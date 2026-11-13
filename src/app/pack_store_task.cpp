// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_store_task.h"

#include "net/pack_downloader.h"
#include "thread_stop.h"
#include "use_cases/install_pack.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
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
        Infra::PackDownloader downloader(opts);

        const QString cacheDir = QDir(m_request.packsRoot).filePath(QStringLiteral("store/cache"));
        QDir().mkpath(cacheDir);
        const QString name = QFileInfo(QUrl(m_request.url).path()).fileName();
        packFile = QDir(cacheDir).filePath(name.isEmpty() ? QStringLiteral("download.pack") : name);

        QEventLoop loop;
        QObject::connect(&downloader, &Infra::PackDownloader::progress, this,
                         [this](qint64 rec, qint64 total) {
                             emit downloadProgress(rec, total);
                         });
        // QueuedConnection + worker 线程内的上下文对象：download() 对拒绝路径会同步
        // emit finished，直接连接的话 loop.quit() 会在 exec() 之前调用而失效（实测卡死）；
        // 而接收上下文若用 this（QThread 对象活在主线程），排队信号会投到主线程队列，
        // run() 里的事件循环同样等不到。ctx 生于本线程、活在本线程，投递才落对地方。
        QObject ctx;
        QString downloadError;
        QObject::connect(&downloader, &Infra::PackDownloader::finished, &ctx,
                         [&](const QString &, const QString &error) {
                             downloadError = error;
                             loop.quit();
                         },
                         Qt::QueuedConnection);

        emit statusText(QStringLiteral("正在下载 %1…").arg(m_request.url));
        downloader.download(QUrl(m_request.url), packFile);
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
