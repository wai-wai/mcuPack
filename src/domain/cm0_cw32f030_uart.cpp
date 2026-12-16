// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：CM0Cw32f030 档案的串口半边。CW32 UART：CR1(TXEN/RXEN/OVER/STOP/
// PARITY/START) + CR2(SOURCE) + BRRI/BRRF + ISR(TXE) + TDR，GPIO 用 DIR/
// OPENDRAIN/SPEED/ANALOG + AFRL/AFRH 4bit 复用编号；端口与 UART 时钟均在
// SYSCTRL（AHBEN / APBEN2 / APBEN1）。BRR 16 倍采样：BRRI = 整数部分，
// BRRF = 小数×16（官方 USART_Init 同款），合起来即 (pclk/baud) 的 16 倍定点。

#include "cm0_cw32f030_profile.h"

#include "cm4_f4_pins.h"

namespace McuPack::Domain {

namespace {

void appendAfPin(QStringList &lines, const QString &portExpr, int pin, unsigned af)
{
    lines << QStringLiteral("    %1->ANALOG &= ~(0x1u << %2);").arg(portExpr).arg(pin);
    lines << QStringLiteral("    %1->DIR &= ~(0x1u << %2);").arg(portExpr).arg(pin);
    lines << QStringLiteral("    %1->OPENDRAIN &= ~(0x1u << %2);").arg(portExpr).arg(pin);
    lines << QStringLiteral("    %1->SPEED |= (0x1u << %2);").arg(portExpr).arg(pin);
    if (pin < 8) {
        lines << QStringLiteral("    %1->AFRL = (%1->AFRL & ~(0xFu << %2)) | (0x%3u << %2);")
                     .arg(portExpr).arg(pin * 4).arg(af);
    } else {
        lines << QStringLiteral("    %1->AFRH = (%1->AFRH & ~(0xFu << %2)) | (0x%3u << %2);")
                     .arg(portExpr).arg((pin - 8) * 4).arg(af);
    }
}

} // namespace

UartCode CM0Cw32f030Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const unsigned af = plan.af != 0u ? plan.af : 2u;

    QStringList &b = code.baudBody;
    const QString portExpr = QStringLiteral("CW_") + plan.port;
    const QString uartExpr = QStringLiteral("CW_") + plan.name;
    b << QStringLiteral("    CW_SYSCTRL->AHBEN |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    CW_SYSCTRL->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用推挽 AF%2（TX） */")
             .arg(Cm4F4Pins::label(plan.port, plan.txPin)).arg(af);
    appendAfPin(b, portExpr, plan.txPin, af);
    b << QStringLiteral("    /* %1 复用上拉（RX） */").arg(Cm4F4Pins::label(plan.port, plan.rxPin));
    appendAfPin(b, portExpr, plan.rxPin, af);
    b << QStringLiteral("    %1->PUR |= (0x1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(portExpr).arg(plan.rxPin);
    b << QStringLiteral("    %1->PDR &= ~(0x1u << %2);").arg(portExpr).arg(plan.rxPin);
    // CW32 只有一个 PCLK 分频 PCLKPRS（CR0 位 3..4）：PCLK = HCLK / (1 << PCLKPRS)。
    b << QStringLiteral("    /* APB 时钟 = HCLK / (1 << PCLKPRS)，运行期读 CR0 位 3..4 */");
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock >> ((CW_SYSCTRL->CR0 >> 3) & 0x3u);");
    b << QStringLiteral("    uint32_t brr = (pclk + baud / 2u) / baud;   /* 16 倍采样定点 */");
    b << QStringLiteral("    %1->BRRI = (uint16_t)(brr >> 4);").arg(uartExpr);
    b << QStringLiteral("    %1->BRRF = (uint16_t)(brr & 0xFu);").arg(uartExpr);
    b << QStringLiteral("    %1->CR1 = UARTx_CR1_TXEN_Msk | UARTx_CR1_RXEN_Msk;").arg(uartExpr);

    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->ISR & UARTx_ISR_TXE_Msk) == 0u) {").arg(uartExpr);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->TDR = (uint8_t)ptr[i];").arg(uartExpr);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain