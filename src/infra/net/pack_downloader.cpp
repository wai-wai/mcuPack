// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_downloader.h"

#include "mcupacktr.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>
#include <utility>

namespace McuPack::Infra {

namespace {
// 回环地址例外：本地夹具（单测）走 http 允许
bool isLoopbackHost(const QUrl &url)
{
    const QString host = url.host();
    if (host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0)
        return true;
    QHostAddress addr;
    return addr.setAddress(host) && addr.isLoopback();
}

// §6.8.2 ②：加速前缀只对 GitHub 类域名生效（§6.8.4 的工具链资产都落在这两个域）
bool isGithubHost(const QUrl &url)
{
    const QString host = url.host().toLower();
    return host == QLatin1String("github.com")
        || host == QLatin1String("objects.githubusercontent.com");
}

bool isUsablePrefix(const QUrl &prefix)
{
    if (!prefix.isValid() || prefix.host().isEmpty())
        return false;
    // 前缀本身必须 https（回环 http 留给单测夹具，与 isUrlAllowed 同一口径）
    if (prefix.scheme() == QLatin1String("https"))
        return true;
    return prefix.scheme() == QLatin1String("http") && isLoopbackHost(prefix);
}
} // namespace

bool PackDownloader::isUrlAllowed(const QUrl &url)
{
    if (url.scheme() == QLatin1String("https"))
        return true;
    return url.scheme() == QLatin1String("http") && isLoopbackHost(url);
}

QVector<QUrl> PackDownloader::candidateUrls(const QUrl &official, const QString &prefix)
{
    QVector<QUrl> urls;
    if (official.isValid() && !official.host().isEmpty())
        urls.push_back(official);
    const QUrl prefixUrl(prefix.trimmed());
    if (!prefix.trimmed().isEmpty() && isUsablePrefix(prefixUrl) && isGithubHost(official)) {
        // 改写规则：前缀整串拼在原 URL 前（业界镜像前缀通用格式，
        // 如 "https://ghfast.top/https://github.com/xpack-dev-tools/..."）
        const QUrl rewritten(prefix.trimmed() + official.toString());
        if (rewritten.isValid() && isUrlAllowed(rewritten)
            && rewritten.toString() != official.toString()) {
            urls.push_back(rewritten);
        }
    }
    return urls;
}

// ---------------------------------------------------------------- 生命周期

PackDownloader::PackDownloader(Options options, QObject *parent)
    : QObject(parent)
    , m_options(std::move(options))
{
    m_nam = new QNetworkAccessManager(this);
    // 代理映射（M69-②）：none → 显式 NoProxy；manual + host/port → HttpProxy；
    // system（默认）与其余情况不做任何设置，QNAM 自动读系统代理。
    if (m_options.proxyMode == QLatin1String("none")) {
        m_nam->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    } else if (m_options.proxyMode == QLatin1String("manual")
               && !m_options.proxyHost.isEmpty() && m_options.proxyPort > 0) {
        m_nam->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, m_options.proxyHost,
                                      quint16(m_options.proxyPort)));
    }
}

PackDownloader::~PackDownloader()
{
    if (m_reply)
        m_reply->deleteLater();
    for (Part &p : m_parts) {
        if (p.reply)
            p.reply->deleteLater();
        delete p.file;
    }
}

// ---------------------------------------------------------------- 启动

void PackDownloader::download(const QUrl &url, const QString &destPath)
{
    downloadUrls({url}, destPath);
}

