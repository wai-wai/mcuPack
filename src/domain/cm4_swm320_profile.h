// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.42 家族落地第二十二站：CM4 + SWM320（REG 模板，v2.178）——
// **首个 soft-float M4 档案**（pdsc Dfpu=0，现有 cm4-f4/gd32f4/hc32f460 全 hard）。
//
// SWM320（Synwit.SWM32_DFP 2.0.0，SWM320xC 256K Flash/64K RAM、SWM320xE
// 512K/128K，CM4 up to 120MHz）CSL 独立（CSL/SWM320/，设备头 SWM320.h 自足）。
// 与 M0 家族五站的关键差异：
//   * 时钟：官方默认 **SYS_CLK_PLL = 120M**——HRC 20M → PLLInit（INSEL=HRC /
//     IN_DIV=5 / FB_DIV=60 / OUT_DIV=÷8）→ PLLCR OUTEN → CLKSEL LFCK=1（PLL）/
//     SYS=0；CLKSEL 位代际全新：LFCK@0（0 LRC/1 PLL）、HFCK@1（0 HRC/1 XTAL）、
//     SYS@2（0 LFCK/1 HFCK）；CLKDIV_SYS@0（÷2），无 CLKDIVx_ON 开关；
//   * Flash 适应走 **ROM IAP 四档**（320 专属地址 0x11000681，无统一 flag）：
//     30→(0x489,0xabf41f25)、40→(0x489,0xabf42929)、80→(0x489,0xabf8524d)、
//     120→(0x48a,0xabfc7a6e)；官方 SystemInit 先保守 120 档、切钟 update 后
//     按实际频率再调（>80M=120 / >40M=80 / >30M=40 / else=30）；
//   * GPIO：**首字段 DATA 读写合一**（同 SWM181 风格，无 ODR！）+ DIR + 中断；
//     六口 GPIOA/B/C/M/N/P（CLKEN A@0/B@1/C@2/M@4/N@5/P@21，单寄存器无 CLKEN1）；
//   * PORT 复用全新机制：PORT 单例 + 每口 PORTx_SEL 2bit/pin（0 GPIO/1 模拟/
//     2 数字 MUX）+ PORTx_MUX0/1 5bit/pin（FUNMUX 通道号）；func>100 → SEL=1 +
//     MUX=func-100（FUNMUX0_UART0_RXD=100 / FUNMUX1_UART0_TXD=100，UART0
//     RXD/TXD 可映射任意引脚）——官方无固定 UART0 引脚，**约定 PA0=RX/PA1=TX
//     （MUX 通道 0）**；
//   * UART：TXIDLE@0 / EN@9 / **BAUDEN@13 必须写 1**（官方 UART_Init：CLKEN →
//     UART_Close → BAUDEN → BAUD）→ **BAUD 无 FRAC 纯整数**（SystemCoreClock/
//     16/baud - 1，同 260 公式）；DATA9b@18/PARITY@19(3bit)/STOP2b@22；
//     DATA 收发合一；UART0@11（单 CLKEN）；
//   * 启动向量：系统段标准 CM4 布局（无专档系统槽，走 cm4 默认分支），外设从
//     GPIOA0..5（每口 6 IRQ）起。
//
// 与 SWM 家族各站一样只做 REG：Synwit 自有 CSL API 体系，SPL/LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM4Swm320Profile : public ICoreProfile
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
