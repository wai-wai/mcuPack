// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "thread_stop.h"
#include "pack_scan_task.h"

namespace McuPack::App {

PackScanTask::PackScanTask(QStringList roots, QObject *parent)
    : QThread(parent)
    , m_roots(std::move(roots))
{
}

void PackScanTask::run()
{
    Infra::PackLocator locator(m_roots);
    m_packs = locator.packs(/*refresh=*/true);
}

PackScanTask::~PackScanTask()
{
    App::stopThread(this);
}

} // namespace McuPack::App
