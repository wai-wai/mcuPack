// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.61 ⑦（M70-⑤ 收尾）：已有工程「调整分区」的编排用例。
//
// 定盘（规划文档 §6.4.5 M70-⑤ ⑦）：只改几何——分区数量与类型由生成物现状锁死，
// 重写范围只碰「请勿手改」生成物（ld + partitions.h/.c），用户代码目录零接触
//（用户代码按角色组织，与分区几何解耦，改几何天然无需迁移源码）。
// 布局现状三来源：src/partitions.c（parseGeneratedPartitionTable）、
// 启动镜像=src/partitions.h 的 MCUPACK_ACTIVE_IMAGE_<名>、多 target=ld/boot.ld。

#pragma once

#include "mcu_project_file.h"
#include "ota_slots.h"

#include "fs/file_writer.h"

#include <QVector>
#include <optional>

namespace McuPack::Domain {
struct DeviceDescriptor;
struct PartitionLayout;
}

namespace McuPack::App {

// 工程现状（对话框回填与重写范围判定的全部事实）
struct AdjustPartitionsFacts
{
    bool ok = false;
    QString error;                   // ok=false 时的人话原因
    McuProject project;              // mcupack/mcu_project.json（ld 重建参数）
    QVector<OtaPartition> partitions;  // src/partitions.c 现状（数量/类型/几何）
    QString activeImage;             // 启动镜像分区名（partitions.h；ld 重挂要用）
    bool multiTarget = false;        // ld/boot.ld 存在 = 多 target 工程
};

// 读工程现状。projectDir 下没有 mcupack/mcu_project.json / src/partitions.c 都报人话。
AdjustPartitionsFacts readAdjustPartitionsFacts(const QString &projectDir);

struct AdjustPartitionsPlan
{
    QVector<Infra::TextFile> files;  // 待重写的生成物（相对 projectDir）
    QStringList deletes;             // 待删除的生成物（相对 projectDir；删除 target 的 ld 等）
};

// 由新布局计算待重写的生成物集——**不落盘**。校验（几何/器件上界）与 ld 生成
// 任一失败整体放弃（调用方一个文件都不该写）。多 target 重写：每 target 一份
// ld + partitions.h/.c；target 集变化（v2.67：新增或删除 BOOT/App 分区）再加
// CMakeLists.txt 与 mcupack/mcu_project.json，被删 target 的 ld 进 deletes。
// 单 target 重写三件（ld/<link.script> + partitions.h/.c）。
// 结构规则（v2.67 定盘）：类型不可改；顺序/几何自由；允许新增（BOOT≤2/App≤2
// 由校验器把关）与删除（至少保留 1 BOOT + 1 APP，UI 守卫 + 校验器双道闸）；
// 参数区增删 = 运行期表源在 CMakeLists 里的增删（与生成器/升级同口径）。
std::optional<AdjustPartitionsPlan> computeAdjustPartitionsFiles(
    const QString &projectDir, const AdjustPartitionsFacts &facts,
    const Domain::DeviceDescriptor &device, const QVector<OtaPartition> &newPartitions,
    QString *error);

// 落盘（覆盖写；文件清单来自 compute，不会碰到用户代码路径；deletes 里的
// 文件先挪成 *.adjust-del.bak 备份再删，尽力而为）
bool applyAdjustPartitions(const QString &projectDir, const QVector<Infra::TextFile> &files,
                           QString *error = nullptr,
                           const QStringList &deletes = {});

} // namespace McuPack::App
