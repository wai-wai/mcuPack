// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：普冉 Puya PY32F040（Cortex-M0+，48 MHz）档案，REG-only。
// 依据：Puya.PY32F0xx_DFP 1.2.8 内的 CMSIS 设备头 py32f040x6/x8/x9/xB（含 C/E/EP 封装变体）与 system_py32f0xx.h。
// pack 不带外设库源码（HAL/LL 由用户另装，且不在 DFP 内）→ supportsSpl=false。
// 器件头是 ST F0 同代寄存器布局：GPIO MODER/OTYPER/OSPEEDR/PUPDR/IDR/ODR/
// BSRR/AFR[2]/BRR；USART SR/DR/BRR/CR1..CR3/GTPR；RCC CR/ICSCR/CFGR/PLLCFGR/
// ECSCR/IOPENR/AHBENR/APBENR1/APBENR2/CCIPR；FLASH ACR（LATENCY 1 bit）。
// 时钟：F040 的 PLLCFGR 有 PLLSRC(0..1) + PLLMUL(2..3)，pllMulValue[4]={2,3,2,2}，
// 取 HSI 24 MHz（HSI_FS=4，TRIM 为 0x1fff3208 低 16 位 + 0x1fff3348 高 16 位，官方
// system_py32f040.c 同款）→ PLLSRC_HSI + PLLMUL=0(×2) = 48 MHz；FLASH 1 等待；
// 不依赖外部晶振。
// 串口：USART1 TX=PA9/RX=PA10 AF1，USART2 TX=PA2/RX=PA3 AF4（与 PY32F030 同代复用表）。
// 只做 REG——器件名推不出 Cube define，LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Py32f040Profile : public ICoreProfile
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