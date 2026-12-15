// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：GD32F10x（GD32F101/103，M3 108M）与 GD32F30x（GD32F303，M4F 120M）
// 的家族特征。两家 pack 都自带**旧 GD API**固件库（rcu/gpio/usart 的
// gpio_init / usart_* 风格），与 E23x/F1x0/F4 的新 API 不同，故 SPL 用
// FamilyTraits::SplFlavor::GdLegacy 单列渲染分支。CL 子族（F105/107/F305/
// 307，25 MHz HXTAL + PLL1 链路）由内核档案门槛明确拒绝。

#include "template_catalog_gd_legacy.h"

namespace McuPack::App {

bool tryGdLegacyTraits(const QString &deviceName, FamilyTraits &f)
{
    if (deviceName.startsWith(QLatin1String("GD32F10"), Qt::CaseInsensitive)) {
        // 设备头 gd32f10x.h include 同目录 gd32f10x_libopt.h → libopt include
        // Device/Firmware/Peripherals/inc 的 23 个外设头，按 extraHeaderDirs 补拷。
        f.key = QStringLiteral("gd32f10x");
        f.deviceHeader = QStringLiteral("gd32f10x.h");
        f.systemHeader = QStringLiteral("system_gd32f10x.h");
        f.supportsSpl = true;
        f.splFlavor = FamilyTraits::SplFlavor::GdLegacy;
        f.splPrefix = QStringLiteral("gd32f10x_");
        f.splConfHeader = QStringLiteral("gd32f10x_conf.h");
        f.splRoot = QStringLiteral("Device/Firmware/Peripherals");
        f.extraHeaderDirs = {QStringLiteral("Device/Include/"),
                             QStringLiteral("Device/Firmware/Peripherals/inc/")};
        return true;
    }
    if (deviceName.startsWith(QLatin1String("GD32F30"), Qt::CaseInsensitive)) {
        // gd32f30x.h include gd32f30x_libopt.h——这份 libopt 在 Device/Template
        // （不在 Device/Include），extraHeaderDirs 必须带 Template 否则编不过。
        f.key = QStringLiteral("gd32f30x");
        f.deviceHeader = QStringLiteral("gd32f30x.h");
        f.systemHeader = QStringLiteral("system_gd32f30x.h");
        f.supportsSpl = true;
        f.splFlavor = FamilyTraits::SplFlavor::GdLegacy;
        f.splPrefix = QStringLiteral("gd32f30x_");
        f.splConfHeader = QStringLiteral("gd32f30x_conf.h");
        f.splRoot = QStringLiteral("Device/Firmware/Peripherals");
        f.extraHeaderDirs = {QStringLiteral("Device/Include/"),
                             QStringLiteral("Device/Template/"),
                             QStringLiteral("Device/Firmware/Peripherals/inc/")};
        return true;
    }
    return false;
}

} // namespace McuPack::App
