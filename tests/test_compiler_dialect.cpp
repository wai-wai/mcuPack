// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.1：编译器方言纯函数单测。协议值按 ARMv7-M / armclang 6.14 /
// IAR EWARM 10.1x 官方文档核实，不凭印象断言。

#include <QtTest>

#include "compiler_dialect.h"

using namespace McuPack::Domain;

namespace {

ProcessorProfile cortexM4()
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m4");
    p.cpu = QStringLiteral("cortex-m4");
    p.fpu = QStringLiteral("fpv4-sp-d16");
    p.floatAbi = QStringLiteral("hard");
    p.thumb = true;
    return p;
}

} // namespace

class TestCompilerDialect : public QObject
{
    Q_OBJECT

private slots:
    void gccMatchesLegacyCflags();       // 零回归护栏
    void armClangAddsTargetPrefix();
    void clangAddsTargetPrefix();
    void iarUsesOfficialCoreNameAndNoThumb();
    void iarM0PlusNameMapping();
    void iarFpuMappingTable();
    void iarSoftFloatMapsToNone();
    void iarUnknownFpuFallsBackToNone();
    void dialectOfMappingAndFallback();
    void emptyProcessorDoesNotCrash();
    void labelsAreHumanReadable();
};

void TestCompilerDialect::gccMatchesLegacyCflags()
{
    const ProcessorProfile p = cortexM4();
    // 关键护栏：Gcc 方言必须逐字节等于现有 cflags()
    QCOMPARE(archFlagsFor(p, CompilerDialect::Gcc), p.cflags());
    const QStringList expected{QStringLiteral("-mcpu=cortex-m4"), QStringLiteral("-mthumb"),
                               QStringLiteral("-mfpu=fpv4-sp-d16"),
                               QStringLiteral("-mfloat-abi=hard")};
    QCOMPARE(archFlagsFor(p, CompilerDialect::Gcc), expected);
}

void TestCompilerDialect::armClangAddsTargetPrefix()
{
    const QStringList f = archFlagsFor(cortexM4(), CompilerDialect::ArmClang);
    QCOMPARE(f.size(), 5);
    QCOMPARE(f.first(), QStringLiteral("--target=arm-arm-none-eabi"));
    // AArch32 无默认态，必须 target；其余与 GCC 一致
    QCOMPARE(f.mid(1), cortexM4().cflags());
}

void TestCompilerDialect::clangAddsTargetPrefix()
{
    const QStringList f = archFlagsFor(cortexM4(), CompilerDialect::Clang);
    QCOMPARE(f, archFlagsFor(cortexM4(), CompilerDialect::ArmClang));
}

void TestCompilerDialect::iarUsesOfficialCoreNameAndNoThumb()
{
    const QStringList f = archFlagsFor(cortexM4(), CompilerDialect::Iar);
    const QStringList expected{QStringLiteral("--cpu=Cortex-M4"),
                               QStringLiteral("--fpu=VFPv4_sp")};
    QCOMPARE(f, expected);
    // Cortex-M 默认 Thumb，无 -mthumb；fpu 隐含 ABI，无 -mfloat-abi
    for (const QString &flag : f) {
        QVERIFY2(!flag.contains(QLatin1String("thumb")), "IAR 不应输出 -mthumb");
        QVERIFY2(!flag.contains(QLatin1String("float-abi")), "IAR 无独立 float-abi 开关");
    }
}

void TestCompilerDialect::iarM0PlusNameMapping()
{
    ProcessorProfile p;
    p.cpu = QStringLiteral("cortex-m0plus");
    p.floatAbi = QStringLiteral("soft");
    const QStringList f = archFlagsFor(p, CompilerDialect::Iar);
    QCOMPARE(f.first(), QStringLiteral("--cpu=Cortex-M0+"));
    QCOMPARE(f.at(1), QStringLiteral("--fpu=none"));
}

