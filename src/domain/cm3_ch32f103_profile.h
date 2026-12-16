// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.192：CM3Ch32f103 档案 —— Cortex-M3 + 沁恒 WCH CH32F103（72 MHz）。
//
// Keil.WCH32F1xx_DFP 1.0.2 官方包（设备头 Device/Include/ch32f10x.h，
// Device/StdPeriph_Driver/ 的 CH32F10x 标准外设库）。
// 寄存器是 WCH 自有命名（RCC->CTLR/CFGR0/APB2PCENR，GPIO->CFGLR/CFGHR/OUTDR，
// FLASH->ACTLR，USART->STATR/DATAR/CTLR1），与 ST F103 的寄存器名不同；
// SPL 函数 API 仍与 ST 同形（RCC_APB2PeriphClockCmd / GPIO_Init / USART_Init）。
// 实现按关注点拆三个 .cpp（profile glue / clock 时钟树 / uart 串口）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3Ch32f103Profile : public ICoreProfile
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