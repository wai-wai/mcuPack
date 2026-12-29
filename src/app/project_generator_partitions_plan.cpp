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
        // A32：Cortex-M0（F0 等）无 VTOR，boot 的 SCB->VTOR 写被 __VTOR_PRESENT
        // 编译门槛跳过；App 中断向量无法由 boot 重定向，生成期如实告知。
        if (c.coreProfile && c.coreProfile->coreHeader() == QLatin1String("core_cm0.h")) {
            c.res.warnings << Tr::tr(
                "内核 %1 无 VTOR（__VTOR_PRESENT 未定义）：boot 跳转样板已跳过 "
                "SCB->VTOR 重定向，App 的中断向量不会自动重定位；分区跳转与中断"
                "运行期需器件级 remap 或硬件支持，当前仅保证真编译与链接产物完整。")
                .arg(c.coreProfile->id());
        }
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
            } else if (family.key == QStringLiteral("air32f103")
                       || family.key == QStringLiteral("mm32f103")) {
                // A39：F1 位布局兼容克隆家族——寄存器名与位布局同 F1，页大小按官方手册。
                files.append({QStringLiteral("src/partition_flash_%1.c").arg(family.key),
                              ProjectRenderer::partitionFlashF1CloneSource(runtimeHeader, family.key)});
            } else if (family.key == QStringLiteral("ch32f103")
                       || family.key == QStringLiteral("ch32f203")) {
                // A39：CH32 同 F1 位布局但寄存器成员改名 CTLR/STATR/ADDR，页 128B。
                files.append({QStringLiteral("src/partition_flash_%1.c").arg(family.key),
                              ProjectRenderer::partitionFlashF1CloneSource(runtimeHeader,
                                                                           QStringLiteral("ch32f1"))});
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
