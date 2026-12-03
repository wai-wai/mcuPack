// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "aria2_downloader.h"

#include "mcupacktr.h"

#include "pack_downloader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTimer>
#include <QUrl>

namespace McuPack::Infra {

namespace {
// JSON-RPC 回环端点（aria2 RPC 固定路径）
constexpr auto kRpcUrl = "http://127.0.0.1:%1/jsonrpc";

QNetworkRequest rpcRequest(int port)
{
    QNetworkRequest req(QUrl(QString::fromLatin1(kRpcUrl).arg(port)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setTransferTimeout(5000);
    return req;
}

QString tokenParam(const QString &secret)
{
    return QStringLiteral("token:%1").arg(secret);
}

// 找一个空闲回环端口：bind :0 → 读回端口号 → 释放（aria2 起来前有小概率被抢，可接受）
int findFreePort()
{
    QTcpServer probe;
    if (!probe.listen(QHostAddress::LocalHost))
        return 0;
    const int port = probe.serverPort();
    probe.close();
    return port;
}
} // namespace

bool Aria2Downloader::isUrlAllowed(const QUrl &url)
{
    return PackDownloader::isUrlAllowed(url);
}

QString Aria2Downloader::resolveAria2Executable(const QString &explicitPath, const QString &toolsRoot)
{
    if (!explicitPath.isEmpty()) {
        const QFileInfo fi(explicitPath);
        if (fi.isFile() && fi.isExecutable())
            return fi.absoluteFilePath();
        return QString();
    }
    // §6.8.6 约定路径：tools/sdk/aria2/aria2c.exe
    if (!toolsRoot.isEmpty()) {
        const QString conventional =
            QDir(toolsRoot).filePath(QStringLiteral("sdk/aria2/aria2c.exe"));
        const QFileInfo fi(conventional);
        if (fi.isFile() && fi.isExecutable())
            return fi.absoluteFilePath();
    }
    return QStandardPaths::findExecutable(QStringLiteral("aria2c"));
}

bool Aria2Downloader::parseCliProgress(const QString &summaryLine, qint64 *received, qint64 *total)
{
    // aria2c 控制台摘要：[#a1b2c3 5.0MiB/20MiB(25%) CN:4 DL:2.1MiB ETA:8s]
    static const QRegularExpression rx(
        QStringLiteral("([0-9]+(?:\\.[0-9]+)?)([KMGT]?i?B)/([0-9]+(?:\\.[0-9]+)?)([KMGT]?i?B)\\("));
    const QRegularExpressionMatch m = rx.match(summaryLine);
    if (!m.hasMatch())
        return false;

    auto unitBytes = [](const QString &unit) -> qint64 {
        if (unit.startsWith(QLatin1Char('K'))) return 1024LL;
        if (unit.startsWith(QLatin1Char('M'))) return 1024LL * 1024;
        if (unit.startsWith(QLatin1Char('G'))) return 1024LL * 1024 * 1024;
        if (unit.startsWith(QLatin1Char('T'))) return 1024LL * 1024 * 1024 * 1024;
        return 1LL;
    };
    const double got = m.captured(1).toDouble() * unitBytes(m.captured(2));
    const double all = m.captured(3).toDouble() * unitBytes(m.captured(4));
    if (all <= 0)
        return false;
    if (received)
        *received = qint64(got);
    if (total)
        *total = qint64(all);
    return true;
}

// ---------------------------------------------------------------- 生命周期

Aria2Downloader::Aria2Downloader(Options options, QObject *parent)
    : QObject(parent)
    , m_options(std::move(options))
{
}

Aria2Downloader::~Aria2Downloader()
{
    stopProcess();
}

void Aria2Downloader::download(const QVector<QUrl> &urls, const QString &destPath)
{
    if (m_running) {
        emit finished(destPath, Tr::tr("已有下载在进行中"));
        return;
    }
    for (const QUrl &u : urls) {
        if (!isUrlAllowed(u)) {
            emit finished(destPath,
                          Tr::tr("出于安全考虑只允许 https 下载（%1）").arg(u.toString()));
            return;
        }
    }
    if (urls.isEmpty() || destPath.isEmpty()) {
        emit finished(destPath, Tr::tr("没有可用的下载地址或目标路径为空"));
        return;
    }

    m_urls = urls;
    m_destPath = destPath;
    m_gid.clear();
    m_rpcTries = 0;
    m_pollTries = 0;
    m_cancelRequested = false;
    m_cliMode = false;
    m_done = false;
    m_running = true;
    // D11：上一轮（或 cancel 后）残留的轮询定时器清掉，避免双轮询
    stopPollTimer();
    // QNAM 复用：每次 download 都 new 一份要到析构才释放，下载次数一多
    // 连接缓存随对象堆积（PackDownloader 同款：构造期一份用到底）
    if (!m_nam)
        m_nam = new QNetworkAccessManager(this);
    startRpc(urls, destPath);
}

void Aria2Downloader::cancel()
{
    // D13（2026-11-18）：同 PackDownloader——「可从其它线程调用」要兑现。
    // 标志原子写；stopProcess()（terminate/waitForFinished/kill）与 emit
    // finished 都涉及本对象线程的状态，排队回所属线程执行（调用方在
    // QEventLoop 里等 finished，排队不影响取消语义）。
    m_cancelRequested = true;
    QMetaObject::invokeMethod(this, &Aria2Downloader::cancelNow, Qt::QueuedConnection);
}

void Aria2Downloader::cancelNow()
{
    stopProcess();
    stopPollTimer();   // RPC 已就绪时轮询表在跑，取消同样要停
    if (m_running && !m_done) {
        m_done = true;
        m_running = false;
        emit finished(m_destPath, Tr::tr("已取消"));
    }
}

void Aria2Downloader::stopPollTimer()
{
    if (!m_pollTimer)
        return;
    m_pollTimer->stop();
    m_pollTimer->deleteLater();
    m_pollTimer = nullptr;
}

void Aria2Downloader::stopProcess()
{
    if (!m_proc)
        return;
    QProcess *proc = m_proc;
    m_proc = nullptr;
    proc->disconnect(this);
    if (proc->state() != QProcess::NotRunning) {
        proc->terminate();
        if (!proc->waitForFinished(2000))
            proc->kill();
        if (proc->state() != QProcess::NotRunning)
            proc->waitForFinished(1000);   // kill 后补一拍收尸（与 supervisor 三段回收同口径）
    }
    proc->deleteLater();
}

// ---------------------------------------------------------------- RPC 模式

void Aria2Downloader::startRpc(const QVector<QUrl> &urls, const QString &destPath)
{
    const QString exe = resolveAria2Executable(m_options.aria2Path, m_options.toolsRoot);
    if (exe.isEmpty()) {
        startCli(urls, destPath);
        return;
    }

    m_port = findFreePort();
    if (m_port == 0) {
        startCli(urls, destPath);
        return;
    }
    m_secret = QString::number(QRandomGenerator::system()->generate64(), 16);

    m_proc = new QProcess(this);
    QStringList args;
    args << QStringLiteral("--enable-rpc")
         << QStringLiteral("--rpc-listen-port=%1").arg(m_port)
         << QStringLiteral("--rpc-secret=%1").arg(m_secret)
         << QStringLiteral("--rpc-max-request-size=1M")
         << QStringLiteral("--dir=%1").arg(QFileInfo(destPath).absolutePath())
         << QStringLiteral("--continue=true")
         << QStringLiteral("--max-connection-per-server=%1").arg(m_options.connections)
         << QStringLiteral("--split=%1").arg(m_options.connections)
         << QStringLiteral("--console-log-level=warn");
    if (m_options.proxyPort > 0 && !m_options.proxyHost.isEmpty())
        args << QStringLiteral("--all-proxy=http://%1:%2").arg(m_options.proxyHost)
                                                                  .arg(m_options.proxyPort);
    // 不加 --rpc-allow-origin-all / --rpc-listen-all：只绑回环（§6.8.6 规范 5）

    // F9-2：先挂槽再 start。R1 已证 Windows 上 FailedToStart 在 start() 内同步发
    // errorOccurred；此前 connect 在 start 之后，信号丢失后只能等 addUri 25×300ms
    // 超时才报"RPC 无响应"，真实原因（进程起不来）被掩盖。
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_running || m_done || m_cliMode)
            return;
        if (m_gid.isEmpty())
            rpcFailed(Tr::tr("aria2c 进程启动失败"));   // RPC 未就绪 → 转 CLI
        else if (m_proc && m_proc->state() == QProcess::NotRunning)
            rpcFailed(Tr::tr("aria2c 进程退出"));
    });
    connect(m_proc, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        if (m_running && !m_done && !m_cliMode && m_gid.isEmpty())
            rpcFailed(Tr::tr("aria2c 进程提前退出"));
    });
    m_proc->start(exe, args);

    // RPC 就绪探测：addUri 一次提交全部 URL（多源同一文件，§6.8.6 规范 1）
    QJsonArray uriList;
    for (const QUrl &u : urls)
        uriList.append(u.toString());
    QJsonObject outOpt;
    outOpt.insert(QStringLiteral("out"), QFileInfo(destPath).fileName());
    QJsonArray params;
    params.append(tokenParam(m_secret));
    params.append(uriList);
    params.append(outOpt);
    rpcCall(QStringLiteral("aria2.addUri"), params);
}

