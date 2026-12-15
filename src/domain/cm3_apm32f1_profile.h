// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.187：CM3 档案 —— Geehy APM32F1xx（APM32F103 全系，Cortex-M3，96 MHz）。
// 与 APM32E1 同构（RCM/CFGLOW/ODATA/CTRL1_B 位段），但 PLL 位名是
// PLL1MULCFG/PLL1SRCSEL/PLL1EN（E1 是 PLLMULCFG/PLLSRCSEL/PLLEN）。
// 厂商 DFP（Geehy.APM32E1xx_DFP）的寄存器层是 STM32F103 的"克隆 + 改名"：
//   RCC→RCM（CTRL/CFG/APB2CLKEN/APB1CLKEN，位段 *_B 后缀）、
//   CRL/CRH→CFGLOW/CFGHIG、ODR→ODATA、
//   USART 的 CR1/SR/DR/BRR→CTRL1/STS/DATA/BR（无 CR1_UE 等位宏，位段式）。
// 因此不能复用 cm3-f1 档案的寄存器名，但位布局与 F1 同构（CFGLOW 每脚 4 位、
// CFG 里的 APB1PSC/APB2PSC/PLLMULCFG 编码与 CFGR 一致）。REG-only：pack 自带
// StdPeriph_Driver 但 API 是 Geehy 自有命名（RCM_EnableAPB2PeriphClock 等），
// 与 ST SPL 的调用式不兼容，SPL/LL/HAL 由 traits + cubeDeviceDefine 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3Apm32f1Profile : public ICoreProfile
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
