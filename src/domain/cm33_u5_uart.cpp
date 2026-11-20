// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.81 §6.4.4：CM33U5 档案的串口半边。U5 的 USART 是新式 ISR/TDR/BRR/CR1 布局
// （与 L5/F7/G0 同代），GPIO 位域同代（MODER=10 + AFR）；差异是五处参数：
//   * 复用编号按方案行取（plan.af：USART1 PA9/PA10=AF7、USART2 PA2/PA3=AF3，
//     pack 自带官方 HAL gpio_ex.h 实盘，同 L5）；
//   * 端口时钟 **AHB2ENR1**（L5 是 AHB2ENR，无 1）；
//   * 外设时钟寄存器 USART1→APB2ENR、USART2→APB1ENR1（同 L5，非 G0 的 APBENR1/2）；
//   * **APB 分频位在 CFGR2**（PPRE1@4、PPRE2@8；L5 在单 CFGR 的 @8/@12）；
//   * 发送轮询位是**裸 TXE：USART_ISR_TXE@7**（同 L5/F7，G0 是 TXE_TXFNF 合并位）。
// TrustZone 关闭态：device header 把 USART2 别名到 USART2_NS，源码写 USART2 即走 NS。

#include "cm33_u5_profile.h"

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

UartCode CM33U5Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const unsigned af = plan.af != 0u ? plan.af : 0x3u;   // 方案行必给；兜底 AF3

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->AHB2ENR1 |= %1;").arg(plan.portClockBit);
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
    // U5 双 APB 分频：APB1 外设按 CFGR2.PPRE1（位 4..6）、APB2 按 CFGR2.PPRE2（位 8..10）
    // 换算 PCLK（L5 是单 CFGR 的位 8..10 / 12..14）。运行期读实际位，不按主频猜（160 MHz 固定档下 DIV1）。
    b << QStringLiteral("    /* APB 时钟 = HCLK / PPRE 分频（读 CFGR2 实际位，别按主频猜） */");
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    if (plan.onApb1)
        b << QStringLiteral("    const uint32_t ppre = (RCC->CFGR2 >> 4) & 0x7u;   /* PPRE1@4 */");
    else
        b << QStringLiteral("    const uint32_t ppre = (RCC->CFGR2 >> 8) & 0x7u;   /* PPRE2@8 */");
    b << QStringLiteral("    if (ppre >= 0x4u)");
    b << QStringLiteral("        pclk >>= (ppre - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    b << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;").arg(plan.name);
    b << QStringLiteral("    %1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;").arg(plan.name);

    // ---- _write 的发送循环体（轮询裸 TXE，写 TDR）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->ISR & USART_ISR_TXE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->TDR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
