// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 调试深度地基（阶段二 T2.1~T2.3）离线用例：
//   - ITM/SWO：按 ARMv7-M DDI 0403 包格式造字节流，断言分类/端口/负载/流式契约。
//   - RTT：按 SEGGER RTT 控制块布局造镜像，断言解析与上行环形读取（含回绕/畸形）。
// 全部纯 domain 函数，不依赖探针/IO；畸形输入断言不崩且被钳制。

#include "itm_swo_decode.h"
#include "rtt_decode.h"

#include <QtTest>

using namespace McuPack::Domain;

namespace {

void appendLe32(QByteArray &out, quint32 v)
{
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
    out.append(static_cast<char>((v >> 16) & 0xFFu));
    out.append(static_cast<char>((v >> 24) & 0xFFu));
}

// 构造 RTT 控制块镜像：ID(16) + maxUp + maxDown + 每个上行描述符 6×u32。
QByteArray makeControlBlock(quint32 maxUp, quint32 maxDown,
                            const QVector<quint32> &descWords)
{
    QByteArray m;
    m.append("SEGGER RTT");   // 10 可见字符
    m.append('\0');           // NUL
    while (m.size() < 16)
        m.append('\0');       // 补足 16 字节 ID
    appendLe32(m, maxUp);
    appendLe32(m, maxDown);
    for (quint32 w : descWords)
        appendLe32(m, w);
    return m;
}

} // namespace

class TestTraceDecode : public QObject
{
    Q_OBJECT

private slots:
    // ITM/SWO
    void itmSoftwareBytePort();
    void itmSoftwareFourBytesLittleEndian();
    void itmHardwareSource();
    void itmOverflowAndSync();
    void itmTimestampAndExtension();
    void itmMalformedAndStreaming();
    void itmEmptyInput();

    // RTT
    void rttParsesControlBlock();
    void rttRejectsBadIdAndTruncated();
    void rttReadSpanNonWrapAndWrap();
    void rttReadSpanEmptyAndMalformed();
    void rttReadPayloadFromImage();
};

void TestTraceDecode::itmSoftwareBytePort()
{
    // 头 0x01 = port0 + SS=1（1字节）；负载 0x41='A'。
    QByteArray src;
    src.append(static_cast<char>(0x01));
    src.append(static_cast<char>(0x41));
    const ItmDecodeResult r = decodeItmStream(src);
    QCOMPARE(r.packets.size(), 1);
    QCOMPARE(r.consumedBytes, 2);
    QCOMPARE(static_cast<int>(r.packets[0].kind), static_cast<int>(ItmPacketKind::Instrumentation));
    QCOMPARE(r.packets[0].port, quint8(0));
    QCOMPARE(r.packets[0].payload, QByteArray(1, 'A'));
    QCOMPARE(itmPayloadToU32(r.packets[0]), quint32(0x41));
}

void TestTraceDecode::itmSoftwareFourBytesLittleEndian()
{
    // 头 0x0B = port1 + SS=3（4字节）；小端负载 78 56 34 12 → 0x12345678。
    QByteArray src;
    src.append(static_cast<char>(0x0B));
    src.append(QByteArray::fromHex("78563412"));
    const ItmDecodeResult r = decodeItmStream(src);
    QCOMPARE(r.packets.size(), 1);
    QCOMPARE(r.consumedBytes, 5);
    QCOMPARE(r.packets[0].port, quint8(1));
    QCOMPARE(itmPayloadToU32(r.packets[0]), quint32(0x12345678));
}

void TestTraceDecode::itmHardwareSource()
{
    // 头 0x15 = 判别号2 + bit2(硬件源) + SS=1；负载 1 字节。
    QByteArray src;
    src.append(static_cast<char>(0x15));
    src.append(static_cast<char>(0x01));
    const ItmDecodeResult r = decodeItmStream(src);
    QCOMPARE(r.packets.size(), 1);
    QCOMPARE(static_cast<int>(r.packets[0].kind), static_cast<int>(ItmPacketKind::Hardware));
    QCOMPARE(r.packets[0].port, quint8(2));
}

