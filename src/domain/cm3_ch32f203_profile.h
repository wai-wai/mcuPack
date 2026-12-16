// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.193：CM3Ch32f203 档案 —— Cortex-M3 + 沁恒 WCH CH32F203（144 MHz，CH32F20x 系）。
//
// Keil.WCH32F2xx_DFP 1.0.3 官方包（设备头 Device/Include/ch32f20x.h，
// Device/StdPeriph_Driver 的 CH32F20x 标准外设库）。寄存器与 CH32F103 同方言：
// RCC->CTLR/CFGR0/APB2PCENR/APB1PCENR、FLASH->ACTLR、GPIO->CFGLR/CFGHR/OUTDR、
// USART->STATR/DATAR/BRR/CTLR1；SPL 函数 API 仍与 ST 同形。
// 注意：ch32f20x.h 顶部按芯片子系列选 PLL 编码宏（无显式 -D 时默认 D6，覆盖
// CH32F203*）；本档案只接入 CH32F203 子系列（D6/D8 同编码），F205/F207/F208
//（D8C 的 PLL2/EXTEN 编码、D8W 的 32 MHz 晶振）明确拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3Ch32f203Profile : public ICoreProfile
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