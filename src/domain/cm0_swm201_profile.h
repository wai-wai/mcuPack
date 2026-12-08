// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.36 家族落地第二十站：CM0 + SWM201（REG 模板，v2.175）。
//
// SWM201（Synwit.SWM32_DFP 2.0.0，SWM201x6：32K Flash / 8K SRAM）与 SWM190
// 同属 CM0，且**共用 CSL/SWM2X1/ 一套固件库与 SWM2X1.h**（由 CHIP_SWM201
// 宏 include SWM201.h）——寄存器布局与 190 同代，但时钟树不同：
//   * 时钟：SYS->HRCCR ON@0/DBL@1（0=30M、1=60M）；SYS->CLKSEL SYS@0
//     （1=HRC/0=CLK_DIVx）、CLK@2（0 LRC/2 LSE/3 HSE/4 HRC）、CLKDIVx@1；
//     __HSI=30M，官方 switchTo30/60MHz 只写 HRCCR + SYS@0；
//     SystemCoreClockUpdate 在 >48M 时写 0x4004A010 的 Flash 适应位
//     （官方实锤，60M 档必需）；pdsc Dclock=60M 即上限，首版不碰 DIVx/XTAL；
//   * 时钟使能：SYS->CLKEN0（GPIOA@0/GPIOB@1/GPIOM@4、UART0@6、ANAC@25）。
//     与 190 的双 CLKEN0/1 不同，SWM201 只有 CLKEN0；
//   * GPIO：GPIOx->DIR 定方向，电平走 **GPIOx->ODR**（同 190，非 181 的 DATA）；
//     另有 DATAPIN0..15 单引脚原子写（首版不用）；
//   * UART：UART_TypeDef 在 SWM201.h 内，PA0=RX / PA1=TX 且 func=2
//     （190 是 func=1；官方 SWM201_port.h PORTA_PIN0_UART0_RX=2 /
//     PORTA_PIN1_UART0_TX=2），FUNC0/1 4bit/pin + INEN 内联展开；
//     BAUD = ((clk/baud)−1)/16 @0、FRAC = %16 @28；**无 BAUDEN 位**
//     （190 有 BAUDEN@13，SWM201 头里没有，不能照抄）；DATA 收发同一寄存器，
//     CTRL.TXIDLE@0 轮询、CTRL.EN@9；
//   * 启动向量：官方 startup_SWM201.s 槽 4..10 / 12..13 全填 0（无 181 魔数、
//     无 190 MEM_CONFIG）——生成器补 SWM201 专档把这些保留槽置 0，照抄官方。
//
// 与 181/190 一样只做 REG：Synwit 自有 CSL API 体系，SPL/LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Swm201Profile : public ICoreProfile
{
public:
    QString id() const override;
    CoreSupport evaluate(const DeviceDescriptor &dev) const override;
    QString coreHeader() const override;
    ProcessorProfile processor() const override;
    QString systemHeaderName() const override;
    QString systemHeaderSource(const QString &deviceHeader) const override;
    QString systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const override;
    quint32 maxClockHz() const override;
    QString gpioPortRange() const override;
    QStringList gpioInitLines(const QString &portLetter, const QString &portExpr,
                              int pin, unsigned mode) const override;
    QVector<UartPlan> uartPlans() const override;
    UartCode uartCode(const UartPlan &plan) const override;
};

} // namespace McuPack::Domain
