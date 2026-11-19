// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.75 §6.4.4：CM7F7 档案的串口半边 —— F7 的 GPIO 复用配置（MODER=10 + AFR
// AF7，与 F4 同代，复用 cm4_f4_pins.h）、AHB1ENR 端口时钟、APB1/APB2 的 BRR
// 时钟域换算。与 F4 唯一的结构差异（离线真编译实验实锤）：F7 的 USART 是新式
// 寄存器——状态在 ISR（TXE/RXNE）、收发在 TDR/RDR，F4 是老式 SR/DR。

#include "cm7_f7_profile.h"

#include "cm4_f4_pins.h"

namespace McuPack::Domain {

namespace {

// TX/RX 引脚都走复用推挽（AF7 = USART1/2/3），RX 另加 PUPDR 上拉防悬空噪声。
void appendPinAf(QStringList &lines, const QString &portExpr, int pin)
{
    lines << Cm4F4Pins::moderLine(portExpr, pin, 0x2u);   // MODER=10 复用
    lines << Cm4F4Pins::afrLine(portExpr, pin, 0x7u);     // AF7
}

} // namespace

UartCode CM7F7Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->AHB1ENR |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    RCC->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用推挽 AF7（TX） */").arg(Cm4F4Pins::label(plan.port, plan.txPin));
    appendPinAf(b, plan.port, plan.txPin);
    b << QStringLiteral("    /* %1 复用上拉（RX） */").arg(Cm4F4Pins::label(plan.port, plan.rxPin));
    appendPinAf(b, plan.port, plan.rxPin);
    b << QStringLiteral("    %1->PUPDR = (%1->PUPDR & ~(0x3u << %2)) | (0x1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(plan.port)
             .arg(plan.rxPin * 2);
    if (plan.onApb1) {
        // 审核问题 7 的 F7 版：APB1 = HCLK / PPRE1（CFGR 位 12..10），运行期读实际位。
        b << QStringLiteral("    /* APB1 时钟 = HCLK / PPRE1 分频（读 CFGR 实际位，别按主频猜） */");
        b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
        b << QStringLiteral("    const uint32_t ppre1 = (RCC->CFGR >> 10) & 0x7u;");
        b << QStringLiteral("    if (ppre1 >= 0x4u)");
        b << QStringLiteral("        pclk >>= (ppre1 - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
        b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    } else {
        b << QStringLiteral("    /* APB2 时钟 = HCLK / PPRE2 分频（读 CFGR 实际位，别按主频猜） */");
        b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
        b << QStringLiteral("    const uint32_t ppre2 = (RCC->CFGR >> 13) & 0x7u;");
        b << QStringLiteral("    if (ppre2 >= 0x4u)");
        b << QStringLiteral("        pclk >>= (ppre2 - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
        b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    }
    b << QStringLiteral("    %1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;").arg(plan.name);

    // ---- _write 的发送循环体（轮询 TXE，写 TDR——F7 新式寄存器，非 F4 的 SR/DR）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->ISR & USART_ISR_TXE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->TDR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
