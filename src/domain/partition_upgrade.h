// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦：单 App → Boot+双 App「结构升级」的领域规则（纯数据 + 纯函数，无 IO）。
//
// 与 v2.61 ⑦「调整分区…」是两条独立链路，刻意不复用 AdjustPartitionsFacts /
// computeAdjustPartitionsFiles（v2.67 起调整链也开放分区增删，但用户代码仍零接触）：
//   - 调整分区 = 改几何 + 分区行增删（≥1 BOOT + ≥1 APP），重写 ld + partitions.h/.c，
//     用户代码零接触（§6.4.5 M70-⑤ ⑦）
//   - 结构升级 = 改工程形态（单 target ↔ 多 target、src/user ↔ src/app），需要重写
//     CMakeLists/mcu_project.json 并迁移用户代码，风险面完全不同（规划「Trae 需求⑦ 定盘」）
//
// 本文件只回答三件可离线断言的事：现状是什么结构、目标布局能否升级、
// 用户文件该怎么搬。器件 Flash 上界校验仍由 PartitionLayoutValidator::validate
// 在编排层做（它需要 DeviceDescriptor）；落盘事务由 infra 层负责。

#pragma once

#include "partitions.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::Domain {

// 工程形态。事实来源只有两个文件存在性 + 分区表解析结果，不猜、不扫目录。
enum class ProjectStructure
{
    SingleApp,          // 无 src/partitions.c、无 ld/boot.ld：用户代码在 src/user/
    PartitionedSingle,  // 有 src/partitions.c、无 ld/boot.ld：单 target 分区工程
    BootDualApp,        // 有 src/partitions.c + ld/boot.ld：boot + app_a/app_b 多 target
    Unknown,            // 事实自相矛盾（有 boot.ld 没分区表等）——一律拒绝升级
};

// 由编排层读盘后填好，纯函数不碰 QFile/QDir（CI 无工程目录也能断言）。
struct StructureFacts
{
    bool hasPartitionTable = false;   // src/partitions.c 存在且解析出分区
    bool hasBootLd = false;           // ld/boot.ld 存在
    int partitionCount = 0;           // 解析出的分区数；0 = 没解析出
};

ProjectStructure classifyStructure(const StructureFacts &facts);
QString structureDisplayName(ProjectStructure structure);

struct UpgradeCheck
{
    bool ok = false;
    QString error;        // 不 ok 时的人话原因（会直接进 UI 错误框）
    QStringList warnings; // ok 但值得说一声的事（覆盖传入值、旧生成物将被重写等）
};

struct StructureUpgradePlan
{
    UpgradeCheck check;
    // 归一化顺序：BOOT → 两个 App（按基址升序）→ Param（至多一个）。
    // 生成器 / ld 渲染 / partitions.h 全吃这一份顺序，避免「谁排第一」各处猜。
    QVector<MemoryPartition> layout;
    QString activeImage;   // 多 target 工程固定指向 BOOT 分区
    QString bootName;
    QString appAName;
    QString appBName;
};

// 只接受 SingleApp / PartitionedSingle → BootDualApp。目标必须恰好 1 BOOT + 2 App，
// Param 至多 1；名称合法且不区分大小写唯一；512 对齐、非零、互不重叠。
// 任一不满足 → check.ok=false + 人话 error，layout 留空（调用方一个文件都不该写）。
StructureUpgradePlan planStructureUpgrade(const StructureFacts &current,
                                          const QVector<MemoryPartition> &target,
                                          const QString &requestedActiveImage = QString());

enum class MigrationKind
{
    Move,      // src/user/<file> → src/app/<file>
    Conflict,  // 不能搬：目标已存在 / 文件名重复 / 路径越界
};

struct MigrationItem
{
    QString from;
    QString to;
    MigrationKind kind = MigrationKind::Move;
    QString reason;    // Conflict 时的人话原因
};

struct MigrationPlan
{
    QVector<MigrationItem> items;
    bool ok = false;   // 全部 Move 才 true；有任一 Conflict 就整体放弃
    QString error;
};

// 用户代码迁移计划：把 src/user/ 下的文件搬到 src/app/（main.c/main.cpp 一并搬，
// 它成为 app_a/app_b 共享的应用入口）。输入是文件名清单，不是绝对路径——
// 编排层负责枚举目录，纯函数只做判定，这样「目标已存在」的冲突可以离线断言。
// 冲突一律整体放弃：宁可不升级，也不能覆盖用户已有文件。
MigrationPlan planUserCodeMigration(const QStringList &userFileNames,
                                    const QStringList &existingAppFileNames);

} // namespace McuPack::Domain
