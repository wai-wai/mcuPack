// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profile_coverage.h"

namespace McuPack::Domain {

namespace {

// 单个器件对档案目录的分类。档案无状态、无副作用，按注册表顺序问：
// 首个 matches=true 的档案即认领者（与 CoreProfileCatalog::forDevice 同语义）；
// 认领者的 error 决定 covered / blocked。
CoverageEntry classify(const DeviceDescriptor &dev,
                       const QVector<const ICoreProfile *> &profiles)
{
    CoverageEntry e;
    e.deviceName = dev.name;
    e.vendor = dev.vendor;
    e.family = dev.family;

    for (const ICoreProfile *p : profiles) {
        if (!p)
            continue;
        const CoreSupport support = p->evaluate(dev);
        if (!support.matches)
            continue;
        e.profileId = p->id();
        e.blockReason = support.error;
        return e;
    }
    return e; // 没有任何档案认领：profileId 空 = noProfile
}

} // namespace

CoverageReport analyzeCoverage(const QVector<DeviceDescriptor> &devices,
                               const QVector<const ICoreProfile *> &profiles)
{
    CoverageReport report;
    report.entries.reserve(devices.size());
    for (const DeviceDescriptor &dev : devices) {
        const CoverageEntry e = classify(dev, profiles);
        report.entries.append(e);
        ++report.total;
        if (e.covered())
            ++report.covered;
        else if (!e.profileId.isEmpty())
            ++report.blocked;
        else
            ++report.noProfile;
    }
    return report;
}

} // namespace McuPack::Domain
