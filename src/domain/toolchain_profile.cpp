// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ToolchainProfile 实现（§6.12 / D27）：纯数据与纯函数，不做 IO、不起进程。

#include "toolchain_profile.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace McuPack::Domain {

namespace {

QStringList toStringList(const QJsonValue &v)
{
    QStringList out;
    if (v.isArray()) {
        for (const QJsonValue &item : v.toArray())
            if (item.isString())
                out.append(item.toString());
    } else if (v.isString()) {
        out.append(v.toString());
    }
    return out;
}

} // namespace

// ------------------------------------------------------------------------------
// ProcessorProfile
// ------------------------------------------------------------------------------

QStringList ProcessorProfile::cflags() const
{
    QStringList f;
    if (!cpu.isEmpty())
        f << QStringLiteral("-mcpu=") + cpu;
    if (thumb)
        f << QStringLiteral("-mthumb");
    if (!fpu.isEmpty())
        f << QStringLiteral("-mfpu=") + fpu;
    if (!floatAbi.isEmpty())
        f << QStringLiteral("-mfloat-abi=") + floatAbi;
    return f;
}

QStringList ProcessorProfile::runtimeDirs() const
{
    QStringList dirs;
    if (!runtimeDir.isEmpty())
        dirs << runtimeDir;
    // 旧版布局没有 nofp 这一层（10.x/12.x 都是 thumb/v7-m/nofp，但 6.x 不是）
    if (runtimeDir.endsWith(QLatin1String("/nofp"))) {
        const QString parent = runtimeDir.left(runtimeDir.size() - int(qstrlen("/nofp")));
        if (!dirs.contains(parent))
            dirs << parent;
    }
    return dirs;
}

QString ProcessorProfile::describe() const
{
    QString out = id.isEmpty() ? QStringLiteral("(未指定内核)") : id;
    if (!cpu.isEmpty())
        out += QStringLiteral("  -mcpu=") + cpu;
    if (!fpu.isEmpty())
        out += QStringLiteral("  -mfpu=") + fpu;
    if (!floatAbi.isEmpty())
        out += QStringLiteral("  -mfloat-abi=") + floatAbi;
    return out;
}

// ------------------------------------------------------------------------------
// ToolchainProfile —— 内置默认
// ------------------------------------------------------------------------------

