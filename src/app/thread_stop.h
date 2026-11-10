// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 退出路径上的线程收尾。为什么需要它：
// 三个 worker 任务都是插件的 QObject 子对象，插件销毁时会 delete 仍在 run() 里的 QThread，
// Qt 对此是 qFatal（"QThread: Destroyed while thread is still running"）→ 整个 IDE abort。
// wait 超时后再 terminate 是不安全操作（QProcess 内部状态可能被破坏），但对象随即销毁，
// 比让 IDE 直接 abort 好。

#pragma once

class QThread;

namespace McuPack::App {

// 返回 true = 线程已停；false = 超时后已 terminate 且仍未停（调用方不要再依赖它）
bool stopThread(QThread *thread, int waitMs = 20000);

} // namespace McuPack::App
