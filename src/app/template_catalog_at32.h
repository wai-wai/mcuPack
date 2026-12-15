// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.189：AT32F403（雅特力）家族特征。DFP 2.1.6 自带 at32f403_* 固件库
//（Device/Firmware/Perimitives，AT32 自有 API：crm_*/gpio_init 结构体/
// usart_init 四参），SPL 走 SplFlavor::At 单列渲染分支。设备头 at32f403.h
// 无条件 include 同目录 at32f403_conf.h，conf 再 include Peripherals/inc 全部
// 23 个外设头——REG 场景也必须补拷这两目录（extraHeaderDirs），且 SPL 渲染版
// conf 与 pack 原版同名（写盘顺序：vendorFiles 后置覆盖）。AT32F403A/407 是
// 另一代 DFP（at32f403a_407.h），名字前缀 AT32F403A 不归本家族。

#pragma once

#include "template_catalog.h"

namespace McuPack::App {

bool tryAt32Traits(const QString &deviceName, FamilyTraits &f);

} // namespace McuPack::App
