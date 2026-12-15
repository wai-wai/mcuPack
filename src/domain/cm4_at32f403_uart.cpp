// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.189：CM4At32f403 串口半边（REG/SPL 共用）。AT32 寄存器小写位域式：
// usart->sts_bit.tdbe / usart->dt / usart->ctrl1_bit.uen|ten|ren|dbn。
// 外设时钟在 CRM 位域（USART1/USART2→apb2en_bit/apb1en_bit；GPIO 恒 APB2）。
// 波特率照官方 usart_init 的整分频公式：baudr = round(pclk/baud)；
// pclk = SystemCoreClock/2（system_clock.c 固定档 APB1/APB2=÷2）。

#include "cm4_at32f403_profile.h"

namespace McuPack::Domain {

namespace {

// AT32F403 的 cfglr/cfghr 每脚 4 位：pin0-7 在 cfglr，pin8-15 在 cfghr。
// 4 位值照库源 gpio_init 公式：(mode & 0x08) | (out_type & 0x04) | (drive & 0x03)。
QString cfgReg(const QString &port, int pin)
{
    return QStringLiteral("%1->%2").arg(port,
                                        pin < 8 ? QStringLiteral("cfglr") : QStringLiteral("cfghr"));
}

int cfgShift(int pin)
{
    return (pin % 8) * 4;
}

QString gpioPinCfg(const QString &port, int pin, unsigned value)
{
    return QStringLiteral("    %1 = (%1 & ~(0xFu << %2)) | (0x%3u << %2);")
        .arg(cfgReg(port, pin)).arg(cfgShift(pin))
        .arg(value, 1, 16, QLatin1Char('0'));
}

QString periphEnBitName(const QString &usartName)
{
    return usartName.toLower();   // USART1 → usart1en
}

} // namespace

UartCode CM4At32f403Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    QStringList &b = code.baudBody;
    const QString portBit = QStringLiteral("CRM->apb2en_bit.gpio%1en = 1u;")
                                .arg(plan.port.mid(4).toLower());
    b << QStringLiteral("    %1").arg(portBit);
    b << QStringLiteral("    CRM->%1en_bit.%2en = 1u;")
             .arg(plan.onApb1 ? QStringLiteral("apb1") : QStringLiteral("apb2"),
                  periphEnBitName(plan.name));
    b << QStringLiteral("    /* %1 TX=PA%2（复用推挽 STRONGER=0x9）/ RX=PA%3（浮空输入 0x4），库源 gpio_init 公式 */")
             .arg(plan.name).arg(plan.txPin).arg(plan.rxPin);
    b << gpioPinCfg(plan.port, plan.txPin, 0x9u);
    b << gpioPinCfg(plan.port, plan.rxPin, 0x4u);
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock / 2u;   /* APB1/2 = ÷2（system_clock.c 固定档） */");
    b << QStringLiteral("    %1->baudr = (pclk + baud / 2u) / baud;   /* 官方 usart_init 整分频四舍五入 */")
             .arg(plan.name);
    b << QStringLiteral("    %1->ctrl1_bit.dbn = 0u;   /* USART_DATA_8BITS */").arg(plan.name);
    b << QStringLiteral("    %1->ctrl1_bit.ten = 1u;").arg(plan.name);
    b << QStringLiteral("    %1->ctrl1_bit.ren = 1u;").arg(plan.name);
    b << QStringLiteral("    %1->ctrl1_bit.uen = 1u;").arg(plan.name);

    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while (%1->sts_bit.tdbe == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->dt = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");
    return code;
}

} // namespace McuPack::Domain
