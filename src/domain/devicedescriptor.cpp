// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "devicedescriptor.h"
#include "rt_table.h"

#include <algorithm>

namespace McuPack::Domain {

const MemoryRegion *DeviceDescriptor::findMemory(const QString &id) const
{
    for (const MemoryRegion &m : memories) {
        if (m.id.compare(id, Qt::CaseInsensitive) == 0)
            return &m;
    }
    return nullptr;
}

// §6.1.1 规则③：Flash 容量取 <memory>，不能取 <algorithm> 的 size
// （F1 pack 里 STM32F103VC 只有 256K，却和 ZE 共用 512K 算法）
const MemoryRegion *DeviceDescriptor::codeMemory() const
{
    if (const MemoryRegion *rom = findMemory(QStringLiteral("IROM1")))
        return rom;
    for (const MemoryRegion &m : memories) {
        if (m.isStartup)
            return &m;
    }
    return nullptr;
}

const MemoryRegion *DeviceDescriptor::dataMemory() const
{
    if (const MemoryRegion *ram = findMemory(QStringLiteral("IRAM1")))
        return ram;
    for (const MemoryRegion &m : memories) {
        if (!m.isStartup)
            return &m;
    }
    return nullptr;
}

quint32 DeviceDescriptor::codeSizeBytes() const
{
    const MemoryRegion *rom = codeMemory();
    return rom ? rom->size : 0;
}

quint32 DeviceDescriptor::dataSizeBytes() const
{
    const MemoryRegion *ram = dataMemory();
    return ram ? ram->size : 0;
}

quint32 DeviceDescriptor::flashPageSize() const
{
    // A12：只有 F1 家族生成按页擦的 Flash 驱动（partition_flash_f1.c）。
    // 用 compileDefines 的 STM32F10X 密度宏识别 F1（与驱动 #if 同条件）；
    // 具体页大小委托 rtSlotSize（器件名推导，同一 F1 规则），避免两处重复推导分歧。
    // 非 F1（F4 等，当前没有按页擦驱动）返回 0 → 调用方退回共识粒度 512。
    const bool isF1 = std::any_of(compileDefines.cbegin(), compileDefines.cend(),
                                  [](const QString &d) {
                                      return d.startsWith(QLatin1String("STM32F10X"));
                                  });
    return isF1 ? rtSlotSize(name) : 0u;
}

QString DeviceDescriptor::summary() const
{
    const MemoryRegion *rom = codeMemory();
    const MemoryRegion *ram = dataMemory();
    return QStringLiteral("%1  flash=%2K@%3  sram=%4K@%5  svd=%6  startup/algo=%7  define=%8")
        .arg(name)
        .arg(rom ? rom->size / 1024 : 0)
        .arg(rom ? QStringLiteral("0x%1").arg(rom->start, 8, 16, QLatin1Char('0')) : QStringLiteral("-"))
        .arg(ram ? ram->size / 1024 : 0)
        .arg(ram ? QStringLiteral("0x%1").arg(ram->start, 8, 16, QLatin1Char('0')) : QStringLiteral("-"))
        .arg(svdPath.isEmpty() ? QStringLiteral("-") : svdPath)
        .arg(algorithms.isEmpty() ? QStringLiteral("-") : algorithms.first().name)
        .arg(compileDefines.isEmpty() ? QStringLiteral("-") : compileDefines.join(QLatin1Char(' ')));
}

// CMSIS 包（非芯片包）的"器件"是模板核：vendor 一律 ARM:82，family 是
// "ARM Cortex Mx ..." / "ARM SC000/SC300" / "ARMv8-M ..."（实测 5.9.0 全集）。
// 真实芯片包不会以 ARM 作 Dvendor。P2 聚合时按这个判掉。
bool DeviceDescriptor::isGenericCore() const
{
    return family.startsWith(QStringLiteral("ARM Cortex"))
        || family.startsWith(QStringLiteral("ARMv8"))
        || vendorDisplay() == QStringLiteral("ARM");
}

// 厂商显示名："STMicroelectronics:13" → "STMicroelectronics"
QString DeviceDescriptor::vendorDisplay() const
{
    const int colon = vendor.indexOf(QLatin1Char(':'));
    return colon < 0 ? vendor : vendor.left(colon);
}

// 指针契约见 devicedescriptor.h：返回 devices 内元素地址，index 只读期间稳定
const DeviceDescriptor *DeviceIndex::find(const QString &name) const
{
    const QString key = name.trimmed();
    if (key.isEmpty())
        return nullptr;
    for (const DeviceDescriptor &d : devices) {
        if (d.name.compare(key, Qt::CaseInsensitive) == 0)
            return &d;
    }
    return nullptr;
}

} // namespace McuPack::Domain
