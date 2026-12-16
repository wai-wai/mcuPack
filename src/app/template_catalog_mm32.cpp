// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.190：MM32F103x8xB 家族特征（同 tryAt32Traits 拆 TU 法：主文件已到 800 行
// noGiantFiles 护栏边，新家族不许再往 template_catalog.cpp 里堆）。

#include "template_catalog_mm32.h"

namespace McuPack::App {

bool tryMm32Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("MM32F103"), Qt::CaseInsensitive))
        return false;
    f.key = QStringLiteral("mm32f103");
    f.deviceHeader = QStringLiteral("MM32F103x8xB.h");
    f.systemHeader = QStringLiteral("system_MM32F103x8xB.h");
    f.supportsSpl = false;
    f.regDeviceHeader = QStringLiteral("MM32F103x8xB.h");
    return true;
}

} // namespace McuPack::App