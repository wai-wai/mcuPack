// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 自制调试视图（局部变量/观察/寄存器/堆栈）+ 本插件 dock 壳。视图数据全部走
// QtC 调试引擎的公开接口——watchHandler/registerHandler/stackHandler 的 model
// （与原生 dock 同源），局部变量和观察窗口用 setRootIndex 指到 watch model 的
// 容器行（原生 WatchTreeView 同款做法）。视图以真 QDockWidget 挂在 QtC 主窗：
// 拖放拼页、拖出浮动、拖边缩放、× 关闭全是 QMainWindow 原生行为。

#pragma once

#include <QString>

class QAction;
class QDockWidget;
class QObject;

namespace McuPack::Ide {

// 在 QtC 主窗挂一个本插件的 dock（幂等，跨会话常驻）。
// 区位/显隐/浮动几何按 name 记忆；拖放组合、拼页、浮动、缩放是原生行为。
// 只建空壳，内容由调用方 dock->setWidget()。
QDockWidget *ensureMcuDock(const QString &name, const QString &title);

// F5 时调用：确保视图 dock 存在并绑定当前引擎的 model。
// dock 本体常驻主窗，model 随引擎切换自动重绑。
// cpu = mcu_project.json 的 "cpu"（cortex-m3/cortex-m4），寄存器视图据此选
// 寄存器清单（CM4 追加 FPU s0-s31/fpscr）。
void createDebugViews(QObject *sessionOwner, const QString &cpu);

// 工具条视图开关 = dock 的 toggleViewAction（Qt 原生通道）。
// name = "locals" / "watch" / "registers" / "stack"
QAction *debugViewAction(const QString &name);

// 外设面板 dock 壳（v2.130 自 peripherals_panel.cpp 拆来，护栏 800 行纪律）：
// 常驻 QtC 主窗的空壳，未启动调试时显示占位提示。
// createPeripheralsPanel（peripherals_panel.cpp）解析 SVD 后把正式面板塞进去。
QDockWidget *ensurePeripheralsDock();

// 「外设」开关 = dock 的 toggleViewAction（Qt 原生通道；显隐全走原生行为）。
QAction *peripheralsPanelAction();

} // namespace McuPack::Ide
