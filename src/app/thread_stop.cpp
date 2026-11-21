// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "thread_stop.h"

#include <QThread>

namespace McuPack::App {

bool stopThread(QThread *thread, int waitMs)
{
    if (!thread)
        return true;
    if (thread->isFinished())
        return true;

    thread->requestInterruption();
    if (thread->wait(waitMs))
        return true;

    // 最后一招：任务里的 QProcess::waitForFinished 无法安全中断，只能 terminate。
    // 紧接着对象会被销毁，所以这里只求"不再有线程在 run() 里"。
    // R-P2 注：terminate 不会回收线程起的子进程（线程栈上 QProcess 析构不跑，
    // pyocd/gcc/tar 会成孤儿占住探针/串口）。所以所有被本函数管辖的任务里的
    // QProcess 阻塞等待都已改为 200ms 分片轮询 + isInterruptionRequested 检查
    // （toolchain_probe / probe_detector / pack_archive），正常路径在线程体内
    // kill 子进程后体面退出，terminate 只兜底"非 QProcess 原因的卡死"。
    thread->terminate();
    thread->wait(2000);
    return thread->isFinished();
}

} // namespace McuPack::App
