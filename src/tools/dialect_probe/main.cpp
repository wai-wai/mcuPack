// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.3 方言 CLI：列出内置三套 ToolchainProfile（gcc-arm / ac6 / iar）
// 在各自方言下的完整编译开关，供人工核对（尤其 IAR 的 --cpu/--fpu 映射）。
//
//   mcupack_dialect                             列出三套内置 profile 的开关（默认）
//   mcupack_dialect --json                      机器可读输出
//   mcupack_dialect --cpu cortex-m4 --fpu fpv4-sp-d16 --abi hard
//                                               用自定义内核核对三套方言（横向对比）
//   mcupack_dialect -profile x.json             加载外部 ToolchainProfile（同 id 覆盖内置）
//
// 组装逻辑全在 domain/compiler_dialect::flagsFor 纯函数里；本文件只做 IO 与呈现。

#include "compiler_dialect.h"
#include "toolchain_profile.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QVector>

using namespace McuPack::Domain;

namespace {

struct Options
{
    bool json = false;
    QString profilePath;
    QString cpu;
    QString fpu;
    QString abi;
};

QString usage()
{
    return QStringLiteral(
        "用法: mcupack_dialect [--json] [-profile x.json] [--cpu NAME] [--fpu NAME] [--abi NAME]\n"
        "  --json            机器可读输出\n"
        "  -profile x.json   外部 ToolchainProfile（同 id 覆盖内置，新 id 追加）\n"
        "  --cpu NAME        覆盖内核名（如 cortex-m4 / cortex-m0plus）\n"
        "  --fpu NAME        覆盖 GCC fpu 值（如 fpv4-sp-d16）\n"
        "  --abi NAME        覆盖浮点 ABI（soft / hard）\n"
        "  --cpu/--fpu/--abi 三者可单独给：未给的字段沿用各 profile 自带内核。\n");
}

bool parseArgs(const QStringList &args, Options *o, QString *error)
{
    for (int i = 0; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QStringLiteral("--json")) {
            o->json = true;
        } else if (a == QStringLiteral("-profile") || a == QStringLiteral("--profile")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("%1 缺少取值：需跟一个 JSON 文件路径").arg(a);
                return false;
            }
            o->profilePath = args.at(++i);
        } else if (a == QStringLiteral("--cpu") || a == QStringLiteral("--fpu")
                   || a == QStringLiteral("--abi")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("%1 缺少取值").arg(a);
                return false;
            }
            const QString v = args.at(++i);
            if (a == QStringLiteral("--cpu"))
                o->cpu = v;
            else if (a == QStringLiteral("--fpu"))
                o->fpu = v;
            else
                o->abi = v;
        } else {
            *error = QStringLiteral("未知参数：") + a;
            return false;
        }
    }
    return true;
}

// 内置三套 + 外部覆盖：用 QVector 保持固定顺序 gcc-arm → ac6 → iar（人眼核对习惯），
// 外部 profile 同 id 覆盖原位、新 id 追加末尾。输出顺序确定，不受 QHash 顺序影响。
QVector<ToolchainProfile> collectProfiles(const Options &o, QString *error)
{
    QVector<ToolchainProfile> out{ToolchainProfile::gccArm(), ToolchainProfile::ac6Arm(),
                                  ToolchainProfile::iarArm()};
    if (o.profilePath.isEmpty())
        return out;

    QFile f(o.profilePath);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("无法读取 profile：") + o.profilePath;
        return out;
    }
    QString parseError;
    const ToolchainProfile external = ToolchainProfile::fromJson(f.readAll(), &parseError);
    if (!parseError.isEmpty()) {
        *error = QStringLiteral("profile 解析失败：") + parseError;
        return out;
    }
    for (ToolchainProfile &p : out) {
        if (p.id == external.id) { // 同 id 覆盖原位
            p = external;
            return out;
        }
    }
    out.append(external); // 新 id 追加
    return out;
}

