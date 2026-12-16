// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.192：CM3Ch32f103 档案的串口半边 —— 沁恒 CH32F103 的 GPIO 复用配置、
// RCC 时钟使能、USART 的 BRR/CTLR1/STATR/DATAR 寄存器写法。
// WCH 器件头寄存器名：RCC->APB2PCENR / APB1PCENR、GPIO->CFGLR / CFGHR / OUTDR、
// USART->STATR / DATAR / BRR / CTLR1；位宏：RCC_IOPxEN / RCC_USARTxEN（USART3
// 宏器件头漏定义，见 profile.cpp）/ USART_CTLR1_UE/TE/RE / USART_STATR_TXE。
// CFGLR/CFGHR 每脚 4 位（pin<8 走 CFGLR，否则 CFGHR），布局同 ST F1。

#include "cm3_ch32f103_profile.h"

namespace McuPack::Domain {

namespace {

// CH32 版 GPIO 配置行：寄存器名 CFGLR/CFGHR（不是 ST 的 CRL/CRH）。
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

UartCode CM3Ch32f103Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CTLR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->APB2PCENR |= %1;").arg(plan.portClockBit);
    // USART3 的时钟位宏在 ch32f10x.h 里漏定义（值同 RCC_APB1Periph_USART3=0x40000），
    // 寄存器代码直接写字面量，避免依赖器件头补丁。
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