// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-② 尾款（v2.53）：下载引擎选择的唯一入口（纯函数）。
//
// v2.52 里「≥50MB 且 aria2c 可解析 → aria2，否则 Qt 原生」的判定散在
// PackStoreTask 与 ToolCenterDialog 两处调用方；这里收口成 chooseDownloadEngine：
//   * 候选 URL 改写（官方 + GitHub 加速前缀，PackDownloader::candidateUrls）；
//   * aria2 判定：expectedSize ≥ threshold（默认 50MB）且 resolveAria2Executable
//     非空（显式路径 → <toolsRoot>/sdk/aria2/aria2c.exe → PATH）→ Aria2，
//     并附解析出的可执行路径（调用方不用再解析一次）；
//   * expectedSize < 0 = 未知大小 → 一律 Qt（aria2 判定需要知道包有多大）；
//   * QtDownloader 内部自带 ≥8MB 的双连接 Range 升级，这里不重复判定。
//
// 失败回退链不变：aria2 下载失败 → 调用方静默回退 QtDownloader。

#pragma once

#include <QString>
#include <QUrl>
#include <QVector>

namespace McuPack::Infra {

enum class DownloadEngine
{
    QtDownloader,   // QNetworkAccessManager（内部含 ≥8MB 双连接升级）
    Aria2           // aria2c RPC→CLI，失败由调用方回退 Qt
};

struct DownloadEngineChoice
{
    DownloadEngine engine = DownloadEngine::QtDownloader;
    QVector<QUrl> urls;        // 降级链候选（官方 + 加速前缀改写），两引擎共用
    QString aria2Executable;   // engine == Aria2 时非空
};

// thresholdBytes 默认 50MB（§6.8.6：Cube 类大资产才值得起一个 aria2 进程）；
// offline = true 时一律 QtDownloader（aria2 引擎没有离线检查，离线闸门在
// PackDownloader 内部——v2.109 第 4 轮审核 D2-H3：此前大包 + aria2 在位会绕过
// PackStoreTask 的离线设置真实联网）
DownloadEngineChoice chooseDownloadEngine(const QUrl &official, const QString &mirrorPrefix,
                                          qint64 expectedSize, const QString &aria2Path,
                                          const QString &toolsRoot, bool offline = false,
                                          qint64 thresholdBytes = 50LL << 20);

} // namespace McuPack::Infra
