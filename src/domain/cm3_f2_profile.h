// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第二站：第三份内核档案 —— Cortex-M3 + STM32F2（REG 模板，v2.73）。
//
// F2 与 F4 的寄存器位域同代（GPIO MODER/OTYPER/AFR/PUPDR、时钟 PLLCFGR 的
// M/N/P、FLASH ACR 的 ICEN/DCEN/PRFTEN），已由"F4 生成代码 + F2 原生头"真编译
// 验证：唯一差异是 F4 168 MHz 需要的 PWR 电压量程（PWR_CR_VOS），F2 120 MHz
// 固定档不需要。因此 GPIO/UART 位域工具直接复用 cm4_f4_pins.h；本档案差异
// 全部是参数：内核 M3 无 FPU、120 MHz 时钟树（N=240 / 3WS / APB1÷2 ÷APB2÷1）。
// F2 只做 REG——pack 无 Cube 拆分资产，LL/HAL 的 cubeDeviceDefine 为空自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3F2Profile : public ICoreProfile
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
