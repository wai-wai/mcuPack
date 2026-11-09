// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M38 订购别名：用户输入的是“订购型号”（STM32F103ZET6），pdsc 里给的往往是“器件名”
// （STM32F103ZE），两者不一定相等。
//
// 实测：Keil.STM32F1xx_DFP 2.4.0 里**没有任何 <variant>**（整包搜索 STM32F103VCT6 无命中），
// 所以别名不能只靠 pack，必须有一条“前缀推导”规则兜底：
//   STM32F103VCT6 → 前缀命中器件 STM32F103VC，剩余 "T6" 是封装/温度码
// 这条规则只在 app 层用，domain 不掺和（domain 只认事实）。

#pragma once

#include "devicedescriptor.h"

#include <QString>

namespace McuPack::App {

struct ResolvedDevice
{
    const Domain::DeviceDescriptor *device = nullptr;
    QString strategy;   // exact-name / exact-variant / order-code-prefix / none
};

class DeviceResolver
{
public:
    // 三级匹配：器件名全等 → 订购型号全等 → 最长器件名前缀
    static ResolvedDevice resolve(const Domain::DeviceIndex &index, const QString &query);
};

} // namespace McuPack::App
