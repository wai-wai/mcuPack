// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.38 家族落地第二十一站：CM0 + SWM211（REG 模板，v2.176）。
//
// SWM211（Synwit.SWM32_DFP 2.0.0，唯一型号 SWM211x8：64K Flash / 8K SRAM）
// 与 SWM201 **共用 CSL/SWM2X1/** 一套固件库与 SWM2X1.h（由 CHIP_SWM211 宏
// include SWM211.h）——寄存器布局与 190/201 同代，但时钟树是本家族首个
// PLL 档：
//   * 时钟：官方默认 SYS_CLK_PLL = 60M——HRC **12M**（HRCCR ON@0，与 201 的
//     30/60M DBL 双档完全不同）→ PLL(INSEL=HRC, INDIV=3, FBDIV=30,
//     OUTDIV=÷8, VCO=480M) → CLKSEL CLK=1/SYS=0；描述 "up to 90MHz"
//     （FBDIV=45 档），pdsc Dclock=60M 是官方默认档；
//   * Flash 适应走 **ROM IAP**（与 201 直写 0x4004A010 完全不同）：函数指针
//     0x110004C1（Thumb），调 (param, 0x0B11FFAC)；官方 Flash_Param_at_xMHz：
//     <33M 与 <66M 同 0x89241、≥66M 0x8A241；切钟前先保守 90M（2WS）；
//   * SystemInit 官方还做：BACKUP[3]>>29==5 时写 (&SYS->HRCCR)+8 恢复 HRC
//     trim（官方未命名保留寄存器，逐句照抄）；切钟后 FMC Cache 清/开、
//     PORTB 上下拉修正、PGACR trim 取自 CHIPID[3]；
//   * SystemCoreClockUpdate 分支表与 201 不同：SYS@1=HRC 恒 12M（无 DBL
//     分档）；CLK **case1=PLL**（201 没有 case 1）/case0 LRC/case3 XTAL/
//     case4 HRC；CLKDIVx@1 → ÷8；
//   * 时钟使能：SYS->CLKEN0（GPIOA@0/GPIOB@1/GPIOM@4、UART0@6、ANAC@25）；
//     CLKEN1 只有 IOFILT/BTIMR/QEI，四源模板用不到 → 单 CLKEN0 门控；
//   * GPIO：GPIOx->ODR 电平/翻转（同 190/201）、DIR、INEN、DATAPIN0..15；
//   * UART：UART_TypeDef 在 SWM211.h 内，PA0=RX / PA1=TX 且 **func=3**
//     （190=1、201=2、211=3，三代各不同）；BAUD = ((clk/baud)−1)/16 @0、
//     FRAC = %16 @28；**无 BAUDEN 位**（同 201）；DATA 收发同一寄存器，
//     CTRL.TXIDLE@0 轮询、CTRL.EN@9；
//   * 启动向量：官方 startup_SWM211.s（arm/gcc 有，IAR 无）槽 4..10 / 12..13
//     全填 0（无 181 魔数、无 190 MEM_CONFIG）——渲染器照 201 分支补 SWM211。
//
// 与 181/190/201 一样只做 REG：Synwit 自有 CSL API 体系，SPL/LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Swm211Profile : public ICoreProfile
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
