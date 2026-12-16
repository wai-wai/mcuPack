// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.194：普冉 Puya PY32F030（Cortex-M0+，48 MHz）家族特征。
// 独立 TU（主文件 template_catalog.cpp 已顶 800 行护栏）。
// Keil Packs 索引实盘：Puya.PY32F0xx_DFP 1.2.8（puyasemi.com/uploadfiles），
// 器件头在 Drivers/CMSIS/Device/PY32F0xx/Include/（新式布局，非 Device/Include）：
// py32f0xx.h 分发头 + py32f030x4/x6/x7/x8.h 器件头 + system_py32f0xx.h。
// pack 只有 CMSIS 头与启动/模板，不含 HAL/LL 源码（LL 在单独的 HAL_Driver 包，
// 不在 DFP 里）→ REG-only：supportsSpl=false，也没有可拷的 SPL 树。
// 设备头 py32f030xN.h 自足（直接 include core_cm0plus.h 与 system_py32f0xx.h，
// 不 include 任何 HAL/conf），但 REG 资产只补拷重定向头本身，system 头由档案合成声明版。

#pragma once

#include "template_catalog.h"

namespace McuPack::App {

// 认领 PY32F030x4/x6/x7/x8（器件名以 PY32F030 开头）；其余 PY32F0xx 子系列
//（002/003/021/031/032/040/071/072）寄存器/时钟树不同，不认领。
bool tryPy32f030Traits(const QString &deviceName, FamilyTraits &f);

// v2.195：同批补齐普冉 PY32F003/PY32F040（REG-only）与武汉芯源 CW32F030、
// 国民技术 N32G430（REG-only）；四家共用这一个入口，主文件 template_catalog.cpp
// 不增行（与 tryPy32f030Traits 同一行 || 调用）。
bool tryV2195Traits(const QString &deviceName, FamilyTraits &f);

} // namespace McuPack::App