void TestTraceDecode::itmOverflowAndSync()
{
    // 同步 0x00 0x00 0x80（3字节），溢出 0x70（1字节）。
    QByteArray src;
    src.append(QByteArray::fromHex("00008070"));
    const ItmDecodeResult r = decodeItmStream(src);
    QCOMPARE(r.packets.size(), 2);
    QCOMPARE(r.consumedBytes, 4);
    QCOMPARE(static_cast<int>(r.packets[0].kind), static_cast<int>(ItmPacketKind::Synchronization));
    QCOMPARE(r.packets[0].consumed, 3);
    QCOMPARE(static_cast<int>(r.packets[1].kind), static_cast<int>(ItmPacketKind::Overflow));
    QCOMPARE(r.overflowCount, 1);
}

void TestTraceDecode::itmTimestampAndExtension()
{
    // 时间戳 0x30 = TS=3（格式2）；扩展 0x08 + 页号 0x02。
    QByteArray src;
    src.append(QByteArray::fromHex("300802"));
    const ItmDecodeResult r = decodeItmStream(src);
    QCOMPARE(r.packets.size(), 2);
    QCOMPARE(static_cast<int>(r.packets[0].kind), static_cast<int>(ItmPacketKind::Timestamp));
    QCOMPARE(r.packets[0].timestamp, quint32(3));
    QCOMPARE(static_cast<int>(r.packets[1].kind), static_cast<int>(ItmPacketKind::Extension));
    QCOMPARE(r.packets[1].payload, QByteArray(1, static_cast<char>(0x02)));
}

void TestTraceDecode::itmMalformedAndStreaming()
{
    // 0x04 = SS=0 保留位 → Malformed 消费 1 字节重同步。
    QByteArray bad;
    bad.append(static_cast<char>(0x04));
    bad.append(static_cast<char>(0x01));
    bad.append(static_cast<char>(0x42));
    const ItmDecodeResult rb = decodeItmStream(bad);
    QCOMPARE(rb.packets.size(), 2);
    QCOMPARE(static_cast<int>(rb.packets[0].kind), static_cast<int>(ItmPacketKind::Malformed));
    QCOMPARE(rb.packets[0].consumed, 1);
    QCOMPARE(static_cast<int>(rb.packets[1].kind), static_cast<int>(ItmPacketKind::Instrumentation));

    // 流式：头 0x03 声明 4 字节负载，只给 2 字节 → 不消费，等下一块。
    QByteArray partial;
    partial.append(static_cast<char>(0x03));
    partial.append(QByteArray::fromHex("7856"));
    const ItmDecodeResult rp = decodeItmStream(partial);
    QCOMPARE(rp.packets.size(), 0);
    QCOMPARE(rp.consumedBytes, 0);   // 尾部保留给调用方拼接

    // 补齐后再解：0x03 + 78 56 34 12。
    QByteArray full = partial;
    full.append(QByteArray::fromHex("3412"));
    const ItmDecodeResult rf = decodeItmStream(full);
    QCOMPARE(rf.packets.size(), 1);
    QCOMPARE(rf.consumedBytes, 5);
    QCOMPARE(itmPayloadToU32(rf.packets[0]), quint32(0x12345678));
}

void TestTraceDecode::itmEmptyInput()
{
    const ItmDecodeResult r = decodeItmStream(QByteArray());
    QCOMPARE(r.packets.size(), 0);
    QCOMPARE(r.consumedBytes, 0);
}

