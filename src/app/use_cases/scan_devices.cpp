// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scan_devices.h"

#include "mcupacktr.h"
#include "error_codes.h"
#include "pack/pack_archive.h"
#include "pdsc_reader.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QThread>

namespace McuPack::App {

PackScanOutcome scanDevicePacks(const QStringList &roots)
{
    PackScanOutcome out;

    // 根目录本身的问题要单独报：用户看到的应该是"这个目录不存在"，
    // 而不是"一个 pack 都没扫到"（后者会让人去查 pack 是不是坏了）。
    QStringList existing;
    for (const QString &root : roots) {
        // v2.128：worker 打断快速短路（逐包循环在 PackLocator::ensureScanned，
        // 那里同样有检查；这里让最外层不再做无谓的目录存在性检查）
        if (QThread::currentThread()->isInterruptionRequested())
            return out;
        if (QFileInfo(root).isDir())
            existing << root;
        else
            out.rootErrors << Tr::tr("%1 不是目录").arg(root);
    }
    if (existing.isEmpty())
        return out;

    Infra::PackLocator locator(existing);
    out.packs = locator.packs(/*refresh=*/true);
    const QString locatorError = locator.lastError().trimmed();
    if (!locatorError.isEmpty())
        out.rootErrors << locatorError;
    return out;
}

DeviceIndexOutcome loadDeviceIndex(const QString &packPath)
{
    DeviceIndexOutcome out;

    if (packPath.isEmpty()) {
        out.error = Tr::tr("pack 路径为空");
        return out;
    }

    Infra::PackArchive archive(packPath);
    if (!archive.isOpen()) {
        // 挂码口径统一：archive 有无 errorString 都带 E003（旧口径非空时只回原文，
        // 向导按挂码分流的行为在"zip 打不开"分支上时有时无）。
        const QString reason = archive.errorString().isEmpty()
                ? Tr::tr("不是有效的 zip 包？")
                : archive.errorString();
        out.error = Tr::tr("%1无法打开 pack：%2")
                        .arg(Domain::errorTag(QStringLiteral("MCU-E003")), reason);
        return out;
    }

    const QString pdsc = archive.findPdsc();
    if (pdsc.isEmpty()) {
        out.error = Tr::tr("%1包内找不到 .pdsc：%2")
                        .arg(Domain::errorTag(QStringLiteral("MCU-E003")),
                             QFileInfo(packPath).fileName());
        return out;
    }

    const QByteArray xml = archive.read(pdsc);
    if (xml.isEmpty() && !archive.lastError().isEmpty()) {
        out.error = archive.lastError();
        return out;
    }

    out.pdsc = pdsc;
    out.pdscBytes = int(xml.size());
    out.entryCount = int(archive.filePaths().size());

    QString parseError;
    out.index = Domain::PdscReader::parse(xml, &parseError);
    if (!parseError.isEmpty()) {
        out.error = parseError;
        return out;
    }
    if (out.index.devices.isEmpty()) {
        // v2.53：无 <device> 的 pdsc 是合法的驱动/中间件包，向导选到它要给人话
        out.error = Tr::tr("该包不含器件描述（驱动/中间件包），无法选择器件");
        return out;
    }

    out.deviceCount = out.index.count();
    out.ok = true;
    return out;
}

} // namespace McuPack::App
