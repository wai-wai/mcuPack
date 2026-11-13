// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_store_task.h"

#include "net/aria2_downloader.h"
#include "net/pack_downloader.h"
#include "thread_stop.h"
#include "use_cases/install_pack.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QUrl>

namespace McuPack::App {

namespace {
// §6.8.6：包 > 50 MB 才切 aria2（Cube 类大资产）；小包 Qt 原生省一个进程
constexpr qint64 kAria2Threshold = 50LL << 20;
} // namespace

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
        packFile = QDir(cacheDir).filePath(name.isEmpty() ? QStringLiteral("download.pack") : name);

        QEventLoop loop;
        // QueuedConnection + worker 线程内的上下文对象：下载器对拒绝路径会同步
        // emit finished，直接连接的话 loop.quit() 会在 exec() 之前调用而失效（实测卡死）；
        // 而接收上下文若用 this（QThread 对象活在主线程），排队信号会投到主线程队列，
        // run() 里的事件循环同样等不到。ctx 生于本线程、活在本线程，投递才落对地方。
        QObject ctx;

        // ---- 引擎选择（§6.8.6）：大包 + aria2c 在位 → aria2（RPC→CLI），失败回退 Qt ----
        if (m_request.expectedSize >= kAria2Threshold
            && !Infra::Aria2Downloader::resolveAria2Executable(m_request.aria2Path,
                                                               m_request.toolsRoot)
                    .isEmpty()) {
            Infra::Aria2Downloader::Options aopts;
            aopts.aria2Path = m_request.aria2Path;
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
            aria2.download(
                Infra::PackDownloader::candidateUrls(QUrl(m_request.url), m_request.mirrorPrefix),
                packFile);
            loop.exec();
            if (aria2Error.isEmpty()) {
                // aria2 成功：直接进安装，不再走 Qt
                auto ok = installPackFromFile(packFile, m_request.packsRoot,
                                              m_request.expectedSize,
                                              [this](const QString &text) { emit statusText(text); });
                m_error = ok.error;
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

        emit statusText(QStringLiteral("正在下载 %1…").arg(m_request.url));
        // §6.8.2 降级链：官方 URL 优先，GitHub 类源再追加加速前缀候选
        downloader.downloadUrls(
            Infra::PackDownloader::candidateUrls(QUrl(m_request.url), m_request.mirrorPrefix),
            packFile);
        loop.exec();

        if (!downloadError.isEmpty()) {
            QFile::remove(packFile);
            m_error = downloadError;
            return;
        }
    }

    if (packFile.isEmpty()) {
        m_error = QStringLiteral("没有指定下载地址或本地 pack 文件");
        return;
    }

    auto outcome = installPackFromFile(packFile, m_request.packsRoot, m_request.expectedSize,
                                       [this](const QString &text) { emit statusText(text); });
    m_error = outcome.error;
    m_installDir = outcome.installDir;

    // 下载缓存不留在磁盘上（§6.8.7：校验失败拒绝入库并删除缓存）
    if (!m_request.url.isEmpty())
        QFile::remove(packFile);
}

} // namespace McuPack::App
