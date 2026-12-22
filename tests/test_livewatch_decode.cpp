// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Live Watch（D1 调试深度）离线用例：
//   - 按类型解码录制字节流（整型/浮点/布尔/字符/数组/字符串/大小端）。
//   - 两帧差分：变化/未变/无效不虚报。
//   - 越界/非法类型/空表容错不崩。
// 全部纯 domain 函数，不依赖探针/IO；真机读 RAM 与 DWARF 符号定位属 R 类，不在此处虚报。

#include "livewatch_decode.h"

#include <QtTest>

using namespace McuPack::Domain;

namespace {

// 构造一段镜像：在小端 at 处写 4 字节。
QByteArray imageWithLe32(quint32 v)
{
    QByteArray m(8, '\0');
    m[0] = static_cast<char>(v & 0xFFu);
    m[1] = static_cast<char>((v >> 8) & 0xFFu);
    m[2] = static_cast<char>((v >> 16) & 0xFFu);
    m[3] = static_cast<char>((v >> 24) & 0xFFu);
    return m;
}

} // namespace

class TestLivewatchDecode : public QObject
{
    Q_OBJECT

private slots:
    void decodesUnsignedIntegers();
    void decodesSignedIntegersWithSignExtension();
    void decodesFloatsAndDoubles();
    void decodesBoolAndChar();
    void decodesBigEndian();
    void decodesArray();
    void decodesAsciiZFiltersControlBytes();
    void rejectsOutOfRangeAndInvalidType();
    void diffMarksOnlyChangedValidVars();
    void diffImagesMatchesFrameDiff();
    void decodesFrameInOrder();
};

void TestLivewatchDecode::decodesUnsignedIntegers()
{
    QByteArray m(8, '\0');
    m[0] = char(0xFE);                 // U8 = 254
    m[1] = 0x34; m[2] = 0x12;          // U16 LE = 0x1234 = 4660
    WatchVar v8; v8.name = QStringLiteral("u8"); v8.kind = WatchKind::U8; v8.addr = 0;
    WatchVar v16; v16.name = QStringLiteral("u16"); v16.kind = WatchKind::U16; v16.addr = 1;
    WatchValue r8 = decodeWatchVar(m, v8);
    WatchValue r16 = decodeWatchVar(m, v16);
    QVERIFY(r8.valid);
    QCOMPARE(r8.text, QStringLiteral("254"));
    QVERIFY(r16.valid);
    QCOMPARE(r16.text, QStringLiteral("4660"));

    WatchVar v32; v32.kind = WatchKind::U32; v32.addr = 0;
    QCOMPARE(decodeWatchVar(imageWithLe32(0x89ABCDEFu), v32).text, QStringLiteral("2309737967"));
}

void TestLivewatchDecode::decodesSignedIntegersWithSignExtension()
{
    QByteArray m(8, '\0');
    m[0] = char(0xFF);   // I8 = -1
    m[1] = 0x00; m[2] = char(0x80);   // I16 LE = 0x8000 = -32768
    WatchVar v8; v8.kind = WatchKind::I8; v8.addr = 0;
    WatchVar v16; v16.kind = WatchKind::I16; v16.addr = 1;
    QCOMPARE(decodeWatchVar(m, v8).text, QStringLiteral("-1"));
    QCOMPARE(decodeWatchVar(m, v16).text, QStringLiteral("-32768"));
}

void TestLivewatchDecode::decodesFloatsAndDoubles()
{
    // 1.5f 的位模式 0x3FC00000；1.5 的 double 位模式 0x3FF8000000000000。
    WatchVar vf; vf.kind = WatchKind::F32; vf.addr = 0;
    QCOMPARE(decodeWatchVar(imageWithLe32(0x3FC00000u), vf).text, QStringLiteral("1.5"));

    QByteArray d(8, '\0');
    const quint64 bits = 0x3FF8000000000000ULL;
    for (int i = 0; i < 8; ++i)
        d[i] = static_cast<char>((bits >> (8 * i)) & 0xFFu);
    WatchVar vd; vd.kind = WatchKind::F64; vd.addr = 0;
    QCOMPARE(decodeWatchVar(d, vd).text, QStringLiteral("1.5"));
}

void TestLivewatchDecode::decodesBoolAndChar()
{
    QByteArray m(2, '\0');
    m[0] = 0x01;   // bool true
    m[1] = 'A';    // char 'A'
    WatchVar vb; vb.kind = WatchKind::Bool; vb.addr = 0;
    WatchVar vc; vc.kind = WatchKind::Char; vc.addr = 1;
    QCOMPARE(decodeWatchVar(m, vb).text, QStringLiteral("true"));
    QCOMPARE(decodeWatchVar(m, vc).text, QStringLiteral("A"));

    m[0] = 0;
    m[1] = 0x01;   // 控制字节 → 0x01
    QCOMPARE(decodeWatchVar(m, vb).text, QStringLiteral("false"));
    QCOMPARE(decodeWatchVar(m, vc).text, QStringLiteral("0x01"));
}

