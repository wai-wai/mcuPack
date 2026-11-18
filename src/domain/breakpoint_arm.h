// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A8（2026-11-18）：断点自动武装的纯决策规则。
//
// 背景：pyOCD 对运行中下发的 Z1 断点只进 pending 队列、要等下次 halt 才写 FPB，
// QtC 的 C++ 断点又是 await 型（-break-insert -a -f），运行中新增的永远不命中。
// 旧方案靠 gdb Python 每 300ms 轮询 info breakpoints 签名、发现变化就 interrupt
// 目标（真机确认会闪停），并在停点后无条件 0.5s 自动 continue（会顶掉用户手动
// 暂停）。A8 修复把「何时该停」的决策抽到这一层，做成无 IDE / 无 gdb 依赖的纯
// 函数，让策略真值表可离线单测；gdb 侧只保留「停点把 await 断点落成真断点」这一
// 必要的 FPB 写入动作，不再轮询、不再主动 interrupt、不再自动续跑。
//
// 三条纪律（评审 A8 修复方向）：
//   1. 只在「新增 + 运行中」打扰，删除/禁用断点不碰运行中的目标；
//   2. 自动续跑是显式策略，默认关——用户手动暂停绝不被顶掉；
//   3. 会话未运行 / 非 C++ 断点 / 未启用武装 → 一律不动。

#pragma once

namespace McuPack::Domain {

struct ArmInput
{
    bool sessionActive = false;   // 调试会话在跑（RunControl started 之后）
    bool targetRunning = false;   // 目标处于 InferiorRunOk（全速运行）
    bool breakpointAdded = false; // 本次事件是「新增断点」（非删除/禁用/更新）
    bool cppBreakpoint = false;   // 新增的是 C++ 源码断点（await 型，才需要武装）
    bool autoResume = false;      // 显式策略：停点武装后是否自动续跑（默认关）
};

struct ArmDecision
{
    bool interruptTarget = false; // 请求 gdb 主动停一次以 flush FPB
    bool resumeAfterArm = false;  // 武装完成后是否自动续跑
};

// 主决策：只有「会话在跑 + 目标全速 + 新增 C++ 断点」才主动停一次；
// 自动续跑仅在显式开启且确实发生了这次停点时才置位。
constexpr ArmDecision decideArm(const ArmInput &in)
{
    const bool shouldInterrupt = in.sessionActive && in.targetRunning
                                 && in.breakpointAdded && in.cppBreakpoint;
    return {shouldInterrupt, shouldInterrupt && in.autoResume};
}

} // namespace McuPack::Domain
