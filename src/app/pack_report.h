// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 把一次 pack 解析的结果变成「弹窗里那几行」。
//
// 抽出来的理由（v2.34，§5.4 规则 5）：这段拼接原来长在 `mcupackplugin.cpp` 的菜单
// lambda 里 —— 改一个措辞就得重新加载插件、点菜单、看弹窗。搬到 app 层之后它是纯函数，
// 测试里可以逐字断言（包括「失败时只给一行错误、不编造器件数」这种分支）。

#pragma once

#include "pack_parse_task.h"

#include <QStringList>

namespace McuPack::App {

// 成功：pack / pdsc / 条目数 / 器件数 + 空行 + 器件摘要前几行。
// 失败：只有一行 `result.error`（调用方据此决定图标级别，不在这里猜）。
QStringList packParseSummary(const PackParseResult &result);

} // namespace McuPack::App
