// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_downloader.h"

#include <QFile>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>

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
} // namespace

bool PackDownloader::isUrlAllowed(const QUrl &url)
{
    if (url.scheme() == QLatin1String("https"))
        return true;
    return url.scheme() == QLatin1String("http") && isLoopbackHost(url);
}

// ---------------------------------------------------------------- 生命周期

PackDownloader::PackDownloader(Options options, QObject *parent)
    : QObject(parent)
    , m_options(std::move(options))
{
    m_nam = new QNetworkAccessManager(this);
    // none → 显式 NoProxy；system（默认）→ 不做任何设置，QNAM 自动读系统代理；
    // manual 的完整代理表单留 M69-②（当前设置里没有 host/port 字段）。
    if (m_options.proxyMode == QLatin1String("none"))
        m_nam->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
}

PackDownloader::~PackDownloader()
{
    if (m_reply)
        m_reply->deleteLater();
}

// ---------------------------------------------------------------- 启动

void PackDownloader::download(const QUrl &url, const QString &destPath)
{
    if (m_running) {
        emit finished(destPath, QStringLiteral("已有下载在进行中"));
        return;
    }
    if (m_options.offline) {
        emit finished(destPath, QStringLiteral("当前处于离线模式（设置 → 网络与下载）,请关闭离线模式或改用本地文件安装"));
        return;
    }
    if (!isUrlAllowed(url)) {
        emit finished(destPath, QStringLiteral("出于安全考虑只允许 https 下载（%1）").arg(url.toString()));
        return;
    }
    if (destPath.isEmpty()) {
        emit finished(destPath, QStringLiteral("下载目标路径为空"));
        return;
    }

    m_url = url;
    m_destPath = destPath;
    m_received = 0;
    m_attempt = 0;
    m_cancelRequested = false;
    m_sizeCapHit = false;
    m_running = true;
    startAttempt();
}

void PackDownloader::startAttempt()
{
    ++m_attempt;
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
        // 大小上限在数据落地前把关；total 是服务器声明的，可能造假
        if (m_received + m_reply->bytesAvailable() > m_options.maxBytes) {
            m_sizeCapHit = true;
            m_reply->abort();
        }
    });
    connect(m_reply, &QNetworkReply::finished, this, &PackDownloader::onReplyFinished);
}

// ---------------------------------------------------------------- 收尾

void PackDownloader::onReplyFinished()
{
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    if (!reply)
        return;
    reply->deleteLater();

    if (m_cancelRequested) {
        settle(QStringLiteral("已取消"));
        return;
    }

    if (m_sizeCapHit) {
        settle(QStringLiteral("下载超过大小上限（%1 MB）").arg(m_options.maxBytes >> 20));
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        // 网络/代理类错误按次数重试；内容类（403/404 等，枚举从 UnknownContentError 起）
        // 不重试。OperationCanceledError 只可能来自 setTransferTimeout（传输超时）——
        // 用户取消在上面 m_cancelRequested 分支已经截住了。
        const bool retryable =
            reply->error() == QNetworkReply::TimeoutError
            || reply->error() == QNetworkReply::OperationCanceledError
            || (reply->error() < QNetworkReply::UnknownContentError
                && reply->error() != QNetworkReply::InsecureRedirectError);
        if (retryable && m_attempt < m_options.retries) {
            startAttempt();
            return;
        }
        settle(QStringLiteral("下载失败：%1").arg(reply->errorString()));
        return;
    }

    const QByteArray data = reply->readAll();
    if (data.isEmpty()) {
        settle(QStringLiteral("下载内容为空"));
        return;
    }
    if (m_options.maxBytes > 0 && data.size() > m_options.maxBytes) {
        settle(QStringLiteral("下载超过大小上限（%1 MB）").arg(m_options.maxBytes >> 20));
        return;
    }

    QSaveFile f(m_destPath);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        settle(QStringLiteral("无法写入下载文件：%1（%2）").arg(m_destPath, f.errorString()));
        return;
    }
    settle(QString());
}

void PackDownloader::settle(const QString &error)
{
    m_running = false;
    emit finished(m_destPath, error);
}

void PackDownloader::cancel()
{
    m_cancelRequested = true;
    if (m_reply)
        m_reply->abort();
}

} // namespace McuPack::Infra