void TestCompilerDialect::iarFpuMappingTable()
{
    QCOMPARE(iarFpuFor(QStringLiteral("fpv4-sp-d16"), QStringLiteral("hard")),
             QStringLiteral("VFPv4_sp"));
    QCOMPARE(iarFpuFor(QStringLiteral("fpv5-sp-d16"), QStringLiteral("hard")),
             QStringLiteral("VFPv5_sp"));
    QCOMPARE(iarFpuFor(QStringLiteral("fpv5-d16"), QStringLiteral("hard")),
             QStringLiteral("VFPv5_d16"));
    QCOMPARE(iarFpuFor(QStringLiteral("fpv3-d16"), QStringLiteral("hard")),
             QStringLiteral("VFPv3_D16"));
}

void TestCompilerDialect::iarSoftFloatMapsToNone()
{
    // soft 优先于 fpu 值（IAR 无 softfp 档）
    QCOMPARE(iarFpuFor(QStringLiteral("fpv4-sp-d16"), QStringLiteral("soft")),
             QStringLiteral("none"));
    QCOMPARE(iarFpuFor(QString(), QStringLiteral("hard")), QStringLiteral("none"));
    QCOMPARE(iarFpuFor(QStringLiteral("softvfp"), QStringLiteral("hard")),
             QStringLiteral("none"));
}

void TestCompilerDialect::iarUnknownFpuFallsBackToNone()
{
    QCOMPARE(iarFpuFor(QStringLiteral("weird-fpu"), QStringLiteral("hard")),
             QStringLiteral("none"));
    // 已是官方写法的 cpu 原样返回
    QCOMPARE(iarCpuName(QStringLiteral("Cortex-M7.fp.sp")),
             QStringLiteral("Cortex-M7.fp.sp"));
}

void TestCompilerDialect::dialectOfMappingAndFallback()
{
    QCOMPARE(dialectOf(QStringLiteral("gcc-arm")), CompilerDialect::Gcc);
    QCOMPARE(dialectOf(QStringLiteral("ac6")), CompilerDialect::ArmClang);
    QCOMPARE(dialectOf(QStringLiteral("armclang")), CompilerDialect::ArmClang);
    QCOMPARE(dialectOf(QStringLiteral("iar")), CompilerDialect::Iar);
    QCOMPARE(dialectOf(QStringLiteral("iccarm")), CompilerDialect::Iar);
    QCOMPARE(dialectOf(QStringLiteral("clang")), CompilerDialect::Clang);
    // 未知 id 回退 Gcc，不崩
    QCOMPARE(dialectOf(QStringLiteral("unknown-toolchain")), CompilerDialect::Gcc);
    QCOMPARE(dialectOf(QString()), CompilerDialect::Gcc);
}

void TestCompilerDialect::emptyProcessorDoesNotCrash()
{
    const ProcessorProfile empty;
    for (CompilerDialect d : {CompilerDialect::Gcc, CompilerDialect::ArmClang,
                              CompilerDialect::Clang, CompilerDialect::Iar}) {
        const QStringList f = archFlagsFor(empty, d);
        QVERIFY2(f.size() <= 2, "空内核不应产出多余开关");
    }
    // IAR 空内核只出 --fpu=none
    const QStringList expected{QStringLiteral("--fpu=none")};
    QCOMPARE(archFlagsFor(empty, CompilerDialect::Iar), expected);
}

void TestCompilerDialect::labelsAreHumanReadable()
{
    for (CompilerDialect d : {CompilerDialect::Gcc, CompilerDialect::ArmClang,
                              CompilerDialect::Clang, CompilerDialect::Iar})
        QVERIFY2(!dialectLabel(d).isEmpty(), "标签不应为空");
    QCOMPARE(dialectLabel(CompilerDialect::Iar), QStringLiteral("IAR EWARM (iccarm)"));
}

QTEST_MAIN(TestCompilerDialect)
#include "test_compiler_dialect.moc"
