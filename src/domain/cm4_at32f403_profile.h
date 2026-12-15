// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.189：AT32F403（雅特力，Cortex-M4F，200 MHz）档案。官方 DFP 2.1.6 自带
// Device/Firmware/Peripherals 的 at32f403_* 固件库（AT32 自有风格：crm_* 带
// confirm_state 参数、gpio_init 结构体、usart_init 四参）。档案本体只放身份、
// 门槛、串口与 GPIO；200 MHz 时钟树（CRM PLL = HEXT/2×50、APB1/2=100M 上限、
// AHB 三步切换）在 cm4_at32f403_clock.cpp，串口发送体在 cm4_at32f403_uart.cpp。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM4At32f403Profile : public ICoreProfile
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
