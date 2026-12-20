// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 能力增强阶段三（RTT 链路适配）离线用例：假内存注入 IRttMemoryAccess，
// 驱动 RttLink 完整链路（open→轮询→bytesReceived→RdOff 推进→close），
// 不依赖探针/真机。真机 J-Link/OpenOCD 内存访问属 R 类验收，不在本测虚报。

#include "serial/rtt_link.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTest>

using namespace McuPack::Infra;

namespace {

void putLe32(QByteArray &buf, int at, quint32 v)
{
    while (buf.size() < at + 4)
        buf.append('\0');
    buf[at] = static_cast<char>(v & 0xFFu);
    buf[at + 1] = static_cast<char>((v >> 8) & 0xFFu);
    buf[at + 2] = static_cast<char>((v >> 16) & 0xFFu);
    buf[at + 3] = static_cast<char>((v >> 24) & 0xFFu);
}

quint32 getLe32(const QByteArray &buf, int at)
{
    const unsigned char *p = reinterpret_cast<const unsigned char *>(buf.constData()) + at;
    return static_cast<quint32>(p[0]) | (static_cast<quint32>(p[1]) << 8)
         | (static_cast<quint32>(p[2]) << 16) | (static_cast<quint32>(p[3]) << 24);
}

// 假目标内存：一段扁平字节数组，read/write 按绝对地址偏移。
// 布局：控制块@0（头24B + 1个上行描述符24B = 48B），环形缓冲@0x1000。
class FakeMemory final : public IRttMemoryAccess
{
public:
    QByteArray mem;   // 大小覆盖 0x1000 + ring size

    QByteArray read(quint32 address, int len) override
    {
        const qint64 at = address;
        if (at < 0 || at >= mem.size())
            return {};
        return mem.mid(static_cast<int>(at), len);
    }
    bool write(quint32 address, const QByteArray &data) override
    {
        const qint64 at = address;
        if (at < 0 || at + data.size() > mem.size())
            return false;
        for (int i = 0; i < data.size(); ++i)
            mem[static_cast<int>(at) + i] = data[i];
        return true;
    }
};

// 构造一个合法控制块：ID + maxUp=1/maxDown=0 + 上行描述符(size=8, WrOff=6, RdOff=2)。
FakeMemory makeMemory(quint32 rd = 2, quint32 wr = 6)
{
    FakeMemory fm;
    fm.mem.fill('\0', 0x1000 + 8);
    fm.mem.replace(0, 10, QByteArray("SEGGER RTT"));
    fm.mem[10] = '\0';
    putLe32(fm.mem, 16, 1);          // MaxNumUpBuffers
    putLe32(fm.mem, 20, 0);          // MaxNumDownBuffers
    putLe32(fm.mem, 24 + 4, 0x1000); // pBuffer
    putLe32(fm.mem, 24 + 8, 8);      // SizeOfBuffer
    putLe32(fm.mem, 24 + 12, wr);    // WrOff
    putLe32(fm.mem, 24 + 16, rd);    // RdOff
    // ring 内容 00..07
    for (int i = 0; i < 8; ++i)
        fm.mem[0x1000 + i] = static_cast<char>(i);
    return fm;
}

RttAttachOptions fixedOptions()
{
    RttAttachOptions o;
    o.mode = RttAttachOptions::Mode::FixedAddress;
    o.controlBlockAddress = 0;
    o.upChannel = 0;
    o.pollIntervalMs = 10;
    return o;
}

} // namespace

class TestRttLink : public QObject
{
    Q_OBJECT

private slots:
    void openReadsControlBlockAndEmitsState();
    void pollDeliversBytesAndAdvancesRdOff();
    void wrapAroundDelivery();
    void emptyBufferDeliversNothing();
    void rejectsBadPortAndBadControlBlock();
    void closeStopsPolling();
    void availablePortNamesReflectChannels();
    void scanRangeFindsControlBlock();
};

void TestRttLink::openReadsControlBlockAndEmitsState()
{
    FakeMemory fm = makeMemory();
    RttLink link(&fm);
    link.setAttachOptions(fixedOptions());
    QSignalSpy stateSpy(&link, &ISerialLink::stateChanged);
    QVERIFY(link.open(QStringLiteral("RTT:0"), 0));
    QCOMPARE(link.isOpen(), true);
    QCOMPARE(stateSpy.count(), 1);
    QCOMPARE(stateSpy.at(0).at(0).toBool(), true);
    link.close();
}

void TestRttLink::pollDeliversBytesAndAdvancesRdOff()
{
    FakeMemory fm = makeMemory(2, 6);   // [2,6) = 02 03 04 05
    RttLink link(&fm);
    link.setAttachOptions(fixedOptions());
    QSignalSpy bytesSpy(&link, &ISerialLink::bytesReceived);
    QVERIFY(link.open(QStringLiteral("RTT:0"), 0));
    QTRY_COMPARE(bytesSpy.count(), 1);
    const QByteArray got = bytesSpy.at(0).at(0).toByteArray();
    QCOMPARE(got, QByteArray::fromHex("02030405"));
    // RdOff 推进到 6（=原 rd 2 + 4 字节）
    QCOMPARE(getLe32(fm.mem, 24 + 16), quint32(6));
    link.close();
}

