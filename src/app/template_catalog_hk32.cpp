// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.191：HK32F103xxxxA（航顺）家族特征。独立 TU（主文件已顶 800 行护栏）。
// 官方 DFP 1.0.1 只带 CMSIS/startup/FLM/SVD，设备头与 StdPeriph 库在官方
// Libraries zip 里——已合并进 tools/HKMicroChip.HK32F103xxxxA_DFP.1.0.1.pack
// （Device/Include 三头 + Device/StdPeriph_Driver/{inc,src} 24 模块，pdsc 补
// compile@header）。库是 ST 风格 API（RCC_APB2PeriphClockCmd / GPIO_Init /
// USART_Init），走 SPL St 分支；conf 头由生成器裁剪渲染（官方 conf 无条件
// include 全部外设头且自带晶振常量，REG 场景只给壳）。

#include "template_catalog_hk32.h"

namespace McuPack::App {

bool tryHk32Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("HK32F103"), Qt::CaseInsensitive))
        return false;
    f.key = QStringLiteral("hk32f103a");
    f.deviceHeader = QStringLiteral("hk32f103xxxxa.h");
    f.systemHeader = QStringLiteral("system_hk32f103xxxxa.h");
    f.supportsSpl = true;
    f.splFlavor = FamilyTraits::SplFlavor::St;
    f.splPrefix = QStringLiteral("hk32f103xxxxa_");
    f.splConfHeader = QStringLiteral("hk32f103xxxxa_conf.h");
    f.splRoot = QStringLiteral("Device/StdPeriph_Driver");
    return true;
}

} // namespace McuPack::App