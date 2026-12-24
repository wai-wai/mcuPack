// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 分相 5.9a：分区工程的运行期文件分相（从 project_generator_plan.cpp 拆出，
// A27：plan TU 触 800 行护栏，按「先拆再合」纪律独立成 TU）。
// partitions 表 + 参数区读写 + F1 Flash 驱动 + 非 F1 家族 save 降级告警（A25）。

#include "project_generator_internal.h"

#include "mcupacktr.h"
#include "project_renderer.h"

namespace McuPack::App {

void appendPartitionRuntimeFiles(RenderCtx &c, QVector<Infra::TextFile> &files)
{
    const GenerationRequest &req = c.req;
    const FamilyTraits &family = c.family;
    const QString &runtimeHeader = c.runtimeHeader;
    if (!req.partitions.isEmpty()) {
        files.append({QStringLiteral("src/partitions.h"),
                      ProjectRenderer::partitionsHeader(req.partitions)});
        files.append({QStringLiteral("src/partitions.c"),
                      ProjectRenderer::partitionsTableSource(req.partitions)});
        // M68-③：参数区在 → 运行期表读写；F1 再带 Flash 驱动（与 extraSources 一致）
        bool hasParam = false;
        for (const auto &p : req.partitions.partitions) {
            if (p.kind == Domain::PartitionKind::Param) {
                hasParam = true;
                break;
            }
        }
        if (hasParam) {
            files.append({QStringLiteral("src/partition_store.c"),
                          ProjectRenderer::partitionStoreSource()});
            if (family.key == QStringLiteral("f1")) {
                files.append({QStringLiteral("src/partition_flash_f1.c"),
                              ProjectRenderer::partitionFlashF1Source(runtimeHeader)});
            } else {
                // A25：分区 Flash 擦/写钩子只有 F1 有强符号驱动；其他家族
                // partition_store.c 走弱符号默认返回 -1（load 只读可用，
                // save 静默失败）。生成期如实告知，避免用户在运行期才发现
                // 参数区写入不生效（与 LVGL 帧缓冲 RAM 告警同构）。
                c.res.warnings << Tr::tr(
                    "家族 %1 暂无内置分区 Flash 驱动：参数区 load 只读可用，"
                    "save 走弱符号默认返回 -1（写入不会生效）。可参考 "
                    "partition_flash_f1.c 以强符号覆盖 mcupack_partition_flash_erase"
                    "/mcupack_partition_flash_program 实现本家族擦写。").arg(family.key);
            }
        }
    }
}

} // namespace McuPack::App
