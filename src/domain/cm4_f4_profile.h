// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 domain/core / M58：第二份内核档案 —— Cortex-M4F + STM32F4。
//
// 与 CM3F1 同构：身份、系列门槛、内核参数、GPIO、串口方案表在本文件，
// 时钟树整文件在 cm4_f4_clock.cpp，串口硬件代码块在 cm4_f4_uart.cpp。
// F4 与 F1 的差别全部落在档案里：168 MHz PLL（M/N/P/Q 四分频）、GPIO 时钟
// 在 AHB1ENR、MODER 2 位模式 + AFR 复用编号、APB1=42/APB2=84 的 BRR 时钟域。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM4F4Profile : public ICoreProfile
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
