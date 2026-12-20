// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.2：多编译器 profile 工厂单测。纯数据层，离线断言，不依赖真工具链。
// 程序路径为公开文档布局，真机核对属 T4.4；此处只验字段完整性与 JSON 往返。

#include <QtTest>

#include "toolchain_profile.h"
#include "compiler_dialect.h"

using namespace McuPack::Domain;

class TestToolchainProfile : public QObject
{
    Q_OBJECT

private slots:
    void gccFactoryBaseline();
    void ac6FactoryFields();
    void iarFactoryFields();
    void allFactoriesHaveRequiredPrograms();
    void defaultsCarryNoArchFlags();      // 职责分离护栏
    void jsonRoundTripAllFactories();
    void ac6RoundTripDropsGccLeftovers();   // 回归：fromJson 整体替换，不残留 GCC 程序/能力
    void fromJsonFallsBackToGccArm();
    void malformedJsonRejected();
    void factoryIdMapsToDialect();
    void archFlagsUseFactoryProcessor();
};

void TestToolchainProfile::gccFactoryBaseline()
{
    const ToolchainProfile p = ToolchainProfile::gccArm();
    QCOMPARE(p.id, QStringLiteral("gcc-arm"));
    QVERIFY(!p.capabilityCandidates.isEmpty());  // GCC 有 newlib specs 能力
    QVERIFY(p.capabilityCandidates.contains(QStringLiteral("nanoSpecs")));
    QVERIFY(p.processor.runtimeDir.contains(QStringLiteral("v7-m")));
}

void TestToolchainProfile::ac6FactoryFields()
{
    const ToolchainProfile p = ToolchainProfile::ac6Arm();
    QCOMPARE(p.id, QStringLiteral("ac6"));
    QVERIFY(p.label.contains(QStringLiteral("Compiler 6")));
    QCOMPARE(p.programs.value(QStringLiteral("cc")), QStringLiteral("bin/armclang.exe"));
    QCOMPARE(p.programs.value(QStringLiteral("ar")), QStringLiteral("bin/armar.exe"));
    QCOMPARE(p.programs.value(QStringLiteral("ld")), QStringLiteral("bin/armlink.exe"));
    QCOMPARE(p.programs.value(QStringLiteral("objcopy")), QStringLiteral("bin/fromelf.exe"));
    QVERIFY(p.capabilityCandidates.isEmpty());   // AC6 无 newlib specs
    QVERIFY(p.processor.runtimeDir.isEmpty());   // 不误拼 newlib 库目录
    QCOMPARE(p.processor.cpu, QStringLiteral("cortex-m3"));
}

void TestToolchainProfile::iarFactoryFields()
{
    const ToolchainProfile p = ToolchainProfile::iarArm();
    QCOMPARE(p.id, QStringLiteral("iar"));
    QVERIFY(p.label.contains(QStringLiteral("IAR")));
    QCOMPARE(p.programs.value(QStringLiteral("cc")), QStringLiteral("arm/bin/iccarm.exe"));
    QCOMPARE(p.programs.value(QStringLiteral("ar")), QStringLiteral("arm/bin/iarchive.exe"));
    QCOMPARE(p.programs.value(QStringLiteral("ld")), QStringLiteral("arm/bin/ilinkarm.exe"));
    QCOMPARE(p.programs.value(QStringLiteral("objcopy")), QStringLiteral("arm/bin/ielftool.exe"));
    QVERIFY(p.capabilityCandidates.isEmpty());   // IAR 用 DLIB，无 newlib specs
}

void TestToolchainProfile::allFactoriesHaveRequiredPrograms()
{
    // requiredPrograms() 硬编码 6 个逻辑名，三份 profile 都必须覆盖，否则 probe  checks 全崩
    const ToolchainProfile factories[] = {ToolchainProfile::gccArm(),
                                          ToolchainProfile::ac6Arm(),
                                          ToolchainProfile::iarArm()};
    for (const ToolchainProfile &p : factories) {
        for (const QString &name : p.requiredPrograms()) {
            QVERIFY2(p.programs.contains(name),
                     qPrintable(QStringLiteral("profile %1 缺必需逻辑名 %2").arg(p.id, name)));
            QVERIFY2(!p.programs.value(name).isEmpty(),
                     qPrintable(QStringLiteral("profile %1 的 %2 路径为空").arg(p.id, name)));
        }
        // 稳定能力顺序：GCC 非空，AC6/IAR 空但不应崩
        QVERIFY(!p.capabilityNames().isEmpty());
    }
}

void TestToolchainProfile::defaultsCarryNoArchFlags()
{
    // 职责分离护栏：defaultCxxFlags/LinkFlags/CFlags 不得含内核开关，
    // 否则会与 compiler_dialect::archFlagsFor 重复、且切方言时残留 GCC/IAR 开关。
    const QStringList archMarkers{QStringLiteral("-mcpu"), QStringLiteral("-mthumb"),
                                  QStringLiteral("-mfpu"), QStringLiteral("-mfloat-abi"),
                                  QStringLiteral("--target"), QStringLiteral("--cpu"),
                                  QStringLiteral("--fpu")};
    const ToolchainProfile factories[] = {ToolchainProfile::gccArm(),
                                          ToolchainProfile::ac6Arm(),
                                          ToolchainProfile::iarArm()};
    for (const ToolchainProfile &p : factories) {
        for (const QStringList &list : {p.defaultCFlags, p.defaultCxxFlags, p.defaultLinkFlags}) {
            for (const QString &flag : list) {
                for (const QString &marker : archMarkers)
                    QVERIFY2(!flag.startsWith(marker),
                             qPrintable(QStringLiteral("profile %1 的通用开关含内核开关 %2")
                                            .arg(p.id, flag)));
            }
        }
    }
}

