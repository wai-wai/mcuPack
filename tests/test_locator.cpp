// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 产物路径解析（v2.29）。纯文件系统判断，不依赖 IDE，所以能脱机跑。
// 它盯的是 v2.27 审计第 6 条：Run 配置硬拼 buildDir/projectName "碰巧对"。

#include "executable_locator.h"

#include <QTemporaryDir>
#include <QtTest>

using McuPack::App::locateExecutable;

class TestLocator : public QObject
{
    Q_OBJECT

private slots:
    void prefersBuildTargetInfo();
    void fallsBackToElfSuffix();
    void fallsBackToNoSuffix();
    void targetInfoMustExistToWin();
    void reportsExpectedPathWhenNothingBuilt();
    void emptyProjectNameIsEmpty();
    void describeSaysBuildOnce();
};

namespace {

void touch(const QString &path)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("x");
}

} // namespace

void TestLocator::prefersBuildTargetInfo()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString buildDir = dir.path();
    touch(buildDir + QStringLiteral("/stm32f103ze.elf"));
    const QString target = buildDir + QStringLiteral("/custom-name.elf");
    touch(target);

    const auto loc = locateExecutable(buildDir, QStringLiteral("stm32f103ze"), target);
    QVERIFY(loc.found());
    QCOMPARE(loc.path, target);          // 构建系统说了算
    QCOMPARE(loc.source, QStringLiteral("buildTargetInfo"));
}

void TestLocator::fallsBackToElfSuffix()
{
    QTemporaryDir dir;
    const QString buildDir = dir.path();
    touch(buildDir + QStringLiteral("/stm32f103ze.elf"));

    const auto loc = locateExecutable(buildDir, QStringLiteral("stm32f103ze"));
    QVERIFY(loc.found());
    QCOMPARE(loc.source, QStringLiteral("elfSuffix"));
    QVERIFY(loc.path.endsWith(QStringLiteral("stm32f103ze.elf")));
}

void TestLocator::fallsBackToNoSuffix()
{
    // 旧工程：生成器还没给 target 设 SUFFIX 时产物没有后缀
    QTemporaryDir dir;
    const QString buildDir = dir.path();
    touch(buildDir + QStringLiteral("/stm32f103ze"));

    const auto loc = locateExecutable(buildDir, QStringLiteral("stm32f103ze"));
    QVERIFY(loc.found());
    QCOMPARE(loc.source, QStringLiteral("noSuffix"));
}

void TestLocator::targetInfoMustExistToWin()
{
    // CMake 插件给了 targetFilePath，但还没构建过：不能直接采信，
    // 否则后面 disabledReason 会一直说"没产物"却连退路都不试
    QTemporaryDir dir;
    const QString buildDir = dir.path();
    touch(buildDir + QStringLiteral("/stm32f103ze.elf"));

    const auto loc = locateExecutable(buildDir, QStringLiteral("stm32f103ze"),
                                      buildDir + QStringLiteral("/not-built-yet.elf"));
    QVERIFY(loc.found());
    QCOMPARE(loc.source, QStringLiteral("elfSuffix"));
}

void TestLocator::reportsExpectedPathWhenNothingBuilt()
{
    QTemporaryDir dir;
    const QString buildDir = dir.path();

    const auto loc = locateExecutable(buildDir, QStringLiteral("stm32f103ze"));
    QVERIFY(!loc.found());
    QCOMPARE(loc.source, QStringLiteral("expected"));
    QVERIFY(loc.path.endsWith(QStringLiteral("stm32f103ze.elf")));
}

void TestLocator::emptyProjectNameIsEmpty()
{
    QTemporaryDir dir;
    const auto loc = locateExecutable(dir.path(), QString(), QString());
    QVERIFY(loc.path.isEmpty());
    QVERIFY(!loc.found());
}

void TestLocator::describeSaysBuildOnce()
{
    QTemporaryDir dir;
    const auto loc = locateExecutable(dir.path(), QStringLiteral("stm32f103ze"));
    QVERIFY(loc.describe().contains(QStringLiteral("Build")));
    QVERIFY(loc.describe().contains(QStringLiteral("stm32f103ze.elf")));
}

QTEST_GUILESS_MAIN(TestLocator)
#include "test_locator.moc"
