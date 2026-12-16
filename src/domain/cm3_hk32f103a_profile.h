// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.191：CM3Hk32f103a 档案 —— Cortex-M3 + 航顺 HK32F103xxxxA（96 MHz）。
//
// HKMicroChip.HK32F103xxxxA_DFP 1.0.1 + 官方 Libraries 合并 pack（设备头
// Device/Include/hk32f103xxxxa.h，标准外设库 Device/StdPeriph_Driver/）。
// 寄存器与 ST F103 同构（RCC_CFGR / FLASH->ACR / GPIO CRL/CRH / USART SR/DR/BRR），
// 但器件头是 bit-mask 宏（RCC_CFGR_PLLMULL_Pos/_Mask）而非 ST 的枚举常量，
// 所以时钟树按官方 system_hk32f103xxxxa.c 的位值写字面常量。
// 实现按关注点拆三个 .cpp（profile glue / clock 时钟树 / uart 串口）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3Hk32f103aProfile : public ICoreProfile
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