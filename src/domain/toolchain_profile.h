// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.12 / D27 ToolchainProfile —— 工具链的"数据描述"，不含任何版本分支。
//
// 纪律（D27）：
//   * domain / app / ide 层禁止出现 `>= 15`、`=="12.3"` 这类版本比较；
//   * 能力一律查 capabilities（由 infra 的 ToolchainProbe 按文件存在性填充）；
//   * 换工具链 = 换一份 JSON，不改代码。

#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

namespace McuPack::Domain {

// 处理器型号也是数据：-mcpu/-mfpu/-mfloat-abi 由 profile 给出，代码不写死 cortex-m3
struct ProcessorProfile
{
    QString id;          // cortex-m3 / cortex-m4
    QString cpu;         // -mcpu=cortex-m3
    QString fpu;         // -mfpu=fpv4-sp-d16（空 = 不带该开关）
    QString floatAbi;    // -mfloat-abi=soft / hard
    bool thumb = true;   // -mthumb
    QString runtimeDir;  // newlib 子目录：thumb/v7-m/nofp（拼 libc_nano.a 等）

    // 生成实际编译开关（纯函数）
    QStringList cflags() const;
    QStringList runtimeDirs() const;   // 候选 newlib 目录（含回退：不带 nofp 的旧布局）
    QString describe() const;
};

// 工具链描述：程序路径 + 能力候选 + 默认开关
struct ToolchainProfile
{
    QString id;          // gcc-arm
    QString label;       // "ARM GNU Toolchain (xPack)"
    QString vendor;

    // 逻辑名 → 相对 root 的路径。逻辑名固定为 cc/cxx/gdb/objcopy/size/objdump/ld/ar
    QHash<QString, QString> programs;

    // 能力名 → 候选相对路径（任一存在即视为具备）。能力名见 capabilitiesOf()
    QHash<QString, QStringList> capabilityCandidates;

    QStringList defaultCFlags;
    QStringList defaultCxxFlags;
    QStringList defaultLinkFlags;

    // 版本/目标探测参数（D27：仅显示用，不做版本比较）。缺省 = GCC 风格；
    // 换工具链时由 JSON 覆盖，probe 只消费数据、不写死 id 判断。
    QStringList versionProbeArgs;  // 依次回退：取首个 exitCode=0 且非空的输出
    QString tripleProbeArg;        // 空 = 不探测（AC6/IAR 的 -dumpmachine 无意义）

    ProcessorProfile processor;

    // ---- 内置默认（xPack arm-none-eabi-gcc 的实测布局，见附录 I / §15.8）----
    static ToolchainProfile gccArm();

    // ---- 阶段四 T4.2：多编译器 profile 工厂（数据描述，换工具链=换 JSON）----
    // 注意：这两份只描述"程序路径 + 通用开关"，内核开关由 compiler_dialect::archFlagsFor 生成；
    // 能力候选按各自运行时库（AC6 armlib / IAR DLIB）给出，probe 不写死 newlib 话术。
    // 程序路径按公开文档布局填写，实际安装位置需真机核对后由用户 JSON 覆盖。
    static ToolchainProfile ac6Arm();   // ARM Compiler 6 (armclang)
    static ToolchainProfile iarArm();   // IAR EWARM (iccarm)

    // ---- 外部覆盖：用户在 IDE 里改了路径就存成 JSON，读回来即可 ----
    static ToolchainProfile fromJson(const QByteArray &json, QString *error = nullptr);
    QByteArray toJson() const;

    // ---- 查询（纯函数）----
    QString programRelative(const QString &name) const;   // 缺失返回空串
    QStringList requiredPrograms() const;                  // 缺了就跑不起来的那些
    QStringList capabilityNames() const;                   // 稳定顺序，便于自检断言
    QString describe() const;
};

} // namespace McuPack::Domain
