// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.192：CH32F103（沁恒 WCH）家族特征。独立 TU（主文件已顶 800 行护栏）。
// Keil.WCH32F1xx_DFP 1.0.2 官方 pack 自带设备头 ch32f10x.h + CH32F10x 标准外设库
// （Device/StdPeriph_Driver/{inc,src}：rcc/gpio/usart 等 25 模块），库 API 与
// ST 同形（RCC_APB2PeriphClockCmd / GPIO_Init / USART_Init），走 SPL St 分支；
// 器件头末尾无条件 include ch32f10x_conf.h（SPL 由生成器渲染裁剪版，REG 补壳）。

#include "template_catalog_ch32.h"

namespace McuPack::App {

bool tryCh32Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("CH32F103"), Qt::CaseInsensitive))
        return false;
    f.key = QStringLiteral("ch32f103");
    f.deviceHeader = QStringLiteral("ch32f10x.h");
    f.systemHeader = QStringLiteral("system_ch32f10x.h");
    f.supportsSpl = true;
    f.splFlavor = FamilyTraits::SplFlavor::St;
    f.splPrefix = QStringLiteral("ch32f10x_");
    f.splConfHeader = QStringLiteral("ch32f10x_conf.h");
    f.splRoot = QStringLiteral("Device/StdPeriph_Driver");
    // 官方 system_ch32f10x.h 声明 extern unsigned int SystemCoreClock，与生成代码的
    // uint32_t（ARM GCC 下是 long unsigned int）冲突——改由档案合成 uint32_t 声明头。
    f.overridesPackSystemHeader = true;
    return true;
}

// v2.193：CH32F203（WCH32F2xx 1.0.3 单包，器件头 ch32f20x.h + CH32F20x SPL）。
// 官方 system_ch32f20x.h 已是 uint32_t 声明（与生成代码一致），不接管系统头；
// 器件头默认 CH32F20x_D6（覆盖 CH32F203*）；F205/207/208 在档案 evaluate 拒绝。
bool tryCh32f20xTraits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("CH32F203"), Qt::CaseInsensitive))
        return false;
    f.key = QStringLiteral("ch32f203");
    f.deviceHeader = QStringLiteral("ch32f20x.h");
    f.systemHeader = QStringLiteral("system_ch32f20x.h");
    f.supportsSpl = true;
    f.splFlavor = FamilyTraits::SplFlavor::St;
    f.splPrefix = QStringLiteral("ch32f20x_");
    f.splConfHeader = QStringLiteral("ch32f20x_conf.h");
    f.splRoot = QStringLiteral("Device/StdPeriph_Driver");
    return true;
}

} // namespace McuPack::App