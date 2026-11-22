// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.4 M69-②：工具链下载中心的**清单与判定**（UI 在 ui/tool_center_dialog）。
//
// 纪律（§6.8.4 D2）：插件不捆绑任何工具链二进制；这里只回答三件事——
//   * 官方最新版本是什么（GitHub Releases API，纯函数解析可单测）；
//   * 本地装没装、是什么版本（复用既有探测设施，不另起炉灶）；
//   * J-Link 只给官网链接（官网要过许可页，禁止机器人直下）。
// 取不到联网数据时由调用方整页降级「手动安装」模式，本层只把 error 报清楚。

#pragma once

#include "settings_options.h"

#include <QByteArray>
#include <QVector>

namespace McuPack::App {

struct ToolDef
{
    QString id;              // gcc / openocd / pyocd / jlink / cmake / ninja / aria2
    QString displayName;     // 表格里的人话名
    QString repo;            // GitHub owner/repo（空 = 不走 Releases API）
    QString homepage;        // 官网 / Releases 页
    bool linkOnly = false;   // true = 只给链接（J-Link）
    QString assetHint;       // Windows x64 zip 资产名的挑选线索（子串，不区分大小写）
};

QVector<ToolDef> toolCatalog();

struct ReleaseInfo
{
    QString version;         // tag_name 原样（展示用）
    QString assetName;       // 选中的 Windows zip 资产名
    QString assetUrl;        // browser_download_url
    qint64 assetSize = -1;   // 字节；未知 -1
    QString error;           // 非空 = 查询失败（网络/限流/没有匹配资产）
};

// GitHub `releases/latest` 响应 → 选中 Windows x64 zip（纯函数，单测喂 JSON）
ReleaseInfo parseReleaseJson(const QByteArray &json, const ToolDef &def);

// 从版本输出（gcc -dumpfullversion / pyocd --version / openocd --version …）抓 x.y.z
QString extractVersion(const QString &text);

// 本地探测：返回版本串；空 = 未装。只查存在性与版本号，不做能力判断（那是诊断的事）
QString detectLocalVersion(const ToolDef &def, const EnvironmentOptions &env);

// toolsRoot/sdk/gcc-* 里挑「最新」的工具链目录（数字感知比较，gcc-12.3 > gcc-9.3；
// 目录里必须有 bin/arm-none-eabi-gcc.exe 才算数）。空 = 没有可用的 gcc-*。
// 唯一入口：tool_catalog 的 gcc 定位与 settings_groups 的工具链目录回退共用，
// 两处口径必须一致（v2.109 D2-M1：此前一个降序一个升序，两处可推出不同 gcc）。
QString newestGccToolchainDir(const QString &toolsRoot);

} // namespace McuPack::App
