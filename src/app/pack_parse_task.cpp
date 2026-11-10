// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "thread_stop.h"
#include "pack_parse_task.h"

#include "use_cases/scan_devices.h"

namespace McuPack::App {

PackParseTask::PackParseTask(QString packPath, QObject *parent)
    : QThread(parent)
    , m_packPath(std::move(packPath))
{
}

void PackParseTask::run()
{
    // 编排在用例层（app/use_cases/scan_devices）；本类只管把结果带回来给主线程
    const DeviceIndexOutcome outcome = loadDeviceIndex(m_packPath);
    if (!outcome.ok) {
        m_result.error = outcome.error;
        return;
    }
    m_index = outcome.index;
    const Domain::DeviceIndex &index = m_index;

    m_result.packName = index.packName;
    m_result.packVersion = index.packVersion;
    m_result.vendor = index.vendor;
    m_result.pdsc = outcome.pdsc;
    m_result.pdscBytes = outcome.pdscBytes;
    m_result.entryCount = outcome.entryCount;
    m_result.deviceCount = index.count();
    for (const Domain::DeviceDescriptor &d : index.devices) {
        m_result.deviceSummaries << d.summary();
        if (m_result.deviceSummaries.size() >= 5)
            break;
    }
}


PackParseTask::~PackParseTask()
{
    App::stopThread(this);
}

} // namespace McuPack::App
