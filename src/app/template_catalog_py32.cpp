// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "template_catalog_py32.h"

namespace McuPack::App {

bool tryPy32f030Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("PY32F030"), Qt::CaseInsensitive))
        return false;
    // pdsc 器件名是 PY32F030x8（x 为占位），对应设备头 py32f030x8.h；x4/x6/x7 同理。
    // 兼容带封装后缀的写法（PY32F030C8T6 -> x8 档由 Flash 字母定），这里只处理 pdsc 原名。
    QString lower = deviceName.toLower();
    if (lower.size() < 10 || lower.at(8) != QLatin1Char('x'))
        return false;
    f.key = QStringLiteral("py32f030");
    f.deviceHeader = lower + QStringLiteral(".h");
    f.regDeviceHeader = f.deviceHeader;
    f.systemHeader = QStringLiteral("system_py32f0xx.h");
    f.supportsSpl = false;
    f.splPrefix = QStringLiteral("py32f0xx_");
    f.splConfHeader = QStringLiteral("py32f0xx_hal_conf.h");
    return true;
}

// v2.195：武汉芯源 CW32F030（REG-only，M0+，64MHz）
bool tryCw32f030Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("CW32F030"), Qt::CaseInsensitive))
        return false;
    f.key = QStringLiteral("cw32f030");
    f.deviceHeader = QStringLiteral("cw32f030.h");
    f.regDeviceHeader = f.deviceHeader;
    f.systemHeader = QStringLiteral("system_cw32f030.h");
    // v2.196：官方 StandardPeripheralLib V2.2 的 Libraries/{inc,src} 已合并进本地 pack；
    // 该库没有 conf 头（各外设头自包含），由渲染器生成 cw32f030_conf.h。
    f.supportsSpl = true;
    f.splFlavor = FamilyTraits::SplFlavor::Whxy;
    f.splRoot = QStringLiteral("Libraries");
    f.splPrefix = QStringLiteral("cw32f030_");
    f.splConfHeader = QStringLiteral("cw32f030_conf.h");
    return true;
}

// v2.195：国民技术 NSING N32G430（REG-only，M4F，128MHz）
bool tryN32g430Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("N32G430"), Qt::CaseInsensitive))
        return false;
    f.key = QStringLiteral("n32g430");
    f.deviceHeader = QStringLiteral("n32g430.h");
    f.regDeviceHeader = f.deviceHeader;
    f.systemHeader = QStringLiteral("system_n32g430.h");
    // v2.196：pack 的 Device/Firmware/Peripherals 自带全套 NSING SPL 源码 +
    // Device/Include/n32g430_conf.h，SPL 模板直接可用（渲染器生成裁剪版 conf）。
    f.supportsSpl = true;
    f.splFlavor = FamilyTraits::SplFlavor::Nsing;
    f.splRoot = QStringLiteral("Device/Firmware/Peripherals");
    f.splPrefix = QStringLiteral("n32g430_");
    f.splConfHeader = QStringLiteral("n32g430_conf.h");
    // n32g430.h 自带 USE_STDPERIPH_DRIVER → 无条件 include n32g430_conf.h →
    // 20 个外设头在 Device/Firmware/Peripherals/inc，必须随 REG 资产补拷。
    f.extraHeaderDirs << QStringLiteral("Device/Firmware/Peripherals/inc/");
    // 档案合成 system_n32g430.h（加 ODR→POD 兼容别名），跳过 pack 原版拷贝。
    f.overridesPackSystemHeader = true;
    return true;
}

// v2.195：普冉 PY32F003（REG-only，M0+，HSI 24MHz 档）/ PY32F040（48MHz）
bool tryPy32f003Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("PY32F003"), Qt::CaseInsensitive))
        return false;
    const QString lower = deviceName.toLower();
    if (lower.size() < 10 || lower.at(8) != QLatin1Char('x'))
        return false;
    f.key = QStringLiteral("py32f003");
    f.deviceHeader = lower + QStringLiteral(".h");
    f.regDeviceHeader = f.deviceHeader;
    f.systemHeader = QStringLiteral("system_py32f0xx.h");
    f.supportsSpl = false;
    f.splPrefix = QStringLiteral("py32f0xx_");
    f.splConfHeader = QStringLiteral("py32f0xx_hal_conf.h");
    return true;
}

bool tryPy32f040Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("PY32F040"), Qt::CaseInsensitive))
        return false;
    // pdsc Dname: PY32F040x6/x8/x9/xB、PY32F040Cx6..、PY32F040Ex6..、PY32F040EPxB；
    // 设备头同名小写（py32f040x8.h / py32f040cx8.h / ...）。
    f.key = QStringLiteral("py32f040");
    f.deviceHeader = deviceName.toLower() + QStringLiteral(".h");
    f.regDeviceHeader = f.deviceHeader;
    f.systemHeader = QStringLiteral("system_py32f0xx.h");
    f.supportsSpl = false;
    f.splPrefix = QStringLiteral("py32f0xx_");
    f.splConfHeader = QStringLiteral("py32f0xx_hal_conf.h");
    return true;
}

bool tryV2195Traits(const QString &deviceName, FamilyTraits &f)
{
    return tryCw32f030Traits(deviceName, f) || tryN32g430Traits(deviceName, f)
        || tryPy32f003Traits(deviceName, f) || tryPy32f040Traits(deviceName, f);
}

} // namespace McuPack::App