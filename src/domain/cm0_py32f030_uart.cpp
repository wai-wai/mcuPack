// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.194：CM0Py32f030 档案的串口半边。PY32F030 的 USART 是经典 SR/DR/BRR/CR1
// 布局，GPIO 位域同代（MODER=10 + AFR[0]）；差异：
//   * 复用编号按方案行取（USART1 PA9/PA10=AF1、USART2 PA2/PA3=AF4，数据手册表 4-4 实盘）；
//   * 端口时钟在 IOPENR、外设时钟在 APBENR1/APBENR2；
//   * 只有一个 APB 分频 PPRE（CFGR 位 12..14），PCLK 按该位运行期读实际值。
// 结构对齐 cm0_air001_uart.cpp：test_renderer 的 BRR 时钟域断言按这些字符串判。

#include "cm0_py32f030_profile.h"

#include "cm4_f4_pins.h"

namespace McuPack::Domain {

namespace {

// TX/RX 引脚都走复用推挽，RX 另加 PUPDR 上拉防悬空噪声。复用编号取方案行。
void appendPinAf(QStringList &lines, const QString &portExpr, int pin, unsigned af)
{
    lines << Cm4F4Pins::moderLine(portExpr, pin, 0x2u);   // MODER=10 复用
    lines << Cm4F4Pins::afrLine(portExpr, pin, af);
}

} // namespace

UartCode CM0Py32f030Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const unsigned af = plan.af != 0u ? plan.af : 0x1u;   // 方案行必给；兜底 AF1

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->IOPENR |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    RCC->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用推挽 AF%2（TX） */")
             .arg(Cm4F4Pins::label(plan.port, plan.txPin)).arg(af);
    appendPinAf(b, plan.port, plan.txPin, af);
    b << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(plan.port).arg(plan.txPin);
    b << QStringLiteral("    /* %1 复用上拉（RX） */").arg(Cm4F4Pins::label(plan.port, plan.rxPin));
    appendPinAf(b, plan.port, plan.rxPin, af);
    b << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(plan.port).arg(plan.rxPin);
    b << QStringLiteral("    %1->PUPDR = (%1->PUPDR & ~(0x3u << %2)) | (0x1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(plan.port)
             .arg(plan.rxPin * 2);
    // PY32F030 只有一个 APB 分频：PCLK = HCLK / PPRE（CFGR 位 12..14），运行期读实际位。
    b << QStringLiteral("    /* APB 时钟 = HCLK / PPRE 分频（读 CFGR 实际位 12..14，别按主频猜） */");
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    b << QStringLiteral("    const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;");
    b << QStringLiteral("    if (ppre >= 0x4u)");
    b << QStringLiteral("        pclk >>= (ppre - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    b << QStringLiteral("    %1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;").arg(plan.name);

    // ---- _write 的发送循环体（轮询 TXE，写 DR）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->SR & USART_SR_TXE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->DR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain