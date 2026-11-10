// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "device_resolver.h"

namespace McuPack::App {

namespace {

// 只保留字母数字并转大写：用户可能输入 STM32F103ZET6 / stm32f103zet6 / STM32F103ZE-T6
QString normalize(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (const QChar ch : s) {
        if (ch.isLetterOrNumber())
            out.append(ch.toUpper());
    }
    return out;
}

} // namespace

ResolvedDevice DeviceResolver::resolve(const Domain::DeviceIndex &index, const QString &query)
{
    ResolvedDevice r;
    r.strategy = QStringLiteral("none");
    const QString wanted = normalize(query);
    if (wanted.isEmpty())
        return r;

    // 1) 独立条目名称全等（包括 variant）
    for (const auto &d : index.devices) {
        if (normalize(d.name) == wanted) {
            r.device = &d;
            r.strategy = d.variantOf.isEmpty() ? QStringLiteral("exact-name")
                                              : QStringLiteral("exact-variant");
            return r;
        }
    }

    // 2) 最长基础器件名前缀：STM32F103VCT6 → STM32F103VC
    //    限制：器件名至少 8 字符；剩余后缀不超过 4 字符（封装 1~2 + 温度 1~2）
    const Domain::DeviceDescriptor *best = nullptr;
    int bestLen = 0;
    for (const auto &d : index.devices) {
        if (!d.variantOf.isEmpty())
            continue;
        const QString dn = normalize(d.name);
        if (dn.size() < 8 || wanted.size() <= dn.size())
            continue;
        if (!wanted.startsWith(dn))
            continue;
        const int remain = wanted.size() - dn.size();
        if (remain > 4)
            continue;
        if (dn.size() > bestLen) {
            best = &d;
            bestLen = dn.size();
        }
    }
    if (best) {
        r.device = best;
        r.strategy = QStringLiteral("order-code-prefix");
    }
    return r;
}

} // namespace McuPack::App
