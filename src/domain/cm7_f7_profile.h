// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第四站：第五份内核档案 —— Cortex-M7 + STM32F7（REG 模板，v2.75）。
//
// F7 的向量表是 v7-M 家族 16 项布局（与 M3/M4 同，v2.74 的 coreVectorLayoutFor
// 默认分支已覆盖，渲染器无需再动）；GPIO 位域与 F4 完全同代（MODER/OTYPER/AFR/
// PUPDR/AHB1ENR），复用 cm4_f4_pins.h。与 F4 的三处真实差异（离线真编译实验
// —— F7 生成形态 + F746 原生头四源 0 警告 + 链接 armv7e-m ELF —— 已实锤）：
//   * PWR 是 CR1（F4 是 CR），216 MHz 必须 VOS Scale 1 升压；
//   * FLASH ACR 只有 PRFTEN/ARTEN（无 ICEN/DCEN 位名）+ 6 等待周期；
//   * USART 是新式寄存器 ISR/TDR/RDR（F4 是老式 SR/DR）—— uartCode 必须另写。
// M7 带 DP FPU：fpv5-d16 hard（multilib thumb/v7e-m+dp/hard，本机 gcc-12.3 有）。
// F7 只做 REG——pack 虽带 Cube 拆分资产，但 cubeDeviceDefine 不在档案里给，
// LL/HAL 模板自动拒绝（与 F2/Air001 同口径，下一步可扩）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM7F7Profile : public ICoreProfile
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
