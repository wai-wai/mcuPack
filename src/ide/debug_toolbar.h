// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 浮动调试工具条：调试动作（继续/暂停/停止/单步）借 ActionManager 命令转发，
// 启用状态、图标、快捷键语义全部跟随 QtC 本体；另有一排视图按钮，误关的调试
// 面板（堆栈/局部变量/寄存器/外设寄存器等）点一下即重开。工具条置顶悬浮、
// 不抢焦点，随 RunControl 结束自动销毁。

#pragma once

class QObject;

namespace McuPack::Ide {

// owner 是本次调试会话的 RunControl（仅作生命周期锚点，不 deref）
void createDebugFloatingToolbar(QObject *sessionOwner);

} // namespace McuPack::Ide
