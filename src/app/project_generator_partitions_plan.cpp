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
            } else if (family.key == QStringLiteral("apm32f1")
                       || family.key == QStringLiteral("gd32f30x")
                       || family.key == QStringLiteral("at32f403")) {
                // A40：克隆家族第二批——APM32F103 控制器宏叫 FMC、成员改名
                // CTRL2/STS/ADDR/KEY；GD32F303 无结构体、GD 宏式
                // FMC_CTL0/FMC_STAT0/FMC_ADDR0/FMC_KEY0（gd32f30x.h 无条件
                // libopt 引入 fmc.h）；AT32F403 小写成员 ctrl/sts/addr/unlock。
                // 三者均 F1 位布局、半字编程、页 2KB。
                files.append({QStringLiteral("src/partition_flash_%1.c").arg(family.key),
                              ProjectRenderer::partitionFlashF1CloneSource(runtimeHeader, family.key)});
            } else if (family.key == QStringLiteral("py32f030")
                       || family.key == QStringLiteral("py32f003")
                       || family.key == QStringLiteral("py32f040")) {
                // A40：PY32F0xx（Puya）——无 ADDR/PNB 页号寄存器，SER + 写 0xFF
                // 触发扇区擦（FLASH_SECTOR_SIZE 4/8KB 头自带宏），页缓冲字编程
                // + PGSTRT（FLASH_PAGE_SIZE 128/256B）。三档共用一份驱动文件。
                files.append({QStringLiteral("src/partition_flash_py32.c"),
                              ProjectRenderer::partitionFlashPy32Source(runtimeHeader)});
            } else if (family.key == QStringLiteral("hk32f103a")
                       || family.key == QStringLiteral("n32g430")) {
                // A41：HK32F103A 与 F1 寄存器名/位布局完全同构（2KB 页、半字）；
                // N32G430 同 F1 位布局但成员改名 CTRL/STS/ADD/KEY 且仅 32 位
                // 字编程（CMSIS FLM szPage 2KB）。文件名同 key。
                files.append({QStringLiteral("src/partition_flash_%1.c").arg(family.key),
                              ProjectRenderer::partitionFlashF1CloneSource(runtimeHeader, family.key)});
            } else if (family.key == QStringLiteral("cw32f030")) {
                // A41：CW32F030 独立 Flash 模型——CW_FLASH 高 16 位 KEY 0x5A5A，
                // CR1.MODE 页擦/页写 + 写触发、512B 页、PAGELOCK 页锁。
                files.append({QStringLiteral("src/partition_flash_cw32f030.c"),
                              ProjectRenderer::partitionFlashCw32Source(runtimeHeader)});
            } else if (family.key == QStringLiteral("gd32f10x")
                       || family.key == QStringLiteral("gd32f1x0")
                       || family.key == QStringLiteral("gd32e23")
                       || family.key == QStringLiteral("apm32e1")) {
                // A42：GD32F10x（FMC_CTL0/STAT0/ADDR0/KEY0）、GD32F1x0/E23x
                //（FMC_CTL/STAT/ADDR/KEY）宏式寄存器，主头无条件 libopt 引入 fmc.h；
                // APM32E103 位域式 FMC_T（CTRL2/STS/ADDR/KEY）。四家均 F1 位布局、
                // 半字编程、页 1KB（CMSIS FLM szPage=1024 实盘核值）。
                files.append({QStringLiteral("src/partition_flash_%1.c").arg(family.key),
                              ProjectRenderer::partitionFlashF1CloneSource(runtimeHeader, family.key)});
            } else if (family.key == QStringLiteral("air001")) {
                // A42：AIR001（M0+）与 PY32F0xx 的 F0 风格闪存模型同构——无 ADDR
                // 寄存器，SER + 写 0xFF 触发扇区擦（FLASH_SECTOR_SIZE 4KB 头自带宏），
                // 页缓冲 32 位字 + PGSTRT（FLASH_PAGE_SIZE 128B，官方 FlashPrg.c 同款）。
                files.append({QStringLiteral("src/partition_flash_air001.c"),
                              ProjectRenderer::partitionFlashPy32Source(runtimeHeader,
                                                                        QStringLiteral("air001"))});
            } else {
                // A25：分区 Flash 擦/写钩子强符号驱动覆盖 F1 及其克隆家族
                //（A39：AIR32/MM32/CH32；A40：APM32/GD32F30x/AT32F403/PY32F0xx；
                // A41：HK32F103A/N32G430/CW32F030；A42：GD32F10x/F1x0/E23x/APM32E1/AIR001）；
                // 其余家族 partition_store.c 走弱符号默认返回 -1（load 只读可用，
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
