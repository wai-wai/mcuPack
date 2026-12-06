// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第十二站：第十三份内核档案 —— Cortex-M0+ + STM32C0（REG 模板，v2.83）。
//
// STM32C0（Keil.STM32C0xx_DFP 1.0.0；2.0.0+ 移除 compile device header，同 H5/U5/F7/H7
// 须取旧版）的设备头是"壳 + 分发"结构：stm32c0xx.h 按 define（STM32C031xx 风格）
// include stm32c031xx.h，双拷/向量抽取走 v2.76 已泛化路径。与 G0/F0（同为 M0+/M0）
// 同源但差异真实，落地前先做离线真编译验证（v2.83，tools/c0_exp 三源 0 警告 +
// armv6S-M ELF 11KB）：
//   * C0 **无 PLL**：RCC 无 PLLCFGR/PLLON 等任何 PLL 位；SYSCLK 只能 HSE/HSI/LSI/LSE
//     直选（F0 是 PLLMUL、G0 是 PLLCFGR，C0 全砍掉）；
//   * HSI_VALUE = 48 MHz（F0 8M、G0 16M）；复位默认 HSI 即系统时钟；
//   * RCC_CR 新增两级分频：SYSDIV[4:2] + HSIDIV[13:11]，固定档清 0 = ÷1 → 48 MHz
//     （ST 官方 Nucleo-C0 SystemClock_Config = SYSCLK_DIV1 + FLASH_LATENCY_1 实锤）；
//   * SYSCLK 源编码 4 值：HSI=0/HSE=1(SW_0)/LSI=3/LSE=4；SWS@3 同序（G0 是 5 值编码）；
//   * CFGR 单寄存器：SW@0(3位)/HPRE@8(4位)/PPRE@12(3位)；无 G0 的 PLLCFGR；
//   * FLASH ACR：LATENCY 3 位但只有 0/1 两档（FLASH_LATENCY_1 = FLASH_ACR_LATENCY_0
//     = 1<<0），48 MHz = 1 WS + PRFTEN（G0 64 MHz 是 2 WS）；
//   * 调试外设叫 DBG（同 G0，不叫 DBGMCU）：成员 APBFZ1/APBFZ2 + CR，位宏
//     DBG_APB_FZ1_DBG_* / DBG_CR_DBG_*；
//   * 端口时钟 IOPENR（同 G0/Air001）；USART1 时钟在 APBENR2、USART2 在 APBENR1
//     （同 G0）；USART 无裸 TXE 用 USART_ISR_TXE_TXFNF（同 G0）；
//   * 引脚实盘（ST 官方 STM32C0316-DK STCubeGenerated main.c）：USART1 TX=PB6/RX=PB7
//     **AF0**（不是 G0/F0 的 PA9/PA10 AF1！）、USART2 TX=PA2/RX=PA3 AF1；
//   * M0+ 有 VTOR（__VTOR_PRESENT=1、core_cm0plus.h 有该字段）——SystemInit 写
//     SCB->VTOR = &__MCUPACK_ACTIVE_BASE（ld 锚点；F0 的 M0 无该字段不能写）。
// C0 只做 REG——pack 1.0.0 虽带 HAL 源（FW_C0 V1.0.0）但 LL/HAL 模板未扩，
// deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0C0Profile : public ICoreProfile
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
