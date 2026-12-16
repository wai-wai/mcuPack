// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.190：MM32F103x8xB（MindMotion，Cortex-M3，96 MHz）档案。官方 DFP 1.4.8
// 只带 CMSIS 设备头（HAL_device.h → MM32F103x8xB.h）与 system 源，**不含
// 标准外设库源码**（supportsSpl=false，REG-only）。GPIO 是 ST F103 风格
//（CRL/CRH 每脚 4 位），但时钟 PLL 是 MM32 自有 PLLDN/PLLDM 字段、串口是
// MM32 自有 UART_TDR/CSR/BRR/FRA 结构。时钟树与串口发送体拆到 _clock.cpp /
// _uart.cpp（同 cm3-gd32f10x 拆法）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3Mm32f103Profile : public ICoreProfile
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