void TestLivewatchDecode::decodesBigEndian()
{
    QByteArray m(2, '\0');
    m[0] = 0x12; m[1] = 0x34;   // BE U16 = 0x1234
    WatchVar v; v.kind = WatchKind::U16; v.addr = 0; v.littleEndian = false;
    QCOMPARE(decodeWatchVar(m, v).text, QStringLiteral("4660"));
}

void TestLivewatchDecode::decodesArray()
{
    QByteArray m(4, '\0');
    m[0] = 1; m[1] = 2; m[2] = 3; m[3] = 4;
    WatchVar v; v.kind = WatchKind::U8; v.addr = 0; v.count = 4;
    WatchValue r = decodeWatchVar(m, v);
    QVERIFY(r.valid);
    QCOMPARE(r.text, QStringLiteral("[1, 2, 3, 4]"));
    QCOMPARE(r.raw.size(), 4);
}

void TestLivewatchDecode::decodesAsciiZFiltersControlBytes()
{
    QByteArray m(8, '\0');
    const char s[] = "he\x01llo";   // 'h','e',0x01,'l','l','o',0
    for (int i = 0; i < 7; ++i)
        m[i] = s[i];
    WatchVar v; v.kind = WatchKind::AsciiZ; v.addr = 0; v.count = 8;
    WatchValue r = decodeWatchVar(m, v);
    QVERIFY(r.valid);
    QCOMPARE(r.text, QStringLiteral("hello"));   // 控制字节被过滤
}

void TestLivewatchDecode::rejectsOutOfRangeAndInvalidType()
{
    QByteArray m(2, '\0');
    WatchVar v; v.kind = WatchKind::U32; v.addr = 0;   // 需 4 字节，只有 2
    QVERIFY(!decodeWatchVar(m, v).valid);
    v.addr = 0xFFFFFFF0u;   // 大到 int 会溢出/越界
    QVERIFY(!decodeWatchVar(m, v).valid);

    WatchVar bad; bad.kind = static_cast<WatchKind>(99); bad.addr = 0;
    QVERIFY(!decodeWatchVar(m, bad).valid);

    WatchVar astray; astray.kind = WatchKind::AsciiZ; astray.addr = 0xFFFFFFF0u; astray.count = 8;
    QVERIFY(!decodeWatchVar(m, astray).valid);
}

void TestLivewatchDecode::diffMarksOnlyChangedValidVars()
{
    QByteArray a(4, '\0');
    QByteArray b(4, '\0');
    a[0] = 10; b[0] = 10;   // v1 不变
    a[1] = 20; b[1] = 21;   // v2 变化
    WatchVar v1; v1.name = QStringLiteral("v1"); v1.kind = WatchKind::U8; v1.addr = 0;
    WatchVar v2; v2.name = QStringLiteral("v2"); v2.kind = WatchKind::U8; v2.addr = 1;
    WatchVar v3; v3.name = QStringLiteral("v3"); v3.kind = WatchKind::U32; v3.addr = 2; // 越界无效
    const QVector<WatchVar> vars{v1, v2, v3};
    const QVector<WatchDelta> d = diffWatchImages(a, b, vars);
    QCOMPARE(d.size(), 3);
    QVERIFY(d[0].valid);  QVERIFY(!d[0].changed);
    QVERIFY(d[1].valid);  QVERIFY(d[1].changed);
    QCOMPARE(d[1].oldText, QStringLiteral("20"));
    QCOMPARE(d[1].newText, QStringLiteral("21"));
    QVERIFY(!d[2].valid); QVERIFY(!d[2].changed);   // 无效项不虚报为变化
    QCOMPARE(d[2].name, QStringLiteral("v3"));
}

void TestLivewatchDecode::diffImagesMatchesFrameDiff()
{
    QByteArray a(1, '\0');
    QByteArray b(1, '\0');
    a[0] = 1; b[0] = 2;
    WatchVar v; v.name = QStringLiteral("x"); v.kind = WatchKind::U8; v.addr = 0;
    const QVector<WatchVar> vars{v};
    const QVector<WatchDelta> fromImages = diffWatchImages(a, b, vars);
    const QVector<WatchDelta> fromFrames = diffWatchFrames(decodeWatchFrame(a, vars),
                                                           decodeWatchFrame(b, vars));
    QCOMPARE(fromImages.size(), fromFrames.size());
    QVERIFY(fromImages[0].changed == fromFrames[0].changed);
}

void TestLivewatchDecode::decodesFrameInOrder()
{
    QByteArray m(2, '\0');
    m[0] = 7; m[1] = 9;
    WatchVar a; a.name = QStringLiteral("a"); a.kind = WatchKind::U8; a.addr = 0;
    WatchVar b; b.name = QStringLiteral("b"); b.kind = WatchKind::U8; b.addr = 1;
    const WatchFrame f = decodeWatchFrame(m, QVector<WatchVar>{a, b});
    QCOMPARE(f.values.size(), 2);
    QCOMPARE(f.values[0].text, QStringLiteral("7"));
    QCOMPARE(f.values[1].text, QStringLiteral("9"));
}

QTEST_MAIN(TestLivewatchDecode)
#include "test_livewatch_decode.moc"
