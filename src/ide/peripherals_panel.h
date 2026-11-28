// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 外设寄存器面板（QtC 主窗 dock 内容，Keil Peripherals 同款布局）：左列外设
// 清单（勾选 = 把整组寄存器作为一条"人工数组"观察挂进 watch 通道——gdbserver
// 单连接下唯一公开的取值通道；gdb 表达式不支持匿名结构体强转，用
// *(volatile unsigned int (*)[N])addr，下标 k 对应 base+4k 的寄存器），右侧
// 明细表显示选中外设的全部寄存器（可展开位域，值随停点刷新）。观察窗口里
// 每个打开的外设只占一行 "GPIOA（外设）"，可同时打开多个，取消勾选自动移除。

#pragma once

#include <QString>

class QAction;

namespace McuPack::Ide {

// 解析失败返回 false（调用方负责给出提示）；成功创建面板但【不自动弹出】，
// 通过 peripheralsPanelAction() 的「外设」开关按需显示/隐藏
bool createPeripheralsPanel(QObject *sessionOwner, const QString &svdPath);

// 「外设」开关（checkable）：显示/隐藏当前会话的外设寄存器面板。
// v2.130 声明挪至 debug_views.h（实现随之拆去；此处不再重复声明）
// QAction *peripheralsPanelAction();

// 十六进制/十进制 全局切换（checkable）：作用于 局部变量 + 观察窗口的值。
// 工具条也挂同一个动作，两处状态天然同步。
QAction *hexDecValueAction();

// 窗口位置记忆诊断：把 save/restore 事件逐条追加到
// <userResourcePath>/mcupack_windows.log（工具条/面板/外设窗口/调试 dock 共用）
void appendWindowLog(const QString &line);

// 该日志的绝对路径（menu_actions 诊断包收集同一份文件，路径只算一次）
QString windowLogPath();

} // namespace McuPack::Ide
