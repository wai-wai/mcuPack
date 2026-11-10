// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 `app/run_selfcheck`：七步自检与错误分类。
//
// 以前"诊断"这条链路有两个调用方（菜单入口、设置页按钮），各自写一遍
// "跑检查 → 判断 ok → 拼一句结论 → 决定弹窗图标"。结论措辞和分级规则
// 散在 UI 里，改一处忘一处。这里把它们收成用例输出：
//   * `headline`  —— 给人看的一句话结论（含错误/警告数）
//   * `plainText` —— 落盘/粘贴用的完整文本
// 图标、弹窗、颜色仍由 UI 决定（那才是 UI 的事）。

#pragma once

#include "environment_check.h"

#include <QString>

namespace McuPack::App {

struct SelfCheckOutcome
{
    EnvironmentReport report;
    int errors = 0;
    int warnings = 0;
    QString headline;    // "可以生成工程" / "先修掉 N 个错误项再生成"
    QString plainText;   // 逐项明细 + 结论
    bool ok() const { return errors == 0; }
};

// 纯数据入口：不碰 QSettings、不起线程，可以在 worker 线程里跑。
SelfCheckOutcome runSelfCheck(const EnvironmentRequest &request);

// 便捷入口：主线程取快照后走上面那条（保持单一实现）
SelfCheckOutcome runSelfCheck(const SettingsStore &settings);

} // namespace McuPack::App
