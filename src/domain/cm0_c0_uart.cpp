// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.83 §6.4.4：CM0C0 档案的串口半边。C0 的 USART 是新式 ISR/TDR/BRR/CR1 布局
// （同 F0/F7/G0），GPIO 位域同代（MODER=10 + AFR）；与 G0 差异：USART1 在
// PB6/PB7 走 **AF0**（不是 G0 的 PA9/PA10 AF1），故 plan.af 直接取方案行值，
// 不能用 G0 的 "af!=0?af:1" 兜底（会把合法 AF0 误改成 AF1）。
// 端口时钟 IOPENR、外设时钟 APBENR1/2、APB 分频读 CFGR PPRE@12、轮询 TXE_TXFNF
// 均同 G0。

#include "cm0_c0_profile.h"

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

UartCode CM0C0Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    // AF0 是 C0 USART1 的合法复用号——直接取方案行值，不做 "!=0" 兜底（G0 才那样写）。
    const unsigned af = plan.af;

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->IOPENR |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    RCC->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用推挽 AF%2（TX） */")
             .arg(Cm4F4Pins::label(plan.port, plan.txPin)).arg(af);
    appendPinAf(b, plan.port, plan.txPin, af);
    b << QStringLiteral("    /* %1 复用上拉 AF%2（RX） */")
             .arg(Cm4F4Pins::label(plan.port, plan.rxPin)).arg(af);
    appendPinAf(b, plan.port, plan.rxPin, af);
    b << QStringLiteral("    %1->PUPDR = (%1->PUPDR & ~(0x3u << %2)) | (0x1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(plan.port)
             .arg(plan.rxPin * 2);
    // C0 只有一个 APB 分频：PCLK = HCLK / PPRE（CFGR 位 12..14），运行期读实际位。
    b << QStringLiteral("    /* APB 时钟 = HCLK / PPRE 分频（读 CFGR 实际位 12..14，别按主频猜） */");
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    b << QStringLiteral("    const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;");
    b << QStringLiteral("    if (ppre >= 0x4u)");
    b << QStringLiteral("        pclk >>= (ppre - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    b << QStringLiteral("    %1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;").arg(plan.name);

    // ---- _write 的发送循环体（轮询 TXE_TXFNF，写 TDR——C0 无裸 TXE 位宏）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->ISR & USART_ISR_TXE_TXFNF) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->TDR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
