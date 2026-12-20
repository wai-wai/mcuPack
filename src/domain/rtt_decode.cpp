// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RTT 控制块 + 上行环形读取实现（协议依据见 rtt_decode.h）。
// 小端读取统一走 readLe32，越界返回 false 由调用方判畸形。

#include "rtt_decode.h"

namespace McuPack::Domain {
namespace {

constexpr int kIdBytes = 16;
constexpr int kDescBytes = 24;
constexpr int kHeaderBytes = 24;   // 16 ID + 4 + 4
constexpr quint32 kMaxChannels = 64;   // 畸形 count 钳制（正常 1~2）

bool readLe32(const QByteArray &m, int at, quint32 &out)
{
    if (at < 0 || at + 4 > m.size())
        return false;
    const unsigned char *p = reinterpret_cast<const unsigned char *>(m.constData()) + at;
    out = static_cast<quint32>(p[0])
        | (static_cast<quint32>(p[1]) << 8)
        | (static_cast<quint32>(p[2]) << 16)
        | (static_cast<quint32>(p[3]) << 24);
    return true;
}

bool idMatches(const QByteArray &m, int cbOffset)
{
    if (cbOffset < 0 || cbOffset + kIdBytes > m.size())
        return false;
    const char *id = m.constData() + cbOffset;
    // "SEGGER RTT" 10 可见字符 + NUL；后续 5 字节为 0（宽松：只校验前 11）。
    static const char expected[] = "SEGGER RTT";
    for (int i = 0; i < 10; ++i)
        if (id[i] != expected[i])
            return false;
    return id[10] == '\0';
}

bool readDescriptor(const QByteArray &m, int at, RttBufferDesc &desc)
{
    return readLe32(m, at + 0, desc.nameAddr)
        && readLe32(m, at + 4, desc.bufferAddr)
        && readLe32(m, at + 8, desc.size)
        && readLe32(m, at + 12, desc.writeOffset)
        && readLe32(m, at + 16, desc.readOffset)
        && readLe32(m, at + 20, desc.flags);
}

} // namespace

bool parseRttControlBlock(const QByteArray &memory, int cbOffset, RttControlBlock *out)
{
    if (!out || !idMatches(memory, cbOffset))
        return false;
    if (!readLe32(memory, cbOffset + 16, out->maxUpBuffers)
        || !readLe32(memory, cbOffset + 20, out->maxDownBuffers))
        return false;

    const quint32 upCount = qMin(out->maxUpBuffers, kMaxChannels);
    out->upBuffers.clear();
    out->upBuffers.reserve(static_cast<int>(upCount));
    for (quint32 i = 0; i < upCount; ++i) {
        RttBufferDesc desc;
        const int at = cbOffset + kHeaderBytes + static_cast<int>(i) * kDescBytes;
        if (!readDescriptor(memory, at, desc))
            return false;   // 截断镜像 → 畸形
        out->upBuffers.append(desc);
    }
    return true;
}

bool parseRttDescriptor(const QByteArray &memory, int offset, RttBufferDesc *out)
{
    return out && readDescriptor(memory, offset, *out);
}

RttReadSpan rttUpReadSpan(quint32 size, quint32 rd, quint32 wr)
{
    RttReadSpan span;
    if (size == 0 || rd >= size || wr >= size || rd == wr)
        return span;   // 空或畸形（指针越界）
    if (wr > rd) {
        span.firstPos = static_cast<int>(rd);
        span.firstLen = static_cast<int>(wr - rd);
    } else {
        // 回绕：[rd, size) + [0, wr)
        span.firstPos = static_cast<int>(rd);
        span.firstLen = static_cast<int>(size - rd);
        span.secondPos = 0;
        span.secondLen = static_cast<int>(wr);
    }
    span.total = span.firstLen + span.secondLen;
    return span;
}

QByteArray readRttUpPayload(const QByteArray &bufferImage, const RttReadSpan &span)
{
    QByteArray out;
    out.reserve(span.total);
    if (span.firstLen > 0 && span.firstPos >= 0
        && span.firstPos + span.firstLen <= bufferImage.size())
        out.append(bufferImage.constData() + span.firstPos, span.firstLen);
    if (span.secondLen > 0 && span.secondPos >= 0
        && span.secondPos + span.secondLen <= bufferImage.size())
        out.append(bufferImage.constData() + span.secondPos, span.secondLen);
    return out;
}

} // namespace McuPack::Domain
