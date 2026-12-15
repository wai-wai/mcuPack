// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 domain/core / M58：第一份内核档案 —— Cortex-M3 + STM32F1。
//
// 这里集中了原来散在生成器里的全部 F1 硬编码：72 MHz 时钟树（RCC 位名）、
// system_air32f10x.h 合成头、GPIO 的 CRL/CRH、USART1/2/3 的引脚与时钟方案。
// 实现按关注点拆三个 .cpp（profile  glue / clock 时钟树 / uart 串口），
// 但对外只是 ICoreProfile 的 12 个方法（§5.4 规则 1）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3Air32f103Profile : public ICoreProfile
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