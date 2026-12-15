// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：GD32F10x（Cortex-M3，108 MHz）档案。官方 DFP 2.0.3 自带
// Device/Firmware/Peripherals 的 gd32f10x_* 固件库（**旧 GD API**：
// gpio_init/usart_*，与新 GD32E23x/F1x0/F4 的 gpio_mode_set 不同），档案本体
// 只放身份/门槛/串口/GPIO；时钟树与串口发送体拆到 _clock.cpp / _uart.cpp。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3Gd32f10xProfile : public ICoreProfile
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
