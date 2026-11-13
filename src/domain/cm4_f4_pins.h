// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58：CM4F4 档案内部的引脚工具（F4 的 GPIO MODER/OTYPER/OSPEEDR/PUPDR/AFR 位
// 布局），由 profile 与 uart 两个翻译单元共用。不是对外接口，只是档案实现细节。

#pragma once

#include <QString>

namespace McuPack::Domain::Cm4F4Pins {

// F4 每脚 2 位 MODER（00 输入 01 输出 10 复用 11 模拟），OSPEEDR/PUPDR 同样 2 位。
inline QString moderLine(const QString &portExpr, int pin, unsigned mode2)
{
    const int shift = pin * 2;
    const QString hex = QString::number(mode2, 16).toUpper();
    return QStringLiteral("    %1->MODER = (%1->MODER & ~(0x3u << %2)) | (0x%3 << %2);")
        .arg(portExpr)
        .arg(shift)
        .arg(hex);
}

// 复用功能编号写 AFR：pin<8 走 AFR[0]，否则 AFR[1]。
inline QString afrLine(const QString &portExpr, int pin, unsigned af)
{
    const bool low = pin < 8;
    const int shift = (low ? pin : pin - 8) * 4;
    const QString hex = QString::number(af, 16).toUpper();
    return QStringLiteral("    %1->AFR[%2] = (%1->AFR[%2] & ~(0xFu << %3)) | (0x%4 << %3);")
        .arg(portExpr)
        .arg(low ? 0 : 1)
        .arg(shift)
        .arg(hex);
}

// GPIOA + 2 → "PA2"（写进注释，读代码时不用自己换算）
inline QString label(const QString &port, int pin)
{
    QString letter = port;
    if (letter.startsWith(QLatin1String("GPIO")))
        letter.remove(0, 4);
    return QStringLiteral("P%1%2").arg(letter).arg(pin);
}

// F4 的 GPIO 时钟都在 AHB1ENR：RCC_AHB1ENR_GPIO<字母>EN
inline QString clockEnableLine(const QString &portLetter)
{
    return QStringLiteral("    RCC->AHB1ENR |= RCC_AHB1ENR_GPIO%1EN;").arg(portLetter.toUpper());
}

} // namespace McuPack::Domain::Cm4F4Pins
