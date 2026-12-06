// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第十三站：第十四份内核档案 —— Cortex-M0+ + STM32L0（REG 模板，v2.84）。
//
// STM32L0（Keil.STM32L0xx_DFP 2.3.0；3.0.0+ 移除 compile device header，同 H5/U5/C0/F7/H7
// 须取旧版）的设备头是"壳 + 分发"结构：stm32l0xx.h 按 define（STM32L072xx 风格）
// include stm32l072xx.h，双拷/向量抽取走 v2.76 已泛化路径。L0 与 G0/C0（同为 M0+）
// 同源但时钟与串口寄存器形态差异最大，落地前先离线真编译验证（v2.84，tools/l0_exp
// 三源 0 警告 + 1036B soft-float ELF）：
//   * 复位默认 MSI 2.097 MHz（G0/C0 复位即 HSI；SystemCoreClock 复位值 2097152）；
//   * HSI = 16 MHz（F0 8M、G0 16M、C0 48M），HSI 有 HSIDIVEN@3/HSIDIVF@4 可选 ÷4；
//   * PLL 在单 CFGR 且编码与前几站全不同：PLLSRC@16 单 bit(HSI=0/HSE=1)、
//     PLLMUL@18 **查表 index**(0=×3,1=×4,2=×6,...,8=×48)、PLLDIV@22 **写值+1=除数**
//     (写 1=PLLDIV2=÷2)；32 MHz = HSI16 ÷2 ×4，官方 SystemCoreClockUpdate 同口径；
//   * SYSCLK 源 4 值编码 MSI=0/HSI=1/HSE=2/PLL=3；SWS@2 同序；
//   * 单 CFGR：SW@0(2位)/HPRE@4(4位)/PPRE1@8(3位)/PPRE2@11(3位)——L0 是**双 APB**
//     （G0/C0 是单 PPRE@12，且位不同）；
//   * FLASH ACR：LATENCY 仅 1 bit（0=0WS/1=1WS），32 MHz 需 1WS + PRFTEN
//     （G0 是 2WS、C0 是 FLASH_LATENCY_1）；
//   * 调试外设叫 DBGMCU（不是 G0/C0 的 DBG）：成员 APB1FZ/APB2FZ、CR，位宏
//     DBGMCU_CR_DBG_* / DBGMCU_APB1_FZ_*；
//   * 端口时钟 IOPENR（同 G0/C0）；USART1 时钟在 **APB2ENR**、USART2 在 **APB1ENR**
//     （G0/C0 是 APBENR2/APBENR1！）；USART 新式 ISR/TDR/BRR 但轮询 **裸 TXE@7**
//     （G0/C0 是 TXE_TXFNF 合并位）；
//   * 引脚实盘（pack 内 HAL AF 表 L082/L072 段）：USART1=PA9/PA10 AF4、
//     USART2=PA2/PA3 AF4（G0/C0 是 AF1，F0 是 AF1）；
//   * M0+ 有 VTOR（__VTOR_PRESENT=1、core_cm0plus.h 有该字段）——SystemInit 写
//     SCB->VTOR = &__MCUPACK_ACTIVE_BASE（ld 锚点；F0 的 M0 无该字段不能写）。
// L0 只做 REG——pack 2.3.0 虽带 HAL 源但 LL/HAL 模板未扩，deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0L0Profile : public ICoreProfile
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
