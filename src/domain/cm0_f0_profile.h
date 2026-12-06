// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第六站：第七份内核档案 —— Cortex-M0 + STM32F0（REG 模板，v2.77）。
//
// STM32F0（Keil.STM32F0xx_DFP 2.1.1）的设备头是"壳 + 分发"结构：stm32f0xx.h 按
// define（STM32F030x8 风格，同 F1 时代）include stm32f030x8.h，双拷/向量抽取走
// v2.76 已泛化的路径。GPIO 与 F2/F4 同代（MODER/OTYPER/PUPDR/AFR），USART 是
// 新式 ISR/TDR/BRR/CR1 布局（与 F7 同代，不是 Air001/F1 的经典 SR/DR），RCC：
//   * 端口时钟 AHBENR（GPIO 挂 AHB2 总线但寄存器名是 AHBENR，非 Air001 的 IOPENR）；
//   * 外设时钟 USART1→APB2ENR、USART2→APB1ENR（经典 STM32 分工）；
//   * 时钟树老结构：CFGR 一把梭（PLLSRC/PLLMUL/HPRE/PPRE 全在 CFGR，单组 PPRE@8），
//     HSI 8 MHz ÷2 ×12 = 48 MHz（F0 全系上限 48 MHz）。
// 落地前先做离线真编译验证（v2.77，tools/f0_exp 实验工程）：
//   * "本档案生成形态 + F030x8 原生头"三源（system_clock/main/startup.c C 形态）
//     编译 0 警告 + 链接 ELF（armv6S-M）通过；
//   * 官方 Arduino core PeripheralPins.c（F030R8T variant）证实
//     USART1=PA9/PA10 AF1、USART2=PA2/PA3 AF1；
//   * Cortex-M0 没有 VTOR（core_cm0.h 无该字段；Air001 是 M0+ 且 air001_dev.h
//     定义 __VTOR_PRESENT=1 才能写）——SystemInit 不写 VTOR，单镜像向量表本来
//     就在 FLASH 基址天然正确；分区 App 场景 M0 靠 boot 拷贝向量到 RAM，REG
//     模板不生成该逻辑（与 M65 的差异如实留痕）；
//   * DBGMCU 冻结寄存器：结构体成员 APB1FZ（无下划线），位宏 APB1_FZ_DBG_*
//     （带下划线）——与 F4 的 DBGMCU_APB1FZ 位宏、Air001 的 APBFZ1 都不同名。
// F0 只做 REG——pack 不带 HAL/SPL 源（ST 的 StdPeriph 是独立 zip），LL/HAL 由
// deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0F0Profile : public ICoreProfile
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