ToolchainProfile ToolchainProfile::gccArm()
{
    ToolchainProfile p;
    p.id = QStringLiteral("gcc-arm");
    p.label = QStringLiteral("ARM GNU Toolchain (xPack / arm-none-eabi)");
    p.vendor = QStringLiteral("ARM / xPack");

    // 实测：三套包（10.3.1 / 12.3.1 / 15.2.1）bin 下的主程序名完全一致
    p.programs.insert(QStringLiteral("cc"),      QStringLiteral("bin/arm-none-eabi-gcc.exe"));
    p.programs.insert(QStringLiteral("cxx"),     QStringLiteral("bin/arm-none-eabi-g++.exe"));
    p.programs.insert(QStringLiteral("ar"),      QStringLiteral("bin/arm-none-eabi-ar.exe"));
    p.programs.insert(QStringLiteral("ld"),      QStringLiteral("bin/arm-none-eabi-ld.exe"));
    p.programs.insert(QStringLiteral("gdb"),     QStringLiteral("bin/arm-none-eabi-gdb.exe"));
    p.programs.insert(QStringLiteral("objcopy"), QStringLiteral("bin/arm-none-eabi-objcopy.exe"));
    p.programs.insert(QStringLiteral("objdump"), QStringLiteral("bin/arm-none-eabi-objdump.exe"));
    p.programs.insert(QStringLiteral("size"),    QStringLiteral("bin/arm-none-eabi-size.exe"));
    p.programs.insert(QStringLiteral("nm"),      QStringLiteral("bin/arm-none-eabi-nm.exe"));
    p.programs.insert(QStringLiteral("strip"),   QStringLiteral("bin/arm-none-eabi-strip.exe"));

    // newlib 目录候选：v7-m/nofp 是 Cortex-M3 的实际布局；再补两种历史布局做回退
    const QStringList runtime = {QStringLiteral("thumb/v7-m/nofp"),
                                 QStringLiteral("thumb/v7-m"),
                                 QStringLiteral("thumb/v6-m/nofp")};

    QStringList nanoSpecs, nosysSpecs, libcNano, libmNano, libnosys, libstdcxxNano, libsupcxxNano;
    for (const QString &dir : runtime) {
        const QString base = QStringLiteral("arm-none-eabi/lib/") + dir + QStringLiteral("/");
        nanoSpecs    << base + QStringLiteral("nano.specs");
        nosysSpecs   << base + QStringLiteral("nosys.specs");
        libcNano     << base + QStringLiteral("libc_nano.a");
        libmNano     << base + QStringLiteral("libm_nano.a");
        libnosys     << base + QStringLiteral("libnosys.a");
        libstdcxxNano << base + QStringLiteral("libstdc++_nano.a");
        libsupcxxNano << base + QStringLiteral("libsupc++_nano.a");
    }
    // specs 也可能直接在 lib/ 下（xPack 包同时给了两套位置）
    nanoSpecs  << QStringLiteral("arm-none-eabi/lib/nano.specs");
    nosysSpecs << QStringLiteral("arm-none-eabi/lib/nosys.specs");

    p.capabilityCandidates.insert(QStringLiteral("nanoSpecs"), nanoSpecs);
    p.capabilityCandidates.insert(QStringLiteral("nosysSpecs"), nosysSpecs);
    p.capabilityCandidates.insert(QStringLiteral("libcNano"), libcNano);
    p.capabilityCandidates.insert(QStringLiteral("libmNano"), libmNano);
    p.capabilityCandidates.insert(QStringLiteral("libnosys"), libnosys);
    p.capabilityCandidates.insert(QStringLiteral("libstdcxxNano"), libstdcxxNano);
    p.capabilityCandidates.insert(QStringLiteral("libsupcxxNano"), libsupcxxNano);

    // 15.2 起 gcc 默认 -std=gnu23，这里显式钉回 gnu11（D26），两端一致
    p.defaultCFlags = {
        QStringLiteral("-std=gnu11"),
        QStringLiteral("-ffunction-sections"),
        QStringLiteral("-fdata-sections"),
        QStringLiteral("-fno-common"),
        QStringLiteral("-Wall"),
        QStringLiteral("-Wextra"),
        QStringLiteral("-finput-charset=UTF-8"),   // M50：中文注释不炸
        QStringLiteral("-fexec-charset=UTF-8"),
    };
    p.defaultCxxFlags = {
        QStringLiteral("-std=gnu++17"),
        QStringLiteral("-fno-exceptions"),         // M49：默认关，向导可开
        QStringLiteral("-fno-rtti"),
        QStringLiteral("-fno-use-cxa-atexit"),
        QStringLiteral("-ffunction-sections"),
        QStringLiteral("-fdata-sections"),
    };
    p.defaultLinkFlags = {
        QStringLiteral("-Wl,--gc-sections"),       // 必须配 -ffunction-sections -fdata-sections
        QStringLiteral("-Wl,--print-memory-usage"),
        QStringLiteral("-Wl,-Map=output.map"),
    };

    // 探测参数（回退链）：12.3 起 -dumpfullversion 有输出；10.3 可能只回空，
    // 再退 -dumpversion / --version 首行。probe 只认 exitCode=0 且非空的输出。
    p.versionProbeArgs = {QStringLiteral("-dumpfullversion"),
                          QStringLiteral("-dumpversion"),
                          QStringLiteral("--version")};
    p.tripleProbeArg = QStringLiteral("-dumpmachine");

    p.processor.id = QStringLiteral("cortex-m3");
    p.processor.cpu = QStringLiteral("cortex-m3");
    p.processor.floatAbi = QStringLiteral("soft");
    p.processor.thumb = true;
    p.processor.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

// ------------------------------------------------------------------------------
// 阶段四 T4.2：多编译器 profile 工厂（数据描述）
// ------------------------------------------------------------------------------

ToolchainProfile ToolchainProfile::ac6Arm()
{
    ToolchainProfile p;
    p.id = QStringLiteral("ac6");
    p.label = QStringLiteral("ARM Compiler 6 (armclang)");
    p.vendor = QStringLiteral("ARM");

    // 程序名按 AC6 独立工具链 / Keil MDK ARMCLANG/bin 的公开布局；
    // 实际安装位置因版本而异，需真机核对后由用户 JSON 覆盖 programs 逻辑名。
    p.programs.insert(QStringLiteral("cc"),      QStringLiteral("bin/armclang.exe"));
    p.programs.insert(QStringLiteral("cxx"),     QStringLiteral("bin/armclang.exe"));
    p.programs.insert(QStringLiteral("ar"),      QStringLiteral("bin/armar.exe"));
    p.programs.insert(QStringLiteral("ld"),      QStringLiteral("bin/armlink.exe"));
    p.programs.insert(QStringLiteral("objcopy"), QStringLiteral("bin/fromelf.exe"));
    p.programs.insert(QStringLiteral("size"),    QStringLiteral("bin/fromelf.exe"));
    p.programs.insert(QStringLiteral("nm"),      QStringLiteral("bin/fromelf.exe"));

    // 运行时能力（真机核实：ARMCLANG/lib/armlib/c_*.l 存在）；无 newlib specs 概念。
    // 能力名与 GCC 的 7 个 newlib 名不同，probe 不写死 newlib 话术。
    p.capabilityCandidates.insert(QStringLiteral("armlib"), {
        QStringLiteral("lib/armlib/c_2.l"),
        QStringLiteral("lib/armlib/c_8.l"),
    });

    // 真机实测：-dumpfullversion 返回 rc=1 且把 fatal error 写进 stdout，
    // -dumpversion=13.0.0、--version 首行="Product: MDK Plus 5.35"。
    // 只给 --version：回退链唯一一项，避免把错误信息当版本；-dumpmachine 返回
    // "unspecified-arm-none-unspecified" 无意义，留空不探测。
    p.versionProbeArgs = {QStringLiteral("--version")};
    p.tripleProbeArg.clear();

    // 通用开关（不含内核开关，内核开关由 compiler_dialect::archFlagsFor 生成）。
    p.defaultCFlags = {
        QStringLiteral("-std=gnu11"),
        QStringLiteral("-ffunction-sections"),
        QStringLiteral("-fdata-sections"),
        QStringLiteral("-Wall"),
    };
    p.defaultCxxFlags = {
        QStringLiteral("-std=gnu++17"),
        QStringLiteral("-fno-exceptions"),
        QStringLiteral("-fno-rtti"),
        QStringLiteral("-ffunction-sections"),
        QStringLiteral("-fdata-sections"),
    };
    p.defaultLinkFlags = {
        QStringLiteral("--map"),
        QStringLiteral("--info"),
        QStringLiteral("sizes"),
    };

    p.processor.id = QStringLiteral("cortex-m3");
    p.processor.cpu = QStringLiteral("cortex-m3");
    p.processor.floatAbi = QStringLiteral("soft");
    p.processor.thumb = true;
    // AC6 无 newlib runtimeDir 概念，留空（runtimeDirs() 返回空，不误拼 newlib 库）
    return p;
}

ToolchainProfile ToolchainProfile::iarArm()
{
    ToolchainProfile p;
    p.id = QStringLiteral("iar");
    p.label = QStringLiteral("IAR EWARM (iccarm)");
    p.vendor = QStringLiteral("IAR Systems");

    // 程序名按 EWARM 公开布局 arm/bin；实际安装位置需真机核对后由用户 JSON 覆盖。
    p.programs.insert(QStringLiteral("cc"),      QStringLiteral("arm/bin/iccarm.exe"));
    p.programs.insert(QStringLiteral("cxx"),     QStringLiteral("arm/bin/iccarm.exe"));
    p.programs.insert(QStringLiteral("ar"),      QStringLiteral("arm/bin/iarchive.exe"));
    p.programs.insert(QStringLiteral("ld"),      QStringLiteral("arm/bin/ilinkarm.exe"));
    p.programs.insert(QStringLiteral("objcopy"), QStringLiteral("arm/bin/ielftool.exe"));
    p.programs.insert(QStringLiteral("size"),    QStringLiteral("arm/bin/ielftool.exe"));
    p.programs.insert(QStringLiteral("nm"),      QStringLiteral("arm/bin/ielftool.exe"));

    // 运行时能力（真机核实：EWARM/arm/lib/dl4t_*.a 存在）；DLIB 对应 --dlib_config。
    p.capabilityCandidates.insert(QStringLiteral("dlib"), {
        QStringLiteral("arm/lib/dl4t_abf.a"),
        QStringLiteral("arm/lib/dl4t_abn.a"),
    });

    // 真机实测：iccarm 只接受 --version（首行 "IAR ANSI C/C++ Compiler V8.32..."），
    // -dumpfullversion/-dumpmachine 均 rc=2 无输出。
    p.versionProbeArgs = {QStringLiteral("--version")};
    p.tripleProbeArg.clear();

    // 通用开关（不含内核开关：--cpu/--fpu 由 compiler_dialect::archFlagsFor 生成）。
    p.defaultCFlags = {
        QStringLiteral("--dlib_config"),
        QStringLiteral("normal"),
        QStringLiteral("--require_prototypes"),
    };
    p.defaultCxxFlags = {
        QStringLiteral("--dlib_config"),
        QStringLiteral("normal"),
        QStringLiteral("--require_prototypes"),
    };
    p.defaultLinkFlags = {
        QStringLiteral("--map"),
    };

    p.processor.id = QStringLiteral("cortex-m3");
    p.processor.cpu = QStringLiteral("cortex-m3");
    p.processor.floatAbi = QStringLiteral("soft");
    p.processor.thumb = true;
    return p;
}

// ------------------------------------------------------------------------------
// JSON 往返
// ------------------------------------------------------------------------------

ToolchainProfile ToolchainProfile::fromJson(const QByteArray &json, QString *error)
{
    ToolchainProfile p = gccArm();   // 缺字段时保留内置默认，避免半截 profile
    QJsonParseError pe {};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("JSON 解析失败：") + pe.errorString();
        return {};
    }

    const QJsonObject root = doc.object();
    if (root.contains(QStringLiteral("id")))
        p.id = root.value(QStringLiteral("id")).toString(p.id);
    if (root.contains(QStringLiteral("label")))
        p.label = root.value(QStringLiteral("label")).toString(p.label);
    if (root.contains(QStringLiteral("vendor")))
        p.vendor = root.value(QStringLiteral("vendor")).toString(p.vendor);

    if (root.value(QStringLiteral("programs")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("programs")).toObject();
        // 整体替换而非增量合并：JSON 给出 programs 就是完整描述，
        // 否则从 gccArm() 起步读 AC6/IAR profile 会残留 gcc 的 gdb/objdump/strip 路径。
        p.programs.clear();
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            // 值类型不对（数字/数组等）时 toString() 静默给空串，落库成空路径——直接拒
            if (!it.value().isString()) {
                if (error)
                    *error = QStringLiteral("programs.%1 的值必须是字符串").arg(it.key());
                return {};
            }
            p.programs.insert(it.key(), it.value().toString());
        }
    }
    if (root.value(QStringLiteral("capabilityFiles")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("capabilityFiles")).toObject();
        // 同理整体替换：AC6/IAR 无 newlib specs，不能残留 GCC 的 7 个能力候选。
        p.capabilityCandidates.clear();
        for (auto it = obj.begin(); it != obj.end(); ++it)
            p.capabilityCandidates.insert(it.key(), toStringList(it.value()));
    }
    // 三个 flag 列表：值不是字符串/数组时 toStringList 静默给空表、清掉内置默认——直接拒
    const auto assignFlags = [root, error](const char *key, QStringList &target) -> bool {
        const QJsonValue v = root.value(QString::fromLatin1(key));
        if (v.isUndefined())
            return true;
        if (!v.isArray() && !v.isString()) {
            if (error)
                *error = QStringLiteral("%1 必须是字符串或字符串数组").arg(QString::fromLatin1(key));
            return false;
        }
        target = toStringList(v);
        return true;
    };
    if (!assignFlags("defaultCFlags", p.defaultCFlags)
        || !assignFlags("defaultCxxFlags", p.defaultCxxFlags)
        || !assignFlags("defaultLinkFlags", p.defaultLinkFlags))
        return {};

    // 探测参数：未给时保留内置默认（GCC 三件套）；给了空数组 = 显式不探测。
    const QJsonValue vArgs = root.value(QStringLiteral("versionProbeArgs"));
    if (vArgs.isArray() || vArgs.isString()) {
        p.versionProbeArgs = toStringList(vArgs);
    } else if (root.contains(QStringLiteral("versionProbeArgs"))) {
        if (error)
            *error = QStringLiteral("versionProbeArgs 必须是字符串或字符串数组");
        return {};
    }
    const QJsonValue vTriple = root.value(QStringLiteral("tripleProbeArg"));
    if (root.contains(QStringLiteral("tripleProbeArg"))) {
        if (!vTriple.isString()) {
            if (error)
                *error = QStringLiteral("tripleProbeArg 必须是字符串");
            return {};
        }
        p.tripleProbeArg = vTriple.toString();
    }

    if (root.value(QStringLiteral("processor")).isObject()) {
        const QJsonObject obj = root.value(QStringLiteral("processor")).toObject();
        p.processor.id         = obj.value(QStringLiteral("id")).toString(p.processor.id);
        p.processor.cpu        = obj.value(QStringLiteral("cpu")).toString(p.processor.cpu);
        p.processor.fpu        = obj.value(QStringLiteral("fpu")).toString(p.processor.fpu);
        p.processor.floatAbi   = obj.value(QStringLiteral("floatAbi")).toString(p.processor.floatAbi);
        p.processor.runtimeDir = obj.value(QStringLiteral("runtimeDir")).toString(p.processor.runtimeDir);
        if (obj.contains(QStringLiteral("thumb")))
            p.processor.thumb = obj.value(QStringLiteral("thumb")).toBool(p.processor.thumb);
    }
    return p;
}

