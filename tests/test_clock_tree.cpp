// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.6：时钟树计算纯函数单测。
// 事实口径取自 cm3_f1_clock.cpp / cm4_f4_clock.cpp（72M / 168M 目标档）：
//   F1: 8MHz×9=72, AHB=1, APB2=1, APB1=2 → 72/72/36, TIM1=72, TIM2=72
//   F4: 8MHz÷4×168÷2=168, AHB=1, APB2=2, APB1=4 → 168/84/42, TIM1=168, TIM2=84
// 纯离线断言，不依赖真工具链/真机。

#include <QtTest>

#include "clock_tree.h"

using namespace McuPack::Domain;

namespace {

ClockInput f1Input(quint32 hseHz, quint32 mul)
{
    ClockInput in;
    in.hseHz = hseHz;
    in.pllMul = mul;
    in.apb1Div = 2u;   // F1 默认 APB1=÷2（36 MHz）
    return in;
}

ClockInput f4Input(quint32 hseHz, quint32 m, quint32 n, quint32 p)
{
    ClockInput in;
    in.hseHz = hseHz;
    in.pllM = m;
    in.pllN = n;
    in.pllP = p;
    in.apb1Div = 4u;   // F4 默认 APB1=÷4（42 MHz）
    in.apb2Div = 2u;   // F4 默认 APB2=÷2（84 MHz）
    return in;
}

bool hasError(const ClockTreeResult &r, const QString &keyword)
{
    for (const QString &e : r.errors)
        if (e.contains(keyword))
            return true;
    return false;
}

} // namespace

class TestClockTree : public QObject
{
    Q_OBJECT

private slots:
    void f1FamilyRulesAreFromArchive();
    void f4FamilyRulesAreFromArchive();
    void divisorEncodingSets();
    void f1EightMhzNineMulReaches72();
    void f1TwelveMhzSixMulReaches72();
    void f1MulOutOfRange();
    void f1ZeroHseRejected();
    void f1Apb1LimitEnforced();
    void f4EightMhzMnpReaches168();
    void f4MnpOutOfRange();
    void f4POnlyEvenFourChoices();
    void f4VcoRangeEnforced();
    void timerClockDoublingRule();
    void invalidClockDividersRejected();
    void overflowDoesNotWrap();
    void describeIsHumanReadable();
};

void TestClockTree::f1FamilyRulesAreFromArchive()
{
    const ClockLimits l = f1ClockLimits();
    QCOMPARE(l.label, QStringLiteral("F1"));
    QVERIFY(l.pllKind == PllKind::Mul);
    QCOMPARE(l.maxSysclkHz, 72000000u);
    QCOMPARE(l.maxPclk1Hz, 36000000u);
    QCOMPARE(l.maxPclk2Hz, 72000000u);
    QCOMPARE(l.mulMin, 2u);
    QCOMPARE(l.mulMax, 16u);
}

void TestClockTree::f4FamilyRulesAreFromArchive()
{
    const ClockLimits l = f4ClockLimits();
    QCOMPARE(l.label, QStringLiteral("F4"));
    QVERIFY(l.pllKind == PllKind::MNP);
    QCOMPARE(l.maxSysclkHz, 168000000u);
    QCOMPARE(l.maxPclk1Hz, 42000000u);
    QCOMPARE(l.maxPclk2Hz, 84000000u);
    QCOMPARE(l.mMin, 2u);
    QCOMPARE(l.mMax, 63u);
    QCOMPARE(l.nMin, 50u);
    QCOMPARE(l.nMax, 432u);
    QCOMPARE(l.vcoMinHz, 192000000u);
    QCOMPARE(l.vcoMaxHz, 432000000u);
    QCOMPARE(l.vcoInMinHz, 1000000u);
    QCOMPARE(l.vcoInMaxHz, 2000000u);
}

void TestClockTree::divisorEncodingSets()
{
    for (quint32 d : {1u, 2u, 4u, 8u, 16u, 64u, 128u, 256u, 512u})
        QVERIFY2(isValidAhbDiv(d), "AHB 合法分频被拒");
    for (quint32 d : {0u, 3u, 32u, 1024u})
        QVERIFY2(!isValidAhbDiv(d), "AHB 非法分频被放行");
    for (quint32 d : {1u, 2u, 4u, 8u, 16u})
        QVERIFY2(isValidApbDiv(d), "APB 合法分频被拒");
    for (quint32 d : {0u, 3u, 32u, 64u})
        QVERIFY2(!isValidApbDiv(d), "APB 非法分频被放行");
}

