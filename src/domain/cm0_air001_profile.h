// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第三站：第四份内核档案 —— Cortex-M0+ + 合宙 Air001（REG 模板，v2.74）。
//
// Air001（Keil.AIR001_DFP）的设备头 air001_dev.h 是 ST CMSIS 风格的 M0+ 器件头
// （BSD 授权注明 ST 版权）：GPIO 与 F2/F4 同代（MODER/OTYPER/PUPDR/AFR），USART
// 是经典 SR/DR/BRR/CR1 布局，RCC 是 G0 风（IOPENR/APBENR1/APBENR2/CFGR SW+HPRE+PPRE）。
// 落地前先做离线真编译验证（v2.74，实验工程未入库）：
//   * "本档案生成形态 + Air001 原生头"四源编译 0 警告 + 链接 ELF（armv6s-m）通过；
//   * 参考工程 E:\work\mcuPlugin\参考\air001_cmt2119a_ok.zip（用户真机验证）证实
//     HSI 24 MHz 直供配置与厂校 TRIM 从 0x1fff0f04 读入的 SystemInit 模式；
//   * 官方 Arduino core PeripheralPins.c 证实 USART1=PA2/PA3 AF1、USART2=PA0/PA1 AF9。
// 与 F2 档案的三处差异（全部已验证）：
//   * 内核 M0+：无 FPU、multilib thumb/v6-m/nofp、core_cm0plus.h；
//   * startup 向量表 M0+ 是 16 项核心布局（无 MemManage/BusFault/UsageFault/
//     DebugMon，HardFault 与 SVC 之间 7 个保留）——由渲染器按 processor().cpu 出；
//   * 设备头重定向：pdsc 的 compile@header 是 air001xx.h，它无条件 include pack 里
//     不存在的 air001xx_hal.h（HAL 头不随 DFP 发布）——REG 的 include/向量抽取/
//     拷贝匹配统一改用真正的 CMSIS 设备头 air001_dev.h（FamilyTraits.regDeviceHeader）。
// Air001 只做 REG——器件名推不出 Cube define，LL/HAL 由 deviceSupportError 自动拒绝；
// pack 也无 SPL 源（air32f10x_* 是 AIR32F103 的库，不是 Air001 的）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Air001Profile : public ICoreProfile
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
