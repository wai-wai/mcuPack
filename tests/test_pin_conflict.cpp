// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.5：引脚冲突检测纯函数单测。
// 端口写法归一（GPIOA/A/a）、两类冲突、幂等、无效引脚、跨脚不误报。

#include <QtTest>

#include "pin_conflict.h"

using namespace McuPack::Domain;

namespace {

PinAssignment pin(const QString &port, int n, const QString &fn, unsigned af = 0)
{
    PinAssignment a;
    a.port = port;
    a.pin = n;
    a.function = fn;
    a.af = af;
    return a;
}

} // namespace

class TestPinConflict : public QObject
{
    Q_OBJECT

private slots:
    void normalizePortVariants();
    void normalizePortRejectsInvalid();
    void pinLabelFormatting();
    void noConflictDifferentPins();
    void duplicatePinDetected();
    void afCollisionDetected();
    void gpioVsAfIsAfCollision();
    void idempotentSameFunctionNoConflict();
    void invalidPinsIgnored();
    void stableOrderAndMultipleGroups();
    void describeConflictReadable();
};

void TestPinConflict::normalizePortVariants()
{
    QCOMPARE(normalizePort(QStringLiteral("GPIOA")), QStringLiteral("A"));
    QCOMPARE(normalizePort(QStringLiteral("gpioa")), QStringLiteral("A"));
    QCOMPARE(normalizePort(QStringLiteral("A")), QStringLiteral("A"));
    QCOMPARE(normalizePort(QStringLiteral(" a ")), QStringLiteral("A"));
    QCOMPARE(normalizePort(QStringLiteral("GPIOG")), QStringLiteral("G"));
}

void TestPinConflict::normalizePortRejectsInvalid()
{
    QCOMPARE(normalizePort(QString()), QString());
    QCOMPARE(normalizePort(QStringLiteral("GPIO")), QString());   // 无字母
    QCOMPARE(normalizePort(QStringLiteral("AB")), QString());      // 多字母
    QCOMPARE(normalizePort(QStringLiteral("H")), QString());       // 超出 A..G
    QCOMPARE(normalizePort(QStringLiteral("X")), QString());
}

void TestPinConflict::pinLabelFormatting()
{
    QCOMPARE(pinLabel(QStringLiteral("A"), 5), QStringLiteral("PA5"));
    QCOMPARE(pinLabel(QStringLiteral("GPIOA"), 9), QStringLiteral("PA9"));
    QCOMPARE(pinLabel(QStringLiteral("b"), 0), QStringLiteral("PB0"));
    QCOMPARE(pinLabel(QStringLiteral("A"), 15), QStringLiteral("PA15"));
    QCOMPARE(pinLabel(QStringLiteral("A"), 16), QString());   // 越界
    QCOMPARE(pinLabel(QStringLiteral("A"), -1), QString());
    QCOMPARE(pinLabel(QStringLiteral("X"), 1), QString());
}

void TestPinConflict::noConflictDifferentPins()
{
    const QVector<PinAssignment> as{
        pin(QStringLiteral("A"), 5, QStringLiteral("LED")),
        pin(QStringLiteral("A"), 9, QStringLiteral("USART1_TX"), 7),
        pin(QStringLiteral("B"), 0, QStringLiteral("USART1_RX"), 7),
    };
    QCOMPARE(detectPinConflicts(as).size(), 0);
}

void TestPinConflict::duplicatePinDetected()
{
    // 同一脚，两个功能，AF 都为 0（LED 与 KEY 抢占同一 GPIO）
    const QVector<PinAssignment> as{
        pin(QStringLiteral("A"), 5, QStringLiteral("LED")),
        pin(QStringLiteral("GPIOA"), 5, QStringLiteral("KEY")),  // 端口写法不同也应识别
    };
    const QVector<PinConflict> cs = detectPinConflicts(as);
    QCOMPARE(cs.size(), 1);
    QCOMPARE(cs.first().kind, PinConflictKind::DuplicatePin);
    QCOMPARE(cs.first().location, QStringLiteral("PA5"));
    QCOMPARE(cs.first().firstFunction, QStringLiteral("LED"));
    QCOMPARE(cs.first().secondFunction, QStringLiteral("KEY"));
}

