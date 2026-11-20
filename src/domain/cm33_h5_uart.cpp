// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.82 §6.4.4：CM33H5 档案的串口半边。H5 的 USART 是新式 ISR/TDR/BRR/CR1 布局
// （与 U5/L5/F7/G0 同代），GPIO 位域同代（MODER=10 + AFR）；差异是六处参数：
//   * 复用编号按方案行取（plan.af：USART1 PA9/PA10=AF7、USART2 PA2/PA3=AF7，
//     pack 自带官方 HAL gpio_ex.h 实盘，U5 的 USART2 是 AF3）；
//   * 端口时钟 **AHB2ENR**（U5 是 AHB2ENR1）；
//   * 外设时钟寄存器 USART1→APB2ENR、USART2→**APB1LENR**（U5 是 APB1ENR1，
//     H7 家族式 APB1L 命名）；
//   * APB 分频位在 CFGR2（PPRE1@4、PPRE2@8；同 U5，H5 另有 PPRE3@12 但本档案
//     两个串口都在 APB1/2 用不到）；
//   * 发送轮询位是**裸 TXE：USART_ISR_TXE@7**（同 U5/L5/F7）；
//   * USART 时钟源默认 PCLK（CCIPR1.USARTxSEL 复位 0），无需显式选 PLL2Q/3Q。
// TrustZone 关闭态：device header 把 USART2 别名到 USART2_NS，源码写 USART2 即走 NS。

#include "cm33_h5_profile.h"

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

UartCode CM33H5Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const unsigned af = plan.af != 0u ? plan.af : 0x7u;   // 方案行必给；兜底 AF7（H5 通用映射）

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BRR + CR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->AHB2ENR |= %1;").arg(plan.portClockBit);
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
    // H5 双 APB 分频：APB1 外设按 CFGR2.PPRE1（位 4..6）、APB2 按 CFGR2.PPRE2（位 8..10）
    // 换算 PCLK（同 U5；H5 另有 PPRE3@12 供 APB3，本档案两串口用不到）。
    // 运行期读实际位，不按主频猜（250 MHz 固定档下 DIV1）。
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
