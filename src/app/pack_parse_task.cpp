// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_parse_task.h"

#include "pack/pack_archive.h"
#include "pdsc_reader.h"

namespace McuPack::App {

PackParseTask::PackParseTask(QString packPath, QObject *parent)
    : QThread(parent)
    , m_packPath(std::move(packPath))
{
}

void PackParseTask::run()
{
    Infra::PackArchive pack(m_packPath);
    if (!pack.isOpen()) {
        m_result.error = pack.errorString();
        return;
    }
    const QString pdsc = pack.findPdsc();
    if (pdsc.isEmpty()) {
        m_result.error = QStringLiteral("包内找不到 .pdsc 文件。");
        return;
    }
    const QByteArray xml = pack.read(pdsc);
    if (xml.isEmpty() && !pack.lastError().isEmpty()) {
        m_result.error = pack.lastError();
        return;
    }

    QString error;
    const Domain::DeviceIndex index = Domain::PdscReader::parse(xml, &error);
    if (!error.isEmpty()) {
        m_result.error = error;
        return;
    }

    m_result.packName = index.packName;
    m_result.packVersion = index.packVersion;
    m_result.vendor = index.vendor;
    m_result.pdsc = pdsc;
    m_result.pdscBytes = int(xml.size());
    m_result.entryCount = int(pack.filePaths().size());
    m_result.deviceCount = index.count();
    for (const Domain::DeviceDescriptor &d : index.devices) {
        m_result.deviceSummaries << d.summary();
        if (m_result.deviceSummaries.size() >= 5)
            break;
    }
}


PackParseTask::~PackParseTask()
{
    if (!isFinished()) {
        requestInterruption();
        wait(10000);
    }
}

} // namespace McuPack::App
