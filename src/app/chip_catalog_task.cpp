// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "thread_stop.h"
#include "chip_catalog_task.h"

#include "use_cases/scan_devices.h"

namespace McuPack::App {

ChipCatalogTask::ChipCatalogTask(QStringList packPaths, QObject *parent)
    : QThread(parent)
    , m_packPaths(std::move(packPaths))
{
}

void ChipCatalogTask::run()
{
    // 编排在用例层（scan_devices / chip_catalog），本类只管串起来带回去
    QVector<QPair<QString, Domain::DeviceIndex>> parsed;
    for (const QString &path : m_packPaths) {
        const DeviceIndexOutcome outcome = loadDeviceIndex(path);
        if (!outcome.ok) {
            m_parseErrors.append({path, outcome.error});
            continue;
        }
        parsed.append({path, outcome.index});
    }
    m_catalog = buildChipCatalog(parsed);
}

ChipCatalogTask::~ChipCatalogTask()
{
    App::stopThread(this);
}

} // namespace McuPack::App