void Aria2Downloader::rpcCall(const QString &method, const QJsonArray &params)
{
    // D11：转 CLI 后 RPC 侧一切残留（addUri 300ms 重试链、tellStatus 500ms 轮询）
    // 一律静默——继续打已死的 RPC 端点只会在 m_pollTries>10 时触发 rpcFailed，
    // 把健康的 CLI 下载杀掉，调用方再回退 QtDownloader 重下。
    if (m_done || !m_running || m_cliMode)
        return;
    QJsonObject body;
    body.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    body.insert(QStringLiteral("id"), QStringLiteral("mcupack"));
    body.insert(QStringLiteral("method"), method);
    body.insert(QStringLiteral("params"), params);

    QNetworkReply *reply = m_nam->post(rpcRequest(m_port), QJsonDocument(body).toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply, method] {
        reply->deleteLater();
        if (m_done || !m_running || m_cliMode)   // D11：CLI 模式下在途回复一律丢弃
            return;
        if (reply->error() != QNetworkReply::NoError) {
            if (m_gid.isEmpty() && method == QLatin1String("aria2.addUri")) {
                // 进程还没起来：间隔重试，超限（约 8s）转 CLI
                if (++m_rpcTries < 25) {
                    QTimer::singleShot(300, this, [this] {
                        // 重新发起 addUri（参数原样重建）
                        QJsonArray uriList;
                        for (const QUrl &u : m_urls)
                            uriList.append(u.toString());
                        QJsonObject outOpt;
                        outOpt.insert(QStringLiteral("out"), QFileInfo(m_destPath).fileName());
                        QJsonArray p;
                        p.append(tokenParam(m_secret));
                        p.append(uriList);
                        p.append(outOpt);
                        rpcCall(QStringLiteral("aria2.addUri"), p);
                    });
                } else {
                    rpcFailed(Tr::tr("aria2 RPC 无响应"));
                }
            } else if (!m_gid.isEmpty() && method == QLatin1String("aria2.tellStatus")) {
                if (++m_pollTries > 10)
                    rpcFailed(Tr::tr("aria2 RPC 轮询失败"));
            }
            return;
        }

        const QJsonObject resp = QJsonDocument::fromJson(reply->readAll()).object();
        if (resp.contains(QStringLiteral("error"))) {
            const QString msg = resp.value(QStringLiteral("error")).toObject()
                                    .value(QStringLiteral("message")).toString();
            if (!m_gid.isEmpty()) {
                rpcFailed(msg.isEmpty() ? Tr::tr("aria2 RPC 错误") : msg);
            } else {
                rpcFailed(msg.isEmpty() ? Tr::tr("aria2 RPC 拒绝请求") : msg);
            }
            return;
        }

        if (method == QLatin1String("aria2.addUri")) {
            m_gid = resp.value(QStringLiteral("result")).toString();
            if (m_gid.isEmpty()) {
                rpcFailed(Tr::tr("aria2 未返回 gid"));
                return;
            }
            // 就绪 → 开始轮询（D11：存成员句柄，转 CLI / 析构时必须停掉）
            m_pollTimer = new QTimer(this);
            connect(m_pollTimer, &QTimer::timeout, this, &Aria2Downloader::pollStatus);
            m_pollTimer->start(500);
            return;
        }
        if (method == QLatin1String("aria2.tellStatus")) {
            // aria2 的长度字段以字符串返回
            const QJsonObject st = resp.value(QStringLiteral("result")).toObject();
            const QString status = st.value(QStringLiteral("status")).toString();
            const qint64 total = st.value(QStringLiteral("totalLength")).toString().toLongLong();
            const qint64 done = st.value(QStringLiteral("completedLength")).toString().toLongLong();
            m_pollTries = 0;
            if (total > 0)
                emit progress(done, total);
            // R-P2：completedLength 增量复核——超限立即止损（对照 pack_downloader
            // 落地前实时 sizeCap），不等 complete 后才查 fi.size()（2GB+ 大包撑满
            // 磁盘才报错）。杀进程即停 RPC 任务，半截文件一并清掉。
            if (m_options.maxBytes > 0 && done > m_options.maxBytes) {
                stopProcess();
                QFile::remove(m_destPath);
                finish(Tr::tr("下载超过大小上限（%1 MB）").arg(m_options.maxBytes >> 20));
                return;
            }
            if (status == QLatin1String("complete")) {
                stopProcess();
                const QFileInfo fi(m_destPath);
                if (m_options.maxBytes > 0 && fi.size() > m_options.maxBytes) {
                    QFile::remove(m_destPath);
                    finish(Tr::tr("下载超过大小上限（%1 MB）").arg(m_options.maxBytes >> 20));
                } else {
                    finish(QString());
                }
            } else if (status == QLatin1String("error") || status == QLatin1String("removed")) {
                const QString msg = st.value(QStringLiteral("errorMessage")).toString();
                QFile::remove(m_destPath);
                rpcFailed(msg.isEmpty() ? Tr::tr("下载失败") : msg);
            }
        }
    });
}

