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
    void probeArgsAreProfileData();        // 版本/三元组探测参数随 profile，不写死 GCC
    void capabilityNamesFollowCandidates(); // 能力名从候选 key 派生，GCC 保持历史优先序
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
    QVERIFY(!p.capabilityCandidates.contains(QStringLiteral("nanoSpecs")));  // 无 newlib specs
    QVERIFY(p.capabilityCandidates.contains(QStringLiteral("armlib")));      // 有 armlib 运行时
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
    QVERIFY(!p.capabilityCandidates.contains(QStringLiteral("nanoSpecs")));  // 无 newlib specs
    QVERIFY(p.capabilityCandidates.contains(QStringLiteral("dlib")));        // 用 DLIB 运行时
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
        // 三份 profile 都声明了各自运行时能力（GCC newlib / AC6 armlib / IAR dlib）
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
        QCOMPARE(back.versionProbeArgs, p.versionProbeArgs);
        QCOMPARE(back.tripleProbeArg, p.tripleProbeArg);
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
    QVERIFY2(!back.capabilityCandidates.contains(QStringLiteral("nanoSpecs")),
             "不应残留 GCC 的 newlib 能力候选");
    QVERIFY2(back.capabilityCandidates.contains(QStringLiteral("armlib")), "应保留 AC6 的 armlib");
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

void TestToolchainProfile::probeArgsAreProfileData()
{
    // GCC 走回退链；AC6/IAR 真机实测只有 --version 可用且 -dumpmachine 无意义 → 留空
    const ToolchainProfile gcc = ToolchainProfile::gccArm();
    QVERIFY(gcc.versionProbeArgs.contains(QStringLiteral("-dumpfullversion")));
    QVERIFY(gcc.versionProbeArgs.contains(QStringLiteral("--version")));
    QCOMPARE(gcc.tripleProbeArg, QStringLiteral("-dumpmachine"));

    const QStringList singleVersionArg{QStringLiteral("--version")};
    for (const ToolchainProfile &p : {ToolchainProfile::ac6Arm(), ToolchainProfile::iarArm()}) {
        QCOMPARE(p.versionProbeArgs, singleVersionArg);
        QVERIFY2(p.tripleProbeArg.isEmpty(),
                 qPrintable(QStringLiteral("profile %1 不应探测无意义三元组").arg(p.id)));
    }

    // JSON 可覆盖为空数组 = 显式不探测（区别于"未给"时保留 GCC 默认）
    QString err;
    const ToolchainProfile custom = ToolchainProfile::fromJson(
        "{\"versionProbeArgs\":[],\"tripleProbeArg\":\"\"}", &err);
    QVERIFY(err.isEmpty());
    QVERIFY(custom.versionProbeArgs.isEmpty());
    QVERIFY(custom.tripleProbeArg.isEmpty());

    err.clear();
    const ToolchainProfile bad = ToolchainProfile::fromJson("{\"versionProbeArgs\":123}", &err);
    QVERIFY(!err.isEmpty());
    QVERIFY(bad.id.isEmpty());
}

void TestToolchainProfile::capabilityNamesFollowCandidates()
{
    // GCC 保持 7 个 newlib 名的历史优先序（零回归）；AC6/IAR 由候选 key 派生
    const ToolchainProfile gcc = ToolchainProfile::gccArm();
    QCOMPARE(gcc.capabilityNames().first(), QStringLiteral("nanoSpecs"));
    QCOMPARE(gcc.capabilityNames().size(), 7);
    const QStringList ac6Caps{QStringLiteral("armlib")};
    const QStringList iarCaps{QStringLiteral("dlib")};
    QCOMPARE(ToolchainProfile::ac6Arm().capabilityNames(), ac6Caps);
    QCOMPARE(ToolchainProfile::iarArm().capabilityNames(), iarCaps);

    // 自定义候选 key 按字母序追加，顺序稳定
    ToolchainProfile custom = ToolchainProfile::iarArm();
    custom.capabilityCandidates.insert(QStringLiteral("zzzExtra"), {});
    custom.capabilityCandidates.insert(QStringLiteral("aaaExtra"), {});
    // dlib 不在 newlib 优先表，与自定义 key 一起按字母序（aaaExtra < dlib < zzzExtra）
    const QStringList expected{QStringLiteral("aaaExtra"), QStringLiteral("dlib"),
                               QStringLiteral("zzzExtra")};
    QCOMPARE(custom.capabilityNames(), expected);
}

QTEST_MAIN(TestToolchainProfile)
#include "test_toolchain_profile.moc"
