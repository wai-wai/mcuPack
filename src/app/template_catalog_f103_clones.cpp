// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "template_catalog_f103_clones.h"

namespace McuPack::App {

bool tryF103CloneTraits(const QString &deviceName, FamilyTraits &f)
{
    // v2.187：两家 F103 兼容替代——库 API 风格不同（Geehy vs ST F1），
    // 各走自己的 SPL 分支；寄存器层硬代码在 cm3-apm32f1 / cm3-air32f103 档案里。
    if (deviceName.startsWith(QLatin1String("APM32F1"), Qt::CaseInsensitive)) {
        // Geehy 库（rcm/gpio/usart + GPIO_Config_T），壳头 include 11 个容量头 → 补拷。
        f.key = QStringLiteral("apm32f1");
        f.deviceHeader = QStringLiteral("apm32f10x.h");
        f.systemHeader = QStringLiteral("system_apm32f10x.h");
        f.supportsSpl = true;
        f.splFlavor = FamilyTraits::SplFlavor::Geehy;
        f.splPrefix = QStringLiteral("apm32f10x_");
        f.splConfHeader = QStringLiteral("apm32f10x_conf.h");
        f.splRoot = QStringLiteral("Device/StdPeriphDriver");
        f.extraHeaderDirs = {QStringLiteral("Device/Device/Geehy/APM32F10x/Include/")};
        return true;
    }
    if (deviceName.startsWith(QLatin1String("AIR32F103"), Qt::CaseInsensitive)) {
        // ST F1 同构库；官方 72M 档（pdsc 216M 标称不采信），misc.h 是裸名。
        f.key = QStringLiteral("air32f103");
        f.deviceHeader = QStringLiteral("air32f10x.h");
        f.systemHeader = QStringLiteral("system_air32f10x.h");
        f.supportsSpl = true;
        f.splFlavor = FamilyTraits::SplFlavor::St;
        f.splPrefix = QStringLiteral("air32f10x_");
        f.splConfHeader = QStringLiteral("air32f10x_conf.h");
        f.splRoot = QStringLiteral("Device/StdPeriph_Driver");
        // 不把 templates/ 加进 extraHeaderDirs：那里的 air32f10x_conf.h 是
        // 全外设模板（include 未拷的头），REG/SPL 的 conf 都由生成器裁剪生成。
        return true;
    }
    return false;
}

} // namespace McuPack::App
