// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A48：分区 Flash 擦除单元几何表（纯函数）。取值逐项来自 A39~A47 各家族
// 内置分区 Flash 驱动渲染的官方核值常量（RT_PAGE_SIZE / RT_SECTOR_SIZE /
// RT_ERASE_PAGE / RT_SEG1_SIZE / RT_SECTOR_SHIFT_* / FLASH_SECTOR_SIZE），
// 与生成期参数区布局校验、运行期双槽间距共用同一份事实。
//
// 擦除单元 = 一次擦除动作实际影响的 Flash 字节数（页或扇区）；分区参数区
// 双槽必须各自独占一个完整擦除单元，否则擦一槽会越界擦掉相邻 Boot/App 分区，
// 或双槽落在同一擦除单元失去断电冗余。
//
// A49：扇区擦系（F2/F4/F7/GD32F4）扇区大小不均匀（4×seg1 + 1×seg2 + 余 seg3），
// 驱动按目标地址所在扇区起点向下取整擦除；A48 仅用最小单元（seg1）校验会把
// 「起址 seg1 对齐且 ≥2×seg1」但实际落在大扇区内的 PARAM 误判为安全（擦一槽
// 会连带擦掉整个 64/128/256KB 扇区，含 slot1 或邻分区）。故 A49 改用扇区图
// 求「槽 0/槽 1 各自所在扇区」的真实起址与大小，槽距取所在扇区大小。

#include "project_generator_internal.h"

#include <QString>

