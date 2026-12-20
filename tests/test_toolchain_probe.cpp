// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四后续：ToolchainProbe 的多编译器适配。
// 纯判定用 finalizeReport() 离线断言（不需起进程）；真机部分按安装存在条件跑，
// 未装 Keil/IAR 的环境 QSKIP，不让 CI 因外部工具链缺失而红。

#include <QtTest>

#include "toolchain_probe.h"
#include "toolchain_profile.h"

#include <QDir>
#include <QFileInfo>

using namespace McuPack;
using namespace McuPack::Domain;
using namespace McuPack::Infra;

namespace {

// 填一个"程序齐 + 指定能力"的事实报告，交给 finalizeReport 判定
Infra::ToolchainReport facts(const ToolchainProfile &profile,
                             const QStringList &caps, bool missingProgram = false)
{
    Infra::ToolchainReport r;
    r.profileId = profile.id;
    r.capabilities = caps;
    for (const QString &name : profile.requiredPrograms())
        r.programPaths.insert(name, QStringLiteral("bin/stub"));
    if (missingProgram)
        r.missingPrograms << QStringLiteral("cc");
    return r;
}

QString realAc6Root()
{
    // 真机路径：Keil MDK Plus 5.35 的 ARMCLANG 目录（其下 bin/ 与 lib/armlib/）
    const QString p = QStringLiteral("C:/Keil_v5/ARM/ARMCLANG");
    return QFileInfo::exists(p + QStringLiteral("/bin/armclang.exe")) ? p : QString();
}

QString realIarRoot()
{
    // 真机路径：EWARM 8.2（其下 arm/bin/ 与 arm/lib/）
    const QString p = QStringLiteral("C:/Program Files (x86)/IAR Systems/Embedded Workbench 8.2");
    return QFileInfo::exists(p + QStringLiteral("/arm/bin/iccarm.exe")) ? p : QString();
}

} // namespace

class TestToolchainProbe : public QObject
{
    Q_OBJECT

private slots:
    void gccNeedsSpecsAsBefore();
    void ac6UsesArmlibNotSpecs();
    void iarUsesDlibNotSpecs();
    void missingProgramOverridesCapability();
    void noCapabilityDegradesWithoutNewlibTalk();
    void ac6RealProbe();
    void iarRealProbe();
};

void TestToolchainProbe::gccNeedsSpecsAsBefore()
{
    // 零回归：GCC 仍以 nano/nosys specs 为可用判据
    const ToolchainProfile p = ToolchainProfile::gccArm();
    Infra::ToolchainReport withSpecs = facts(p, {QStringLiteral("nanoSpecs"),
                                                 QStringLiteral("nosysSpecs")});
    Infra::ToolchainProbe::finalizeReport(p, withSpecs);
    QVERIFY(withSpecs.ok);

    Infra::ToolchainReport noSpecs = facts(p, {QStringLiteral("libcNano")});
    Infra::ToolchainProbe::finalizeReport(p, noSpecs);
    QVERIFY(!noSpecs.ok);
    QVERIFY(noSpecs.degradations.contains(
        QStringLiteral("nano.specs 与 nosys.specs 都没有：编译能过但链接会缺 _write 等符号")));
}

void TestToolchainProbe::ac6UsesArmlibNotSpecs()
{
    const ToolchainProfile p = ToolchainProfile::ac6Arm();
    Infra::ToolchainReport r = facts(p, {QStringLiteral("armlib")});
    Infra::ToolchainProbe::finalizeReport(p, r);
    QVERIFY2(r.ok, "AC6 有 armlib + 程序齐应判可用，不再因无 newlib specs 永远 false");
    for (const QString &d : r.degradations)
        QVERIFY2(!d.contains(QStringLiteral("nano.specs")), "不应给 AC6 说 newlib 话术");
    QVERIFY2(!r.degradations.contains(
                 QStringLiteral("运行时库缺失（armlib）：编译可能过但链接会失败")),
             "有 armlib 时不应报运行时库缺失");
}

