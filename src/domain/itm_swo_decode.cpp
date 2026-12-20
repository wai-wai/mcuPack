// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ITM/SWO 包解码实现（见 itm_swo_decode.h 协议依据）。逐字节解析，
// 单包长度不足时返回 needMore 让调用方保留尾部，畸形头消费 1 字节重同步。

#include "itm_swo_decode.h"

namespace McuPack::Domain {
namespace {

// SS（bit1:0）→ 负载字节数。0 保留给协议包，不应出现在源码包。
int ssPayloadLength(int ss)
{
    switch (ss) {
    case 1: return 1;
    case 2: return 2;
    case 3: return 4;
    default: return 0;
    }
}

// 同步包：0x00 序列 + 收尾 0x80。返回 -1 表示尾部未收尾（needMore）。
int syncConsumed(const QByteArray &src, int at)
{
    int p = at;
    while (p < src.size() && static_cast<unsigned char>(src[p]) == 0x00u)
        ++p;
    if (p < src.size() && static_cast<unsigned char>(src[p]) == 0x80u)
        return p + 1 - at;
    return -1;
}

// 解析 src[at] 起的一个包。needMore=true 表示字节不足，调用方应保留尾部。
ItmPacket parseOne(const QByteArray &src, int at, bool &needMore)
{
    ItmPacket pkt;
    needMore = false;
    const int n = src.size();
    const unsigned char h = static_cast<unsigned char>(src[at]);

    // 同步（含单独 0x80）：字节形态 0x00*N + 0x80。
    if ((h & 0x7Fu) == 0u) {
        const int consumed = syncConsumed(src, at);
        if (consumed < 0) {
            needMore = true;   // 只有 0x00 没等到 0x80
            return pkt;
        }
        pkt.kind = ItmPacketKind::Synchronization;
        pkt.consumed = consumed;
        return pkt;
    }

    // 溢出：单字节 0x70。
    if (h == 0x70u) {
        pkt.kind = ItmPacketKind::Overflow;
        pkt.consumed = 1;
        return pkt;
    }

    // 本地时间戳格式2：低4位0、高4位1..6（0x70 已被溢出抢先）。
    if ((h & 0x0Fu) == 0u && ((h >> 4) & 0x0Fu) >= 1u && ((h >> 4) & 0x0Fu) <= 6u) {
        pkt.kind = ItmPacketKind::Timestamp;
        pkt.timestamp = (h >> 4) & 0x0Fu;
        pkt.consumed = 1;
        return pkt;
    }

    // 扩展包：低4位 0x08(软件页)/0x0C(硬件页)，负载 1 字节页号。
    if ((h & 0x0Fu) == 0x08u || (h & 0x0Fu) == 0x0Cu) {
        if (n - at < 2) {
            needMore = true;
            return pkt;
        }
        pkt.kind = ItmPacketKind::Extension;
        pkt.port = (h >> 4) & 0x07u;
        pkt.payload.append(src[at + 1]);
        pkt.consumed = 2;
        return pkt;
    }

    // bit2=0 软件源、bit2=1 硬件源；SS=bit1:0 给负载长度。SS=0 落此按畸形。
    const int ss = h & 0x03u;
    const int len = ssPayloadLength(ss);
    if (len == 0) {   // SS=0 保留 → 消费 1 字节重同步
        pkt.kind = ItmPacketKind::Malformed;
        pkt.consumed = 1;
        return pkt;
    }
    if (n - at < 1 + len) {
        needMore = true;   // 负载不足
        return pkt;
    }
    pkt.kind = (h & 0x04u) ? ItmPacketKind::Hardware : ItmPacketKind::Instrumentation;
    pkt.port = (h >> 3) & 0x1Fu;
    pkt.payload = src.mid(at + 1, len);
    pkt.consumed = 1 + len;
    return pkt;
}

} // namespace

ItmDecodeResult decodeItmStream(const QByteArray &src)
{
    ItmDecodeResult out;
    int at = 0;
    while (at < src.size()) {
        bool needMore = false;
        const ItmPacket pkt = parseOne(src, at, needMore);
        if (needMore)
            break;
        if (pkt.consumed <= 0)   // 防御：parseOne 必须前进，避免死循环
            break;
        if (pkt.kind == ItmPacketKind::Overflow)
            ++out.overflowCount;
        out.packets.append(pkt);
        at += pkt.consumed;
    }
    out.consumedBytes = at;
    return out;
}

quint32 itmPayloadToU32(const ItmPacket &packet)
{
    quint32 value = 0;
    const int n = qMin(packet.payload.size(), 4);
    for (int i = 0; i < n; ++i)
        value |= static_cast<quint32>(static_cast<unsigned char>(packet.payload[i])) << (8 * i);
    return value;
}

} // namespace McuPack::Domain
