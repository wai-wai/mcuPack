// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：国民技术 NSING N32G430（Cortex-M4F，128 MHz）档案，REG-only。
// 依据：NSING.N32G430_DFP 1.1.1（nsing.com.sg/public/uploads/armpacks）。
// 设备头 n32g430.h 自带 USE_STDPERIPH_DRIVER 定义，末尾无条件 include
// n32g430_conf.h（20 个外设头在 Device/Firmware/Peripherals/inc → FamilyTraits
// extraHeaderDirs 补拷）。寄存器模块是 NSING 自有命名：RCC/GPIOD/USART/FLASH
// 都叫 *_Module，字段 CTRL/CFG/CTRL1/STAT/PMODE/POD/BRCF 等，硬碰硬代码全部
// 收在本档案四件套里。DFP 的 SPL 源码在 Device/Firmware/Peripherals/src，但
// 模板不支持 NSING API → supportsSpl=false，本轮只出 REG。
// 时钟：HSI 8 MHz ÷2 ×32 = 128 MHz（PLLHSIPRE = HSI_DIV2；PLLMULFCT32；官方
// system_n32g430.c 同款 128 MHz 路径），FLASH 3 等待周期 + ICache；
// AHB÷1 / APB2÷2(64 MHz) / APB1÷4(32 MHz)。
// 串口：USART1 TX=PA9/RX=PA10 AF5（APB2 64 MHz），USART2 TX=PA2/RX=PA3 AF5
// （APB1 32 MHz）；GPIO 输出电平寄存器叫 POD（系统头给 ODR→POD 兼容别名）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM4N32g430Profile : public ICoreProfile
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