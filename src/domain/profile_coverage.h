// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 档案覆盖度诊断（能力增强规划 2026-12-20 阶段一 T1.1）。
//
// 为什么有这个文件：pdsc 能解析任意 pack 的器件，但生成工程只认 41 份
// ICoreProfile 档案。此前"哪些器件能被生成、哪些被档案挡下"没有可观测入口。
// 本模块把这件事做成纯函数：只吃器件表 + 档案目录，不碰 IO / IDE，
// 单测可用假档案 + 假器件离线断言（§5.4 规则 7）。
//
// 判定语义完全复用 ICoreProfile::evaluate()：
//   matches=false → 没有任何档案认领 → noProfile
//   matches=true 且 error 非空 → 档案认领但不可生成 → blocked
//   matches=true 且 error 为空 → 可生成 → covered
// 不在这里重新实现任何系列门槛（避免与档案漂移）。

#pragma once

#include "devicedescriptor.h"
#include "core_profile.h"

#include <QVector>

namespace McuPack::Domain {

struct CoverageEntry
{
    QString deviceName;
    QString vendor;
    QString family;
    QString profileId;    // 命中档案 id，空 = 无档案
    QString blockReason;  // 空 = 可生成；否则给人看的原因
    bool covered() const { return !profileId.isEmpty() && blockReason.isEmpty(); }
};

struct CoverageReport
{
    int total = 0;
    int covered = 0;
    int blocked = 0;
    int noProfile = 0;
    QVector<CoverageEntry> entries;
};

// 纯函数：对器件表逐条问档案目录，产出覆盖度分类与聚合计数。
// profiles 通常传 CoreProfileCatalog::all()，但参数化以便单测注入假档案。
CoverageReport analyzeCoverage(const QVector<DeviceDescriptor> &devices,
                               const QVector<const ICoreProfile *> &profiles);

} // namespace McuPack::Domain
