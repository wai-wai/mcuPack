// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// D22（2026-11-18）：SVD 数值解码——除十/十六进制外还有二进制（0b/#）与
// k/m 缩放后缀（CMSIS SVD 规范）。旧实现（svd_parser.cpp 匿名命名空间）
// 遇到这些形态静默返 0，寄存器地址/bitOffset 全错且无提示。纯解析函数，
// 按 i18n_util 先例下沉 domain 层：test_domain 可直测真值表。

#pragma once

#include <QString>

namespace McuPack::Domain {

// 解不出来返回 0（与旧口径一致；调用方对 size/offset 的 0 已有钳制兜底）
inline quint64 decodeSvdNumber(const QString &raw)
{
    QString text = raw.trimmed();
    quint64 scale = 1;
    if (text.endsWith(QLatin1Char('k'), Qt::CaseInsensitive)) {
        scale = 1024u;
        text.chop(1);
    } else if (text.endsWith(QLatin1Char('m'), Qt::CaseInsensitive)) {
        scale = 1024u * 1024u;
        text.chop(1);
    }
    text = text.trimmed();

    // 二进制：0b1010 或 #1010（SVD 规范写法）
    QString bits;
    if (text.startsWith(QLatin1String("0b"), Qt::CaseInsensitive))
        bits = text.mid(2);
    else if (text.startsWith(QLatin1Char('#')))
        bits = text.mid(1);
    if (!bits.isEmpty()) {
        bool binOk = false;
        const quint64 value = bits.toULongLong(&binOk, 2);
        return binOk ? value * scale : 0;
    }

    bool ok = false;
    const quint64 result = text.toULongLong(&ok, 10);
    if (ok)
        return result * scale;
    const quint64 hex = text.toULongLong(&ok, 16);
    return ok ? hex * scale : 0;
}

} // namespace McuPack::Domain