void TestToolchainProbe::iarUsesDlibNotSpecs()
{
    const ToolchainProfile p = ToolchainProfile::iarArm();
    Infra::ToolchainReport r = facts(p, {QStringLiteral("dlib")});
    Infra::ToolchainProbe::finalizeReport(p, r);
    QVERIFY(r.ok);
    for (const QString &d : r.degradations)
        QVERIFY2(!d.contains(QStringLiteral("nano.specs")), "不应给 IAR 说 newlib 话术");
}

void TestToolchainProbe::missingProgramOverridesCapability()
{
    const ToolchainProfile p = ToolchainProfile::ac6Arm();
    Infra::ToolchainReport r = facts(p, {QStringLiteral("armlib")}, true);
    Infra::ToolchainProbe::finalizeReport(p, r);
    QVERIFY(!r.ok);
}

void TestToolchainProbe::noCapabilityDegradesWithoutNewlibTalk()
{
    const ToolchainProfile p = ToolchainProfile::iarArm();
    Infra::ToolchainReport r = facts(p, {});
    Infra::ToolchainProbe::finalizeReport(p, r);
    QVERIFY(!r.ok);
    QVERIFY(r.degradations.contains(
        QStringLiteral("运行时库缺失（dlib）：编译可能过但链接会失败")));
    for (const QString &d : r.degradations)
        QVERIFY2(!d.contains(QStringLiteral("nano.specs")), "无 newlib 能力时不产生 newlib 话术");
}

void TestToolchainProbe::ac6RealProbe()
{
    const QString root = realAc6Root();
    if (root.isEmpty())
        QSKIP("未装 Keil MDK ARMCLANG，跳过 AC6 真机探测");
    const ToolchainReport r = ToolchainProbe::probe(root, ToolchainProfile::ac6Arm(), 10000);
    QVERIFY2(!r.compilerVersion.isEmpty(), "AC6 --version 应取到版本");
    QVERIFY2(!r.compilerVersion.contains(QStringLiteral("fatal error")),
             "不应把 armclang -dumpfullversion 的错误文本当版本");
    QVERIFY2(r.targetTriple.isEmpty(), "AC6 profile 不探测无意义三元组");
    QVERIFY2(r.ok, qPrintable(QStringLiteral("AC6 真机应判可用：%1").arg(r.summary())));
    QVERIFY(r.capabilities.contains(QStringLiteral("armlib")));
    for (const QString &d : r.degradations)
        QVERIFY2(!d.contains(QStringLiteral("nano.specs")), "AC6 不应出现 newlib 话术");
}

void TestToolchainProbe::iarRealProbe()
{
    const QString root = realIarRoot();
    if (root.isEmpty())
        QSKIP("未装 IAR EWARM，跳过 IAR 真机探测");
    const ToolchainReport r = ToolchainProbe::probe(root, ToolchainProfile::iarArm(), 10000);
    QVERIFY2(!r.compilerVersion.isEmpty(), "IAR --version 应取到版本");
    QVERIFY2(r.compilerVersion.contains(QStringLiteral("IAR")),
             qPrintable(QStringLiteral("版本首行应是 IAR 编译器：%1").arg(r.compilerVersion)));
    QVERIFY2(r.targetTriple.isEmpty(), "IAR profile 不探测三元组");
    QVERIFY2(r.ok, qPrintable(QStringLiteral("IAR 真机应判可用：%1").arg(r.summary())));
    QVERIFY(r.capabilities.contains(QStringLiteral("dlib")));
    for (const QString &d : r.degradations)
        QVERIFY2(!d.contains(QStringLiteral("nano.specs")), "IAR 不应出现 newlib 话术");
}

QTEST_MAIN(TestToolchainProbe)
#include "test_toolchain_probe.moc"
