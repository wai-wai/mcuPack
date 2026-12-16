// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "template_catalog.h"

#include <QString>

namespace McuPack::App {

// v2.192：CH32F103（沁恒 WCH）家族特征。独立 TU（同 MM32/AT32 拆法：
// template_catalog.cpp 已顶到 800 行护栏）。
bool tryCh32Traits(const QString &deviceName, FamilyTraits &f);
// v2.193：CH32F203（沁恒 WCH，CH32F20x 系 144 MHz，仅 F203 子系列）。
bool tryCh32f20xTraits(const QString &deviceName, FamilyTraits &f);

} // namespace McuPack::App