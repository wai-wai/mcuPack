// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.191：CM3Hk32f103a 档案的串口半边 —— 与 ST F103 同构的 GPIO 复用配置、
// RCC 时钟使能、USART 的 BRR/CR1/SR/DR 寄存器写法（航顺器件头同名宏：
// USART_SR_TXE / USART_CR1_UE / RCC_APB2ENR_IOPxEN / RCC_APB2ENR_USART1EN）。
// 引脚工具复用 cm3_f1_pins.h（CRL/CRH 每脚 4 位布局与 F1 完全相同）。

#include "cm3_hk32f103a_profile.h"

#include "cm3_f1_pins.h"

namespace McuPack::Domain {

UartCode CM3Hk32f103aProfile::uartCode(const UartPlan &plan) const
{
    UartCode code;

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->APB2ENR |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    RCC->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用推挽 50MHz（TX） */").arg(Cm3F1Pins::label(plan.port, plan.txPin));
    b << Cm3F1Pins::configLine(plan.port, plan.txPin, 0xBu);
    b << QStringLiteral("    /* %1 上拉输入（RX） */").arg(Cm3F1Pins::label(plan.port, plan.rxPin));
    b << Cm3F1Pins::configLine(plan.port, plan.rxPin, 0x4u);
    b << QStringLiteral("    %1->ODR |= (1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(plan.port)
             .arg(plan.rxPin);
    if (plan.onApb1) {
        b << QStringLiteral("    /* APB1 时钟 = HCLK / PPRE1 分频（读 CFGR 实际位，别按主频猜） */");
        b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
        b << QStringLiteral("    const uint32_t ppre1 = (RCC->CFGR >> 8) & 0x7u;");
        b << QStringLiteral("    if (ppre1 >= 0x4u)");
        b << QStringLiteral("        pclk >>= (ppre1 - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
        b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    } else {
        b << QStringLiteral("    /* USART1 在 APB2：本模板 APB2 恒不分频，时钟即主频 */");
        b << QStringLiteral("    %1->BRR = (SystemCoreClock + baud / 2u) / baud;").arg(plan.name);
    }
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