// 用 --cpu/--fpu/--abi 覆盖内核字段（只覆盖给了的字段），得到本次核对用的 processor。
ProcessorProfile applyProcessorOverrides(const ProcessorProfile &base, const Options &o)
{
    ProcessorProfile p = base;
    if (!o.cpu.isEmpty()) {
        p.cpu = o.cpu;
        // id 同步为 cpu 值，避免 describe() 显示 "cortex-m3 -mcpu=cortex-m4" 自相矛盾；
        // 未知内核名（如 star-mc1）同样原样呈现，不臆造。
        p.id = o.cpu;
    }
    if (!o.fpu.isEmpty())
        p.fpu = o.fpu;
    if (!o.abi.isEmpty())
        p.floatAbi = o.abi;
    return p;
}

QString joined(const QStringList &flags)
{
    return flags.isEmpty() ? QStringLiteral("(无)") : flags.join(QLatin1Char(' '));
}

void printText(const QVector<ToolchainProfile> &profiles, const Options &o, QTextStream &out)
{
    out << "== 编译器方言开关核对（供人工核对；方言策略来自 domain/compiler_dialect）==\n";
    if (!o.cpu.isEmpty() || !o.fpu.isEmpty() || !o.abi.isEmpty())
        out << "内核覆盖: " << applyProcessorOverrides(ToolchainProfile::gccArm().processor, o).describe()
            << "\n";
    int n = 0;
    for (const ToolchainProfile &p : profiles) {
        const CompilerDialect d = dialectOf(p.id);
        const ProcessorProfile proc = applyProcessorOverrides(p.processor, o);
        const DialectFlagSet f = flagsFor(p, proc, d);
        out << "\n[" << ++n << "] " << p.label << "  [" << p.id << " / "
            << dialectLabel(d) << "]\n"
            << "  内核:        " << proc.describe() << "\n"
            << "  编译程序:    " << joined(QStringList{p.programRelative(QStringLiteral("cc")),
                                                     p.programRelative(QStringLiteral("cxx"))}) << "\n"
            << "  C 开关:      " << joined(f.cFlags) << "\n"
            << "  C++ 开关:    " << joined(f.cxxFlags) << "\n"
            << "  链接开关:    " << joined(f.linkFlags) << "\n";
    }
    out << "\n提示: AC6/Clang 只比 GCC 多 --target；IAR 内核开关是 --cpu/--fpu，"
           "不含 -mthumb/-mfloat-abi。\n";
}

void printJson(const QVector<ToolchainProfile> &profiles, const Options &o, QTextStream &out)
{
    QJsonArray arr;
    for (const ToolchainProfile &p : profiles) {
        const CompilerDialect d = dialectOf(p.id);
        const ProcessorProfile proc = applyProcessorOverrides(p.processor, o);
        const DialectFlagSet f = flagsFor(p, proc, d);
        QJsonObject obj;
        obj[QStringLiteral("profileId")] = f.profileId;
        obj[QStringLiteral("profileLabel")] = p.label;
        obj[QStringLiteral("dialect")] = dialectLabel(d);
        obj[QStringLiteral("processor")] = proc.describe();
        auto toArray = [](const QStringList &l) {
            QJsonArray a;
            for (const QString &s : l)
                a.append(s);
            return a;
        };
        obj[QStringLiteral("commonFlags")] = toArray(f.commonFlags);
        obj[QStringLiteral("archFlags")] = toArray(f.archFlags);
        obj[QStringLiteral("cFlags")] = toArray(f.cFlags);
        obj[QStringLiteral("cxxFlags")] = toArray(f.cxxFlags);
        obj[QStringLiteral("linkFlags")] = toArray(f.linkFlags);
        arr.append(obj);
    }
    QJsonObject root;
    root[QStringLiteral("profiles")] = arr;
    out << QJsonDocument(root).toJson(QJsonDocument::Indented);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    QTextStream err(stderr);

    Options o;
    QString error;
    if (!parseArgs(app.arguments().mid(1), &o, &error)) {
        err << error << "\n" << usage();
        return 2;
    }
    const QVector<ToolchainProfile> profiles = collectProfiles(o, &error);
    if (!error.isEmpty()) {
        err << error << "\n";
        return 2;
    }
    if (o.json)
        printJson(profiles, o, out);
    else
        printText(profiles, o, out);
    return 0;
}