void TestToolchainProfile::jsonRoundTripAllFactories()
{
    const ToolchainProfile factories[] = {ToolchainProfile::gccArm(),
                                          ToolchainProfile::ac6Arm(),
                                          ToolchainProfile::iarArm()};
    for (const ToolchainProfile &p : factories) {
        QString err;
        const ToolchainProfile back = ToolchainProfile::fromJson(p.toJson(), &err);
        QVERIFY2(err.isEmpty(), qPrintable(QStringLiteral("%1 往返报错：%2").arg(p.id, err)));
        QCOMPARE(back.id, p.id);
        QCOMPARE(back.label, p.label);
        QCOMPARE(back.vendor, p.vendor);
        QCOMPARE(back.programs, p.programs);
        QCOMPARE(back.capabilityCandidates, p.capabilityCandidates);
        QCOMPARE(back.defaultCFlags, p.defaultCFlags);
        QCOMPARE(back.defaultCxxFlags, p.defaultCxxFlags);
        QCOMPARE(back.defaultLinkFlags, p.defaultLinkFlags);
        QCOMPARE(back.processor.id, p.processor.id);
        QCOMPARE(back.processor.cpu, p.processor.cpu);
        QCOMPARE(back.processor.fpu, p.processor.fpu);
        QCOMPARE(back.processor.floatAbi, p.processor.floatAbi);
        QCOMPARE(back.processor.thumb, p.processor.thumb);
        QCOMPARE(back.processor.runtimeDir, p.processor.runtimeDir);
    }
}

void TestToolchainProfile::ac6RoundTripDropsGccLeftovers()
{
    // 回归：fromJson 从 gccArm() 起步，若 programs/capabilityFiles 用增量合并，
    // AC6 往返会残留 gcc 的 gdb/objdump/strip 与 7 个 newlib 能力——破坏"换 JSON 即换工具链"。
    QString err;
    const ToolchainProfile back = ToolchainProfile::fromJson(ToolchainProfile::ac6Arm().toJson(), &err);
    QVERIFY(err.isEmpty());
    QVERIFY2(!back.programs.contains(QStringLiteral("gdb")), "不应残留 GCC 的 gdb");
    QVERIFY2(!back.programs.contains(QStringLiteral("objdump")), "不应残留 GCC 的 objdump");
    QVERIFY2(!back.programs.contains(QStringLiteral("strip")), "不应残留 GCC 的 strip");
    QVERIFY2(back.capabilityCandidates.isEmpty(), "不应残留 GCC 的 newlib 能力候选");
    QCOMPARE(back.programs.size(), ToolchainProfile::ac6Arm().programs.size());
}

void TestToolchainProfile::fromJsonFallsBackToGccArm()
{
    // 缺字段时保留内置默认（GCC），避免半截 profile —— 既有行为不能被新工厂破坏
    QString err;
    const ToolchainProfile p = ToolchainProfile::fromJson("{}", &err);
    QVERIFY(err.isEmpty());
    QCOMPARE(p.id, QStringLiteral("gcc-arm"));
    QVERIFY(p.capabilityCandidates.contains(QStringLiteral("nanoSpecs")));
    QCOMPARE(p.programs.value(QStringLiteral("cc")), QStringLiteral("bin/arm-none-eabi-gcc.exe"));
}

void TestToolchainProfile::malformedJsonRejected()
{
    QString err;
    const ToolchainProfile p = ToolchainProfile::fromJson("{bad json", &err);
    QVERIFY(!err.isEmpty());
    QVERIFY(p.id.isEmpty());  // 解析失败返回空 profile

    // programs 值非字符串应被拒（既有校验）
    err.clear();
    const ToolchainProfile p2 = ToolchainProfile::fromJson(
        "{\"programs\":{\"cc\":123}}", &err);
    QVERIFY(!err.isEmpty());
    QVERIFY(p2.id.isEmpty());
}

void TestToolchainProfile::factoryIdMapsToDialect()
{
    QCOMPARE(dialectOf(ToolchainProfile::gccArm().id), CompilerDialect::Gcc);
    QCOMPARE(dialectOf(ToolchainProfile::ac6Arm().id), CompilerDialect::ArmClang);
    QCOMPARE(dialectOf(ToolchainProfile::iarArm().id), CompilerDialect::Iar);
}

void TestToolchainProfile::archFlagsUseFactoryProcessor()
{
    // 工厂 processor 经方言函数生成内核开关：Gcc 用 -mcpu，IAR 用 --cpu=Cortex-Mx
    const ToolchainProfile gcc = ToolchainProfile::gccArm();
    const QStringList gccArch = archFlagsFor(gcc.processor, CompilerDialect::Gcc);
    QCOMPARE(gccArch, gcc.processor.cflags());

    const ToolchainProfile iar = ToolchainProfile::iarArm();
    const QStringList iarArch = archFlagsFor(iar.processor, CompilerDialect::Iar);
    QVERIFY(!iarArch.isEmpty());
    QVERIFY(iarArch.first().startsWith(QStringLiteral("--cpu=Cortex-")));
}

QTEST_MAIN(TestToolchainProfile)
#include "test_toolchain_profile.moc"
