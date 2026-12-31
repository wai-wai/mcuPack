// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A48：分区 Flash 擦除单元几何表（纯函数）。取值逐项来自 A39~A47 各家族
// 内置分区 Flash 驱动渲染的官方核值常量（RT_PAGE_SIZE / RT_SECTOR_SIZE /
// RT_ERASE_PAGE / RT_SEG1_SIZE / RT_SECTOR_SHIFT_* / FLASH_SECTOR_SIZE），
// 与生成期参数区布局校验、运行期双槽间距共用同一份事实。
//
// 擦除单元 = 一次擦除动作实际影响的 Flash 字节数（页或扇区）；分区参数区
// 双槽必须满足「起址按擦除单元对齐 + 容量 ≥ 2×擦除单元」，否则擦一槽会
// 越界擦掉相邻 Boot/App 分区，或双槽落在同一擦除单元失去断电冗余。

#include "project_generator_internal.h"

#include <QString>

namespace McuPack::App {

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

} // namespace McuPack::App
