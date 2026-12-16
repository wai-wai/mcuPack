// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：普冉 Puya PY32F003（Cortex-M0+，HSI 24 MHz 固定档）档案，REG-only。
// 依据：Puya.PY32F0xx_DFP 1.2.8 内的 CMSIS 设备头 py32f003x4/x6/x7/x8.h（含
// system_py32f0xx.h）。F003 无 PLL（RCC_CR 无 PLLON，PLLCFGR 只有 PLLSRC），
// HSI 最高 24 MHz → 时钟树固定 HSI 24 MHz、FLASH 0 等待；不依赖外部晶振。pack
// 不带外设库源码 → supportsSpl=false，SPL 由模板目录明确拒绝。
// 器件头是 ST F0 同代寄存器布局：GPIO MODER/OTYPER/OSPEEDR/PUPDR/IDR/ODR/
// BSRR/AFR[2]/BRR；USART SR/DR/BRR/CR1..CR3/GTPR；RCC CR/ICSCR/CFGR/PLLCFGR/
// ECSCR/IOPENR/AHBENR/APBENR1/APBENR2/CCIPR；FLASH ACR（LATENCY 1 bit）。
// 时钟：HSI 可选 4/8/16/22.12/24 MHz（HSIFreqTable[8]），本档案取 HSI 24 MHz 档
// （HSI_FS=4，TRIM 从 0x1fff0f04 读低 13 位），不依赖外部晶振；DFP 把 F003 标成
// 48 MHz，但器件头没有 PLL 控制位，按 HSI 可用上限 24 MHz 生成。
// 串口：USART1 TX=PA9/RX=PA10 AF1（数据手册实测可用组合），USART2 TX=PA2/RX=PA3
// AF4（与 PY32F0xx 同代复用表；USART2 另有 PA0/PA1 AF9 备选）。
// 只做 REG——器件名推不出 Cube define，LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Py32f003Profile : public ICoreProfile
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