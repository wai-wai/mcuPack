// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第七站：第八份内核档案 —— Cortex-M0+ + STM32G0（REG 模板，v2.78）。
//
// STM32G0（Keil.STM32G0xx_DFP 1.4.0）的设备头是"壳 + 分发"结构：stm32g0xx.h 按
// define（STM32G071xx 风格）include stm32g071xx.h，双拷/向量抽取走 v2.76 已泛化的
// 路径。与 Air001（同为 M0+）同源但也有一批真实差异，落地前先做离线真编译验证
// （v2.78，tools/g0_exp 实验工程，三源 0 警告 + 链接 armv6S-M ELF 900B）：
//   * PLL 是 RCC_PLLCFGR：M-1 编码（PLLM@4）、**N 直接值**（PLLN@8——HAL 读回
//     plln 原值不 +1，与 H7 的 N-1 相反！）、R-1 编码（PLLREN@28 + PLLR@29）；
//     VCO out 96~344 MHz、N∈[8,86]；
//   * SYSCLK 5 值编码：HSISYS=0/HSE=1/PLLRCLK=2/LSI=3/LSE=4（SWS 同序 0x00/0x08/0x10）；
//   * CFGR：HPRE 4 位 @8、PPRE 3 位 @12（REG 固定档均 DIV1）；
//   * FLASH ACR：LATENCY 3 位（64 MHz=2WS，官方 UM 达标例程实锤）+ PRFTEN；
//   * 调试外设叫 **DBG**（不叫 DBGMCU！ST 的 G0 器件头里 DBGMCU_TypeDef 不存在）：
//     成员 APBFZ1/APBFZ2，位宏 DBG_APB_FZ1_DBG_*（带下划线），CR 有 DBG_STANDBY；
//   * PWR 复位默认即 Range 1（RM0444 PWR_CR1 复位值 0x208 → VOS=01b，64 MHz 就绪）
//     ——REG 固定档不碰 PWR；HSI 16 MHz 固定、无厂校 trim 软件读取（异于 Air001
//     的 ICSCR 0x1fff0f04 读入）；
//   * 端口时钟 IOPENR（与 Air001 同代）；USART1 时钟在 **APBENR2**、USART2 在
//     **APBENR1**（G0 把 APB 使能寄存器改名 APBENR1/2）；
//   * USART 无裸 TXE：发送轮询位叫 **USART_ISR_TXE_TXFNF**（TXFIFO not empty
//     合并位），TDR 写法同 F7 新式 USART；
//   * 引脚实盘（stm32duino G0 系列 PeripheralPins.c）：USART1 TX=PA9/RX=PA10 AF1、
//     USART2 TX=PA2/RX=PA3 AF1；
//   * M0+ 有 VTOR（core_cm0plus.h 有该字段）——SystemInit 写 SCB->VTOR = FLASH_BASE
//     （与 Air001 同口径；F0 的 M0 无该字段不能写）。
// G0 只做 REG——pack 不带 HAL/LL 源（ST 的 HAL 是独立仓库），LL/HAL 由
// deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0G0Profile : public ICoreProfile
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