void TestClockTree::f1EightMhzNineMulReaches72()
{
    const ClockTreeResult r = computeClockTree(f1Input(8000000u, 9u), f1ClockLimits());
    QVERIFY2(r.valid, qPrintable(r.errors.join(QStringLiteral("；"))));
    QCOMPARE(r.sysclkHz, 72000000u);
    QCOMPARE(r.hclkHz, 72000000u);
    QCOMPARE(r.pclk2Hz, 72000000u);
    QCOMPARE(r.pclk1Hz, 36000000u);
    QCOMPARE(r.tim1ClkHz, 72000000u);
    QCOMPARE(r.tim2ClkHz, 72000000u);
}

void TestClockTree::f1TwelveMhzSixMulReaches72()
{
    // 12 MHz 晶振 ×6 = 72 MHz（此前 12MHz 误配 8MHz 的现场教训）。
    const ClockTreeResult r = computeClockTree(f1Input(12000000u, 6u), f1ClockLimits());
    QVERIFY2(r.valid, qPrintable(r.errors.join(QStringLiteral("；"))));
    QCOMPARE(r.sysclkHz, 72000000u);
    QCOMPARE(r.pclk1Hz, 36000000u);
}

void TestClockTree::f1MulOutOfRange()
{
    for (quint32 mul : {0u, 1u, 17u, 32u}) {
        const ClockTreeResult r = computeClockTree(f1Input(8000000u, mul), f1ClockLimits());
        QVERIFY(!r.valid);
        QVERIFY2(hasError(r, QStringLiteral("倍数")), "倍数越界应报倍数错误");
    }
}

void TestClockTree::f1ZeroHseRejected()
{
    const ClockTreeResult r = computeClockTree(f1Input(0u, 9u), f1ClockLimits());
    QVERIFY(!r.valid);
    QVERIFY(hasError(r, QStringLiteral("HSE")));
}

void TestClockTree::f1Apb1LimitEnforced()
{
    ClockInput in = f1Input(8000000u, 9u);
    in.apb1Div = 1u;   // 72 MHz 落在 APB1 → 超 36 MHz 上限
    const ClockTreeResult r = computeClockTree(in, f1ClockLimits());
    QVERIFY(!r.valid);
    QVERIFY(hasError(r, QStringLiteral("PCLK1")));
    QCOMPARE(r.pclk1Hz, 72000000u);   // 非法时仍给出已算值，便于 UI 显示
}

void TestClockTree::f4EightMhzMnpReaches168()
{
    // 8MHz÷4=2MHz(VCO in)，×168=336MHz(VCO out)，÷2=168MHz — 与 cm4_f4_clock.cpp 一致。
    const ClockTreeResult r = computeClockTree(f4Input(8000000u, 4u, 168u, 2u), f4ClockLimits());
    QVERIFY2(r.valid, qPrintable(r.errors.join(QStringLiteral("；"))));
    QCOMPARE(r.sysclkHz, 168000000u);
    QCOMPARE(r.hclkHz, 168000000u);
    QCOMPARE(r.pclk2Hz, 84000000u);
    QCOMPARE(r.pclk1Hz, 42000000u);
    QCOMPARE(r.tim1ClkHz, 168000000u);   // APB2 ÷2 → ×2
    QCOMPARE(r.tim2ClkHz, 84000000u);    // APB1 ÷4 → ×2
}

void TestClockTree::f4MnpOutOfRange()
{
    const ClockTreeResult mBad = computeClockTree(f4Input(8000000u, 1u, 168u, 2u), f4ClockLimits());
    QVERIFY(!mBad.valid);
    QVERIFY(hasError(mBad, QStringLiteral("M=")));

    const ClockTreeResult nBad = computeClockTree(f4Input(8000000u, 4u, 49u, 2u), f4ClockLimits());
    QVERIFY(!nBad.valid);
    QVERIFY(hasError(nBad, QStringLiteral("N=")));
}

