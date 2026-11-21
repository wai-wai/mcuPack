// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.6.1 DeviceDescriptor —— 全系统唯一的器件事实载体。
// 生成器、UI、调试推导只认这个结构，代码里不出现任何具体型号分支。

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <cstdint>

namespace McuPack::Domain {

// CMSIS-Pack <memory id="..." start size startup init default/>
struct MemoryRegion
{
    QString id;          // id（缺省时取 name）：IROM1 / IRAM1 / IRAM2 / ...
    quint32 start = 0;
    quint32 size = 0;
    bool isStartup = false;   // startup="1"：启动代码所在区（通常就是 Flash）
    bool isDefault = false;   // default="1"：默认下载区
};

// CMSIS-Pack <algorithm name="..." start size default/>
// name 是 pack 内相对路径，如 Flash/STM32F10x_512.FLM
struct FlashAlgorithm
{
    QString name;
    quint32 start = 0;
    quint32 size = 0;
    bool isDefault = false;
};

struct DeviceDescriptor
{
    // ---- 身份 ----
    QString name;             // Dname，或独立 variant 条目的 Dvariant
    QString variantOf;        // variant 的父设备 Dname；基础设备留空
    QStringList variants;     // 父设备上的 variant 名称元数据；事实在各独立条目中
    QString vendor;           // <device Dvendor="STMicroelectronics:13">
    QString family;           // <family Dfamily="STM32F1 Series">
    QString subFamily;        // <subFamily DsubFamily="STM32F103">
    QString packName;         // Keil.STM32F1xx_DFP
    QString packVersion;      // 2.3.0

    // ---- 内核 ----
    QString processorName;    // Pname（F1 pack 多数不写，留空）
    quint32 clockHz = 0;      // Dclock

    // ---- 编译/调试资产（相对 pack 根目录）----
    QString svdPath;          // SVD/STM32F103xx.svd
    QString compileHeader;    // Device/Include/stm32f10x.h
    QStringList compileDefines; // STM32F10X_HD

    QVector<MemoryRegion> memories;
    QVector<FlashAlgorithm> algorithms;

    // ---- 派生查询（实现见 .cpp，全部为纯函数）----
    const MemoryRegion *findMemory(const QString &id) const;
    const MemoryRegion *codeMemory() const;   // §6.1.1 规则③：容量以 IROM1/startup 区为准
    const MemoryRegion *dataMemory() const;
    quint32 codeSizeBytes() const;
    quint32 dataSizeBytes() const;
    // A12：Flash 擦除页大小。从 pdsc 的 compileDefines 密度宏推导，与生成的
    // partition_flash_f1.c 的 RT_PAGE_SIZE 判定同源（校验口径 == 运行期擦除口径）。
    // F1 高密度/互联/XL=2048、其余 F1=1024；非 F1 或密度未知返回 0（=不强制页对齐，
    // 由调用方退回共识粒度），避免对没有按页擦驱动的家族误加约束。
    quint32 flashPageSize() const;
    bool isValid() const { return !name.isEmpty(); }

    // CMSIS 包（非芯片包）的"器件"是模板核：vendor 一律 ARM:82，family 是
    // "ARM Cortex Mx ..." / "ARM SC000/SC300" / "ARMv8-M ..."。P2 聚合时按这个判掉，
    // 中间件包（LVGL/FreeRTOS 等）本来就没有 <device>，在 pdsc_reader 层就是 error。
    bool isGenericCore() const;

    // 厂商显示名：去掉 "STMicroelectronics:13" 里的 id 后缀
    QString vendorDisplay() const;

    // 供日志/自检使用的一行摘要
    QString summary() const;
};

// 一次解析的结果集（一个 pdsc = 一个 pack 版本）
struct DeviceIndex
{
    QString pdscPath;
    QString packName;
    QString packVersion;
    QString vendor;
    QVector<DeviceDescriptor> devices;

    int count() const { return devices.size(); }

    // 仅匹配独立条目的名称（含 variant）；订购型号前缀推导在 app 层做。
    // 指针契约（R-P2 批3 钉死）：返回 devices（QVector）内元素地址。DeviceIndex
    // 由 PdscReader::parse 一次成型、之后只读不增删，指针在本 index 对象存活且
    // devices 未被改动期间稳定；不得越过 index 的生命周期持有。现调用方两式皆
    // 合规：当次解引用（adjust_partitions_dialog / probe 工具），或立刻拷值
    // （upgrade_partitions_dialog 的 m_device = *found、partition_page 的
    // m_device = *device）。
    const DeviceDescriptor *find(const QString &name) const;
};

} // namespace McuPack::Domain
