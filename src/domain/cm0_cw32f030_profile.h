// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：武汉芯源 CW32F030（Cortex-M0+，64 MHz）档案，REG-only。
// 依据：WHXY.CW32F030_DFP 1.0.5 内的 cw32f030.h（SVDConv 生成的 union+bitfield
// 寄存器头，直接 include core_cm0plus.h 与 system_cw32f030.h）；另核对了官方
// CW32F030_StandardPeripheralLib_V2.2 的 Libraries/src 实现（rcc/gpio/uart/flash）
// 与 Examples/rcc/rcc_hsi_pll 时钟示例。DFP 不含固件库源码 → supportsSpl=false。
// 寄存器命名：SYSCTRL（CR0/CR1/HSI/PLL/AHBEN/APBEN1/APBEN2）、GPIO（DIR/
// OPENDRAIN/SPEED/PUR/PDR/AFRL/AFRH/ODR/BSRR/BRR/TOG）、UART（CR1/CR2/BRRI/
// BRRF/ISR/TDR）、FLASH（CR2: WAIT+FETCH+CACHE，写需 0x5A5A 密钥）。
// 时钟：HSI 48 MHz ÷6 = 8 MHz（HSI=0x6<<11 + 厂校 TRIM 0x12600）→ PLL ×8 = 64 MHz
// （SYSCTRL->PLL：WAITCYCLE=16384 | FREQOUT=4 | MUL=8 | FREQIN=1 | SRC=HSI；
//  与官方 RCC_PLL_Enable(RCC_PLLSOURCE_HSI, 8000000, RCC_PLL_MUL_8) 同值），
// FLASH 2 等待周期（CR2=0x5A5A0000|WAIT=1|FETCH|CACHE = 0x5A5A0019），
// SYSCLK=PLL / HCLK÷1 / PCLK÷1。
// 串口：UART1 TX=PA8/RX=PA9 AF2，UART2 TX=PA2/RX=PA3 AF2（官方 gpio.h
// PA08_AFx_UART1TXD/PA09_AFx_UART1RXD/PA02_AFx_UART2TXD/PA03_AFx_UART2RXD）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Cw32f030Profile : public ICoreProfile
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