QByteArray ToolchainProfile::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("id"), id);
    root.insert(QStringLiteral("label"), label);
    root.insert(QStringLiteral("vendor"), vendor);

    QJsonObject progs;
    for (auto it = programs.begin(); it != programs.end(); ++it)
        progs.insert(it.key(), it.value());
    root.insert(QStringLiteral("programs"), progs);

    QJsonObject caps;
    for (auto it = capabilityCandidates.begin(); it != capabilityCandidates.end(); ++it) {
        QJsonArray arr;
        for (const QString &s : it.value())
            arr.append(s);
        caps.insert(it.key(), arr);
    }
    root.insert(QStringLiteral("capabilityFiles"), caps);

    auto toArr = [](const QStringList &l) {
        QJsonArray a;
        for (const QString &s : l)
            a.append(s);
        return a;
    };
    root.insert(QStringLiteral("defaultCFlags"), toArr(defaultCFlags));
    root.insert(QStringLiteral("defaultCxxFlags"), toArr(defaultCxxFlags));
    root.insert(QStringLiteral("defaultLinkFlags"), toArr(defaultLinkFlags));
    root.insert(QStringLiteral("versionProbeArgs"), toArr(versionProbeArgs));
    root.insert(QStringLiteral("tripleProbeArg"), tripleProbeArg);

    QJsonObject proc;
    proc.insert(QStringLiteral("id"), processor.id);
    proc.insert(QStringLiteral("cpu"), processor.cpu);
    proc.insert(QStringLiteral("fpu"), processor.fpu);
    proc.insert(QStringLiteral("floatAbi"), processor.floatAbi);
    proc.insert(QStringLiteral("thumb"), processor.thumb);
    proc.insert(QStringLiteral("runtimeDir"), processor.runtimeDir);
    root.insert(QStringLiteral("processor"), proc);

    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

