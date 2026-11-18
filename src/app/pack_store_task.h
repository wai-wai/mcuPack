// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-①：商店安装任务（在线下载 / 本地文件 → 校验 → 落库），离开 UI 线程。
// 模式仿 PackScanTask（QThread 子类，run() 里干活，析构 wait）。
//
// 在线下载走 PackDownloader（异步信号），所以 run() 里起 QEventLoop 等 finished；
// 本地文件直接进用例。两条路最终都汇到 installPackFromFile 用例。

#pragma once

#include <QThread>
#include <QString>

namespace McuPack::App {

class PackStoreTask : public QThread
{
    Q_OBJECT

public:
    struct Request
    {
        QString url;             // 在线安装（优先）；空 = 只认 localFile
        QString localFile;       // 本地 .pack 兜底（§6.8.1 优先级 3）
        QString packsRoot;       // 安装根目录（packs/<vendor>/<pack>/<version>/ 的根）
        qint64 expectedSize = -1; // 索引声明大小；-1 = 未知（本地文件安装）
        bool offline = false;    // NetworkOptions.offline
        QString proxyMode = QStringLiteral("system");   // system / none / manual
        QString proxyHost;       // manual 时生效（v2.52）
        int proxyPort = 0;       // manual 时生效（v2.52）
        QString mirrorPrefix;    // GitHub 类 URL 的加速前缀；空 = 关闭（v2.52）
        qint64 sizeCapBytes = 0; // 下载大小上限；0 = 默认 2 GB
        // aria2 引擎（§6.8.6）：expectedSize ≥ 50 MB 且 aria2c 可解析时启用；
        // aria2 失败自动回退 QtDownloader，用户只看到「下载失败」
        QString aria2Path;
        QString toolsRoot;
    };

    explicit PackStoreTask(Request request, QObject *parent = nullptr);
    ~PackStoreTask() override;

    void run() override;

    // 只在 finished 之后由主线程调用
    QString error() const { return m_error; }
    QString warning() const { return m_warning; }         // v2.53：无器件描述等非致命提示
    QString installDir() const { return m_installDir; }   // 装好的版本目录
    // D28：用户主动取消（requestInterruption 走到取消出口）≠ 安装失败，
    // 调用方据此不弹「安装失败」框
    bool cancelled() const { return m_cancelled; }

signals:
    void statusText(const QString &text);                 // 阶段进度（人话）
    void downloadProgress(qint64 received, qint64 total);

private:
    Request m_request;
    QString m_error;
    QString m_warning;
    QString m_installDir;
    bool m_cancelled = false;   // D28：run() 取消出口置位（用户主动取消）
};

} // namespace McuPack::App