void PackDownloader::downloadUrls(const QVector<QUrl> &urls, const QString &destPath)
{
    if (m_running) {
        emit finished(destPath, Tr::tr("已有下载在进行中"));
        return;
    }
    if (m_options.offline) {
        emit finished(destPath, Tr::tr("当前处于离线模式（设置 → 网络与下载）,请关闭离线模式或改用本地文件安装"));
        return;
    }
    for (const QUrl &u : urls) {
        if (!isUrlAllowed(u)) {
            emit finished(destPath, Tr::tr("出于安全考虑只允许 https 下载（%1）").arg(u.toString()));
            return;
        }
    }
    if (urls.isEmpty()) {
        emit finished(destPath, Tr::tr("没有可用的下载地址"));
        return;
    }
    if (destPath.isEmpty()) {
        emit finished(destPath, Tr::tr("下载目标路径为空"));
        return;
    }
    // v2.180：目标父目录不存在时自动创建（QSaveFile/QFile 不会建父目录）。
    // 全新目标机 <packsRoot>/store/ 从未生成 → 索引下载必报「系统找不到指定的路径」
    //（MCU-E051 的实锤根因）；pack 缓存目录调用方已建，这里兜底统一把关。
    const QString destDir = QFileInfo(destPath).absolutePath();
    if (!QDir().mkpath(destDir)) {
        emit finished(destPath, Tr::tr("无法创建下载目标目录：%1").arg(destDir));
        return;
    }

    m_urls = urls;
    m_destPath = destPath;
    m_urlIndex = 0;
    m_sourceErrors.clear();
    m_cancelRequested = false;
    m_sizeCapHit = false;
    m_running = true;
    startSource();
}

void PackDownloader::startSource()
{
    m_url = m_urls.at(m_urlIndex);
    m_attempt = 0;
    m_upgradeChecked = false;
    m_dual = false;
    startAttempt();
}

void PackDownloader::startAttempt()
{
    ++m_attempt;
    m_dual = false;
    // D60：单连接累计必须随新 attempt 复位——downloadProgress 是每 reply 的
    // 累计，重试/回退新 reply 从 0 重新计；若 readyRead 先于 progress 到达，
    // 上一次 attempt 的陈旧 m_received（可能近上限）会误触 sizeCap 提前 abort。
    m_received = 0;
    discardSingleFile();
    singleAttempt();
}

void PackDownloader::discardSingleFile()
{
    if (m_singleFile) {
        m_singleFile->deleteLater();   // 未 commit 的 QSaveFile 析构即丢半截
        m_singleFile = nullptr;
    }
    m_singleWritten = 0;
    m_writeError.clear();
}

void PackDownloader::singleAttempt()
{
    QNetworkRequest req(m_url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);   // https 不经手降级
    req.setTransferTimeout(m_options.timeoutMs);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("mcuPlugin"));

    m_reply = m_nam->get(req);

    connect(m_reply, &QNetworkReply::downloadProgress, this,
            [this](qint64 rec, qint64 total) {
                m_received = rec;
                emit progress(rec, total);
            });
    connect(m_reply, &QNetworkReply::readyRead, this, [this]() {
        // 首个数据块到达时做一次「升级双连接」判定：声明支持 Range 且够大才拆
        if (!m_upgradeChecked && m_reply) {
            m_upgradeChecked = true;
            const QVariant len = m_reply->header(QNetworkRequest::ContentLengthHeader);
            const qint64 total = len.isValid() ? len.toLongLong() : -1;
            if (maybeUpgradeToDual(m_reply, total)) {
                m_upgrading = true;          // 让 abort 触发的 finished 走换道分支
                m_dualTotal = total;
                m_reply->abort();
                return;
            }
        }
        // 大小上限在数据落地前把关；total 是服务器声明的，可能造假
        if (m_options.maxBytes > 0 && m_received + m_reply->bytesAvailable() > m_options.maxBytes) {
            m_sizeCapHit = true;
            m_reply->abort();
            return;
        }
        // D2-M5：流式落盘，不再攒整个包到 readAll——2GB 量级的包不该吃同等内存。
        // 写失败不走就地 settle（reply 还活着），与 sizeCap 同款：置标志 + abort，
        // 由 onSingleFinished 的分支收口。
        const qint64 incoming = m_reply->bytesAvailable();
        if (incoming > 0) {
            if (!m_singleFile) {
                m_singleFile = new QSaveFile(m_destPath, this);
                if (!m_singleFile->open(QIODevice::WriteOnly)) {
                    m_writeError = m_singleFile->errorString();
                    m_reply->abort();
                    return;
                }
            }
            m_singleWritten += m_singleFile->write(m_reply->readAll());
            if (m_singleFile->error() != QFileDevice::NoError) {
                m_writeError = m_singleFile->errorString();
                m_reply->abort();
                return;
            }
        }
    });
    connect(m_reply, &QNetworkReply::finished, this, &PackDownloader::onSingleFinished);
}

// ---------------------------------------------------------------- 单连接收尾

void PackDownloader::onSingleFinished()
{
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    if (!reply)
        return;
    reply->deleteLater();

    // 首块判定要升级双连接：这次 finished 是 abort 造成的，换道而不是报错
    if (m_upgrading) {
        m_upgrading = false;
        if (m_cancelRequested) {
            settle(Tr::tr("已取消"));
            return;
        }
        discardSingleFile();   // 单连接半截数据作废，双连接自建分片文件
        startDual(m_dualTotal);
        return;
    }

    if (m_cancelRequested) {
        discardSingleFile();
        settle(Tr::tr("已取消"));
        return;
    }

    if (m_sizeCapHit) {
        settle(Tr::tr("下载超过大小上限（%1 MB）").arg(m_options.maxBytes >> 20));
        return;
    }

    if (!m_writeError.isEmpty()) {
        settle(Tr::tr("无法写入下载文件：%1（%2）").arg(m_destPath, m_writeError));
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        // 网络/代理类错误按次数重试；内容类（403/404 等，枚举自 ContentAccessDeniedError
        // 起）不重试——换源或报错都比重试同一坏 URL 快。OperationCanceledError 只可能
        // 来自 setTransferTimeout（传输超时）——用户取消在上面 m_cancelRequested 分支
        // 已经截住了。
        const bool retryable =
            reply->error() == QNetworkReply::TimeoutError
            || reply->error() == QNetworkReply::OperationCanceledError
            || reply->error() < QNetworkReply::ContentAccessDenied;
        if (retryable && m_attempt < m_options.retries) {
            startAttempt();
            return;
        }
        if (!tryNextSource(Tr::tr("下载失败：%1").arg(reply->errorString())))
            return;   // settle 已在 tryNextSource 里完成
        return;
    }

    if (!m_singleFile) {
        if (!tryNextSource(Tr::tr("下载内容为空")))
            return;
        return;
    }
    if (m_options.maxBytes > 0 && m_singleWritten > m_options.maxBytes) {
        discardSingleFile();
        settle(Tr::tr("下载超过大小上限（%1 MB）").arg(m_options.maxBytes >> 20));
        return;
    }
    if (!m_singleFile->commit()) {
        const QString why = m_singleFile->errorString();
        discardSingleFile();
        settle(Tr::tr("无法写入下载文件：%1（%2）").arg(m_destPath, why));
        return;
    }
    discardSingleFile();
    settle(QString());
}

// ---------------------------------------------------------------- 降级链

bool PackDownloader::tryNextSource(const QString &reason)
{
    m_sourceErrors.push_back(
        QStringLiteral("[%1] %2").arg(m_url.host(), reason));
    ++m_urlIndex;
    if (m_urlIndex < m_urls.size()) {
        startSource();
        return true;
    }
    // 全角分号不是 Latin-1 字符，不能用 QLatin1String 包（会变成三个 Latin-1 字节）
    settle(m_sourceErrors.join(Tr::tr("；")));
    return false;
}

// ---------------------------------------------------------------- 双连接 Range（M69-②）

bool PackDownloader::maybeUpgradeToDual(QNetworkReply *reply, qint64 total)
{
    if (m_options.dualMinBytes <= 0 || m_cancelRequested)
        return false;
    if (total < m_options.dualMinBytes || total > m_options.maxBytes)
        return false;
    if (!reply->hasRawHeader("Accept-Ranges"))
        return false;
    if (reply->rawHeader("Accept-Ranges") != "bytes")
        return false;
    return true;
}

void PackDownloader::startDual(qint64 total)
{
    const qint64 mid = total / 2;
    m_dual = true;
    m_dualTotal = total;
    m_parts[0] = {};
    m_parts[1] = {};
    m_parts[0].expected = mid;
    m_parts[1].expected = total - mid;

    // 分片文件：dest.part0 / dest.part1；打不开就退回单连接（不算最终失败）
    for (int i = 0; i < 2; ++i) {
        auto *file = new QSaveFile(QStringLiteral("%1.part%2").arg(m_destPath).arg(i), this);
        if (!file->open(QIODevice::WriteOnly)) {
            delete file;
            cleanupDualParts();
            retrySingleAfterDual();
            return;
        }
        m_parts[i].file = file;
    }

    const QByteArray ranges[2] = {
        "bytes=0-" + QByteArray::number(mid - 1),
        "bytes=" + QByteArray::number(mid) + "-"
    };
    for (int i = 0; i < 2; ++i) {
        QNetworkRequest req(m_url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(m_options.timeoutMs);
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("mcuPlugin"));
        req.setRawHeader("Range", ranges[i]);
        m_parts[i].reply = m_nam->get(req);
        connectPart(m_parts[i]);
    }
}