// ------------------------------------------------------------------------------
// 查询
// ------------------------------------------------------------------------------

QString ToolchainProfile::programRelative(const QString &name) const
{
    return programs.value(name);
}

QStringList ToolchainProfile::requiredPrograms() const
{
    // 缺了就直接"跑不起来"的那些；gdb 缺失只影响调试，不算必需（§6.12 降级表）
    return {QStringLiteral("cc"), QStringLiteral("cxx"), QStringLiteral("objcopy"),
            QStringLiteral("size"), QStringLiteral("ar"), QStringLiteral("ld")};
}

QStringList ToolchainProfile::capabilityNames() const
{
    // 稳定顺序：自检与日志比对不受 QHash 顺序影响。
    // GCC 的 7 个 newlib 名保持历史优先序（零回归）；其他家族的运行时能力
    // （AC6 armlib / IAR dlib）按字母序追加，由 profile 数据驱动而非写死。
    static const QStringList newlibOrder = {
        QStringLiteral("nanoSpecs"), QStringLiteral("nosysSpecs"),
        QStringLiteral("libcNano"), QStringLiteral("libmNano"),
        QStringLiteral("libnosys"), QStringLiteral("libstdcxxNano"),
        QStringLiteral("libsupcxxNano")
    };
    QStringList names;
    for (const QString &name : newlibOrder)
        if (capabilityCandidates.contains(name))
            names << name;
    QStringList extra;
    for (const QString &key : capabilityCandidates.keys())
        if (!newlibOrder.contains(key))
            extra << key;
    extra.sort(Qt::CaseSensitive);
    return names + extra;
}

QString ToolchainProfile::describe() const
{
    return QStringLiteral("%1 (%2)  %3  programs=%4  caps=%5")
        .arg(label, id, processor.describe())
        .arg(programs.size())
        .arg(capabilityNames().size());
}

} // namespace McuPack::Domain
