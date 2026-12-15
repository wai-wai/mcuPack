// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：GD32F10x/GD32F30x 家族特征（官方 DFP 2.0.3 / 2.2.1）。独立 TU
// 的原因与 template_catalog_f103_clones 相同：主 template_catalog.cpp 受
// 800 行护栏约束，新家族的注释 + 分支直接写进去会越线。

#pragma once

#include "template_catalog.h"

namespace McuPack::App {

bool tryGdLegacyTraits(const QString &deviceName, FamilyTraits &out);

} // namespace McuPack::App
