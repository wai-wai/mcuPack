// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：CM4Gd32f30x 串口半边（REG/SPL 共用）。与 F10x 同属**旧 GD API**，
// 唯一寄存器差别：F30x 状态寄存器叫 USART_STAT0（F10x 叫 USART_STAT），
// TBE@7 / USART_DATA@4 / USART_BAUD@8 / USART_CTL0@C 一致。
// 端口时钟在 RCU_APB2EN；USART0→APB2EN、USART1→APB1EN；波特率公式同官方
// usart_baudrate_set 的 16 过采样整分频：(pclk + baud/2)/baud。

#include "cm4_gd32f30x_profile.h"

namespace McuPack::Domain {

namespace {

QString ctlReg(int pin)
{
    return QStringLiteral("GPIO_CTL%1").arg(pin < 8 ? 0 : 1);
}

int ctlShift(int pin)
{
    return (pin % 8) * 4;
}

QString gpioPinCfg(const QString &reg, const QString &port, int pin, unsigned value)
{
    return QStringLiteral("    %1(%2) = (%1(%2) & ~(0xFu << %3)) | (0x%4u << %3);")
        .arg(reg, port).arg(ctlShift(pin))
        .arg(value, 1, 16, QLatin1Char('0'));
}

} // namespace

UartCode CM4Gd32f30xProfile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    QStringList &b = code.baudBody;
    b << QStringLiteral("    %1 |= %2;").arg(plan.portClockBit.startsWith(QLatin1String("RCU_APB2"))
                                                  ? QStringLiteral("RCU_APB2EN")
                                                  : QStringLiteral("RCU_APB1EN"),
                                              plan.portClockBit);
    b << QStringLiteral("    RCU_%1 |= %2;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 TX=PA%2（AF_PP 50MHz）/ RX=PA%3（浮空），旧 GD AFIO 默认映射 */")
             .arg(plan.name).arg(plan.txPin).arg(plan.rxPin);
    b << gpioPinCfg(ctlReg(plan.txPin), plan.port, plan.txPin, 0x1Bu);
    b << gpioPinCfg(ctlReg(plan.rxPin), plan.port, plan.rxPin, 0x04u);
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    b << QStringLiteral("    const uint32_t psc = (RCU_CFG0 >> %1) & 0x7u;")
             .arg(plan.onApb1 ? 8 : 11);
    b << QStringLiteral("    if (psc >= 0x4u)");
    b << QStringLiteral("        pclk >>= (psc - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
    b << QStringLiteral("    USART_BAUD(%1) = (pclk + baud / 2u) / baud;   /* 16 过采样 */").arg(plan.name);
    b << QStringLiteral("    USART_CTL0(%1) = USART_CTL0_UEN | USART_CTL0_TEN | USART_CTL0_REN;")
             .arg(plan.name);

    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((USART_STAT0(%1) & USART_STAT0_TBE) == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        USART_DATA(%1) = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");
    return code;
}

} // namespace McuPack::Domain