void TestClockTree::f4POnlyEvenFourChoices()
{
    for (quint32 p : {1u, 3u, 5u, 16u}) {
        const ClockTreeResult r = computeClockTree(f4Input(8000000u, 4u, 168u, p), f4ClockLimits());
        QVERIFY(!r.valid);
        QVERIFY2(hasError(r, QStringLiteral("P=")), "非法 P 应报 P 错误");
    }
    QVERIFY(computeClockTree(f4Input(8000000u, 8u, 336u, 4u), f4ClockLimits()).valid);
    QVERIFY(computeClockTree(f4Input(8000000u, 4u, 168u, 8u), f4ClockLimits()).valid);
}

void TestClockTree::f4VcoRangeEnforced()
{
    // M=2 时 VCO in=4MHz 超 2MHz 上限（既有档案优先 2MHz / 其次 1MHz）。
    const ClockTreeResult inBad = computeClockTree(f4Input(8000000u, 2u, 168u, 2u), f4ClockLimits());
    QVERIFY(!inBad.valid);
    QVERIFY(hasError(inBad, QStringLiteral("VCO 输入")));

    // N=50、VCO in=2MHz → 100MHz < 192MHz 下限。
    const ClockTreeResult outBad = computeClockTree(f4Input(8000000u, 4u, 50u, 2u), f4ClockLimits());
    QVERIFY(!outBad.valid);
    QVERIFY(hasError(outBad, QStringLiteral("VCO 输出")));
}

void TestClockTree::timerClockDoublingRule()
{
    // AHB=÷2、APB1=÷1 → PCLK1=HCLK，TIM2=PCLK1（不分频时 ×1）。
    ClockInput in = f1Input(8000000u, 9u);
    in.ahbDiv = 2u;
    in.apb1Div = 1u;
    in.apb2Div = 1u;
    const ClockTreeResult r = computeClockTree(in, f1ClockLimits());
    QVERIFY2(r.valid, qPrintable(r.errors.join(QStringLiteral("；"))));
    QCOMPARE(r.hclkHz, 36000000u);
    QCOMPARE(r.pclk1Hz, 36000000u);
    QCOMPARE(r.tim2ClkHz, 36000000u);   // APB1 ÷1 → TIM 时钟不倍增
    QCOMPARE(r.tim1ClkHz, 36000000u);
}

void TestClockTree::invalidClockDividersRejected()
{
    ClockInput in = f1Input(8000000u, 9u);
    in.ahbDiv = 3u;
    QVERIFY(hasError(computeClockTree(in, f1ClockLimits()), QStringLiteral("AHB")));

    in = f1Input(8000000u, 9u);
    in.apb2Div = 0u;
    const ClockTreeResult r = computeClockTree(in, f1ClockLimits());
    QVERIFY(hasError(r, QStringLiteral("APB2")));
    QCOMPARE(r.hclkHz, 72000000u);   // AHB 合法 → HCLK 仍算出
    QCOMPARE(r.pclk2Hz, 0u);         // 除零防御：非法分频不参与除法
}

void TestClockTree::overflowDoesNotWrap()
{
    ClockInput in;
    in.hseHz = 0xFFFFFFFFu;
    in.pllMul = 16u;
    const ClockTreeResult r = computeClockTree(in, f1ClockLimits());
    QVERIFY(!r.valid);
    QVERIFY(hasError(r, QStringLiteral("溢出")));
    QVERIFY(r.sysclkHz <= f1ClockLimits().maxSysclkHz || r.sysclkHz == 0u);
}

void TestClockTree::describeIsHumanReadable()
{
    const ClockTreeResult r = computeClockTree(f1Input(8000000u, 9u), f1ClockLimits());
    const QString text = describeClockTree(r);
    QVERIFY(text.contains(QStringLiteral("SYSCLK 72 MHz")));
    QVERIFY(text.contains(QStringLiteral("PCLK1 36 MHz")));
    QVERIFY(!text.contains(QStringLiteral("非法")));

    const ClockTreeResult bad = computeClockTree(f1Input(8000000u, 1u), f1ClockLimits());
    QVERIFY(describeClockTree(bad).contains(QStringLiteral("非法")));
}

QTEST_MAIN(TestClockTree)
#include "test_clock_tree.moc"
