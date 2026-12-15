// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58：CM3Air32f103 档案内部的引脚工具（GPIO 的 CRL/CRH 位布局），由 profile 与 uart
// 两个翻译单元共用。不是对外接口，只是档案实现细节。

#pragma once

#include <QString>

namespace McuPack::Domain::Cm3F1Pins {

// F1 每脚 4 位：pin<8 走 CRL，否则 CRH。mode 是该脚的 4 位值（CNF<<2 | MODE）。
inline QString configLine(const QString &portExpr, int pin, unsigned mode)
{
    const bool low = pin < 8;
    const int shift = (low ? pin : pin - 8) * 4;
    const QString cr = low ? QStringLiteral("CRL") : QStringLiteral("CRH");
    const QString hex = QString::number(mode, 16).toUpper();
    return QStringLiteral("    %1->%2 = (%1->%2 & ~(0xFu << %3)) | (0x%4 << %3);")
        .arg(portExpr, cr)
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

// F1 的 GPIO 时钟都在 APB2ENR：RCC_APB2ENR_IOP<字母>EN
inline QString clockEnableLine(const QString &portLetter)
{
    return QStringLiteral("    RCC->APB2ENR |= RCC_APB2ENR_IOP%1EN;").arg(portLetter.toUpper());
}

} // namespace McuPack::Domain::Cm3F1Pins