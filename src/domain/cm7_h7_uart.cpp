// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.76 §6.4.4：CM7H7 档案的串口半边 —— H7 的 GPIO 复用配置（MODER=10 + AFR
// AF7，与 F4/F7 同代，复用 cm4_f4_pins.h）、AHB4ENR 端口时钟（F4/F7 是 AHB1ENR）、
// APB1L/APB2 的 BRR 时钟域换算。与 F7 的两处结构差异（离线真编译实验实锤）：
//   * H7 的 USART 无 USART_ISR_TXE——FIFO 版叫 TXFE（发送轮询用 TXFE，写 TDR）；
//   * 总线分频不在 CFGR：HCLK 分频在 D1CFGR.HPRE（位 3..0，1000b=÷2 ...
//     1111b=÷512，其余=÷1），APB1 在 D2CFGR.D2PPRE1（位 6..4）、APB2 在
//     D2CFGR.D2PPRE2（位 12..10），编码与 F4 的 PPRE 同型（100=÷2 ...）。
//     BRR 基准 = rcc_pclk = SystemCoreClock ÷ HPRE ÷ PPREx，运行期读回实际位。

#include "cm7_h7_profile.h"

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

UartCode CM7H7Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->AHB4ENR |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    RCC->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用推挽 AF7（TX） */").arg(Cm4F4Pins::label(plan.port, plan.txPin));
    appendPinAf(b, plan.port, plan.txPin);
    b << QStringLiteral("    /* %1 复用上拉（RX） */").arg(Cm4F4Pins::label(plan.port, plan.rxPin));
    appendPinAf(b, plan.port, plan.rxPin);
    b << QStringLiteral("    %1->PUPDR = (%1->PUPDR & ~(0x3u << %2)) | (0x1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(plan.port)
             .arg(plan.rxPin * 2);
    if (plan.onApb1) {
        // 审核问题 7 的 H7 版：pclk1 = SystemCoreClock ÷ HPRE（D1CFGR 位 3..0）
        // ÷ D2PPRE1（D2CFGR 位 6..4），运行期读实际位（别按主频猜）。
        b << QStringLiteral("    /* APB1 时钟 = HCLK / HPRE / D2PPRE1（读 D1CFGR/D2CFGR 实际位） */");
        b << QStringLiteral("    uint32_t hclk = SystemCoreClock;");
        b << QStringLiteral("    const uint32_t hpre = (RCC->D1CFGR >> 0) & 0xFu;   /* 1000b=÷2 ... 1111b=÷512，其余=÷1 */");
        b << QStringLiteral("    if (hpre >= 0x8u)");
        b << QStringLiteral("        hclk >>= (hpre - 0x7u);");
        b << QStringLiteral("    uint32_t pclk = hclk;");
        b << QStringLiteral("    const uint32_t ppre1 = (RCC->D2CFGR >> 4) & 0x7u;   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
        b << QStringLiteral("    if (ppre1 >= 0x4u)");
        b << QStringLiteral("        pclk >>= (ppre1 - 0x3u);");
        b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    } else {
        // USART1 在 APB2：pclk2 = SystemCoreClock ÷ HPRE ÷ D2PPRE2（位 12..10）。
        b << QStringLiteral("    /* APB2 时钟 = HCLK / HPRE / D2PPRE2（读 D1CFGR/D2CFGR 实际位） */");
        b << QStringLiteral("    uint32_t hclk = SystemCoreClock;");
        b << QStringLiteral("    const uint32_t hpre = (RCC->D1CFGR >> 0) & 0xFu;   /* 1000b=÷2 ... 1111b=÷512，其余=÷1 */");
        b << QStringLiteral("    if (hpre >= 0x8u)");
        b << QStringLiteral("        hclk >>= (hpre - 0x7u);");
        b << QStringLiteral("    uint32_t pclk = hclk;");
        b << QStringLiteral("    const uint32_t ppre2 = (RCC->D2CFGR >> 10) & 0x7u;   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
        b << QStringLiteral("    if (ppre2 >= 0x4u)");
        b << QStringLiteral("        pclk >>= (ppre2 - 0x3u);");
        b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    }
    b << QStringLiteral("    %1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;").arg(plan.name);

    // ---- _write 的发送循环体（轮询 TXFE，写 TDR——H7 无 TXE，FIFO 版叫 TXFE）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->ISR & USART_ISR_TXFE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->TDR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
