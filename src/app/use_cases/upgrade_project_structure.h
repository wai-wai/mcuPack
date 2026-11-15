// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦：单 App → Boot+双 App 结构升级的编排用例。
//
// 与 v2.61「调整分区」（只改几何）刻意分开：这里会改工程形态，所以要
// 读现状 → 三组纯函数校验 → 组装 Write/Move/Delete 清单 → 一次性事务落盘。
// 领域规则在 domain/partition_upgrade.h，事务在 infra/fs/file_writer.h，
// 本文件只做编排，不自己写文件、不重新实现渲染器。
//
// 边界（规划「Trae 需求⑦ 定盘」）：src/app/ 或 src/boot/ 已有文件一律拒绝；
// 用户代码只搬不改；任一校验失败零落盘；临时工程之外不做任何写操作。

#pragma once

#include "mcu_project_file.h"

#include "devicedescriptor.h"
#include "partition_upgrade.h"
#include "fs/file_writer.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

// 工程现状。与 AdjustPartitionsFacts 不同：单 App 工程没有 src/partitions.c，
// 用那份 facts 读会直接报错，所以这里另读一份「结构升级专用」事实。
struct UpgradeFacts
{
    bool ok = false;
    QString error;
    McuProject project;                  // mcupack/mcu_project.json
    Domain::StructureFacts structure;    // 分区表 / ld/boot.ld 存在性
    QStringList userFiles;               // src/user/ 下的文件名（不含目录）
    QStringList appFiles;                // src/app/ 下已有的文件名
    QString oldLdFile;                  // project.ldScript，如 ld/xxx.ld（升级后要删）
    // 单 target 分区工程可能带运行期表源文件；目标不带参数区时它们既不会被
    // CMakeLists 引用、也不会被 glob 收，留着就是孤儿生成物，应随升级一起删掉。
    QStringList staleRtFiles;           // 现存 src/partition_store.c / partition_flash_f1.c
};

UpgradeFacts readUpgradeFacts(const QString &projectDir);

// 调用方（UI / 生成器接线）提供的生成物文本。这些文件需要完整 GenerationRequest
// 上下文（内核档案、模板规格、preset 参数），编排层不重新实现一份生成器；
// 三份 ld、partitions.h/.c、src/boot/main.* 由编排层自己用既有渲染函数产出。
struct UpgradeArtifacts
{
    QVector<Infra::TextFile> files;   // 必须含 CMakeLists.txt / CMakePresets.json /
                                      // mcupack/mcu_project.json（link.script = ld/boot.ld）
    QString deviceHeader;             // 器件头文件名，bootMainSource 用，如 stm32f10x.h
};

struct UpgradeOutcome
{
    bool ok = false;
    QString error;
    QStringList warnings;
    QVector<Infra::FileOp> ops;       // 可预览、可直接喂 applyFileOps 的完整清单
    int writes = 0;
    int moves = 0;
    int deletes = 0;
    QVector<Domain::MemoryPartition> layout;   // 归一化后的目标布局
    QString activeImage;
};

// 只算不写（UI 的「将移动 N 个文件 / 重写 M 个文件」预览吃这份结果）。
UpgradeOutcome planProjectUpgrade(const QString &projectDir,
                                  const Domain::DeviceDescriptor &device,
                                  const QVector<Domain::MemoryPartition> &target,
                                  const UpgradeArtifacts &artifacts,
                                  const QString &requestedActiveImage = QString());

// 落盘 = planProjectUpgrade + applyFileOps 一次性事务。
bool applyProjectUpgrade(const QString &projectDir,
                         const Domain::DeviceDescriptor &device,
                         const QVector<Domain::MemoryPartition> &target,
                         const UpgradeArtifacts &artifacts,
                         QString *error = nullptr,
                         const QString &requestedActiveImage = QString());

} // namespace McuPack::App
