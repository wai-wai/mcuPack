// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.78 §6.4.4：CM0G0 档案的串口半边。G0 的 USART 是新式 ISR/TDR/BRR/CR1 布局
// （与 F0/F7 同代），GPIO 位域同代（MODER=10 + AFR）；差异是三处参数：
//   * 复用编号按方案行取（plan.af：USART1 PA9/PA10=AF1、USART2 PA2/PA3=AF1，
//     官方 Arduino core PeripheralPins.c G0 系列 variants 实盘）；
//   * 端口时钟在 IOPENR（Air001 同款）；外设时钟寄存器是 G0 特有命名——
//     USART1 在 APBENR2、USART2 在 APBENR1（不是 F0 的 APB2ENR/APB1ENR）；
//   * G0 只有一个 APB 分频 PPRE（CFGR 位 12..14——与 F0 的位 8..10 位置不同，
//     同 Air001 的 PPRE@12），两个方案的 PCLK 都按位 12 读，onApb1 语义合并。
// 发送轮询位名是 **USART_ISR_TXE_TXFNF**（G0 无裸 TXE 位宏，TXFIFO not empty
// 合并位）；TDR 写法与 F7 同构。

#include "cm0_g0_profile.h"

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

UartCode CM0G0Profile::uartCode(const UartPlan &plan) const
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
    b << QStringLiteral("    /* %1 复用上拉 AF%2（RX） */")
             .arg(Cm4F4Pins::label(plan.port, plan.rxPin)).arg(af);
    appendPinAf(b, plan.port, plan.rxPin, af);
    b << QStringLiteral("    %1->PUPDR = (%1->PUPDR & ~(0x3u << %2)) | (0x1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(plan.port)
             .arg(plan.rxPin * 2);
    // G0 只有一个 APB 分频：PCLK = HCLK / PPRE（CFGR 位 12..14，不是 F0 的位 8..10），
    // 运行期读实际位。（Air001 的 PPRE 也在位 12..14——两代 CFGR 布局在这里同位。）
    b << QStringLiteral("    /* APB 时钟 = HCLK / PPRE 分频（读 CFGR 实际位 12..14，别按主频猜） */");
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    b << QStringLiteral("    const uint32_t ppre = (RCC->CFGR >> 12) & 0x7u;");
    b << QStringLiteral("    if (ppre >= 0x4u)");
    b << QStringLiteral("        pclk >>= (ppre - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    b << QStringLiteral("    %1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;").arg(plan.name);

    // ---- _write 的发送循环体（轮询 TXE_TXFNF，写 TDR——G0 无裸 TXE 位宏）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->ISR & USART_ISR_TXE_TXFNF) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->TDR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
