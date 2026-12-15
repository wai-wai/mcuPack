// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.187：F103 兼容替代两家的 FamilyTraits 填充（APM32F103 / AIR32F103）。
// 独立 TU 避免 template_catalog.cpp 超过 800 行护栏（§4.3）。

#pragma once

#include "template_catalog.h"

namespace McuPack::App {

// 命中两家之一则填 f 并返回 true；否则返回 false（主 TU 继续后续分支）。
bool tryF103CloneTraits(const QString &deviceName, FamilyTraits &f);

} // namespace McuPack::App
