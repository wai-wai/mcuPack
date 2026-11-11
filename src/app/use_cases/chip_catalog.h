// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.39 P2 重构：把"包"翻译成"芯片系列"。用户不认识 Keil.STM32F1xx_DFP.2.4.0.pack，
// 他们认识"ST · STM32F1 系列"。编排规则：
//   * CMSIS 包的模板核（family "ARM Cortex ..."）不是芯片 → 过滤；
//   * 中间件包（LVGL/FreeRTOS 等）没有 <device>，pdsc 层就是 error，进不来这里；
//   * 同名器件跨包版本去重（同 die 的 2.3.0/2.4.0 只留高版本）。

#pragma once

#include "devicedescriptor.h"

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

struct ChipEntry
{
    Domain::DeviceDescriptor device;
    QString packPath;
    QString packName;
    QString packVersion;
};

struct ChipSeries
{
    QString vendor;    // 显示名（"STMicroelectronics:13" → "STMicroelectronics"）
    QString family;    // pdsc 的 family 原文；空 = "(无系列)"
    QString label;     // 组合显示："STMicroelectronics · STM32F1 Series"
    QVector<ChipEntry> entries;
};

struct ChipCatalog
{
    QVector<ChipSeries> series;
    int chipPackCount = 0;      // 贡献了芯片的 pack 个数
    QStringList filteredPacks;  // 被过滤的非芯片包名（诊断用，P2 不展示）

    int deviceCount() const;
};

// 输入：{pack 绝对路径, 已解析的器件索引}（来自 loadDeviceIndex / PackParseTask）
ChipCatalog buildChipCatalog(const QVector<QPair<QString, Domain::DeviceIndex>> &parsed);

} // namespace McuPack::App
