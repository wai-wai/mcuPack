// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.189：AT32F403 家族特征（见头注释）。

#include "template_catalog_at32.h"

namespace McuPack::App {

bool tryAt32Traits(const QString &deviceName, FamilyTraits &f)
{
    if (deviceName.startsWith(QLatin1String("AT32F403"), Qt::CaseInsensitive)
        && !deviceName.startsWith(QLatin1String("AT32F403A"), Qt::CaseInsensitive)) {
        // 设备头 at32f403.h 无条件 include 同目录 at32f403_conf.h → conf include
        // Device/Firmware/Peripherals/inc 的 23 个外设头，按 extraHeaderDirs 补拷
        //（REG 场景靠拷进来的 pack 原版 conf；SPL 场景渲染版 conf 同名后置覆盖）。
        f.key = QStringLiteral("at32f403");
        f.deviceHeader = QStringLiteral("at32f403.h");
        f.systemHeader = QStringLiteral("system_at32f403.h");
        f.supportsSpl = true;
        f.splFlavor = FamilyTraits::SplFlavor::At;
        f.overridesPackSystemHeader = true;   // 官方 system 头的 SystemCoreClock 宏与生成代码冲突
        f.splPrefix = QStringLiteral("at32f403_");
        f.splConfHeader = QStringLiteral("at32f403_conf.h");
        f.splRoot = QStringLiteral("Device/Firmware/Peripherals");
        f.extraHeaderDirs = {QStringLiteral("Device/Include/"),
                             QStringLiteral("Device/Firmware/Peripherals/inc/")};
        return true;
    }
    return false;
}

} // namespace McuPack::App
