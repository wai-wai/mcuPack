// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.6 M69-②：aria2 下载引擎（可选，默认不捆绑 GPL 组件）。
//
// 调用规范（硬性约束，§6.8.6 逐条兑现）：
//   1. **RPC 优先**：`aria2c --enable-rpc --rpc-listen-port=<空闲端口>
//      --rpc-secret=<随机>`，JSON-RPC `aria2.addUri` 一次提交官方+镜像 URL 数组
//      （多源同一文件），`aria2.tellStatus` 轮询进度；完成后立刻结束进程。
//   2. RPC 起不来（进程退出 / 端口被占 / 超时无响应）→ 退化 CLI：
//      `-x N -s N -c --dir=<目录> -o <文件名>`，解析摘要行取进度。
//   3. aria2 整体失败 → finished 带错误回来，由调用方回退 QtDownloader，
//      用户只看到「下载失败」，不暴露「下载器故障」这类实现细节。
//   4. 只允许 https（回环例外同 PackDownloader）；**URL 一律作为 QProcess
//      参数数组传入，禁止拼进命令行字符串**。
//   5. 不开 `--rpc-allow-origin-all`、不监听 0.0.0.0（RPC 只绑回环）；
//      进程结束即释放端口。
//   6. 默认不捆绑 aria2c.exe：约定路径 `tools/sdk/aria2/aria2c.exe`，或设置里
//      显式指定（EnvironmentOptions.aria2Path）。
//
// 用法：与 PackDownloader 同一信号口径（progress / finished），调用方用
// QEventLoop 等 finished；cancel() 可从其它线程请求取消。

#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

#include <atomic>

class QJsonArray;
class QNetworkAccessManager;
class QProcess;
class QTimer;

namespace McuPack::Infra {

class Aria2Downloader : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        QString aria2Path;        // 显式路径；空 → 按 toolsRoot 约定路径 / PATH 探测
        QString toolsRoot;        // 约定路径 <toolsRoot>/sdk/aria2/aria2c.exe 的根
        int connections = 8;      // -x / -s
        int timeoutMs = 30000;    // RPC 就绪等待上限的基准
        QString proxyHost;        // manual 代理 → --all-proxy
        int proxyPort = 0;
        qint64 maxBytes = 2LL << 30;   // aria2 侧上限（RPC 轮询增量复核 + 完成后按实际文件大小复核）
    };

    explicit Aria2Downloader(Options options, QObject *parent = nullptr);
    ~Aria2Downloader() override;

    // 多源下载：urls[0] 官方，其余镜像；destPath 决定目录与文件名
    void download(const QVector<QUrl> &urls, const QString &destPath);

    // 可从其它线程调用。D13：标志原子写，stopProcess/emit finished 排队回所属线程
    void cancel();

    // 探测可用性：显式路径 → <toolsRoot>/sdk/aria2/aria2c.exe → PATH；找不到返回空串
    static QString resolveAria2Executable(const QString &explicitPath, const QString &toolsRoot);

    // CLI 摘要行解析（纯函数，测试用）：「5.0MiB/20MiB(25%)」→ 已收/总字节；认不出返回 false
    static bool parseCliProgress(const QString &summaryLine, qint64 *received, qint64 *total);

    // 下载前后 URL 口径（与 PackDownloader::isUrlAllowed 同一规则），供调用方预检
    static bool isUrlAllowed(const QUrl &url);

signals:
    void progress(qint64 received, qint64 total);
    void finished(const QString &destPath, const QString &error);   // error 空 = 成功

private:
    // ---- RPC 模式 ----
    void startRpc(const QVector<QUrl> &urls, const QString &destPath);
    void rpcCall(const QString &method, const QJsonArray &params);
    void pollStatus();
    void rpcFailed(const QString &why);   // RPC 折戟 → 转 CLI
    void stopProcess();
    void stopPollTimer();   // 停/删/清空 tellStatus 轮询表（转 CLI、finish、cancelNow 共用）

    // ---- CLI 模式 ----
    void startCli(const QVector<QUrl> &urls, const QString &destPath);
    void finish(const QString &error);

    void cancelNow();   // D13：cancel() 排队到所属线程后真正杀进程/收尾的槽

    Options m_options;
    QProcess *m_proc = nullptr;
    QNetworkAccessManager *m_nam = nullptr;
    QTimer *m_pollTimer = nullptr;   // tellStatus 轮询（D11：转 CLI 必须停掉）
    QString m_destPath;
    QString m_secret;
    int m_port = 0;
    QString m_gid;
    int m_rpcTries = 0;           // addUri 就绪探测次数
    int m_pollTries = 0;          // tellStatus 连续失败次数（进程还活着就容忍抖动）
    bool m_running = false;
    std::atomic_bool m_cancelRequested{false};   // D13：跨线程写、所属线程读
    bool m_cliMode = false;
    bool m_done = false;
    QVector<QUrl> m_urls;
};

} // namespace McuPack::Infra
