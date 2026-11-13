// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-①：Qt 原生下载器（QNetworkAccessManager 单连接）。
//
// 设计要点（全部来自 §6.8.5 / §6.8.6 的硬性约束）：
//   * **https-only**：非 https 一律拒绝——唯一例外是回环地址（127.0.0.1 / ::1 /
//     localhost）允许 http，这是给单测的本地夹具留的缝，真实商店流量永远 https。
//   * **offline 直接拒绝**：报人话，不发起任何网络请求。
//   * **大小上限 2 GB**：下载中实时累计，超限立刻断（不等下完才发现）。
//   * **超时重试 3 次**：用 reply 的传输超时；重试只针对网络类错误，
//     上限超规 / 用户取消 / https 拒绝不重试。
//   * 落盘用 QSaveFile（半截文件不留名）；进度信号直接透传 reply 的
//     downloadProgress。
//   * Range 续传 / 镜像降级链 / aria2 引擎留 M69-②（§6.8.7 分期）。
//
// 用法：本类是 QObject，须在持有它的线程内使用。同步调用方（PackStoreTask 的
// run()）用 QEventLoop 等 finished 信号；cancel() 可从其它线程请求取消。

#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

namespace McuPack::Infra {

class PackDownloader : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        bool offline = false;                  // NetworkOptions.offline
        QString proxyMode = "system";          // none → NoProxy，其余走系统默认
        qint64 maxBytes = 2LL << 30;           // §6.8.5：默认 2 GB
        int timeoutMs = 30000;                 // 单次传输超时
        int retries = 3;                       // 网络错误重试次数
        bool followRedirects = true;
    };

    explicit PackDownloader(Options options, QObject *parent = nullptr);
    ~PackDownloader() override;

    // 发起异步下载；同一时刻只支持一个任务（再次调用会直接 finished 报错）
    void download(const QUrl &url, const QString &destPath);

    // 可从其它线程调用：请求取消（finished 会带「已取消」错误回来）
    void cancel();

    // §6.8.5：https-only 的唯一判定入口，供 UI 预检与测试复用
    static bool isUrlAllowed(const QUrl &url);

signals:
    void progress(qint64 received, qint64 total);   // total <= 0 = 服务器未声明
    void finished(const QString &destPath, const QString &error);   // error 空 = 成功

private:
    void startAttempt();
    void onReplyFinished();
    void settle(const QString &error);

    Options m_options;
    QNetworkAccessManager *m_nam = nullptr;
    QNetworkReply *m_reply = nullptr;
    QUrl m_url;
    QString m_destPath;
    qint64 m_received = 0;
    int m_attempt = 0;          // 已尝试次数（含当前）
    bool m_cancelRequested = false;
    bool m_sizeCapHit = false;  // 上限超规主动断开——不可重试
    bool m_running = false;
};

} // namespace McuPack::Infra
