// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58：CM3Air32f103 档案的串口半边 —— F1 的 GPIO 复用配置、RCC 时钟使能、USART 的
// BRR/CR1/SR/DR 寄存器写法。原来写在 app/project_renderer.cpp 的 syscallsSource 里，
// 搬进档案后渲染器只组装 newlib 通用骨架，不再认识任何 F1 寄存器。
// 文本逐字保留：test_renderer 的 BRR 时钟域断言与 host_sim 的 -Uart 桩都按这些字符串判。

#include "cm3_air32f103_profile.h"

#include "cm3_air32f103_pins.h"

namespace McuPack::Domain {

UartCode CM3Air32f103Profile::uartCode(const UartPlan &plan) const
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
        // 审核问题 7：APB1 外设时钟不等于主频——PPRE1 在 CFGR 里运行期才定，
        // 且时钟降级（M56）写回 HSI 时仍保留 ÷2，按 SystemCoreClock 硬算差 2 倍。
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