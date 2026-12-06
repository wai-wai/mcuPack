// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.170 §6.6.29：CM3Gd32f1x0 档案的串口半边。**CM3 + GD 宏式组合**（第三份 GD
// 宏式档案）：REG32(base+offset) 函数宏 + 位宏，无结构体写法；GPIO 行不能复用
// cm4_f4_pins.h（那是 ST 的 GPIOx 点 MODER 结构体式）——本文件直接出宏式行。
//   * 复用编号按方案行取（plan.af：USART1 PA2/PA3=AF2、USART0 PA9/PA10=AF1，
//     GD32F130xx datasheet Table 2-9 坐标级抽取实锤——与 E23 的 AF1/AF4 不同）；
//   * GPIO：模式 2bit/pin 在 GPIO_CTL（AF=2）、上下拉 2bit/pin 在 GPIO_PUD、
//     AF 4bit/pin 在 GPIO_AFSEL0/1（pin<8 → AFSEL0，pin>=8 → AFSEL1 且移位
//     4*(pin-8)）；
//   * 端口时钟 RCU_AHBEN（位宏 PAEN）、外设时钟 USART1→RCU_APB1EN/USART0→
//     RCU_APB2EN（GD 位宏名，plan.clockReg 只放寄存器名）；
//   * APB 分频编码 = ST 老式非连续（0=÷1 4=÷2 5=÷4 6=÷8 7=÷16），APB2PSC@11..13、
//     APB1PSC@8..10——按方案行 onApb1 选移位基址。F1x0 的 APB1 有 36M 上限
//    （本档案 APB1 一律 DIV2），读实际位算波特率是硬需求不是保险；
//   * USART：发送轮询位 USART_STAT_TBE@7（经典 SR 风格，非 F0/G0 的 ISR）、
//     数据口 USART_TDATA/USART_RDATA（分离寄存器，非 F1 的共享 DR）；波特率
//     16 过采样 USART_BAUD(x) = (uclk + baud/2) / baud（官方 usart_baudrate_set
//     实锤）；CR1 位名 UEN@0/TEN@3/REN@2（非 ST 的 UE/TE/RE）。

#include "cm3_gd32f1x0_profile.h"

namespace McuPack::Domain {

namespace {

// 引脚标签（注释用）：GPIOA→PA9 风格
QString pinLabel(const QString &port, int pin)
{
    return QStringLiteral("%1P%2").arg(port.mid(4)).arg(pin);
}

} // namespace

UartCode CM3Gd32f1x0Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const unsigned af = plan.af != 0u ? plan.af : 0x1u;   // 方案行必给；兜底 AF1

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
    b << QStringLiteral("    RCU_AHBEN |= %1;").arg(plan.portClockBit);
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
    // APB 分频读实际位：APB2PSC@11..13 / APB1PSC@8..10，编码 = ST 老式非连续
    // （0=÷1 4=÷2 5=÷4 6=÷8 7=÷16）。F1x0 的 APB1 一律 DIV2（36M 上限）。
    b << QStringLiteral("    /* APB 时钟 = HCLK / APB%1PSC 分频（读 CFG0 实际位，别按主频猜） */")
             .arg(plan.onApb1 ? QStringLiteral("1") : QStringLiteral("2"));
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    b << QStringLiteral("    const uint32_t psc = (RCU_CFG0 >> %1) & 0x7u;")
             .arg(plan.onApb1 ? 8 : 11);
    b << QStringLiteral("    if (psc >= 0x4u)");
    b << QStringLiteral("        pclk >>= (psc - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    // 16 过采样：官方 usart_baudrate_set 的整分频公式（uclk + baud/2) / baud
    b << QStringLiteral("    USART_BAUD(%1) = (pclk + baud / 2u) / baud;").arg(plan.name);
    b << QStringLiteral("    USART_CTL0(%1) = USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN;")
             .arg(plan.name);

    // ---- _write 的发送循环体（轮询 TBE@7，写 TDATA——GD 是 STAT/TDATA 经典风格）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((USART_STAT(%1) & USART_STAT_TBE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        USART_TDATA(%1) = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
