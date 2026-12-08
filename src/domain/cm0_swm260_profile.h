// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.40 家族落地第二十一站：CM0 + SWM260（REG 模板，v2.177）——SWM32 家族
// M0 收官站（181/190/201/211/260 五站全）。
//
// SWM260（Synwit.SWM32_DFP 2.0.0，唯一型号 SWM260xB：128K Flash / 8K SRAM，
// CM0 up to 64MHz）与 190/201/211 同属 CM0，但 CSL 独立（CSL/SWM260/，设备头
// SWM260.h 自足、非 SWM2X1.h 宏分派壳）。与 201/211 的关键差异：
//   * 时钟：SYS->HRCCR ON@0/DBL@1（0=24M、1=48M）；SYS->CLKSEL SYS@0
//     （1=HRC 直连/0=CLK_DIVx）、CLK_DIVx@1（0=÷1/1=÷8，需先 SYS->CLKDIVx_ON=1
//     ——260 特有开关）、CLK@2 3bit 分支表（0 LRC/1 PLL/2 XTAL_32K/3 XTAL/
//     4 HRC）；__HSI=24M，官方默认档 SYS_CLK_48MHz 只写 HRCCR + SYS@0；
//     SystemCoreClockUpdate 在 >48M 时直写 0x4004A010 的 Flash 适应位
//     （同 201 直写风格，非 211 的 ROM IAP；默认 48M 不触发但照抄）；
//   * SystemInit 极简：只做 CLKEN0 |= ANAC + switchTo48MHz + update——
//     无 211 的 BACKUP[3] trim / PGACR / FMC Cache / PORTB 修正全套；
//   * 时钟使能：SYS->CLKEN0（GPIOA@0/GPIOB@1/GPIOC@2/GPIOD@3）+
//     CLKEN1（UART4/I2C4 等少数外设）双门控（同 190 形制，本站只用 CLKEN0）；
//   * GPIO：GPIOx->DIR 定方向，电平走 GPIOx->ODR（同 190/201/211）；
//     实例 GPIOA..GPIOD + PORTA..PORTD（201 只有 A/B/M）；
//   * UART：**引脚不在 PA0/PA1**！官方复用仅两组——PORTD PIN4=TX/PIN5=RX
//     func=1 或 PORTC PIN13=TX/PIN14=RX func=2（官方 SWM260_port.h），
//     本档案选 PORTD func=1；BAUD 14bit@0 **无 FRAC 纯整数分频**
//     （BAUD = SystemCoreClock/16/baud - 1，TXD/RXD 读位占 14/15）；
//     **BAUDEN@13 必须写 1**（同 190，异于 201/211 无此位）；
//     DATA 收发合一、CTRL.TXIDLE@0 轮询、CTRL.EN@9；
//   * 启动向量：官方 startup_SWM260.s（arm/gcc 一致）槽 4..10 / 12..13
//     全填 0——同 201/211 槽形，渲染器补 SWM260 专档照抄官方。
//
// 与 181/190/201/211 一样只做 REG：Synwit 自有 CSL API 体系，SPL/LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Swm260Profile : public ICoreProfile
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
