// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.33 家族落地第十九站：CM0 + SWM190（REG 模板，v2.174）。
//
// SWM190（Synwit.SWM32_DFP 2.0.0，仅 x9/xB 两器件，代表 SWM190xB）与已落地的
// SWM181 同属 CM0，但属于**另一代寄存器布局**（§6.6.33 勘察实锤）：
//   * 时钟：SYS->CLKSEL 的 SYS@0（1=HRC/0=CLK_DIVx）、CLK@2（0 LRC/1 PLL/
//     2 XTAL_32K/3 XTAL/4 HRC）、CLKDIVx@1；SYS->HRCCR ON@0/DBL@1；
//     官方 system_SWM190.c 默认 SYS_CLK=SYS_CLK_48MHz，PLL 非默认入口——
//     目标固定 48M、上限记 64M（pdsc Dclock），首版不碰 PLL/DIVx/XTAL；
//   * 时钟使能：SYS->CLKEN0（GPIOA-D@0..3、UART0@6、ANAC@25）+
//     SYS->CLKEN1（GPIOE@0）——SWM181 是单一 SYS->CLKEN；
//   * GPIO：SYS->CLKEN0/1 门控 + GPIOx->DIR（1bit/pin 定方向，与 SWM181 同），
//     **电平走 GPIOx->ODR**（不是 SWM181 的 DATA；另有 DATAPIN0..15 单引脚
//     原子写寄存器，首版不用）；端口基址 APB1 0x40040000、PORT 在 APB2
//     0x40000000；LED 翻转走 GPIOA->ODR ^= (1u<<pin)；
//   * UART：UART_TypeDef 在**设备头内**（SWM181 是独立 uart.h）；PA0=RX /
//     PA1=TX（func=1，与 SWM181 的 PA0=TX/PA1=RX 极性相反），引脚功能由
//     PORT_Init(PORTA, PINn, func, digit_in_en) 写 PORTx->FUNC0/1 的
//     4bit/pin（不是 SWM181 的 5bit FUNMUX 编码；由于生成器只产四源、链不到
//     CSL 库，出码时内联展开 FUNC0/1+INEN 而不调库函数）；BAUD 有 BAUD@0 + FRAC@28
//     双段（官方 UART_SetBaudrate：BAUD=((clk/baud)-1)/16、FRAC=((clk/baud)-1)%16）；
//     DATA 仍是收发同一寄存器，CTRL.TXIDLE@0 轮询；
//   * 启动向量：仅槽10 = MEM_CONFIG（0=Cache On 120K/20K，Keil ARM；2=Cache
//     Off 32K/4K，GCC/IAR 默认）——取 0 匹配 pdsc IRAM1=0x5000（20K SRAM）。
//
// 与 SWM181 一样只做 REG：Synwit 自有 CSL API 体系，SPL/LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Swm190Profile : public ICoreProfile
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
