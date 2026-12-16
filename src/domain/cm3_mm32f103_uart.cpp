// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.190：CM3Mm32f103 串口半边（REG 模板的 printf/_write）。MM32F103 的 UART 是
// MindMotion 自有外设（非 ST USART）：TDR@0 / RDR@4 / CSR@8 / ISR@C / IER@10 /
// ICR@14 / GCR@18 / CCR@1C / BRR@20 / FRA@24（UM_MM32F103xx 20.5）。
//   * 波特率（UM 20.3.4）：f_baud = f_PCLK / (16 × UARTDIV)，UARTDIV = BRR + FRA/16
//     → (16×BRR + FRA) = round(f_PCLK / baud)，BRR 最小 4。
//   * GCR：UARTEN@0 / RXEN@3 / TXEN@4；CCR：CHAR[5:4]=11 为 8 位、SPB@2=0 为 1 停止位。
//   * 发送：CSR 的 TXBUF_EMPTY@3 置位后写 TDR（UM 20.5.3 / 20.3.2 配置步骤）。
// GPIO 同 ST F103：TX=复用推挽 50MHz（0xB），RX=浮空输入（0x4）；时钟在 APB2ENR。

#include "cm3_mm32f103_profile.h"

namespace McuPack::Domain {

namespace {

QString gpioNibbleLine(const QString &portExpr, int pin, unsigned value)
{
    const QString reg = pin < 8 ? QStringLiteral("CRL") : QStringLiteral("CRH");
    const int shift = (pin % 8) * 4;
    return QStringLiteral("    %1->%2 = (%1->%2 & ~(0xFu << %3)) | (0x%4u << %3);")
        .arg(portExpr, reg).arg(shift).arg(value, 1, 16, QLatin1Char('0'));
}

} // namespace

UartCode CM3Mm32f103Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCC->APB2ENR |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    RCC->%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 默认映射（无重映射）：TX=P%2%3 复用推挽 50MHz / RX=P%2%4 浮空输入 */")
             .arg(plan.name, plan.port.mid(4)).arg(plan.txPin).arg(plan.rxPin);
    b << gpioNibbleLine(plan.port, plan.txPin, 0xBu);
    b << gpioNibbleLine(plan.port, plan.rxPin, 0x4u);
    if (plan.onApb1) {
        // APB1 时钟 = HCLK / PPRE1 分频：读 CFGR 实际位，别按主频猜（时钟降级也走这条）。
        b << QStringLiteral("    /* APB1 时钟 = HCLK / PPRE1 分频（读 CFGR 实际位，别按主频猜） */");
        b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
        b << QStringLiteral("    const uint32_t ppre1 = (RCC->CFGR >> 8) & 0x7u;");
        b << QStringLiteral("    if (ppre1 >= 0x4u)");
        b << QStringLiteral("        pclk >>= (ppre1 - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    } else {
        b << QStringLiteral("    /* UART1 在 APB2：本模板 APB2 恒不分频，时钟即主频 */");
        b << QStringLiteral("    const uint32_t pclk = SystemCoreClock;");
    }
    b << QStringLiteral("    /* UARTDIV = PCLK / baud（16 倍过采样）：BRR=整数部分、FRA=4 位小数部分 */");
    b << QStringLiteral("    const uint32_t div16 = (pclk + baud / 2u) / baud;");
    b << QStringLiteral("    %1->BRR = (uint16_t)(div16 >> 4);").arg(plan.name);
    b << QStringLiteral("    %1->FRA = (uint16_t)(div16 & 0xFu);").arg(plan.name);
    b << QStringLiteral("    %1->GCR = UART_GCR_UARTEN;").arg(plan.name);
    b << QStringLiteral("    %1->CCR = UART_CCR_CHAR;   /* CHAR=11：8 位字长、1 停止位、无校验 */")
             .arg(plan.name);
    b << QStringLiteral("    %1->GCR |= UART_GCR_TXEN | UART_GCR_RXEN;").arg(plan.name);

    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->CSR & UART_CSR_TXBUF_EMPTY) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->TDR = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");
    return code;
}

} // namespace McuPack::Domain