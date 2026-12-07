// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.30 家族落地第十七站：CM0 + SWM181（REG 模板，v2.172）。
//
// SWM181（Synwit.SWM32_DFP 2.0.0，SWM181x9/xB/xC 三器件）是 SWM32 家族首站：
// 7 系列 × 3 内核中最简单的一站（M0 / 48M / 单模板 / 内部 HRC 入口），后续
// SWM190/201/211/260/320/341 各立独立站，不做单档案多分支（§5.4 纪律）。
//
// 与既有 17 份档案的关键差异（pack 原生头 + 官方 system_SWM181.c/SWM181_uart.c
// 实锤）：
//   * **时钟入口是内部 HRC**，不是 HSE：SYS->HRCCR 的 EN@0 + DBL@1（0=24M/
//     1=48M），SYS->CLKSEL 的 HFCK@1（0=HRC/1=HRC÷4）+ SYS@2（0=LFCK/
//     1=HFCK）；HSE（XTALCR）是可选源而非默认。生成代码照抄官方
//     switchToRC24/48MHz 双档，目标固定 48M（pdsc Dclock=48M），HSE 参数
//     仅注释留痕；
//   * **Flash 0x0 起**（IROM1 0x00000000 / IRAM1 0x20000000）——与 M65 的
//     VTOR 锚点链天然兼容；M0 无 VTOR，SystemInit 不写 SCB；
//   * **GPIO 结构体首字段 DATA**（不是 ST 的 ODR/BSRR，也不是 GD 宏式）：
//     SYS->CLKEN |= SYS_CLKEN_GPIOx_Msk 开端口时钟，GPIOx->DIR 的 1bit/pin
//     定方向，电平读写同一 DATA 寄存器；LED 翻转走 GPIOA->DATA ^= (1u<<pin)；
//   * **UART0 是任意引脚映射**（SWM 的 FUNMUX 架构）：FUNMUX_UART0_TXD=101
//     / RXD=100，写 PORTA->FUNMUX0 的 5bit/pin 把功能落到 PA0/PA1；
//     UART_TypeDef 的 DATA 是发送/接收**同一寄存器**（不是 F1 的共享 DR
//     也不是 GD 的 TDATA/RDATA 分离），TX 空闲轮询 CTRL.TXIDLE@0；
//     波特率 BAUD = SystemCoreClock/16/baud - 1（官方 UART_SetBaudrate
//     实锤）——与 ST/GD/HD 的除法公式全不同；
//   * **设备头是"壳 + 全家桶"**：SWM181.h 末尾 include 17 个 SWM181_*.h
//     （在 SWM181_StdPeriph_Driver），extraHeaderDirs 补拷 DeviceSupport +
//     StdPeriph_Driver 两目录；pdsc 无 define 属性——系列门槛只能靠头名/
//     器件名前缀，不能靠编译宏。
//
// SWM181 只做 REG——固件库是 Synwit 自有 CSL API 体系（SWM181_*.c），
// SPL/LL/HAL 由 deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM0Swm181Profile : public ICoreProfile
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
