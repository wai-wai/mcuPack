// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.85 §6.4.4：CM4Gd32f4 档案的串口半边。**第二份 GD 宏式寄存器代码块**
// （第一份 GD32E23x/v2.79）；GPIO 行不能复用 cm4_f4_pins.h（那是 ST 的结构体式）。
// 与 E23x 同 API 体系但四处关键差异（全部经 tools/gd32f4_exp 原生头实锤）：
//   * 端口时钟 RCU_AHB1EN（位宏 PAEN@0..PIEN@8，E23x 是 RCU_AHBEN）；
//   * APB 分频位域 APB2PSC@13..15 / APB1PSC@10..12（E23x 是 @11/@8，位宽同为 3bit）；
//   * 状态寄存器 USART_STAT0（TBE@7，E23x 叫 USART_STAT）；
//   * 数据口是共享 USART_DATA（同 STM32F4/F1 经典 DR，非 E23x 的 TDATA/RDATA 分离）；
//   * 复用编号 AF7（USART0 PA9/PA10、USART1 PA2/PA3，GD32F407 与 STM32F407 兼容）。
// GPIO 模式仍是 GD 宏式：GPIO_CTL 2bit/pin（AF=2）、GPIO_PUD 2bit/pin、
// GPIO_AFSEL0/1 4bit/pin（pin<8→AFSEL0，pin>=8→AFSEL1 移位 4*(pin-8)）。
// 波特率 16 过采样 USART_BAUD(x) = (uclk + baud/2) / baud；CR1 位名 UEN/TEN/REN。

#include "cm4_gd32f4_profile.h"

namespace McuPack::Domain {

namespace {

// 引脚标签（注释用）：GPIOA→PA9 风格
QString pinLabel(const QString &port, int pin)
{
    return QStringLiteral("%1P%2").arg(port.mid(4)).arg(pin);
}

} // namespace

UartCode CM4Gd32f4Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const unsigned af = plan.af != 0u ? plan.af : 0x7u;   // 方案行必给；兜底 AF7

    // GPIO 位域偏移：CTL/PUD 是 2bit/pin（pin*2）；AFSEL 分半（pin<8 在 AFSEL0
    // 移位 4*pin，pin>=8 在 AFSEL1 移位 4*(pin-8)）。
    const auto ctlShift = [](int pin) { return pin * 2; };
    const auto afselReg = [port = plan.port](int pin) {
        return pin < 8 ? QStringLiteral("GPIO_AFSEL0(%1)").arg(port)
                       : QStringLiteral("GPIO_AFSEL1(%1)").arg(port);
    };
    const auto afselShift = [](int pin) { return (pin % 8) * 4; };

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BAUD + CTL0）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCU_AHB1EN |= %1;").arg(plan.portClockBit);
    b << QStringLiteral("    RCU_%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用 AF%2（TX） */")
             .arg(pinLabel(plan.port, plan.txPin)).arg(af);
    b << QStringLiteral("    GPIO_CTL(%1) = (GPIO_CTL(%1) & ~(0x3u << %2)) | (0x2u << %2);")
             .arg(plan.port).arg(ctlShift(plan.txPin));
    b << QStringLiteral("    %1 = (%1 & ~(0xFu << %2)) | (0x%3u << %2);")
             .arg(afselReg(plan.txPin)).arg(afselShift(plan.txPin))
             .arg(af, 1, 16, QLatin1Char('0'));
    b << QStringLiteral("    /* %1 复用 AF%2 上拉（RX） */")
             .arg(pinLabel(plan.port, plan.rxPin)).arg(af);
    b << QStringLiteral("    GPIO_CTL(%1) = (GPIO_CTL(%1) & ~(0x3u << %2)) | (0x2u << %2);")
             .arg(plan.port).arg(ctlShift(plan.rxPin));
    b << QStringLiteral("    %1 = (%1 & ~(0xFu << %2)) | (0x%3u << %2);")
             .arg(afselReg(plan.rxPin)).arg(afselShift(plan.rxPin))
             .arg(af, 1, 16, QLatin1Char('0'));
    b << QStringLiteral("    GPIO_PUD(%1) = (GPIO_PUD(%1) & ~(0x3u << %2)) | (0x1u << %2);   /* RX 上拉，避免悬空收到噪声 */")
             .arg(plan.port).arg(ctlShift(plan.rxPin));
    // APB 分频读实际位：GD32F4 的 APB2PSC@13..15 / APB1PSC@10..12（3bit），
    // 编码 = ST 老式非连续（0=÷1 4=÷2 5=÷4 6=÷8 7=÷16）。REG 固定档两口
    // APB2=DIV2（编码4）/APB1=DIV4（编码5），读位保证按实际分频算波特率。
    b << QStringLiteral("    /* APB 时钟 = HCLK / APB%1PSC 分频（读 CFG0 实际位，别按主频猜） */")
             .arg(plan.onApb1 ? QStringLiteral("1") : QStringLiteral("2"));
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    b << QStringLiteral("    const uint32_t psc = (RCU_CFG0 >> %1) & 0x7u;")
             .arg(plan.onApb1 ? 10 : 13);
    b << QStringLiteral("    if (psc >= 0x4u)");
    b << QStringLiteral("        pclk >>= (psc - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    // 16 过采样：官方 usart_baudrate_set 的整分频公式（uclk + baud/2) / baud
    b << QStringLiteral("    USART_BAUD(%1) = (pclk + baud / 2u) / baud;").arg(plan.name);
    b << QStringLiteral("    USART_CTL0(%1) = USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN;")
             .arg(plan.name);

    // ---- _write 的发送循环体（轮询 USART_STAT0.TBE@7，写共享 USART_DATA）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((USART_STAT0(%1) & USART_STAT0_TBE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        USART_DATA(%1) = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
