// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：GD32F30x（Cortex-M4F，120 MHz）档案。官方 DFP 2.2.1 自带
// Device/Firmware/Peripherals 的 gd32f30x_* 固件库（旧 GD API：gpio_init /
// usart_*；与新 GD32E23x/F1x0/F4 的 gpio_mode_set 不同）。档案本体只放身份、
// 门槛、串口与 GPIO；120 MHz 时钟树（PMU 高压/高驱动 + PLL1 路径仅 CL）在
// cm4_gd32f30x_clock.cpp，串口发送体在 cm4_gd32f30x_uart.cpp。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM4Gd32f30xProfile : public ICoreProfile
{
public:
    QString id() const override;
    CoreSupport evaluate(const DeviceDescriptor &dev) const override;
    QString coreHeader() const override;
    ProcessorProfile processor() const override;
    QString systemHeaderName() const override;
    QString systemHeaderSource(const QString &deviceHeader) const override;
    QString systemClockSource(const QString &deviceHeader, quint32 hseHz,
                              const QString &deviceName) const override;
    quint32 maxClockHz() const override;
    QString gpioPortRange() const override;
    QStringList gpioInitLines(const QString &portLetter, const QString &portExpr,
                              int pin, unsigned mode) const override;
    QVector<UartPlan> uartPlans() const override;
    UartCode uartCode(const UartPlan &plan) const override;
};

} // namespace McuPack::Domain
