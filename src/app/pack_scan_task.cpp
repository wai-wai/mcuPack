// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "thread_stop.h"
#include "pack_scan_task.h"

#include "use_cases/scan_devices.h"

namespace McuPack::App {

PackScanTask::PackScanTask(QStringList roots, QObject *parent)
    : QThread(parent)
    , m_roots(std::move(roots))
{
}

void PackScanTask::run()
{
    // 编排在用例层（app/use_cases/scan_devices），本类只是线程壳
    const PackScanOutcome outcome = scanDevicePacks(m_roots);
    m_packs = outcome.packs;
    m_rootErrors = outcome.rootErrors;
}

PackScanTask::~PackScanTask()
{
    App::stopThread(this);
}

} // namespace McuPack::App