void TestPinConflict::afCollisionDetected()
{
    // 同一脚 TX(AF7) 与 SPI_SCK(AF5) 打架
    const QVector<PinAssignment> as{
        pin(QStringLiteral("A"), 9, QStringLiteral("USART1_TX"), 7),
        pin(QStringLiteral("A"), 9, QStringLiteral("SPI1_SCK"), 5),
    };
    const QVector<PinConflict> cs = detectPinConflicts(as);
    QCOMPARE(cs.size(), 1);
    QCOMPARE(cs.first().kind, PinConflictKind::AfCollision);
    QCOMPARE(cs.first().firstAf, 7u);
    QCOMPARE(cs.first().secondAf, 5u);
}

void TestPinConflict::gpioVsAfIsAfCollision()
{
    // 普通 GPIO(0) 与复用功能(AF7) 抢占同一脚 → AF 冲突
    const QVector<PinAssignment> as{
        pin(QStringLiteral("A"), 9, QStringLiteral("LED")),
        pin(QStringLiteral("A"), 9, QStringLiteral("USART1_TX"), 7),
    };
    const QVector<PinConflict> cs = detectPinConflicts(as);
    QCOMPARE(cs.size(), 1);
    QCOMPARE(cs.first().kind, PinConflictKind::AfCollision);
}

void TestPinConflict::idempotentSameFunctionNoConflict()
{
    // 同功能同 AF 重复列出（如多处都声明 USART1_TX@PA9 AF7）→ 幂等，不报
    const QVector<PinAssignment> as{
        pin(QStringLiteral("A"), 9, QStringLiteral("USART1_TX"), 7),
        pin(QStringLiteral("GPIOA"), 9, QStringLiteral("USART1_TX"), 7),
    };
    QCOMPARE(detectPinConflicts(as).size(), 0);
}

void TestPinConflict::invalidPinsIgnored()
{
    const QVector<PinAssignment> as{
        pin(QStringLiteral("A"), -1, QStringLiteral("BAD1")),
        pin(QStringLiteral("A"), 16, QStringLiteral("BAD2")),
        pin(QStringLiteral("X"), 5, QStringLiteral("BAD3")),
        pin(QStringLiteral("A"), 5, QStringLiteral("LED")),
    };
    const QVector<PinConflict> cs = detectPinConflicts(as);
    // 无效项被忽略，只剩一个有效分配 → 无冲突，不崩
    QCOMPARE(cs.size(), 0);
}

void TestPinConflict::stableOrderAndMultipleGroups()
{
    // 两组冲突：按首次出现的 (port,pin) 顺序输出（PA5 先于 PB0）
    const QVector<PinAssignment> as{
        pin(QStringLiteral("A"), 5, QStringLiteral("LED")),
        pin(QStringLiteral("B"), 0, QStringLiteral("KEY")),
        pin(QStringLiteral("A"), 5, QStringLiteral("USART1_TX"), 7),
        pin(QStringLiteral("B"), 0, QStringLiteral("ADC_IN0"), 0),
    };
    const QVector<PinConflict> cs = detectPinConflicts(as);
    QCOMPARE(cs.size(), 2);
    QCOMPARE(cs.at(0).location, QStringLiteral("PA5"));
    QCOMPARE(cs.at(0).kind, PinConflictKind::AfCollision);
    QCOMPARE(cs.at(1).location, QStringLiteral("PB0"));
    // LED(GPIO) vs ADC(AF0)：AF 都为 0，功能不同 → DuplicatePin
    QCOMPARE(cs.at(1).kind, PinConflictKind::DuplicatePin);
}

void TestPinConflict::describeConflictReadable()
{
    PinConflict c;
    c.kind = PinConflictKind::AfCollision;
    c.location = QStringLiteral("PA9");
    c.firstFunction = QStringLiteral("USART1_TX");
    c.firstAf = 7;
    c.secondFunction = QStringLiteral("SPI1_SCK");
    c.secondAf = 5;
    const QString text = describeConflict(c);
    QVERIFY(text.contains(QStringLiteral("PA9")));
    QVERIFY(text.contains(QStringLiteral("USART1_TX")));
    QVERIFY(text.contains(QStringLiteral("AF7")));
    QVERIFY(text.contains(QStringLiteral("复用功能 AF 冲突")));
}

QTEST_MAIN(TestPinConflict)
#include "test_pin_conflict.moc"
