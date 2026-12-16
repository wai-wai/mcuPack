// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.196：CW32F030 官方 StandardPeripheralLib V2.2 的生成侧补丁。
// 只改生成副本（不碰 pack/原始源码），修三处 GNU 工具链/宏冲突：
//  1) 库源 .c 只 include 各自外设头，而 uart.h/rcc.h 依赖 base_types.h 的类型；
//  2) base_types.h 无条件开启 USE_FULL_ASSERT，库内 assert_param 常量比较
//     在 -Wall -Wextra 下触发 -Wtype-limits；生成副本改成空断言。

#include "project_generator_internal.h"

#include <QString>

namespace McuPack::App {

QString patchCw32VendorSource(const QString &fileName, QString src)
{
    if (fileName.compare(QLatin1String("base_types.h"), Qt::CaseInsensitive) == 0) {
        src.replace(QStringLiteral("    #define assert_param(expr) ((expr) ? (void)0U : assert_failed((uint8_t *)__FILE__, __LINE__))"),
                    QStringLiteral("    #define assert_param(expr) ((void)0U)"));
        return src;
    }
    if (!fileName.endsWith(QLatin1String(".c"), Qt::CaseInsensitive))
        return src;
    const int inc = src.indexOf(QStringLiteral("#include"));
    if (inc < 0)
        return src;
    if (!src.left(inc).contains(QLatin1String("base_types.h")))
        src.insert(inc, QStringLiteral("#include \"base_types.h\"\r\n"));
    if (fileName.compare(QLatin1String("cw32f030_iwdt.c"), Qt::CaseInsensitive) == 0)
        src.replace(QStringLiteral("void inline "), QStringLiteral("inline void "));
    if (fileName.compare(QLatin1String("cw32f030_pwr.c"), Qt::CaseInsensitive) == 0)
        src.replace(QStringLiteral("uint32_t RegBack;"),
                    QStringLiteral("uint32_t RegBack = CW_SYSCTRL->CR0;"));
    return src;
}

// N32 SPL 厂商源码在 -Wall -Wextra 下的 3 处告警清理（只改生成副本，不碰原始 pack）：
//  can.c 5 个函数未使用 CANx；rtc.c RTC_Output_Config 未使用 temp；
//  spi.c SPI_I2S_Clear_Flag_Status 的 temp_vlue 只赋值不读。
QString patchN32VendorSource(const QString &fileName, QString src)
{
    if (fileName.compare(QLatin1String("n32g430_can.c"), Qt::CaseInsensitive) == 0) {
        src.replace(QStringLiteral("    RCC_APB1_Peripheral_Reset(RCC_APB1_PERIPH_CAN);"),
                    QStringLiteral("    (void)CANx; RCC_APB1_Peripheral_Reset(RCC_APB1_PERIPH_CAN);"));
        src.replace(QStringLiteral("FlagStatus status_value = RESET;"),
                    QStringLiteral("FlagStatus status_value = RESET; (void)CANx;"));
    } else if (fileName.compare(QLatin1String("n32g430_rtc.c"), Qt::CaseInsensitive) == 0) {
        src.replace(QStringLiteral("__IO uint32_t temp = 0;"),
                    QStringLiteral("__IO uint32_t temp = 0; (void)temp;"));
    } else if (fileName.compare(QLatin1String("n32g430_spi.c"), Qt::CaseInsensitive) == 0) {
        src.replace(QStringLiteral("temp_vlue = SPIx->STS;"),
                    QStringLiteral("temp_vlue = SPIx->STS; (void)temp_vlue;"));
    }
    return src;
}

} // namespace McuPack::App