void PackDownloader::connectPart(Part &part)
{
    QNetworkReply *reply = part.reply;
    // 计数只用 readyRead（实际从 reply 读出、写进分片文件的字节）：
    // downloadProgress 与 readyRead 会对同一批字节各记一次，混用必然超账。
    connect(reply, &QNetworkReply::readyRead, this, [this, &part]() {
        if (!part.reply)
            return;
        const qint64 incoming = part.reply->bytesAvailable();
        // 上限按全文件累计把关（两分片之和）；maxBytes<=0 = 不设限
        if (m_options.maxBytes > 0
            && m_parts[0].received + m_parts[1].received + incoming > m_options.maxBytes) {
            m_sizeCapHit = true;
            part.reply->abort();
            return;
        }
        part.received += incoming;
        // v2.180：进度必须上报两分片之和。旧实现按 offset+part.received 各报各的，
        // 两个 reply 的 readyRead 交替触发 → UI 数值在「分片0 的小值」与「中点+分片1」
        // 之间来回跳（实测进度条乱闪闪烁），且永远到不了真实已收总量。
        emit progress(m_parts[0].received + m_parts[1].received, m_dualTotal);
        // D36：write() 返回实际写入字节数——部分写（磁盘临界）会返回 0<n<len，
        // 旧代码只判 <0 会漏，产出半截分片。必须判齐全长。
        const QByteArray chunk = part.reply->readAll();
        if (part.file && part.file->write(chunk) != chunk.size())
            abortDual(Tr::tr("无法写入分片文件（磁盘空间不足？）"));
    });
    const int index = &part == &m_parts[0] ? 0 : 1;
    connect(reply, &QNetworkReply::finished, this, [this, index] { onPartFinished(index); });
}

void PackDownloader::onPartFinished(int index)
{
    if (!m_dual)
        return;   // 另一半失败时已整体拆除，残留的 finished 直接忽略
    Part &part = m_parts[index];
    QNetworkReply *reply = part.reply;
    part.reply = nullptr;
    if (reply)
        reply->deleteLater();

    if (m_cancelRequested) {
        m_dual = false;   // 先摘旗：cleanup 里 abort 对端的 finished 同步进 onPartFinished，靠 !m_dual 早退，不再二次 settle
        cleanupDualParts();
        settle(Tr::tr("已取消"));
        return;
    }
    if (m_sizeCapHit) {
        m_dual = false;   // 同上：先摘旗再拆，防同步 finished 重入
        cleanupDualParts();
        settle(Tr::tr("下载超过大小上限（%1 MB）").arg(m_options.maxBytes >> 20));
        return;
    }
    if (reply && reply->error() != QNetworkReply::NoError) {
        // 任一半失败 → 整体退回单连接重走（§6.8.7：不计为最终失败，也不再二次升级）
        abortDual(reply->errorString());
        retrySingleAfterDual();
        return;
    }
    if (part.file && !part.file->commit()) {
        abortDual(Tr::tr("分片落盘失败"));
        retrySingleAfterDual();
        return;
    }
    delete part.file;
    part.file = nullptr;

    // 两半都齐了才合并
    if (m_parts[0].reply || m_parts[1].reply)
        return;
    if (m_parts[0].received != m_parts[0].expected
        || m_parts[1].received != m_parts[1].expected) {
        // 声明长度对不上（服务器造假/中途截断）→ 单连接重走
        cleanupDualParts();
        retrySingleAfterDual();
        return;
    }
    if (!mergeParts()) {
        cleanupDualParts();
        retrySingleAfterDual();
        return;
    }
    m_dual = false;
    settle(QString());
}

