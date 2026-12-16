// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：CM4N32g430 档案的串口半边。NSING USART：STS(TXDE)/DAT/BRCF(16bit
// USARTDIV 定点：整数高 12 位 + 小数 4 位)/CTRL1(RXEN/TXEN/UEN) + CTRL2/3；
// GPIO PMODE=10 复用 + POTYPE=0 推挽 + AFL/AFH 4bit AF5 + PUPD 上拉；
// 时钟使能分 APB2PCLKEN(USART1) / APB1PCLKEN(USART2) 与 AHBPCLKEN(IOPA)。
// PCLK 按 CFG 的 APB 分频位运行期换算（APB2 bits11..13，APB1 bits8..10）。

#include "cm4_n32g430_profile.h"

#include "cm4_f4_pins.h"

namespace McuPack::Domain {

namespace {

void appendAfPin(QStringList &lines, const QString &portExpr, int pin, unsigned af)
{
    lines << QStringLiteral("    %1->PMODE = (%1->PMODE & ~(0x3u << %2)) | (0x2u << %2);")
                 .arg(portExpr).arg(pin * 2);
    lines << QStringLiteral("    %1->POTYPE &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    if (pin < 8) {
        lines << QStringLiteral("    %1->AFL = (%1->AFL & ~(0xFu << %2)) | (0x%3u << %2);")
                     .arg(portExpr).arg(pin * 4).arg(af);
    } else {
        lines << QStringLiteral("    %1->AFH = (%1->AFH & ~(0xFu << %2)) | (0x%3u << %2);")
                     .arg(portExpr).arg((pin - 8) * 4).arg(af);
    }
}

} // namespace

UartCode CM4N32g430Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const unsigned af = plan.af != 0u ? plan.af : 5u;

    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    RCC->AHBPCLKEN |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    /* %1 复用推挽 AF%2（TX） */")
             .arg(Cm4F4Pins::label(plan.port, plan.txPin)).arg(af);
    appendAfPin(b, plan.port, plan.txPin, af);
    b << QStringLiteral("    /* %1 复用上拉（RX） */").arg(Cm4F4Pins::label(plan.port, plan.rxPin));
    appendAfPin(b, plan.port, plan.rxPin, af);
    b << QStringLiteral("    %1->PUPD = (%1->PUPD & ~(0x3u << %2)) | (0x1u << %2);   /* 上拉 */")
             .arg(plan.port).arg(plan.rxPin * 2);
    const int shift = plan.onApb1 ? 8 : 11;
    b << QStringLiteral("    /* APB 时钟按 CFG 分频位运行期读：%1 */")
             .arg(plan.onApb1 ? QStringLiteral("APB1 bits8..10") : QStringLiteral("APB2 bits11..13"));
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    b << QStringLiteral("    const uint32_t pres = (RCC->CFG >> %1) & 0x7u;").arg(shift);
    b << QStringLiteral("    if (pres >= 0x4u)");
    b << QStringLiteral("        pclk >>= (pres - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    b << QStringLiteral("    %1->BRCF = (uint16_t)((pclk + baud / 2u) / baud);").arg(plan.name);
    b << QStringLiteral("    %1->CTRL1 = (uint16_t)(USART_CTRL1_UEN | USART_CTRL1_TXEN | USART_CTRL1_RXEN);")
             .arg(plan.name);

    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->STS & USART_STS_TXDE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->DAT = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain