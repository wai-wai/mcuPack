// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.1：编译器方言纯函数单测。协议值按 ARMv7-M / armclang 6.14 /
// IAR EWARM 10.1x 官方文档核实，不凭印象断言。
// T4.3：flagsFor() 完整开关组装的离线断言（通用开关 + 方言内核开关）。

#include <QtTest>

#include "compiler_dialect.h"
#include "toolchain_profile.h"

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
    // T4.3：完整开关清单组装
    void flagsForGccIsCommonPlusArch();
    void flagsForAc6HasTargetPrefix();
    void flagsForIarUsesIarArchFlags();
    void flagsForCxxSharesArchFlags();
    void flagsForLinkFlagsUntouched();
    // T4.4：preset 方言字段组装
    void presetFlagsGccInactive();
    void presetFlagsAc6HasProcessorAndCc();
    void presetFlagsIarHasCpuNoProcessor();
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

// ---- T4.3：flagsFor() 完整开关组装 ----

void TestCompilerDialect::flagsForGccIsCommonPlusArch()
{
    const ToolchainProfile p = ToolchainProfile::gccArm();
    const ProcessorProfile proc = cortexM4();
    const DialectFlagSet f = flagsFor(p, proc, CompilerDialect::Gcc);
    QCOMPARE(f.profileId, QStringLiteral("gcc-arm"));
    QCOMPARE(f.dialect, CompilerDialect::Gcc);
    QCOMPARE(f.processorId, QStringLiteral("cortex-m4"));
    // 通用开关原样、内核开关复用 cflags()，C 开关 = 两者顺序拼接
    QCOMPARE(f.commonFlags, p.defaultCFlags);
    QCOMPARE(f.archFlags, proc.cflags());
    QCOMPARE(f.cFlags, p.defaultCFlags + proc.cflags());
}

void TestCompilerDialect::flagsForAc6HasTargetPrefix()
{
    const ToolchainProfile p = ToolchainProfile::ac6Arm();
    const DialectFlagSet f = flagsFor(p, cortexM4(), CompilerDialect::ArmClang);
    QCOMPARE(f.dialect, CompilerDialect::ArmClang);
    QCOMPARE(f.archFlags.first(), QStringLiteral("--target=arm-arm-none-eabi"));
    QCOMPARE(f.cFlags, p.defaultCFlags + f.archFlags);
    // 通用开关不含内核开关（T4.2 职责分离护栏），拼接后才出现 -mcpu
    QVERIFY2(!p.defaultCFlags.contains(QStringLiteral("-mcpu=cortex-m4")),
             "通用开关不应含内核开关");
    QVERIFY(f.cFlags.contains(QStringLiteral("-mcpu=cortex-m4")));
}

void TestCompilerDialect::flagsForIarUsesIarArchFlags()
{
    const ToolchainProfile p = ToolchainProfile::iarArm();
    const DialectFlagSet f = flagsFor(p, cortexM4(), CompilerDialect::Iar);
    QCOMPARE(f.archFlags, QStringList({QStringLiteral("--cpu=Cortex-M4"),
                                       QStringLiteral("--fpu=VFPv4_sp")}));
    QCOMPARE(f.cFlags, p.defaultCFlags + f.archFlags);
    // IAR 段不应混入 GCC 方言开关
    for (const QString &flag : f.cFlags) {
        QVERIFY2(!flag.contains(QLatin1String("-mcpu")), "IAR 不应有 -mcpu");
        QVERIFY2(!flag.contains(QLatin1String("--target")), "IAR 不应有 --target");
    }
}

void TestCompilerDialect::flagsForCxxSharesArchFlags()
{
    const ToolchainProfile p = ToolchainProfile::gccArm();
    const ProcessorProfile proc = cortexM4();
    const DialectFlagSet f = flagsFor(p, proc, CompilerDialect::Gcc);
    QCOMPARE(f.cxxFlags, p.defaultCxxFlags + proc.cflags());
    QCOMPARE(f.archFlags, f.cFlags.mid(f.commonFlags.size())); // archFlags 即 C 开关尾部
}

void TestCompilerDialect::flagsForLinkFlagsUntouched()
{
    for (const ToolchainProfile &p : {ToolchainProfile::gccArm(), ToolchainProfile::ac6Arm(),
                                      ToolchainProfile::iarArm()}) {
        const DialectFlagSet f = flagsFor(p, cortexM4(), dialectOf(p.id));
        // 链接开关不掺内核开关，原样透传
        QCOMPARE(f.linkFlags, p.defaultLinkFlags);
    }
}

void TestCompilerDialect::presetFlagsGccInactive()
{
    const PresetDialectFlags f = presetFlagsFor(ToolchainProfile::gccArm(), cortexM4(),
                                                CompilerDialect::Gcc);
    // Gcc 走既有 MCU_CPU/MCU_FPU 路径：所有方言字段必须 inactive 且空，零回归。
    QVERIFY(!f.active);
    QVERIFY(f.cFlags.isEmpty());
    QVERIFY(f.cxxFlags.isEmpty());
    QVERIFY(f.linkFlags.isEmpty());
    QVERIFY(f.systemProcessor.isEmpty());
    QVERIFY(f.ccProgram.isEmpty());
    // Gcc 工具链文件不读工具链目录变量，必须留空（零回归）。
    QVERIFY(f.toolchainDirVar.isEmpty());
}

void TestCompilerDialect::presetFlagsAc6HasProcessorAndCc()
{
    const PresetDialectFlags f = presetFlagsFor(ToolchainProfile::ac6Arm(), cortexM4(),
                                                CompilerDialect::ArmClang);
    QVERIFY(f.active);
    QCOMPARE(f.dialectId, QStringLiteral("ARM Compiler 6 (armclang)"));
    // CMake 3.30 CMP0123：AC6 必须显式给 cortex-m4（真机实测缺它 configure 失败）
    QCOMPARE(f.systemProcessor, QStringLiteral("cortex-m4"));
    QCOMPARE(f.ccProgram, QStringLiteral("bin/armclang.exe"));
    // 开关串是空格连接的单串，含 target + cpu，不含列表分号
    QVERIFY(f.cFlags.contains(QStringLiteral("--target=arm-arm-none-eabi")));
    QVERIFY(f.cFlags.contains(QStringLiteral("-mcpu=cortex-m4")));
    QVERIFY(!f.cFlags.contains(QLatin1Char(';')));
    QVERIFY(f.cxxFlags.contains(QStringLiteral("--target=arm-arm-none-eabi")));
    // T5.3：AC6 工具链文件读 MCU_AC6_DIR，preset 必须注入，工程才开箱即用。
    QCOMPARE(f.toolchainDirVar, QStringLiteral("MCU_AC6_DIR"));
}

void TestCompilerDialect::presetFlagsIarHasCpuNoProcessor()
{
    const PresetDialectFlags f = presetFlagsFor(ToolchainProfile::iarArm(), cortexM4(),
                                                CompilerDialect::Iar);
    QVERIFY(f.active);
    QVERIFY(f.cFlags.contains(QStringLiteral("--cpu=Cortex-M4")));
    QVERIFY(f.cFlags.contains(QStringLiteral("--fpu=VFPv4_sp")));
    // IAR 用 --cpu 表达内核，不写 CMAKE_SYSTEM_PROCESSOR
    QVERIFY(f.systemProcessor.isEmpty());
    QCOMPARE(f.ccProgram, QStringLiteral("arm/bin/iccarm.exe"));
    // IAR 工具链文件读 MCU_IAR_DIR（T5.2 既有，T5.3 不回退）。
    QCOMPARE(f.toolchainDirVar, QStringLiteral("MCU_IAR_DIR"));
}

QTEST_MAIN(TestCompilerDialect)
#include "test_compiler_dialect.moc"
