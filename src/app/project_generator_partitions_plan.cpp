// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 分相 5.9a：分区工程的运行期文件分相（从 project_generator_plan.cpp 拆出，
// A27：plan TU 触 800 行护栏，按「先拆再合」纪律独立成 TU）。
// partitions 表 + 参数区读写 + 各家族 Flash 驱动 + 非驱动家族 save 降级告警（A25）。

#include "project_generator_internal.h"

#include "mcupacktr.h"
#include "project_renderer.h"

namespace McuPack::App {

namespace {

// A43：分区 Flash 驱动分派（从 appendPartitionRuntimeFiles 拆出，守 ≤120 行护栏）。
// 驱动文件按 family.key 命名（PY32 三档共用 partition_flash_py32.c 除外），
// 必须与 project_generator_plan.cpp 的 rtSources 双侧一致（A39 教训）。
void appendPartitionFlashDriver(RenderCtx &c, QVector<Infra::TextFile> &files,
                                const QString &runtimeHeader)
{
    const QString &key = c.family.key;
    if (key == QStringLiteral("f1")) {
        files.append({QStringLiteral("src/partition_flash_f1.c"),
                      ProjectRenderer::partitionFlashF1Source(runtimeHeader)});
    } else if (key == QStringLiteral("py32f030") || key == QStringLiteral("py32f003")
               || key == QStringLiteral("py32f040")) {
        // A40：PY32F0xx 三档共用 partition_flash_py32.c（SER + 写 0xFF 扇区擦、页缓冲 + PGSTRT）。
        files.append({QStringLiteral("src/partition_flash_py32.c"),
                      ProjectRenderer::partitionFlashPy32Source(runtimeHeader)});
    } else if (key == QStringLiteral("air32f103") || key == QStringLiteral("mm32f103")
               || key == QStringLiteral("ch32f103") || key == QStringLiteral("ch32f203")
               || key == QStringLiteral("apm32f1") || key == QStringLiteral("gd32f30x")
               || key == QStringLiteral("at32f403")) {
        // A39/A40：F1 位布局兼容克隆家族（CH32 寄存器改名、GD 宏式、APM32 FMC、AT32 小写成员）。
        const QString variant = key.startsWith(QLatin1String("ch32"))
                                    ? QStringLiteral("ch32f1") : key;
        files.append({QStringLiteral("src/partition_flash_%1.c").arg(key),
                      ProjectRenderer::partitionFlashF1CloneSource(runtimeHeader, variant)});
    } else if (key == QStringLiteral("hk32f103a") || key == QStringLiteral("n32g430")
               || key == QStringLiteral("gd32f10x") || key == QStringLiteral("gd32f1x0")
               || key == QStringLiteral("gd32e23") || key == QStringLiteral("apm32e1")
               || key == QStringLiteral("f0")) {
        // A41/A42/A43：F1 位布局克隆（HK32/N32 字编程/GD32F10x/F1x0/E23x/APM32E1/ST F0）。
        files.append({QStringLiteral("src/partition_flash_%1.c").arg(key),
                      ProjectRenderer::partitionFlashF1CloneSource(runtimeHeader, key)});
    } else if (key == QStringLiteral("cw32f030")) {
        // A41：CW32F030 独立 Flash 模型——CW_FLASH 高 16 位 KEY 0x5A5A、512B 页、PAGELOCK 页锁。
        files.append({QStringLiteral("src/partition_flash_cw32f030.c"),
                      ProjectRenderer::partitionFlashCw32Source(runtimeHeader)});
    } else if (key == QStringLiteral("air001")) {
        // A42：AIR001（M0+）与 PY32F0xx 同构，SER + 写 0xFF 扇区擦 / 页缓冲 + PGSTRT。
        files.append({QStringLiteral("src/partition_flash_air001.c"),
                      ProjectRenderer::partitionFlashPy32Source(runtimeHeader,
                                                                QStringLiteral("air001"))});
    } else if (key == QStringLiteral("f2") || key == QStringLiteral("f4")
               || key == QStringLiteral("f7") || key == QStringLiteral("gd32f4")) {
        // A44：扇区擦系（SN+SER+STRT、PSIZE 字宽 + PG 字编程）——F2/F4/F7 CMSIS
        // FLASH 结构体、GD32F4 FMC 宏式 REG32；文件名同 key。
        files.append({QStringLiteral("src/partition_flash_%1.c").arg(key),
                      ProjectRenderer::partitionFlashSectorSource(runtimeHeader, key)});
    } else if (key == QStringLiteral("g0") || key == QStringLiteral("c0")) {
        // A43：ST G0/C0 独立模型——CR.PNB 页号 + PER/STRT bit16、SR.BSY1 bit16、64 位双字编程。
        files.append({QStringLiteral("src/partition_flash_%1.c").arg(key),
                      ProjectRenderer::partitionFlashStm32g0Source(runtimeHeader, key)});
    } else if (key == QStringLiteral("l0")) {
        // A43：ST L0 独立模型——PECR.ERASE+PROG 写页首 0 擦、双 KEY 解锁、32 位字编程。
        files.append({QStringLiteral("src/partition_flash_l0.c"),
                      ProjectRenderer::partitionFlashStm32l0Source(runtimeHeader)});
    } else if (key == QStringLiteral("swm181") || key == QStringLiteral("swm190")
               || key == QStringLiteral("swm201") || key == QStringLiteral("swm211")
               || key == QStringLiteral("swm260") || key == QStringLiteral("swm320")
               || key == QStringLiteral("swm341")) {
        // A45：SWM32 七系列——FMC 直写 / SFC 串行 / IAP ROM 三模型，官方 CSL 实盘核值。
        files.append({QStringLiteral("src/partition_flash_%1.c").arg(key),
                      ProjectRenderer::partitionFlashSwmSource(runtimeHeader, key)});
    } else if (key == QStringLiteral("l5") || key == QStringLiteral("u5")
               || key == QStringLiteral("h5")) {
        // A46：ST M33 三系列——NSCR/NSSR/NSKEYR，PER/SER + PNB + BKER/BKSEL + STRT。
        files.append({QStringLiteral("src/partition_flash_%1.c").arg(key),
                      ProjectRenderer::partitionFlashM33Source(runtimeHeader, key)});
    } else if (key == QStringLiteral("h7")) {
        // A46：ST H7 双 bank——独立 CR1/2/SR1/2/CCR1/2，SER + SNB + PSIZE + START。
        files.append({QStringLiteral("src/partition_flash_h7.c"),
                      ProjectRenderer::partitionFlashH7Source(runtimeHeader)});
    } else if (key == QStringLiteral("hc32f460")) {
        // A47：HDSC HC32F460——M4_EFM FAPRT 解锁 + FWMC.PEMOD 扇区擦/字编程。
        files.append({QStringLiteral("src/partition_flash_hc32f460.c"),
                      ProjectRenderer::partitionFlashHc32Source(runtimeHeader)});
    } else {
        // A25：其余家族 partition_store.c 走弱符号默认返回 -1（load 只读可用，
        // save 静默失败）。生成期如实告知，避免用户运行期才发现参数区写入不生效。
        c.res.warnings << Tr::tr(
            "家族 %1 暂无内置分区 Flash 驱动：参数区 load 只读可用，"
            "save 走弱符号默认返回 -1（写入不会生效）。可参考 "
            "partition_flash_f1.c 以强符号覆盖 mcupack_partition_flash_erase"
            "/mcupack_partition_flash_program 实现本家族擦写。").arg(key);
    }
}

// A48：参数区双槽几何与 Flash 擦除单元匹配校验。不满足时给出人话告警，
// 并由 partitions.h 的 MCUPACK_RT_PARAM_GEOM_OK 0 让运行期写路径安全拒绝。
// A49：改由扇区图模型求槽 0/槽 1 的真实扇区（扇区擦系后段扇区更大），安全时
// 经 *slotSize 回传实际槽距（槽所在扇区大小），不再用最小擦除单元替代。
bool paramGeometrySafe(const RenderCtx &c, const Domain::MemoryPartition &param,
                       quint32 eraseUnit, quint32 *slotSize)
{
    *slotSize = 0u;
    if (eraseUnit == 0u)
        return true;
    if (partitionParamSlotGeometry(c.family.key, param.start, param.size, slotSize))
        return true;
    *slotSize = 0u;
    c.res.warnings << Tr::tr(
        "家族 %1 内置 Flash 擦除单元为 %2 字节，但参数区 %3 起址 0x%4、长度 0x%5 "
        "不满足「起址落在扇区起点且容量 ≥ 2×所在扇区大小，双槽各占一个独立扇区」"
        "（扇区擦系家族后段扇区可能大于最小擦除单元）；参数区写入已安全禁用"
        "（mcupack_rt_save 返回 -1），以免擦除越界破坏相邻 Boot/App 分区或双槽"
        "同扇区失去断电冗余。请调整分区布局（按所在扇区大小对齐并留 2 个完整扇区），"
        "或改用片外存储/备份寄存器保存运行期镜像表。")
        .arg(c.family.key, QString::number(eraseUnit), param.name,
             QString::number(param.start, 16), QString::number(param.size, 16));
    return false;
}

} // namespace

// A44：已内置分区 Flash 驱动的家族键全集（plan.cpp rtSources 与本文件分派共用
// 唯一判定，消除双侧手工同步——A39 教训制度化）。新增家族只改这里与
// appendPartitionFlashDriver 的分派分支。
bool hasPartitionFlashDriverKey(const QString &key)
{
    return key == QStringLiteral("f1") || key == QStringLiteral("f2")
        || key == QStringLiteral("f4") || key == QStringLiteral("f7")
        || key == QStringLiteral("gd32f4") || key == QStringLiteral("air32f103")
        || key == QStringLiteral("mm32f103") || key == QStringLiteral("ch32f103")
        || key == QStringLiteral("ch32f203") || key == QStringLiteral("apm32f1")
        || key == QStringLiteral("gd32f30x") || key == QStringLiteral("at32f403")
        || key == QStringLiteral("hk32f103a") || key == QStringLiteral("n32g430")
        || key == QStringLiteral("cw32f030") || key == QStringLiteral("gd32f10x")
        || key == QStringLiteral("gd32f1x0") || key == QStringLiteral("gd32e23")
        || key == QStringLiteral("apm32e1") || key == QStringLiteral("air001")
        || key == QStringLiteral("py32f030") || key == QStringLiteral("py32f003")
        || key == QStringLiteral("py32f040") || key == QStringLiteral("f0")
        || key == QStringLiteral("g0") || key == QStringLiteral("c0")
        || key == QStringLiteral("l0")
        || key == QStringLiteral("swm181") || key == QStringLiteral("swm190")
        || key == QStringLiteral("swm201") || key == QStringLiteral("swm211")
        || key == QStringLiteral("swm260") || key == QStringLiteral("swm320")
        || key == QStringLiteral("swm341") || key == QStringLiteral("l5")
        || key == QStringLiteral("u5") || key == QStringLiteral("h5")
        || key == QStringLiteral("h7") || key == QStringLiteral("hc32f460");
}

void appendPartitionRuntimeFiles(RenderCtx &c, QVector<Infra::TextFile> &files)
{
    const GenerationRequest &req = c.req;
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
        // A48：取家族擦除单元并校验参数区双槽几何（不满足则安全禁用写路径）
        const quint32 eraseUnit = partitionFlashEraseUnit(c.family.key);
        const Domain::MemoryPartition *param = nullptr;
        for (const auto &p : req.partitions.partitions) {
            if (p.kind == Domain::PartitionKind::Param) {
                param = &p;
                break;
            }
        }
        quint32 slotSize = 0u;
        const bool geomSafe = param ? paramGeometrySafe(c, *param, eraseUnit, &slotSize) : true;
        files.append({QStringLiteral("src/partitions.h"),
                      ProjectRenderer::partitionsHeader(req.partitions, eraseUnit,
                                                        slotSize, geomSafe)});
        files.append({QStringLiteral("src/partitions.c"),
                      ProjectRenderer::partitionsTableSource(req.partitions)});
        // M68-③：参数区在 → 运行期表读写；有驱动家族再带 Flash 驱动（与 extraSources 一致）
        if (param) {
            files.append({QStringLiteral("src/partition_store.c"),
                          ProjectRenderer::partitionStoreSource()});
            appendPartitionFlashDriver(c, files, runtimeHeader);
        }
    }
}

} // namespace McuPack::App
