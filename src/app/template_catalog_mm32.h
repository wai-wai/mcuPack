// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.190：MM32F103x8xB（MindMotion，M3，96 MHz）家族特征。官方 DFP 1.4.8
// 只带 CMSIS 设备头与 system 源，**不含标准外设库源码** → REG-only
// （supportsSpl=false，SPL 由 implementedNote 拒绝；LL/HAL 由 cubeDeviceDefine
// 推不出自动拒绝）。compile@header 是分发壳 HAL_device.h，REG 重定向到同目录
// 的真实器件头 MM32F103x8xB.h（按 basename 从全 pack 补拷，同 Air001 先例）。
// 寄存器：GPIO 同 ST F103（CRL/CRH 每脚 4 位），时钟 PLL 是 MM32 自有
// PLLDN/PLLDM 字段，串口是 MM32 自有 UART_TDR/CSR/BRR/FRA —— 代码全在
// cm3-mm32f103 档案四件套。

#pragma once

#include "template_catalog.h"

namespace McuPack::App {

bool tryMm32Traits(const QString &deviceName, FamilyTraits &f);

} // namespace McuPack::App