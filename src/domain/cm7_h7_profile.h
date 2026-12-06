// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第五站：第六份内核档案 —— Cortex-M7 + STM32H7（REG 模板，v2.76）。
//
// H7 的向量表是 v7-M 家族 16 项布局（与 M3/M4/F7 同，v2.74 的 coreVectorLayoutFor
// 默认分支已覆盖，渲染器无需再动）；GPIO 位域与 F4/F7 同代（MODER/OTYPER/AFR/
// PUPDR），复用 cm4_f4_pins.h。与 F7 的真实差异（离线真编译实验 —— H7 生成形态
// + stm32h743xx.h 四源 0 警告 + 链接 armv7E-M ELF —— 已实锤，tools/h7_exp/）：
//   * 480 MHz 必须 PWR VOS0：先 CR3 SCUEN 解锁供电配置，再写 D3CR.VOS=00b；
//     H7 的 PWR 没有时钟使能位（APB4ENR 无 PWREN，PWR 始终可访问，F7 是
//     APB1ENR.PWREN 先开时钟）；
//   * PLL 是 PLL1 家族：PLLCKSELR（DIVM1 写 M-1）+ PLL1DIVR（N-1 | (P-1)<<9
//     | (Q-1)<<16 | (R-1)<<24）+ PLLCFGR PLL1RGE 输入档 + PLL1VCOSEL=0 宽档；
//     RCC->CR 是 PLL1ON/PLL1RDY，CFGR 是 SW_PLL1/SWS_PLL1；
//   * 总线分频挪进 D1CFGR/D2CFGR/D3CFGR（CFGR 里没有 HPRE/PPRE）：
//     AHB=240（HPRE ÷2，AXI 上限）、APB1/2/3/4=120；
//   * FLASH ACR 按 ACLK 查表：240 MHz @VOS0 = LATENCY_4WS + WRHIGHFREQ_1
//     （RM0433 表 17 原文；无 PRFTEN/ARTEN 位名）；
//   * DBGMCU：WWDG1 冻结位在 APB3FZ1、IWDG1 在 APB4FZ1（F4/F7 同在 APB1FZ），
//     CR 是 DBG_STOPD1/DBG_STANDBYD1；
//   * USART 是 F7 式 ISR/TDR/RDR，但无 USART_ISR_TXE——FIFO 版叫 TXFE；
//   * USART2/3 时钟位在 APB1LENR（H7 把 APB1 拆 L/H），GPIO 端口时钟在
//     AHB4ENR（F4/F7 是 AHB1ENR）；
//   * HSI 是 64 MHz（回退基准，F7 是 16 MHz）。
// M7 带 DP FPU：fpv5-d16 hard（H743 双精度，与 F7 同 multilib）。
// H7 只做 REG——pack 带 CubeH7 资产但 cubeDeviceDefine 不在档案里给，
// LL/HAL 模板自动拒绝（与 F2/F7/Air001 同口径）。
// 注意：480 MHz 仅 rev V 硅支持，rev Y/X 上限 400——生成注释里已警告。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM7H7Profile : public ICoreProfile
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