void Aria2Downloader::pollStatus()
{
    if (m_done || !m_running || m_gid.isEmpty())
        return;
    QJsonArray p;
    p.append(tokenParam(m_secret));
    p.append(m_gid);
    rpcCall(QStringLiteral("aria2.tellStatus"), p);
}

void Aria2Downloader::rpcFailed(const QString &why)
{
    if (m_done || !m_running)
        return;
    if (m_cliMode) {
        // CLI 也失败：不再有退路（调用方回退 QtDownloader）
        stopProcess();
        m_done = true;
        m_running = false;
        emit finished(m_destPath, why);
        return;
    }
    stopProcess();
    startCli(m_urls, m_destPath);   // 规范 2：RPC 起不来退化 CLI
}

// ---------------------------------------------------------------- CLI 模式

void Aria2Downloader::startCli(const QVector<QUrl> &urls, const QString &destPath)
{
    m_cliMode = true;
    // D11：斩断 RPC 侧一切残留——500ms 轮询定时器与 gid 必须清掉，否则残留
    // 轮询对已死的 RPC 端点继续 tellStatus，~5s 后 m_pollTries>10 触发
    // rpcFailed → stopProcess() 杀死刚起步的健康 CLI 下载。
    stopPollTimer();
    m_gid.clear();
    m_pollTries = 0;
    m_rpcTries = 0;
    const QString exe = resolveAria2Executable(m_options.aria2Path, m_options.toolsRoot);
    if (exe.isEmpty()) {
        m_done = true;
        m_running = false;
        emit finished(destPath, Tr::tr("找不到 aria2c.exe（设置 → 环境与路径 可指定，或放 tools/sdk/aria2/）"));
        return;
    }

    m_proc = new QProcess(this);
    QStringList args;
    args << QStringLiteral("-x%1").arg(m_options.connections)
         << QStringLiteral("-s%1").arg(m_options.connections)
         << QStringLiteral("-c")
         << QStringLiteral("--dir=%1").arg(QFileInfo(destPath).absolutePath())
         << QStringLiteral("-o%1").arg(QFileInfo(destPath).fileName())
         << QStringLiteral("--summary-interval=1")
         << QStringLiteral("--console-log-level=warn");
    if (m_options.proxyPort > 0 && !m_options.proxyHost.isEmpty())
        args << QStringLiteral("--all-proxy=http://%1:%2").arg(m_options.proxyHost)
                                                                  .arg(m_options.proxyPort);
    for (const QUrl &u : urls)
        args << u.toString();   // URL 一律独立参数（§6.8.6 规范 4）

    // F9-2：同 RPC 路径——先挂槽再 start，保证 FailedToStart 同步信号不丢。
    connect(m_proc, &QProcess::readyReadStandardOutput, this, [this] {
        const QString out = QString::fromLocal8Bit(m_proc->readAllStandardOutput());
        for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            qint64 rec = 0, total = 0;
            if (parseCliProgress(line, &rec, &total))
                emit progress(rec, total);
        }
    });
    connect(m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        if (m_done || !m_running)
            return;
        m_done = true;
        m_running = false;
        const QFileInfo fi(m_destPath);
        // D38：CLI 成功分支补 maxBytes 复核（与 RPC complete 分支 :334 同款）——
        // 旧实现只查 size()>0，超限文件照报成功。
        if (code == 0 && fi.isFile() && fi.size() > 0
            && m_options.maxBytes > 0 && fi.size() > m_options.maxBytes) {
            QFile::remove(m_destPath);
            finish(Tr::tr("下载超过大小上限（%1 MB）").arg(m_options.maxBytes >> 20));
        } else if (code == 0 && fi.isFile() && fi.size() > 0) {
            finish(QString());
        } else {
            // 规范 3：不报「下载器故障」，只给一条可读的下载失败
            finish(Tr::tr("下载失败（aria2c 退出码 %1）").arg(code));
        }
    });
    m_proc->start(exe, args);
}

void Aria2Downloader::finish(const QString &error)
{
    // 下载结束必须停掉 tellStatus 轮询表：pollStatus 有 m_done 空转守卫，但
    // 定时器本身挂到下一次 download（或析构）是纯泄漏
    stopPollTimer();
    m_done = true;
    m_running = false;
    emit finished(m_destPath, error);
}

} // namespace McuPack::Infra