void TestTraceDecode::rttParsesControlBlock()
{
    // 1 个上行通道：size=8、WrOff=6、RdOff=2、bufAddr=0x1000、flags=0。
    QVector<quint32> desc{0u, 0x1000u, 8u, 6u, 2u, 0u};
    const QByteArray m = makeControlBlock(1, 0, desc);
    RttControlBlock cb;
    QVERIFY(parseRttControlBlock(m, 0, &cb));
    QCOMPARE(cb.maxUpBuffers, quint32(1));
    QCOMPARE(cb.maxDownBuffers, quint32(0));
    QCOMPARE(cb.upBuffers.size(), 1);
    QCOMPARE(cb.upBuffers[0].bufferAddr, quint32(0x1000));
    QCOMPARE(cb.upBuffers[0].size, quint32(8));
    QCOMPARE(cb.upBuffers[0].writeOffset, quint32(6));
    QCOMPARE(cb.upBuffers[0].readOffset, quint32(2));
}

void TestTraceDecode::rttRejectsBadIdAndTruncated()
{
    RttControlBlock cb;
    QByteArray bad = makeControlBlock(1, 0, {0u, 0x1000u, 8u, 6u, 2u, 0u});
    bad[0] = 'X';   // 破坏 ID
    QVERIFY(!parseRttControlBlock(bad, 0, &cb));

    // 描述符截断（只到 maxDown，缺 aUp）。
    QByteArray truncated = makeControlBlock(1, 0, {});
    QVERIFY(!parseRttControlBlock(truncated, 0, &cb));

    // 负偏移不崩。
    QVERIFY(!parseRttControlBlock(makeControlBlock(0, 0, {}), -1, &cb));
}

void TestTraceDecode::rttReadSpanNonWrapAndWrap()
{
    // 非回绕：size=8, rd=2, wr=6 → [2,6) 4 字节。
    const RttReadSpan a = rttUpReadSpan(8, 2, 6);
    QCOMPARE(a.firstPos, 2);
    QCOMPARE(a.firstLen, 4);
    QCOMPARE(a.total, 4);
    QCOMPARE(a.secondLen, 0);

    // 回绕：size=8, rd=6, wr=2 → [6,8)=2 字节 + [0,2)=2 字节。
    const RttReadSpan b = rttUpReadSpan(8, 6, 2);
    QCOMPARE(b.firstPos, 6);
    QCOMPARE(b.firstLen, 2);
    QCOMPARE(b.secondPos, 0);
    QCOMPARE(b.secondLen, 2);
    QCOMPARE(b.total, 4);
}

void TestTraceDecode::rttReadSpanEmptyAndMalformed()
{
    QCOMPARE(rttUpReadSpan(8, 3, 3).total, 0);    // 空
    QCOMPARE(rttUpReadSpan(0, 0, 0).total, 0);    // size=0
    QCOMPARE(rttUpReadSpan(8, 9, 2).total, 0);    // rd 越界
    QCOMPARE(rttUpReadSpan(8, 2, 9).total, 0);    // wr 越界
}

void TestTraceDecode::rttReadPayloadFromImage()
{
    // 8 字节环形缓冲内容 00..07；回绕读 rd=6,wr=2 → {06,07,00,01}。
    QByteArray buf;
    for (int i = 0; i < 8; ++i)
        buf.append(static_cast<char>(i));
    const RttReadSpan span = rttUpReadSpan(8, 6, 2);
    const QByteArray payload = readRttUpPayload(buf, span);
    QCOMPARE(payload.size(), 4);
    QCOMPARE(static_cast<unsigned char>(payload[0]), 6);
    QCOMPARE(static_cast<unsigned char>(payload[1]), 7);
    QCOMPARE(static_cast<unsigned char>(payload[2]), 0);
    QCOMPARE(static_cast<unsigned char>(payload[3]), 1);

    // 越界镜像：第二段越界只保留第一段，不崩。
    QByteArray shortBuf = buf.left(7);
    const QByteArray clipped = readRttUpPayload(shortBuf, span);
    QCOMPARE(clipped.size(), 2);
}

QTEST_MAIN(TestTraceDecode)
#include "test_trace_decode.moc"
