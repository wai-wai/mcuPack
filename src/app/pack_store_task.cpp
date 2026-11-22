// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_store_task.h"

#include "mcupacktr.h"
#include "net/aria2_downloader.h"
#include "net/download_engine.h"
#include "net/pack_downloader.h"
#include "thread_stop.h"
#include "use_cases/install_pack.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <QUrl>

namespace McuPack::App {

PackStoreTask::PackStoreTask(Request request, QObject *parent)
    : QThread(parent)
    , m_request(std::move(request))
{
}

PackStoreTask::~PackStoreTask()
{
    App::stopThread(this);
}

void PackStoreTask::run()
{
    QString packFile = m_request.localFile;

    if (!m_request.url.isEmpty()) {
        // ---- 在线下载：缓存到 <packsRoot>/store/cache/<文件名>，装完（无论成败）删除 ----
        Infra::PackDownloader::Options opts;
        opts.offline = m_request.offline;
        opts.proxyMode = m_request.proxyMode;
        opts.proxyHost = m_request.proxyHost;
        opts.proxyPort = m_request.proxyPort;
        if (m_request.sizeCapBytes > 0)
            opts.maxBytes = m_request.sizeCapBytes;
        Infra::PackDownloader downloader(opts);

        const QString cacheDir = QDir(m_request.packsRoot).filePath(QStringLiteral("store/cache"));
        QDir().mkpath(cacheDir);
        const QString name = QFileInfo(QUrl(m_request.url).path()).fileName();
        // D24：缓存文件名加 UUID 唯一化——并发安装两个同名 pack 时旧逻辑写同一个
        // store/cache/<name>，后写会混进前写的字节，sha256 会对半截文件计算。
        // 装（或取消）完都会删缓存，唯一临时名不影响登记与展示。
        packFile = QDir(cacheDir).filePath(
            QStringLiteral("%1.%2.tmp")
                .arg(name.isEmpty() ? QStringLiteral("download.pack") : name,
                     QUuid::createUuid().toString(QUuid::Id128)));

        QEventLoop loop;
        // QueuedConnection + worker 线程内的上下文对象：下载器对拒绝路径会同步
        // emit finished，直接连接的话 loop.quit() 会在 exec() 之前调用而失效（实测卡死）；
        // 而接收上下文若用 this（QThread 对象活在主线程），排队信号会投到主线程队列，
        // run() 里的 QEventLoop 同样等不到。ctx 生于本线程、活在本线程，投递才落对地方。
        QObject ctx;

        // D23：run() 响应 requestInterruption——下载等待期间轮询打断（200ms 粒度，
        // 远小于 stopThread 的 20s 等待），析构停线程不再落到 terminate 强杀
        // QEventLoop 线程（unsafe）这一步。定时器挂 ctx（worker 线程）才会在此循环里触发。
        QTimer stopPoll(&ctx);
        stopPoll.setInterval(200);
        QObject::connect(&stopPoll, &QTimer::timeout, &ctx, [&loop] {
            if (QThread::currentThread()->isInterruptionRequested())
                loop.quit();
        });
        stopPoll.start();

        // ---- 引擎选择（§6.8.6，v2.53 收口为统一入口）：大包 + aria2c 在位 →
        // aria2（RPC→CLI），失败回退 Qt；候选 URL 改写也在入口里一并返回 ----
        const Infra::DownloadEngineChoice engine = Infra::chooseDownloadEngine(
            QUrl(m_request.url), m_request.mirrorPrefix, m_request.expectedSize,
            m_request.aria2Path, m_request.toolsRoot, m_request.offline);

        if (engine.engine == Infra::DownloadEngine::Aria2) {
            Infra::Aria2Downloader::Options aopts;
            aopts.aria2Path = engine.aria2Executable;   // 已解析的在位路径
            aopts.toolsRoot = m_request.toolsRoot;
            aopts.proxyHost = m_request.proxyHost;
            aopts.proxyPort = m_request.proxyPort;
            if (m_request.sizeCapBytes > 0)
                aopts.maxBytes = m_request.sizeCapBytes;
            Infra::Aria2Downloader aria2(aopts);

            QObject::connect(&aria2, &Infra::Aria2Downloader::progress, this,
                             [this](qint64 rec, qint64 total) { emit downloadProgress(rec, total); });
            QString aria2Error;
            QObject::connect(&aria2, &Infra::Aria2Downloader::finished, &ctx,
                             [&](const QString &, const QString &error) {
                                 aria2Error = error;
                                 loop.quit();
                             },
                             Qt::QueuedConnection);
            aria2.download(engine.urls, packFile);
            loop.exec();
            if (QThread::currentThread()->isInterruptionRequested()) {
                // D23：下载中被取消——半截缓存不留，任务体面退出（不再有 terminate 强杀）。
                // 不调 cancel()：它是排队执行，run() 返回后 worker 事件循环即结束、
                // 永不投递；进程回收靠 aria2 析构里的 stopProcess()。
                m_cancelled = true;   // D28：让对话框区分「用户取消」与「安装失败」
                QFile::remove(packFile);
                m_error = Tr::tr("安装已取消");
                return;
            }
            if (aria2Error.isEmpty()) {
                // aria2 成功：直接进安装，不再走 Qt
                auto ok = installPackFromFile(packFile, m_request.packsRoot,
                                              m_request.expectedSize,
                                              [this](const QString &text) { emit statusText(text); });
                m_error = ok.error;
                m_warning = ok.warning;
                m_installDir = ok.installDir;
                QFile::remove(packFile);
                return;
            }
            // aria2 失败：清掉半截文件，静默回退 QtDownloader（§6.8.6 规范 3）
            QFile::remove(packFile);
        }

        QObject::connect(&downloader, &Infra::PackDownloader::progress, this,
                         [this](qint64 rec, qint64 total) {
                             emit downloadProgress(rec, total);
                         });
        QString downloadError;
        QObject::connect(&downloader, &Infra::PackDownloader::finished, &ctx,
                         [&](const QString &, const QString &error) {
                             downloadError = error;
                             loop.quit();
                         },
                         Qt::QueuedConnection);

        emit statusText(Tr::tr("正在下载 %1…").arg(m_request.url));
        // §6.8.2 降级链候选已由引擎选择入口一并改写（官方 + 加速前缀）
        downloader.downloadUrls(engine.urls, packFile);
        loop.exec();

        if (QThread::currentThread()->isInterruptionRequested()) {
            // D23：Qt 下载路径同款取消出口——传输收尾靠 PackDownloader 析构
            // （QNAM 销毁中断在途请求），排队 cancel() 在 run() 返回后不投递。
            m_cancelled = true;   // D28
            QFile::remove(packFile);
            m_error = Tr::tr("安装已取消");
            return;
        }
        if (!downloadError.isEmpty()) {
            QFile::remove(packFile);
            m_error = downloadError;
            return;
        }
    }

    if (packFile.isEmpty()) {
        m_error = Tr::tr("没有指定下载地址或本地 pack 文件");
        return;
    }

    // D23：取消请求在下载后、重安装前也生效（本地大包安装前的最后出口）
    if (QThread::currentThread()->isInterruptionRequested()) {
        m_cancelled = true;   // D28
        m_error = Tr::tr("安装已取消");
        return;
    }

    auto outcome = installPackFromFile(packFile, m_request.packsRoot, m_request.expectedSize,
                                       [this](const QString &text) { emit statusText(text); });
    m_error = outcome.error;
    m_warning = outcome.warning;
    m_installDir = outcome.installDir;

    // 下载缓存不留在磁盘上（§6.8.7：校验失败拒绝入库并删除缓存）
    if (!m_request.url.isEmpty())
        QFile::remove(packFile);
}

} // namespace McuPack::App
