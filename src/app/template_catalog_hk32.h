// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "template_catalog.h"

#include <QString>

namespace McuPack::App {

// v2.191：HK32F103xxxxA（航顺）家族特征。独立 TU（同 MM32/AT32 拆法：
// template_catalog.cpp 已顶到 800 行护栏）。
bool tryHk32Traits(const QString &deviceName, FamilyTraits &f);

} // namespace McuPack::App