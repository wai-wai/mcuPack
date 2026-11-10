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
    thread->terminate();
    thread->wait(2000);
    return thread->isFinished();
}

} // namespace McuPack::App
