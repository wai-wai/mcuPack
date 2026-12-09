// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.45 家族落地第二十四站：CM33 + SWM341（REG 模板，v2.179）——
// **SWM32 家族首个带 FPU 的站**（pdsc Ddsp=DSP / Dfpu=SP_FPU），走现有
// cm33-l5/u5/h5 的 fpv5-sp-d16 / hard / thumb/v8-m.main+fp/hard 体系。
//
// SWM341（Synwit.SWM32_DFP 2.0.0，唯一型号 SWM341xE，512K Flash@0x0 /
// 64K RAM，CM33 up to 140MHz，pdsc Dclock=120M）CSL 独立（CSL/SWM341/，
// 设备头 SWM341.h 自足）。寄存器是**混合代际**：
//   * 时钟：官方默认 SYS_CLK_PLL（官方 PLL 源是 XTAL 12M ÷3×60÷8=120M），
//     本档改用**内部 HRC 20M → IN_DIV=5 / FB_DIV=60 / OUT_DIV=÷8 = 120M**
//     （PLL 公式与 320 完全相同，见下理由）；CLKSEL SYS@0 / CLK_DIVx@1 /
//     CLK[2:4]（0 LRC/1 PLL/2 XTAL32K/3 XTAL/4 HRC），CLKDIVx_ON@?；
//   * Flash 适应走 **ROM IAP 三参数五档**（341 专属函数指针 0x11000431，
//     cfg0/cfg1/flag=0x0B11FFAC）——30/40/80/120/150 各一对参数，不同于
//     320 的四档双参数（0x11000681）与 211 的双参数（0x110004C1）；
//   * GPIO **有 ODR**（同 190/201/211/260，非 320 的 DATA），DIR 方向
//     1bit/pin；七口 A/B/C/D/E/M/N（CLKEN0 A@0/B@1/C@2/D@3/M@4/N@5，
//     GPIOE 在 CLKEN1@0，双门控同 190）；
//   * PORT 复用回**固定复用 4bit/pin**（FUNC0/1 + INEN，同 M0 家族，
//     非 320 的 FUNMUX 通用映射）；UART0 官方 PA12=RX / PA13=TX func=1
//     （均 ≥ PIN8 → FUNC1 寄存器 4bit 段）；
//   * UART：TXIDLE@0 / EN@9 / BAUD+FRAC@28(4bit)（`((clk/baud)-1)/16`
//     与 `%16`，官方 UART_Init 实锤），**无 BAUDEN 位**（同 201/211，
//     异于 190/260/320）；DATA 收发合一；无 FIFO 阈值/超时寄存器依赖；
//   * 启动向量：标准 CM33 布局（系统段 16 槽标准，槽 7/8/9/10/13 保留 0），
//     无 SWM 魔数专档——走 cm33 默认分支即可。
//
// 与 SWM 家族各站一样只做 REG：Synwit 自有 CSL API 体系，SPL/LL/HAL 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM33Swm341Profile : public ICoreProfile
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
