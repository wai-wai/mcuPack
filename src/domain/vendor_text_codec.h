// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// D18（2026-11-18）：vendor 文件（pack SPL 源 / Cube 资产）拷贝的编码解析。
//
// 问题：旧实现一律 QString::fromUtf8，非 UTF-8 字节被打成 U+FFFD 后 toUtf8
// 落盘——真 F1 DFP 2.4.0 里就有 3 个文件（stm32f10x_flash/i2c/usart.c）含
// 非 UTF-8 字节（0x92 式撇号，共 7 处，全在 doxygen 注释），生成物注释乱码。
//
// 策略（有损面最小化，注释乱码不影响编译，目标是生成物可读）：
//   1. UTF-8：绝大多数文件命中，字节级保真（QString 往返 = 原字节）。
//   2. GB18030：GBK/GB2312 的超集，覆盖中文注释 pack——国内 pack 常见，
//      解码结果与 GBK 代码页编辑器（Keil/记事本）所见一致。
//   3. 兜底回 UTF-8：坏字节落 U+FFFD，与旧行为一致。
// 只解析不重排：调用方把结果交给 writeTextFiles（toUtf8），UTF-8 命中时
// 落盘字节与 pack 原始字节完全一致。

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringDecoder>

namespace McuPack::Domain {

inline QString decodeVendorText(const QByteArray &data)
{
    const QString utf8 = QString::fromUtf8(data);
    if (!utf8.contains(QChar(QChar::ReplacementCharacter)))
        return utf8;
    // GB18030 不在 QStringConverter 内置枚举里，按名字取（Qt 带 ICU 才有；
    // 无 ICU 时 isValid()=false，兜底回 UTF-8 旧行为）
    QStringDecoder gb(QStringLiteral("GB18030"));
    if (gb.isValid()) {
        const QString s = gb.decode(data);
        if (!gb.hasError() && !s.contains(QChar(QChar::ReplacementCharacter)))
            return s;
    }
    return utf8;
}

} // namespace McuPack::Domain
