// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M70-①（v2.54）：已装 pack 的更新提示（§6.8.3 更新规则不变：
// 仅提示 + 链接，更新动作由用户确认，绝不自动装）。
//
// 用例层（§5.2）：无 QObject、无 UI、**不碰网络**——只对账两份本地事实：
//   * installed.json（InstalledPacks::load，本地装了哪些 vendor/pack/version）
//   * 缓存 index.pidx（PackIndexCache::load，商店索引里各 pack 的最新版本）
// 无网可查、离线友好；缓存不存在/解析失败报人话（先打开商店刷新一次）。
//
// resolvePacksRoot 原是 PackStoreDialog 的私有逻辑（v2.51 起），这里提为
// 公共自由函数——商店与更新检查共用同一份 pack 根目录口径。

#pragma once

#include <QString>
#include <QVector>

namespace McuPack::App {

class SettingsStore;

// 第一个存在的 packRoot → toolsRoot()/packs → ~/.mcupack/packs（保证返回值目录存在）。
// 收 SettingsStore 而非 EnvironmentOptions：packRoots()/toolsRoot() 的**推导值**只有
// 访问器会给（read() 不推导，v2.33 教训），喂 read() 会丢掉未显式配置的默认根。
QString resolvePacksRoot(SettingsStore &settings);

// candidate 是否比 installed 更新：按 '.' 分段数值比较（2.10 > 2.9），
// 缺段补 0（"2.4" == "2.4.0"）；任一段非数字 → false（宁可漏报不误报）
bool isNewerVersion(const QString &candidate, const QString &installed);

struct PackUpdate
{
    QString vendor;
    QString pack;
    QString installedVersion;   // 本地已装的最高版本
    QString latestVersion;      // 索引里的版本
    QString url;                // 索引条目 url（商店/手动安装用）
    QString date;               // 索引条目日期，原样展示
};

struct PackUpdatesOutcome
{
    QVector<PackUpdate> updates;
    QString error;              // 非空 = 本地事实读不到（无缓存等）
    int installedCount = 0;     // installed.json 里的记录数（区分「没装过」与「都最新」）
};

PackUpdatesOutcome checkPackUpdates(const QString &packsRoot);

} // namespace McuPack::App
