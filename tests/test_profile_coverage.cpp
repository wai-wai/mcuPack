// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 档案覆盖度诊断（阶段一 T1.1）离线用例：假档案 + 假器件断言三分类与聚合计数。
// 判定语义复用 ICoreProfile::evaluate，这里只验 analyzeCoverage 的分类/计数正确。

#include "profile_coverage.h"

#include <QtTest>

using namespace McuPack;

namespace {

// 最小假档案：只认 header 含 token 的器件；blockAll=true 时认领但给出 error。
// 其余纯虚方法给最小实现（覆盖度诊断不调用它们，但类必须可实例化）。
class StubProfile : public Domain::ICoreProfile
{
public:
    StubProfile(QString id, QString token, bool block)
        : m_id(std::move(id)), m_token(std::move(token)), m_block(block) {}

    QString id() const override { return m_id; }
    Domain::CoreSupport evaluate(const Domain::DeviceDescriptor &dev) const override
    {
        const bool match = dev.compileHeader.contains(m_token);
        return {match, match && m_block ? QStringLiteral("超出主频上限") : QString()};
    }
    QString coreHeader() const override { return QStringLiteral("core_cm3.h"); }
    Domain::ProcessorProfile processor() const override { return {}; }
    QString systemHeaderName() const override { return QStringLiteral("system_stub.h"); }
    QString systemHeaderSource(const QString &) const override { return {}; }
    QString systemClockSource(const QString &, quint32, const QString &) const override { return {}; }
    quint32 maxClockHz() const override { return 72000000u; }
    QString gpioPortRange() const override { return QStringLiteral("ABCDEFG"); }
    QStringList gpioInitLines(const QString &, const QString &, int, unsigned) const override { return {}; }
    QVector<Domain::UartPlan> uartPlans() const override { return {}; }
    Domain::UartCode uartCode(const Domain::UartPlan &) const override { return {}; }

private:
    QString m_id;
    QString m_token;
    bool m_block;
};

Domain::DeviceDescriptor device(const QString &name, const QString &header)
{
    Domain::DeviceDescriptor d;
    d.name = name;
    d.vendor = QStringLiteral("ST");
    d.family = QStringLiteral("STM32F1 Series");
    d.compileHeader = header;
    return d;
}

} // namespace

class TestProfileCoverage : public QObject
{
    Q_OBJECT

private slots:
    void classifyCoveredBlockedNoProfile();
    void aggregateCounts();
    void emptyInputs();
    void firstMatchWins();
    void nullProfileSkipped();
};

void TestProfileCoverage::classifyCoveredBlockedNoProfile()
{
    const StubProfile ok(QStringLiteral("cm3-f1"), QStringLiteral("f1.h"), false);
    const StubProfile blocked(QStringLiteral("cm3-f1-fast"), QStringLiteral("f1fast.h"), true);
    const QVector<const Domain::ICoreProfile *> profiles{&ok, &blocked};

    const Domain::DeviceDescriptor covered = device(QStringLiteral("A"), QStringLiteral("f1.h"));
    const Domain::DeviceDescriptor blockedDev = device(QStringLiteral("B"), QStringLiteral("f1fast.h"));
    const Domain::DeviceDescriptor none = device(QStringLiteral("C"), QStringLiteral("unknown.h"));

    const auto r = Domain::analyzeCoverage({covered, blockedDev, none}, profiles);
    QCOMPARE(r.entries.size(), 3);
    QVERIFY(r.entries[0].covered());
    QCOMPARE(r.entries[0].profileId, QStringLiteral("cm3-f1"));
    QVERIFY(r.entries[0].blockReason.isEmpty());
    QVERIFY(!r.entries[1].covered());
    QCOMPARE(r.entries[1].profileId, QStringLiteral("cm3-f1-fast"));
    QCOMPARE(r.entries[1].blockReason, QStringLiteral("超出主频上限"));
    QVERIFY(!r.entries[2].covered());
    QVERIFY(r.entries[2].profileId.isEmpty());
    QCOMPARE(r.entries[2].deviceName, QStringLiteral("C"));
}

void TestProfileCoverage::aggregateCounts()
{
    const StubProfile ok(QStringLiteral("cm3-f1"), QStringLiteral("f1.h"), false);
    const StubProfile blocked(QStringLiteral("cm3-f1-fast"), QStringLiteral("f1fast.h"), true);
    const QVector<const Domain::ICoreProfile *> profiles{&ok, &blocked};

    const auto r = Domain::analyzeCoverage(
        {device(QStringLiteral("A"), QStringLiteral("f1.h")),
         device(QStringLiteral("B"), QStringLiteral("f1.h")),
         device(QStringLiteral("C"), QStringLiteral("f1fast.h")),
         device(QStringLiteral("D"), QStringLiteral("none.h"))}, profiles);
    QCOMPARE(r.total, 4);
    QCOMPARE(r.covered, 2);
    QCOMPARE(r.blocked, 1);
    QCOMPARE(r.noProfile, 1);
    QCOMPARE(r.covered + r.blocked + r.noProfile, r.total);
}

void TestProfileCoverage::emptyInputs()
{
    const StubProfile ok(QStringLiteral("cm3-f1"), QStringLiteral("f1.h"), false);
    const QVector<const Domain::ICoreProfile *> profiles{&ok};
    QVERIFY(Domain::analyzeCoverage({}, profiles).total == 0);

    const auto r = Domain::analyzeCoverage({device(QStringLiteral("A"), QStringLiteral("f1.h"))}, {});
    QCOMPARE(r.total, 1);
    QCOMPARE(r.noProfile, 1);
    QVERIFY(r.entries[0].profileId.isEmpty());
}

void TestProfileCoverage::firstMatchWins()
{
    const StubProfile first(QStringLiteral("first"), QStringLiteral("f1.h"), false);
    const StubProfile second(QStringLiteral("second"), QStringLiteral("f1.h"), true);
    const QVector<const Domain::ICoreProfile *> profiles{&first, &second};
    const auto r = Domain::analyzeCoverage({device(QStringLiteral("A"), QStringLiteral("f1.h"))}, profiles);
    QCOMPARE(r.entries[0].profileId, QStringLiteral("first"));
    QVERIFY(r.entries[0].covered());
    QCOMPARE(r.covered, 1);
}

void TestProfileCoverage::nullProfileSkipped()
{
    const StubProfile ok(QStringLiteral("cm3-f1"), QStringLiteral("f1.h"), false);
    const QVector<const Domain::ICoreProfile *> profiles{nullptr, &ok};
    const auto r = Domain::analyzeCoverage({device(QStringLiteral("A"), QStringLiteral("f1.h"))}, profiles);
    QCOMPARE(r.covered, 1);
    QCOMPARE(r.entries[0].profileId, QStringLiteral("cm3-f1"));
}

QTEST_MAIN(TestProfileCoverage)
#include "test_profile_coverage.moc"
