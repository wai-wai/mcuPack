// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 编译器方言策略实现（阶段四 T4.1）：纯函数，无 IO、无进程。

#include "compiler_dialect.h"

#include <QHash>

namespace McuPack::Domain {
namespace {

// armclang / clang 在 AArch32 态必须显式 --target（官方：AArch32 无默认态）。
const QString kArm32Target = QStringLiteral("--target=arm-arm-none-eabi");

// GCC -mfpu 值 → IAR --fpu 值（EWARM 10.1x 官方文档 / CMSIS-Toolbox IAR 映射脚本）。
// 未列出的值回退 none（软件浮点），不崩。soft 优先于 fpu 值（IAR 无 softfp 概念）。
const QHash<QString, QString> &iarFpuTable()
{
    static const QHash<QString, QString> table{
        {QStringLiteral("fpv4-sp-d16"), QStringLiteral("VFPv4_sp")},
        {QStringLiteral("fpv5-sp-d16"), QStringLiteral("VFPv5_sp")},
        {QStringLiteral("fpv5-d16"),    QStringLiteral("VFPv5_d16")},
        {QStringLiteral("fpv4-d16"),    QStringLiteral("VFPv4_D16")},
        {QStringLiteral("fpv3"),        QStringLiteral("VFPv3")},
        {QStringLiteral("fpv3-d16"),    QStringLiteral("VFPv3_D16")},
        {QStringLiteral("fpv3-fp16"),   QStringLiteral("VFPv3_Fp16")},
    };
    return table;
}

} // namespace

QString dialectLabel(CompilerDialect d)
{
    switch (d) {
    case CompilerDialect::Gcc:      return QStringLiteral("ARM GNU (GCC)");
    case CompilerDialect::ArmClang: return QStringLiteral("ARM Compiler 6 (armclang)");
    case CompilerDialect::Clang:    return QStringLiteral("Clang");
    case CompilerDialect::Iar:      return QStringLiteral("IAR EWARM (iccarm)");
    }
    return QStringLiteral("GCC");
}

CompilerDialect dialectOf(const QString &profileId)
{
    const QString id = profileId.trimmed().toLower();
    if (id == QLatin1String("ac6") || id == QLatin1String("armclang")
        || id == QLatin1String("arm-compiler-6"))
        return CompilerDialect::ArmClang;
    if (id == QLatin1String("iar") || id == QLatin1String("iccarm"))
        return CompilerDialect::Iar;
    if (id == QLatin1String("clang") || id == QLatin1String("arm-clang")
        || id == QLatin1String("clang-arm"))
        return CompilerDialect::Clang;
    // gcc-arm / 空 / 未知 → Gcc（回退不崩，D27 纪律）
    return CompilerDialect::Gcc;
}

QString iarFpuFor(const QString &gccFpu, const QString &floatAbi)
{
    // IAR 无 softfp 档：soft 或未指定 fpu → none（软件浮点库）
    if (floatAbi == QLatin1String("soft") || gccFpu.isEmpty()
        || gccFpu == QLatin1String("softvfp"))
        return QStringLiteral("none");
    return iarFpuTable().value(gccFpu, QStringLiteral("none"));
}

QString iarCpuName(const QString &gccCpu)
{
    QString c = gccCpu.trimmed();
    if (c.isEmpty())
        return c;
    // 已是官方写法（Cortex-M4 / Cortex-M0+）原样返回
    if (c.startsWith(QLatin1String("Cortex-")))
        return c;
    // cortex-m4 → Cortex-M4；cortex-m0plus → Cortex-M0+
    if (c.startsWith(QLatin1String("cortex-"))) {
        QString rest = c.mid(int(qstrlen("cortex-")));
        if (!rest.isEmpty() && rest.at(0) == QLatin1Char('m'))
            rest[0] = QLatin1Char('M');
        rest.replace(QLatin1String("0plus"), QLatin1String("0+"));
        return QStringLiteral("Cortex-") + rest;
    }
    return c; // 非 cortex 型号（如 star-mc1）原样交回，不臆造
}

QStringList archFlagsFor(const ProcessorProfile &p, CompilerDialect d)
{
    switch (d) {
    case CompilerDialect::Gcc:
        // 零回归：直接复用，逐字节一致
        return p.cflags();
    case CompilerDialect::ArmClang:
    case CompilerDialect::Clang: {
        // AC6/Clang 原生支持 GCC 风格 -mcpu/-mthumb/-mfpu/-mfloat-abi，
        // 只需补 AArch32 必需 target 前缀。
        QStringList f;
        f << kArm32Target;
        f += p.cflags();
        return f;
    }
    case CompilerDialect::Iar: {
        // Cortex-M 默认 Thumb，无 -mthumb；fpu 隐含 ABI，无 -mfloat-abi。
        QStringList f;
        if (!p.cpu.isEmpty())
            f << (QStringLiteral("--cpu=") + iarCpuName(p.cpu));
        f << (QStringLiteral("--fpu=") + iarFpuFor(p.fpu, p.floatAbi));
        return f;
    }
    }
    return p.cflags();
}

DialectFlagSet flagsFor(const ToolchainProfile &profile,
                        const ProcessorProfile &processor,
                        CompilerDialect dialect)
{
    DialectFlagSet s;
    s.profileId = profile.id;
    s.dialect = dialect;
    s.processorId = processor.id;
    s.commonFlags = profile.defaultCFlags;
    // 内核开关同一份：C 与 C++ 共用（IAR 的 --cpu/--fpu 对两者都适用；
    // GCC/AC6/Clang 的 -mcpu/-mthumb/-mfpu/-mfloat-abi 亦然）。
    s.archFlags = archFlagsFor(processor, dialect);
    s.cFlags = s.commonFlags + s.archFlags;
    s.cxxFlags = profile.defaultCxxFlags + s.archFlags;
    s.linkFlags = profile.defaultLinkFlags;
    return s;
}

PresetDialectFlags presetFlagsFor(const ToolchainProfile &profile,
                                   const ProcessorProfile &processor,
                                   CompilerDialect dialect)
{
    PresetDialectFlags f;
    f.dialectId = dialectLabel(dialect);
    // Gcc 是既有路径：active=false，调用方不写任何方言字段，逐字节零回归。
    if (dialect == CompilerDialect::Gcc)
        return f;

    f.active = true;
    const DialectFlagSet set = flagsFor(profile, processor, dialect);
    f.cFlags = set.cFlags.join(QLatin1Char(' '));
    f.cxxFlags = set.cxxFlags.join(QLatin1Char(' '));
    f.linkFlags = set.linkFlags.join(QLatin1Char(' '));
    // AC6/Clang 在 CMake 3.30 要求 CMAKE_SYSTEM_PROCESSOR 显式给内核，否则
    // 策略 CMP0123 报错（真机实测：补 cortex-m4 后 configure 通过）。IAR 用
    // --cpu 开关已表达内核，不读该字段，留空。
    if (dialect == CompilerDialect::ArmClang || dialect == CompilerDialect::Clang)
        f.systemProcessor = processor.cpu;
    f.ccProgram = profile.programRelative(QStringLiteral("cc"));
    // 阶段五 T5.2/T5.3：IAR 工具链文件读 MCU_IAR_DIR、AC6/Clang 读 MCU_AC6_DIR，
    // 由 preset 注入（= --gcc 传的工具链根），保证生成的工程开箱即用（无需外部 -D）。
    // Gcc 工具链文件不读该变量，故留空保持逐字节零回归。
    if (dialect == CompilerDialect::Iar)
        f.toolchainDirVar = QStringLiteral("MCU_IAR_DIR");
    else if (dialect == CompilerDialect::ArmClang || dialect == CompilerDialect::Clang)
        f.toolchainDirVar = QStringLiteral("MCU_AC6_DIR");
    return f;
}

} // namespace McuPack::Domain
