// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.1 / D3：编译器方言策略——把写死在 ProcessorProfile::cflags() 里的
// GCC 开关抽成"按方言生成"的纯函数。domain 层，不碰 IO/IDE。
//
// 纪律（D27 延续）：
//   * ToolchainProfile.id 是数据，方言是策略，两者解耦；未知 id 回退 Gcc 不崩；
//   * Gcc 方言输出直接复用 ProcessorProfile::cflags()，逐字节一致，零回归；
//   * IAR 映射表按 EWARM 10.10.x 官方文档，升级需跑 iccarm --fpu=list 复核。
//   * 协议依据：ARMv7-M DDI 0403E / Arm Compiler 6.14 User Guide / IAR EWARM 10.1x。

#pragma once

#include <QString>
#include <QStringList>

#include "toolchain_profile.h"

namespace McuPack::Domain {

// 方言标识：与 ToolchainProfile.id 解耦。
// AC6/Clang 原生支持 GCC 风格开关（只需 --target 前缀），真差异在 IAR。
enum class CompilerDialect
{
    Gcc,       // arm-none-eabi-gcc（现状）
    ArmClang,  // armclang（AC6），需 --target=arm-arm-none-eabi
    Clang,     // clang / arm-none-eabi-clang，需 --target=arm-arm-none-eabi
    Iar        // iccarm，--cpu=Cortex-Mx + --fpu=VFPxx，无 thumb/float-abi
};

QString dialectLabel(CompilerDialect d);                    // 人话标签（仅显示）
CompilerDialect dialectOf(const QString &profileId);        // 从 profile id 推方言，未知回退 Gcc

// 内核开关生成（唯一方言决策点）。
// Gcc 分支直接复用 p.cflags()：与现状逐字节一致，零回归。
QStringList archFlagsFor(const ProcessorProfile &p, CompilerDialect d);

// 阶段四 T4.3：完整开关清单（通用开关 + 方言内核开关）的组装纯函数。
// CLI 只做 IO/呈现，组装逻辑留在这里离线可测；dialect 由调用方用 dialectOf(profile.id)
// 推导后显式传入，函数内无隐藏决策。
struct DialectFlagSet
{
    QString profileId;       // gcc-arm / ac6 / iar
    CompilerDialect dialect = CompilerDialect::Gcc;
    QString processorId;     // cortex-m3 等（仅显示用）
    QStringList commonFlags; // ToolchainProfile.defaultCFlags（不含内核开关）
    QStringList archFlags;   // archFlagsFor(processor, dialect)
    QStringList cFlags;      // commonFlags + archFlags
    QStringList cxxFlags;    // defaultCxxFlags + archFlags
    QStringList linkFlags;   // defaultLinkFlags 原样
};

DialectFlagSet flagsFor(const ToolchainProfile &profile,
                        const ProcessorProfile &processor,
                        CompilerDialect dialect);

// 阶段四 T4.4：写进生成工程 CMakePresets.json 的方言字段。
// 由 flagsFor() 派生，把开关串 join 成空格串（CMake cache 变量是字符串，不是列表）。
// active=false（Gcc）时调用方必须走既有 MCU_CPU/MCU_FPU 路径——逐字节零回归。
struct PresetDialectFlags
{
    QString dialectId;       // gcc / ac6 / iar
    bool active = false;     // Gcc=false → 既有路径；非 Gcc=true → 写方言字段
    QString cFlags;          // 空格串：通用 + arch 内核开关
    QString cxxFlags;
    QString linkFlags;
    QString systemProcessor; // AC6/Clang 必需（CMake 3.30 策略 CMP0123）；IAR 空
    QString ccProgram;       // cc 相对路径（如 bin/armclang.exe / arm/bin/iccarm.exe）
    QString toolchainDirVar; // 阶段五 T5.2：工具链根目录 cache 变量名（IAR=MCU_IAR_DIR，其余空）
};

PresetDialectFlags presetFlagsFor(const ToolchainProfile &profile,
                                   const ProcessorProfile &processor,
                                   CompilerDialect dialect);

// IAR 专用映射（单独成函数，便于独立断言）：
//   GCC fpu 值 → IAR --fpu 值；soft/空 → none
QString iarFpuFor(const QString &gccFpu, const QString &floatAbi);
//   cortex-m4 → Cortex-M4；cortex-m0plus → Cortex-M0+
QString iarCpuName(const QString &gccCpu);

} // namespace McuPack::Domain
