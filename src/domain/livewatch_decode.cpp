// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Live Watch 变量值解码实现（设计见 livewatch_decode.h）。
// 所有读走 readUnsigned + 显式边界检查，越界返回 false 由调用方判畸形。

#include "livewatch_decode.h"

#include <cstring>

namespace McuPack::Domain {
namespace {

// 类型占字节数；非法类型返回 0。
int kindSize(WatchKind kind)
{
    switch (kind) {
    case WatchKind::I8:
    case WatchKind::U8:
    case WatchKind::Bool:
    case WatchKind::Char:
        return 1;
    case WatchKind::I16:
    case WatchKind::U16:
        return 2;
    case WatchKind::I32:
    case WatchKind::U32:
    case WatchKind::F32:
        return 4;
    case WatchKind::I64:
    case WatchKind::U64:
    case WatchKind::F64:
        return 8;
    case WatchKind::AsciiZ:
        return 0;   // 变长，单独处理
    }
    return 0;
}

// 从镜像 m 的 at 处读 size 字节无符号整数（size=1/2/4/8），按字节序组装。
bool readUnsigned(const QByteArray &m, int at, int size, bool littleEndian, quint64 &out)
{
    if (at < 0 || size <= 0 || size > 8 || at + size > m.size())
        return false;
    const unsigned char *p = reinterpret_cast<const unsigned char *>(m.constData()) + at;
    quint64 v = 0;
    if (littleEndian) {
        for (int i = size - 1; i >= 0; --i)
            v = (v << 8) | p[i];
    } else {
        for (int i = 0; i < size; ++i)
            v = (v << 8) | p[i];
    }
    out = v;
    return true;
}

// 有符号扩展：把 size 字节的无符号原始值按符号位扩展到 quint64（再按 qint64 解读）。
quint64 signExtend(quint64 raw, int size)
{
    if (size <= 0 || size >= 8)
        return raw;
    const int bits = size * 8;
    const quint64 sign = quint64(1) << (bits - 1);
    if (raw & sign)
        return raw | (~quint64(0) << bits);
    return raw;
}

// 按类型把原始字节转成可显示文本。ok=false 表示类型非法。
QString formatScalar(quint64 raw, const QByteArray &bytes, WatchKind kind, bool &ok)
{
    ok = true;
    switch (kind) {
    case WatchKind::I8:
        return QString::number(static_cast<qint64>(static_cast<qint8>(raw)));
    case WatchKind::U8:
        return QString::number(static_cast<quint8>(raw));
    case WatchKind::I16:
        return QString::number(static_cast<qint64>(static_cast<qint16>(raw)));
    case WatchKind::U16:
        return QString::number(static_cast<quint16>(raw));
    case WatchKind::I32:
        return QString::number(static_cast<qint64>(static_cast<qint32>(raw)));
    case WatchKind::U32:
        return QString::number(static_cast<quint32>(raw));
    case WatchKind::I64:
        return QString::number(static_cast<qint64>(raw));
    case WatchKind::U64:
        return QString::number(raw);
    case WatchKind::F32: {
        const quint32 bits = static_cast<quint32>(raw);
        float f = 0.0f;
        std::memcpy(&f, &bits, sizeof(f));
        return QString::number(static_cast<double>(f), 'g', 9);
    }
    case WatchKind::F64: {
        double d = 0.0;
        std::memcpy(&d, &raw, sizeof(d));
        return QString::number(d, 'g', 17);
    }
    case WatchKind::Bool:
        return raw != 0 ? QStringLiteral("true") : QStringLiteral("false");
    case WatchKind::Char: {
        const unsigned char c = static_cast<unsigned char>(raw);
        return (c >= 0x20 && c <= 0x7E)
            ? QString(static_cast<char>(c))
            : QStringLiteral("0x") + QString::number(c, 16).rightJustified(2, QLatin1Char('0'));
    }
    case WatchKind::AsciiZ: {
        QString s;
        for (int i = 0; i < bytes.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(bytes.at(i));
            if (c == 0)
                break;
            if (c >= 0x20 && c <= 0x7E)
                s.append(static_cast<char>(c));
        }
        return s;
    }
    }
    ok = false;
    return QString();
}

// 数组元素分隔文本。
QString joinText(const QVector<QString> &items)
{
    QString out = QStringLiteral("[");
    for (int i = 0; i < items.size(); ++i) {
        if (i)
            out.append(QStringLiteral(", "));
        out.append(items.at(i));
    }
    out.append(QStringLiteral("]"));
    return out;
}

} // namespace

WatchValue decodeWatchVar(const QByteArray &memory, const WatchVar &var)
{
    WatchValue result;
    result.name = var.name;
    const int base = static_cast<int>(var.addr);
    const int count = var.count > 0 ? var.count : 1;

    if (var.kind == WatchKind::AsciiZ) {
        // 变长字符串：读至多 count 字节，越界则截到镜像末尾（非致命）。
        const int available = base >= 0 ? memory.size() - base : 0;
        if (available <= 0) {
            result.text = QStringLiteral("(地址越界)");
            return result;
        }
        const int take = qMin(count, available);
        result.raw = memory.mid(base, take);
        bool ok = false;
        result.text = formatScalar(0, result.raw, WatchKind::AsciiZ, ok);
        result.valid = ok;
        return result;
    }

    const int size = kindSize(var.kind);
    if (size == 0) {
        result.text = QStringLiteral("(类型非法)");
        return result;
    }

    QVector<QString> texts;
    texts.reserve(count);
    QByteArray allBytes;
    allBytes.reserve(size * count);
    for (int i = 0; i < count; ++i) {
        const int at = base + i * size;
        quint64 raw = 0;
        if (!readUnsigned(memory, at, size, var.littleEndian, raw)) {
            result.text = QStringLiteral("(读取越界)");
            result.raw.clear();
            result.valid = false;
            return result;
        }
        quint64 value = raw;
        switch (var.kind) {
        case WatchKind::I8:
        case WatchKind::I16:
        case WatchKind::I32:
        case WatchKind::I64:
            value = signExtend(raw, size);
            break;
        default:
            break;
        }
        bool ok = false;
        texts.append(formatScalar(value, QByteArray(), var.kind, ok));
        if (!ok) {
            result.text = QStringLiteral("(类型非法)");
            return result;
        }
        // raw 保留符号扩展后的字节，用于差分；按小端写回便于稳定比较。
        for (int b = 0; b < size; ++b)
            allBytes.append(static_cast<char>((value >> (8 * b)) & 0xFFu));
    }
    result.raw = allBytes;
    result.text = count == 1 ? texts.first() : joinText(texts);
    result.valid = true;
    return result;
}

WatchFrame decodeWatchFrame(const QByteArray &memory, const QVector<WatchVar> &vars)
{
    WatchFrame frame;
    frame.values.reserve(vars.size());
    for (const WatchVar &var : vars)
        frame.values.append(decodeWatchVar(memory, var));
    return frame;
}

QVector<WatchDelta> diffWatchFrames(const WatchFrame &before, const WatchFrame &after)
{
    QVector<WatchDelta> deltas;
    const int n = qMin(before.values.size(), after.values.size());
    deltas.reserve(n);
    for (int i = 0; i < n; ++i) {
        WatchDelta d;
        const WatchValue &a = before.values.at(i);
        const WatchValue &b = after.values.at(i);
        d.name = a.name.isEmpty() ? b.name : a.name;
        d.valid = a.valid && b.valid;
        d.oldText = a.text;
        d.newText = b.text;
        // §9.5 不虚报：只有两边都有效且原始字节不同才算变化。
        d.changed = d.valid && a.raw != b.raw;
        deltas.append(d);
    }
    return deltas;
}

QVector<WatchDelta> diffWatchImages(const QByteArray &before, const QByteArray &after,
                                    const QVector<WatchVar> &vars)
{
    return diffWatchFrames(decodeWatchFrame(before, vars), decodeWatchFrame(after, vars));
}

} // namespace McuPack::Domain
