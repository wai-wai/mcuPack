// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-①/②：Qt 原生下载器（QNetworkAccessManager）。
//
// 设计要点（全部来自 §6.8.5 / §6.8.6 / §6.8.7 的硬性约束）：
//   * **https-only**：非 https 一律拒绝——唯一例外是回环地址（127.0.0.1 / ::1 /
//     localhost）允许 http，这是给单测的本地夹具留的缝，真实商店流量永远 https。
//   * **offline 直接拒绝**：报人话，不发起任何网络请求。
//   * **镜像降级链（M69-②）**：downloadUrls 按候选顺序逐源尝试（官方 URL →
//     加速前缀改写 URL → …），单源失败换下一源，全部失败才报错（错误串拼各源原因）。
//     candidateUrls 是官方+前缀 → 候选列表的纯函数改写入口。
//   * **代理（M69-②）**：none → NoProxy；manual + host/port → HttpProxy；
//     其余（system）走 QNAM 默认（自动读系统代理）。
//   * **双连接 Range 续传（M69-②）**：单连接首响应若声明 Accept-Ranges 且总大小
//     ≥ dualMinBytes，升级为前后两半并行（各自分片文件），收齐合并；任一半失败
//     退回单连接重走（不计为最终失败、不再二次升级）。
//   * **大小上限 2 GB**：单连接下载中实时累计，超限立刻断；双连接按分片分别把关。
//   * **超时重试 3 次**：只针对网络类错误；上限超规 / 用户取消 / https 拒绝不重试。
//   * 单连接路径流式落盘（QSaveFile，readyRead 增量写、收尾 commit；v2.109 起
//     不再整包攒内存）；双连接分片流式落盘。
//   * aria2 引擎留 Aria2Downloader（§6.8.6），本类不感知。
//
// 用法：本类是 QObject，须在持有它的线程内使用。同步调用方（PackStoreTask 的
// run()）用 QEventLoop 等 finished 信号；cancel() 可从其它线程请求取消。

#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

#include <atomic>

class QNetworkAccessManager;
class QNetworkReply;
class QSaveFile;

namespace McuPack::Infra {

class PackDownloader : public QObject
{
    Q_OBJECT

public:
    struct Options
    {
        bool offline = false;                  // NetworkOptions.offline
        QString proxyMode = "system";          // system / none / manual
        QString proxyHost;                     // manual 时生效
        int proxyPort = 0;                     // manual 时生效（<=0 回落系统默认）
        qint64 maxBytes = 2LL << 30;           // §6.8.5：默认 2 GB
        int timeoutMs = 30000;                 // 单次传输超时
        int retries = 3;                       // 每源网络错误重试次数
        bool followRedirects = true;
        qint64 dualMinBytes = 8LL << 20;       // ≥ 此大小时尝试双连接（0 = 禁用双连接）
    };

    explicit PackDownloader(Options options, QObject *parent = nullptr);
    ~PackDownloader() override;

    // 单源下载（downloadUrls 的便捷形式）
    void download(const QUrl &url, const QString &destPath);

    // §6.8.2 降级链：按 urls 顺序逐源尝试，全部失败才 finished 报错
    void downloadUrls(const QVector<QUrl> &urls, const QString &destPath);

    // 可从其它线程调用：请求取消（finished 会带「已取消」错误回来）。
    // D13：实现兑现契约——标志原子写，abort 等 QObject 操作排队回所属线程。
    void cancel();

    // §6.8.5：https-only 的唯一判定入口，供 UI 预检与测试复用
    static bool isUrlAllowed(const QUrl &url);

    // §6.8.2 ②加速前缀：对 GitHub 类 URL 生成「前缀 + 原串」的改写候选。
    // prefix 空 / 非 GitHub 域 / 改写后不合法 → 只返回官方一个候选。
    static QVector<QUrl> candidateUrls(const QUrl &official, const QString &prefix);

signals:
    void progress(qint64 received, qint64 total);   // total <= 0 = 服务器未声明
    void finished(const QString &destPath, const QString &error);   // error 空 = 成功

private:
    // ---- 降级链骨架 ----
    void startSource();
    void startAttempt();
    void singleAttempt();
    void onSingleFinished();
    bool tryNextSource(const QString &reason);   // 还有下一源返回 true（已启动）
    void settle(const QString &error);
    void cancelNow();   // D13：cancel() 排队到所属线程后真正执行 abort 的槽

    // ---- 双连接 Range ----
    struct Part
    {
        QNetworkReply *reply = nullptr;
        QSaveFile *file = nullptr;
        qint64 received = 0;
        qint64 expected = 0;       // 本分片应写字节数（Range 长度）
    };
    bool maybeUpgradeToDual(QNetworkReply *reply, qint64 total);
    void startDual(qint64 total);
    void connectPart(Part &part, qint64 offset);
    void onPartFinished(int index);
    void abortDual(const QString &reason);   // 拆掉双连接（退回单连接）
    void cleanupDualParts();
    void retrySingleAfterDual();             // 双连接失败后的统一退回：拆干净、复位状态、单连接重走
    bool mergeParts();

    Options m_options;
    QNetworkAccessManager *m_nam = nullptr;
    QNetworkReply *m_reply = nullptr;  // 单连接当前响应（双连接走 m_parts）
    QUrl m_url;                        // 当前源
    QVector<QUrl> m_urls;              // 降级链候选
    int m_urlIndex = 0;
    QString m_destPath;
    QSaveFile *m_singleFile = nullptr; // 单连接流式落盘（this 托管；未 commit 析构即丢半截）
    qint64 m_singleWritten = 0;        // 已写入 m_singleFile 的字节数
    qint64 m_received = 0;             // 单连接累计
    int m_attempt = 0;                 // 当前源已尝试次数（含当前）
    std::atomic_bool m_cancelRequested{false};   // D13：跨线程写、所属线程读
    bool m_sizeCapHit = false;         // 上限超规主动断开——不可重试
    QString m_writeError;              // 单连接落盘写失败（abort 后由 finished 分支收口）
    bool m_running = false;
    bool m_upgradeChecked = false;     // 本源是否已做过「升级双连接」判定
    bool m_upgrading = false;          // 正在拆单连接换双连接（吞掉 abort 触发的 finished）
    bool m_dual = false;               // 当前是否双连接
    Part m_parts[2];
    qint64 m_dualTotal = 0;
    QStringList m_sourceErrors;        // 每源失败原因（全部失败时拼给人看）
    void discardSingleFile();          // 丢弃单连接半截文件（重试/换源/换道/取消共用）
};

} // namespace McuPack::Infra
