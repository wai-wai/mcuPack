// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.193：CM3Ch32f203 档案的串口半边 —— 沁恒 CH32F203 的 GPIO 复用配置、
// RCC 时钟使能与 USART（STATR/DATAR/BRR/CTLR1）寄存器写法，与 CH32F103 同方言。
// USART3 的 RCC_USART3EN 宏在 ch32f20x.h 也漏定义（ch32f20x_rcc.h 的
// RCC_APB1Periph_USART3 = 0x00040000），寄存器代码直接写字面量。

#include "cm3_ch32f203_profile.h"

namespace McuPack::Domain {

namespace {

QString configLine(const QString &portExpr, int pin, unsigned mode)
{
    const bool low = pin < 8;
    const int shift = (low ? pin : pin - 8) * 4;
    const QString cfg = low ? QStringLiteral("CFGLR") : QStringLiteral("CFGHR");
    const QString hex = QString::number(mode, 16).toUpper();
    return QStringLiteral("    %1->%2 = (%1->%2 & ~(0xFu << %3)) | (0x%4 << %3);")
        .arg(portExpr, cfg)
        .arg(shift)
        .arg(hex);
}

QString pinLabel(const QString &port, int pin)
{
    QString letter = port;
    if (letter.startsWith(QLatin1String("GPIO")))
        letter.remove(0, 4);
    return QStringLiteral("P%1%2").arg(letter).arg(pin);
}

} // namespace

UartCode CM3Ch32f203Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CTLR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->APB2PCENR |= %1;").arg(plan.portClockBit);
    const bool usart3MissingMacro = plan.clockBit == QLatin1String("RCC_USART3EN");
    if (usart3MissingMacro) {
        b << QStringLiteral("    RCC->%1 |= 0x00040000u;   /* RCC_USART3EN（器件头漏定义，位值同 RCC_APB1Periph_USART3） */")
                 .arg(plan.clockReg);
    } else {
        b << QStringLiteral("    RCC->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    }
    b << QStringLiteral("    /* %1 复用推挽 50MHz（TX） */").arg(pinLabel(plan.port, plan.txPin));
    b << configLine(plan.port, plan.txPin, 0xBu);
    b << QStringLiteral("    /* %1 上拉输入（RX）：CNF=10 MODE=00 + 输出寄存器置 1 选上拉 */")
             .arg(pinLabel(plan.port, plan.rxPin));
    b << configLine(plan.port, plan.rxPin, 0x8u);
    b << QStringLiteral("    %1->OUTDR |= (1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(plan.port)
             .arg(plan.rxPin);
    if (plan.onApb1) {
        b << QStringLiteral("    /* APB1 时钟 = HCLK / PPRE1 分频（读 CFGR0 实际位，别按主频猜） */");
        b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
        b << QStringLiteral("    const uint32_t ppre1 = (RCC->CFGR0 >> 8) & 0x7u;");
        b << QStringLiteral("    if (ppre1 >= 0x4u)");
        b << QStringLiteral("        pclk >>= (ppre1 - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
        b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    } else {
        b << QStringLiteral("    /* USART1 在 APB2：本模板 APB2 恒不分频，时钟即主频 */");
        b << QStringLiteral("    %1->BRR = (SystemCoreClock + baud / 2u) / baud;").arg(plan.name);
    }
    b << QStringLiteral("    %1->CTLR1 = USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE;").arg(plan.name);

    // ---- _write 的发送循环体（轮询 TXE，写 DATAR）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->STATR & USART_STATR_TXE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->DATAR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain