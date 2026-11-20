// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.84 §6.4.4：CM0L0 档案的串口半边。L0 的 USART 是新式 ISR/TDR/BRR/CR1 布局
// （同 F0/F7/G0/C0），GPIO 位域同代（MODER=10 + AFR，AF4）；与 G0/C0 差异：
//   * 外设时钟寄存器是 **APB1ENR/APB2ENR**（不是 G0/C0 的 APBENR1/APBENR2）；
//   * 轮询位是**裸 TXE@7**（USART_ISR_TXE，不是 G0/C0 的 TXE_TXFNF 合并位）；
//   * **双 APB**：USART1 挂 APB2（读 CFGR PPRE2@11）、USART2 挂 APB1（读 PPRE1@8），
//     按 plan.onApb1 选分频域；L0 的 PPRE 编码与 F1 一致（0xx=÷1,100=÷2..111=÷16）。
// 端口时钟 IOPENR、AF 取自方案行（AF4）复用 cm4_f4_pins.h 位域工具。

#include "cm0_l0_profile.h"

#include "cm4_f4_pins.h"

namespace McuPack::Domain {

namespace {

// TX/RX 引脚都走复用推挽，RX 另加 PUPDR 上拉防悬空噪声。复用编号取方案行（L0 = AF4）。
void appendPinAf(QStringList &lines, const QString &portExpr, int pin, unsigned af)
{
    lines << Cm4F4Pins::moderLine(portExpr, pin, 0x2u);   // MODER=10 复用
    lines << Cm4F4Pins::afrLine(portExpr, pin, af);
}

} // namespace

UartCode CM0L0Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const unsigned af = plan.af;   // L0 USART1/2 均 AF4（官方 HAL AF 表实盘）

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
    // L0 双 APB：PCLK1 = HCLK / PPRE1（CFGR 位 8..10），PCLK2 = HCLK / PPRE2（位 11..13）。
    // PPRE 编码与 F1 一致：0xx=÷1、100=÷2、101=÷4、110=÷8、111=÷16。
    b << QStringLiteral("    /* APB 时钟 = HCLK / PPRE 分频（L0 双 APB，读 CFGR 实际位别按主频猜） */");
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    if (plan.onApb1)
        b << QStringLiteral("    const uint32_t ppre = (RCC->CFGR >> 8) & 0x7u;    /* PPRE1@8，APB1 外设 */");
    else
        b << QStringLiteral("    const uint32_t ppre = (RCC->CFGR >> 11) & 0x7u;   /* PPRE2@11，APB2 外设 */");
    b << QStringLiteral("    if (ppre >= 0x4u)");
    b << QStringLiteral("        pclk >>= (ppre - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    b << QStringLiteral("    %1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;").arg(plan.name);

    // ---- _write 的发送循环体（L0 轮询**裸 TXE@7**，写 TDR；不是 G0/C0 的 TXE_TXFNF）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->ISR & USART_ISR_TXE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->TDR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
