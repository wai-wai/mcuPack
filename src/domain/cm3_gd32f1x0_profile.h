// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.29 家族落地第十六站：CM3 + GD32F1x0（REG 模板，v2.170）。
//
// GD32F1x0（GigaDevice.GD32F1x0_DFP 3.7.0，25 器件全 GD32F130x/F150x）是**首个
// CM3 + GD 宏式组合**（第三份 GD 宏式档案）：设备头 gd32f1x0.h 自包含枚举+基址
//（REG32/BIT 宏），寄存器位段经 USE_STDPERIPH_DRIVER → gd32f1x0_libopt.h 链引入
// 全部外设头（libopt 与设备头同目录 Device/Include、外设头在 Peripherals/inc）。
// 与 GD32E23 站的同构差异（pack 原生头 + 官方 system_gd32f1x0.c 实锤）：
//   * **双主频系列**：GD32F130 上限 48 MHz（HXTAL 8M ×6，MUL6=编码 4）、
//     GD32F150 上限 72 MHz（×9，编码 7）——pdsc 两子族 Dclock 都乐观标 72M，
//     时钟树按器件名前缀分档（systemClockSource 第三参 deviceName）；
//   * APB1 上限 36 MHz → APB1 一律 DIV2（APB2 无上限照抄官方 DIV1）；
//   * FMC_WS 只有 WSCNT BITS(0,2)，**无 PFEN 预取位**（E23 有——照抄会编译
//     失败）；48M=1WS、72M=2WS；
//   * GPIO：CTL/PUD/OMODE 宏同 E23/F4、AF 4bit/pin 在 GPIO_AFSEL0/1；**无
//     GPIO_TG 翻转寄存器** → LED 翻转走 GPIO_OCTL 读改写（渲染器按 id 细分）；
//   * USART 与 E23 代码同款：STAT TBE@7/RBNE@5、TDATA/RDATA 分离、BAUD
//     INTDIV/FRADIV（16 过采样）、CTL0 UEN@0/TEN@3/REN@2；AF 表铁实锤
//    （GD32F130xx Datasheet Rev3.8 Table 2-9）：USART0 PA9/PA10=AF1、
//     USART1 PA2/PA3=AF2（与 E23 的 AF1/AF4 不同）；外设时钟 USART0=
//     RCU_APB2EN@14、USART1=RCU_APB1EN@17；
//   * M3 有 VTOR（core_cm3.h SCB 字段在）；核心异常向量 16 项 v7-M 布局
//    （渲染器默认分支零改动），设备头 IRQn_Type 枚举 48 项走 HeaderIrqs 路径。
// GD32F1x0 只做 REG——固件库是 GD 自有 API 体系（gd32f1x0_*.c），LL/HAL 由
// deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM3Gd32f1x0Profile : public ICoreProfile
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