void PackDownloader::retrySingleAfterDual()
{
    m_dual = false;
    m_upgradeChecked = true;   // 双连接这条路走不通，别再升级
    m_attempt = 0;             // §6.8.7：退回单连接不算最终失败，重给满额重试
    m_received = 0;            // D60：回退单连接同样要清单连接累计（走 startAttempt
                               // 的路径已复位，这里直接调 singleAttempt 补上）
    singleAttempt();
}

void PackDownloader::abortDual(const QString &reason)
{
    m_dual = false;   // 先摘旗：另一半的 finished 会被 onPartFinished 忽略
    for (Part &p : m_parts) {
        if (p.reply) {
            p.reply->abort();
            p.reply->deleteLater();
            p.reply = nullptr;
        }
    }
    cleanupDualParts();
    m_sourceErrors.push_back(QStringLiteral("[%1] %2").arg(m_url.host(), reason));
}

void PackDownloader::cleanupDualParts()
{
    // 对端还活着的 reply 一并收掉：否则 settle 后残留 reply 的 readyRead 继续
    // emit progress（假进度报给 UI），且残留 reply 活到下一次 download 时，
    // startDual 的 m_parts[i] = {} 会把它所属的 Part 引用整个换掉。abort 触发
    // 的 finished 若同步进 onPartFinished，靠调用方先摘 m_dual 旗早退。
    // 其余调用点（startDual 开文件失败 / 收齐后核验失败）reply 本就为空，此处为空操作。
    for (Part &p : m_parts) {
        if (p.reply) {
            QNetworkReply *reply = p.reply;
            p.reply = nullptr;
            reply->abort();
            reply->deleteLater();
        }
        delete p.file;
        p.file = nullptr;
    }
    QFile::remove(m_destPath + QStringLiteral(".part0"));
    QFile::remove(m_destPath + QStringLiteral(".part1"));
}

bool PackDownloader::mergeParts()
{
    QSaveFile out(m_destPath);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    qint64 mergedTotal = 0;
    for (int i = 0; i < 2; ++i) {
        QFile in(QStringLiteral("%1.part%2").arg(m_destPath).arg(i));
        if (!in.open(QIODevice::ReadOnly)) {
            out.cancelWriting();
            return false;
        }
        // D36：分片大小必须等于声明长度——磁盘临界写出半截时 onPartFinished 的
        // received 计数（来自 bytesAvailable）仍可能对上，只有读回落盘字节才见真相。
        if (in.size() != m_parts[i].expected) {
            in.close();
            out.cancelWriting();
            return false;
        }
        constexpr qint64 kChunk = 1LL << 20;
        while (!in.atEnd()) {
            const QByteArray block = in.read(kChunk);
            if (block.isEmpty() || out.write(block) != block.size()) {
                out.cancelWriting();
                return false;
            }
            mergedTotal += block.size();
        }
    }
    // 合并总长再兜一层：两片之和必须等于全文件长度，否决截断 pack 冒充成功。
    if (mergedTotal != m_dualTotal) {
        out.cancelWriting();
        return false;
    }
    if (!out.commit())
        return false;
    QFile::remove(m_destPath + QStringLiteral(".part0"));
    QFile::remove(m_destPath + QStringLiteral(".part1"));
    return true;
}

// ---------------------------------------------------------------- 收尾

void PackDownloader::settle(const QString &error)
{
    m_running = false;
    emit finished(m_destPath, error);
}

void PackDownloader::cancel()
{
    // D13（2026-11-18）：头文件宣称「可从其它线程调用」，就得兑现——
    // m_cancelRequested 原子写（跨线程可见），abort() 等 QObject 操作不许从
    // 异线程直接调（QNetworkReply 属于本对象线程），排队回所属线程执行。
    // 调用方都在 QEventLoop 里等 finished，排队不影响取消语义。
    m_cancelRequested = true;
    QMetaObject::invokeMethod(this, &PackDownloader::cancelNow, Qt::QueuedConnection);
}

void PackDownloader::cancelNow()
{
    if (m_reply)
        m_reply->abort();
    for (Part &p : m_parts) {
        if (p.reply)
            p.reply->abort();
    }
}

} // namespace McuPack::Infra