namespace McuPack::App {

namespace {

// 扇区图：均匀页/扇区家族三段同值（等价于按 unit 对齐）；扇区擦系按 A44 驱动
// 渲染的官方几何（4×seg1 + 1×seg2 + 余 seg3）。
struct FlashSectorMap {
    quint32 base;   // Flash 起始地址（扇区擦系 0x08000000；均匀家族用基于 0 的模运算）
    quint32 seg1;
    quint32 seg2;
    quint32 seg3;
};

bool flashSectorMapOf(const QString &familyKey, FlashSectorMap *m)
{
    if (familyKey == QLatin1String("f2") || familyKey == QLatin1String("f4")
        || familyKey == QLatin1String("gd32f4")) {
        *m = {0x08000000u, 16384u, 65536u, 131072u};
        return true;
    }
    if (familyKey == QLatin1String("f7")) {
        *m = {0x08000000u, 32768u, 131072u, 262144u};
        return true;
    }
    const quint32 unit = partitionFlashEraseUnit(familyKey);
    if (unit == 0u)
        return false;
    *m = {0u, unit, unit, unit};
    return true;
}

bool sectorOf(const FlashSectorMap &m, quint32 addr, quint32 *start, quint32 *size)
{
    if (addr < m.base)
        return false;
    const quint32 off = addr - m.base;
    const quint32 s1 = 4u * m.seg1;
    if (off < s1) {
        *start = m.base + (off / m.seg1) * m.seg1;
        *size = m.seg1;
        return true;
    }
    if (off < s1 + m.seg2) {
        *start = m.base + s1;
        *size = m.seg2;
        return true;
    }
    const quint32 rel = off - s1 - m.seg2;
    *start = m.base + s1 + m.seg2 + (rel / m.seg3) * m.seg3;
    *size = m.seg3;
    return true;
}

} // namespace

quint32 partitionFlashEraseUnit(const QString &familyKey)
{
    // f1 返回 0：保留 partitions.h 中按 STM32F10X_HD/XL/CL 宏的
    // 编译期 2048/1024 自适应槽距，不覆盖既有 F1 生成产物。
    static const struct { const char *key; quint32 unit; } kUnits[] = {
        {"f2",           16384u},   // A44：F2 首扇区 16KB
        {"f4",           16384u},   // A44：F4 首扇区 16KB
        {"f7",           32768u},   // A44：F7 首扇区 32KB
        {"gd32f4",       16384u},   // A44：GD32F4 首扇区 16KB
        {"air32f103",     2048u},   // A39：2KB 页
        {"mm32f103",      1024u},   // A39：1KB 页
        {"ch32f103",       128u},   // A39：128B 页
        {"ch32f203",       128u},   // A39：128B 页
        {"apm32f1",       2048u},   // A40：2KB 页
        {"gd32f30x",      2048u},   // A40：2KB 页
        {"at32f403",      2048u},   // A40：2KB 页
        {"hk32f103a",     2048u},   // A41：2KB 页
        {"n32g430",       2048u},   // A41：2KB 页
        {"cw32f030",       512u},   // A41：512B 页
        {"gd32f10x",      1024u},   // A42：1KB 页
        {"gd32f1x0",      1024u},   // A42：1KB 页
        {"gd32e23",       1024u},   // A42：1KB 页
        {"apm32e1",       1024u},   // A42：1KB 页
        {"air001",        4096u},   // A42：FLASH_SECTOR_SIZE 4KB
        {"py32f030",      4096u},   // A40：FLASH_SECTOR_SIZE 4KB
        {"py32f003",      4096u},   // A40：FLASH_SECTOR_SIZE 4KB
        {"py32f040",      8192u},   // A42：FLASH_SECTOR_SIZE 8KB
        {"f0",            2048u},   // A43：驱动 #if 1KB/2KB，取上界保守校验
        {"g0",            2048u},   // A43：2KB 页
        {"c0",            2048u},   // A43：2KB 页
        {"l0",             128u},   // A43：128B 页
        {"swm181",        4096u},   // A45：IAP ROM 4KB 扇区
        {"swm190",        4096u},   // A45：SFC 4KB 扇区
        {"swm201",         512u},   // A45：FMC 512B 页
        {"swm211",        1024u},   // A45：IAP ROM 1KB 扇区
        {"swm260",        2048u},   // A45：FMC 2KB 页
        {"swm320",        4096u},   // A45：IAP ROM 4KB 扇区
        {"swm341",        4096u},   // A45：IAP ROM 4KB 扇区
        {"l5",            4096u},   // A46：双 bank 2KB / 单 bank 4KB，取上界
        {"u5",            8192u},   // A46：恒 8KB 扇区
        {"h5",            8192u},   // A46：恒 8KB 扇区
        {"h7",          131072u},   // A46：128KB 扇区
        {"hc32f460",      8192u},   // A47：8KB 扇区
    };
    for (const auto &e : kUnits) {
        if (familyKey == QLatin1String(e.key))
            return e.unit;
    }
    return 0u;   // f1 或暂无内置驱动的家族：不做家族特定几何校验
}

// A49：参数区双槽真实扇区几何求解。
// 返回 true 表示安全：槽 0 落在扇区起点、槽 1 独占另一个同尺寸扇区且两槽
// 都在 PARAM 内，*slotSize 输出槽距（= 槽所在扇区大小，扇区擦系后段可能大于
// 最小擦除单元）；返回 false 表示不安全（调用方禁用写路径并告警）。
// f1 或无内置驱动家族返回 true 且 *slotSize = 0（沿用 partitions.h 编译期宏）。
bool partitionParamSlotGeometry(const QString &familyKey, quint32 paramStart,
                                quint32 paramSize, quint32 *slotSize)
{
    if (slotSize)
        *slotSize = 0u;
    FlashSectorMap m;
    if (!flashSectorMapOf(familyKey, &m))
        return true;
    if (paramSize > 0xFFFFFFFFu - paramStart)
        return false;
    quint32 s0Start = 0u, s0Size = 0u;
    if (!sectorOf(m, paramStart, &s0Start, &s0Size) || s0Start != paramStart)
        return false;   // 槽 0 未落在扇区起点：擦除会向下越界擦到前一分区
    if (paramSize < 2u * s0Size)
        return false;   // 容不下两个完整扇区
    const quint32 slot1 = paramStart + s0Size;
    quint32 s1Start = 0u, s1Size = 0u;
    if (!sectorOf(m, slot1, &s1Start, &s1Size) || s1Start != slot1 || s1Size != s0Size)
        return false;   // 槽 1 与大扇区同块或尺寸不等：擦一槽会伤另一槽/越界
    if (slotSize)
        *slotSize = s0Size;
    return true;
}

} // namespace McuPack::App
