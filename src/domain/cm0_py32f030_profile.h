// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.194：普冉 Puya PY32F030（Cortex-M0+，48 MHz）档案，REG-only。
// 依据：Puya.PY32F0xx_DFP 1.2.8 内的 CMSIS 设备头 py32f030x8.h（含
// system_py32f0xx.h）+ 官方 LL 驱动参考（LL_PLL_ConfigSystemClock_HSI /
// LL_PLL_ConfigSystemClock_HSE）。pack 不带外设库源码（HAL/LL 由用户另装，
// 且不在 DFP 内）→ supportsSpl=false，SPL 由模板目录明确拒绝。
// 器件头是 ST F0 同代寄存器布局：GPIO MODER/OTYPER/OSPEEDR/PUPDR/IDR/ODR/
// BSRR/AFR[2]/BRR；USART SR/DR/BRR/CR1..CR3/GTPR；RCC CR/ICSCR/CFGR/PLLCFGR/
// ECSCR/IOPENR/AHBENR/APBENR1/APBENR2/CCIPR；FLASH ACR（LATENCY 1 bit）。
// 时钟：PY32F030 的 PLL 倍频固定 ×2（PLLCFGR 只有 PLLSRC 一个位），
// HSI 可选 4/8/16/22.12/24 MHz（HSIFreqTable[8]），默认 SystemInit 设 8 MHz。
// 本档案取 HSI 24 MHz × 2 = 48 MHz（官方 LL_PLL_ConfigSystemClock_HSI 同路径），
// 不依赖外部晶振；HSI 校准低 13 位从 0x1fff0f04 厂校区读入（官方 SystemInit 同款）。
// 串口：USART1 TX=PA9/RX=PA10 AF1，USART2 TX=PA2/RX=PA3 AF4（数据手册表 4-4 端口 A
// 复用映射实盘；USART1 另有 PA2/PA3 AF1 备选，默认用 PA9/PA10）。
// 只做 REG——器件名推不出 Cube define，LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Py32f030Profile : public ICoreProfile
{
public:
    QString id() const override;
    CoreSupport evaluate(const DeviceDescriptor &dev) const override;
    QString coreHeader() const override;
    ProcessorProfile processor() const override;
    QString systemHeaderName() const override;
    QString systemHeaderSource(const QString &deviceHeader) const override;
    QString systemClockSource(const QString &deviceHeader, quint32 hseHz,
                              const QString &deviceName) const override;
    quint32 maxClockHz() const override;
    QString gpioPortRange() const override;
    QStringList gpioInitLines(const QString &portLetter, const QString &portExpr,
                              int pin, unsigned mode) const override;
    QVector<UartPlan> uartPlans() const override;
    UartCode uartCode(const UartPlan &plan) const override;
};

} // namespace McuPack::Domain