void TestRttLink::wrapAroundDelivery()
{
    FakeMemory fm = makeMemory(6, 2);   // 回绕 [6,8)+[0,2) = 06 07 00 01
    RttLink link(&fm);
    link.setAttachOptions(fixedOptions());
    QSignalSpy bytesSpy(&link, &ISerialLink::bytesReceived);
    QVERIFY(link.open(QStringLiteral("RTT:0"), 0));
    QTRY_COMPARE(bytesSpy.count(), 1);
    QCOMPARE(bytesSpy.at(0).at(0).toByteArray(), QByteArray::fromHex("06070001"));
    // RdOff 推进到 (6+4)%8 = 2
    QCOMPARE(getLe32(fm.mem, 24 + 16), quint32(2));
    link.close();
}

void TestRttLink::emptyBufferDeliversNothing()
{
    FakeMemory fm = makeMemory(3, 3);   // rd==wr 空
    RttLink link(&fm);
    link.setAttachOptions(fixedOptions());
    QSignalSpy bytesSpy(&link, &ISerialLink::bytesReceived);
    QVERIFY(link.open(QStringLiteral("RTT:0"), 0));
    QTest::qWait(60);   // 数个轮询 tick
    QCOMPARE(bytesSpy.count(), 0);
    link.close();
}

void TestRttLink::rejectsBadPortAndBadControlBlock()
{
    FakeMemory fm = makeMemory();
    RttLink link(&fm);
    link.setAttachOptions(fixedOptions());
    QSignalSpy errSpy(&link, &ISerialLink::errorOccurred);
    QVERIFY(!link.open(QStringLiteral("COM5"), 115200));   // 非 RTT 端口名
    QCOMPARE(errSpy.count(), 1);
    QCOMPARE(link.isOpen(), false);

    // 坏控制块 ID
    FakeMemory bad = makeMemory();
    bad.mem[0] = 'X';
    RttLink link2(&bad);
    link2.setAttachOptions(fixedOptions());
    QVERIFY(!link2.open(QStringLiteral("RTT:0"), 0));
    QVERIFY(!link2.lastError().isEmpty());
}

void TestRttLink::closeStopsPolling()
{
    FakeMemory fm = makeMemory(2, 6);
    RttLink link(&fm);
    link.setAttachOptions(fixedOptions());
    QSignalSpy bytesSpy(&link, &ISerialLink::bytesReceived);
    QVERIFY(link.open(QStringLiteral("RTT:0"), 0));
    QTRY_COMPARE(bytesSpy.count(), 1);
    const int before = bytesSpy.count();
    link.close();
    QTest::qWait(60);
    QCOMPARE(bytesSpy.count(), before);   // 停止后不再投递
}

void TestRttLink::availablePortNamesReflectChannels()
{
    FakeMemory fm = makeMemory();
    RttLink link(&fm);
    const QStringList names = link.availablePortNames();
    QVERIFY(names.contains(QStringLiteral("RTT:0")));
}

void TestRttLink::scanRangeFindsControlBlock()
{
    // 控制块放 0x200，环形缓冲放 0x1000；ScanRange 扫描 0..0x300 找到它。
    FakeMemory fm;
    fm.mem.fill('\0', 0x1000 + 8);
    const int cb = 0x200;
    fm.mem.replace(cb, 10, QByteArray("SEGGER RTT"));
    fm.mem[cb + 10] = '\0';
    putLe32(fm.mem, cb + 16, 1);            // maxUp
    putLe32(fm.mem, cb + 20, 0);            // maxDown
    putLe32(fm.mem, cb + 24 + 4, 0x1000);   // pBuffer
    putLe32(fm.mem, cb + 24 + 8, 8);        // size
    putLe32(fm.mem, cb + 24 + 12, 6);       // WrOff
    putLe32(fm.mem, cb + 24 + 16, 2);       // RdOff
    for (int i = 0; i < 8; ++i)
        fm.mem[0x1000 + i] = static_cast<char>(i);

    RttLink link(&fm);
    RttAttachOptions o = fixedOptions();
    o.mode = RttAttachOptions::Mode::ScanRange;
    o.scanStart = 0;
    o.scanLength = 0x300;
    link.setAttachOptions(o);
    QSignalSpy bytesSpy(&link, &ISerialLink::bytesReceived);
    QVERIFY2(link.open(QStringLiteral("RTT:0"), 0), qPrintable(link.lastError()));
    QTRY_COMPARE(bytesSpy.count(), 1);
    QCOMPARE(bytesSpy.at(0).at(0).toByteArray(), QByteArray::fromHex("02030405"));
    link.close();
}

QTEST_MAIN(TestRttLink)
#include "test_rtt_link.moc"
