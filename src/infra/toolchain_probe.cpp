// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "toolchain_probe.h"

#include "toolchain_profile.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>

namespace McuPack::Infra {

QString ToolchainReport::summary() const
{
    QStringList lines;
    lines << QStringLiteral("root      : ") + root;
    lines << QStringLiteral("profile   : ") + profileId;
    lines << QStringLiteral("version   : ") + (compilerVersion.isEmpty() ? QStringLiteral("(未取到)") : compilerVersion);
    lines << QStringLiteral("triple    : ") + (targetTriple.isEmpty() ? QStringLiteral("(未取到)") : targetTriple);

    QStringList caps;
    for (const QString &c : capabilities)
        caps << (c + QStringLiteral("=OK"));
    for (const QString &c : missing)
        caps << (c + QStringLiteral("=-"));
    lines << QStringLiteral("caps      : ") + caps.join(QStringLiteral(" "));

    if (!missingPrograms.isEmpty())
        lines << QStringLiteral("缺程序    : ") + missingPrograms.join(QStringLiteral(", "));
    for (const QString &d : degradations)
        lines << QStringLiteral("降级      : ") + d;
    lines << QStringLiteral("结论      : ") + (ok ? QStringLiteral("可用") : QStringLiteral("不可用"));
    return lines.join(QLatin1Char('\n'));
}

QString ToolchainProbe::runCapture(const QString &exe, const QStringList &args, int timeoutMs, bool *ok)
{
    if (ok)
        *ok = false;
    if (!QFileInfo::exists(exe))
        return {};

    QProcess p;
    p.setProgram(exe);
    p.setArguments(args);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start();
    if (!p.waitForStarted(timeoutMs))
        return {};
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(2000);
        return {};
    }
    if (p.exitStatus() != QProcess::NormalExit)
        return {};

    const QString out = QString::fromLocal8Bit(p.readAll()).trimmed();
    // gcc 有些参数（如 --version 的尾部）会把警告写进 stderr，合并通道后一并返回；
    // 只要进程正常退出就算成功，内容交给调用方判断。
    if (ok)
        *ok = !out.isEmpty();
    return out;
}

ToolchainReport ToolchainProbe::probe(const QString &root,
                                      const Domain::ToolchainProfile &profile,
                                      int timeoutMs)
{
    ToolchainReport r;
    r.root = QDir(root).absolutePath();
    r.profileId = profile.id;

    // ---- 1. 程序存在性 ----
    QStringList required = profile.requiredPrograms();
    for (auto it = profile.programs.begin(); it != profile.programs.end(); ++it) {
        const QString abs = QDir(r.root).filePath(it.value());
        if (QFileInfo::exists(abs)) {
            r.programPaths.insert(it.key(), abs);
        } else {
            r.programPaths.insert(it.key(), QString());
            if (required.contains(it.key()))
                r.missingPrograms << it.key();
        }
    }
    // 稳定顺序输出缺失项，避免哈希顺序导致的日志抖动
    QStringList sortedMissing;
    for (const QString &name : required)
        if (r.missingPrograms.contains(name))
            sortedMissing << name;
    r.missingPrograms = sortedMissing;

    // ---- 2. 版本与目标三元组（仅显示） ----
    const QString cc = r.programPaths.value(QStringLiteral("cc"));
    if (!cc.isEmpty()) {
        bool ok = false;
        QString ver = runCapture(cc, {QStringLiteral("-dumpfullversion")}, timeoutMs, &ok);

        // 12.3 起才保证 -dumpfullversion 有输出；10.3 可能只回空，退回 --version 首行
        if (ver.isEmpty())
            ver = runCapture(cc, {QStringLiteral("-dumpversion")}, timeoutMs, &ok);
        if (ver.isEmpty()) {
            const QString all = runCapture(cc, {QStringLiteral("--version")}, timeoutMs, &ok);
            if (!all.isEmpty())
                ver = all.section(QLatin1Char('\n'), 0, 0);
        }
        r.compilerVersion = ver;
        r.targetTriple = runCapture(cc, {QStringLiteral("-dumpmachine")}, timeoutMs, &ok);
    }

    // ---- 3. 能力：按服务端给的候选文件是否至少存在一个 ----
    bool anySpecs = false;
    for (const QString &cap : profile.capabilityNames()) {
        const QStringList candidates = profile.capabilityCandidates.value(cap);
        bool found = false;
        for (const QString &rel : candidates) {
            const QString abs = QDir(r.root).filePath(rel);
            if (QFileInfo::exists(abs)) {
                found = true;
                break;
            }
        }
        if (found) {
            r.capabilities << cap;
            if (cap == QLatin1String("nanoSpecs") || cap == QLatin1String("nosysSpecs"))
                anySpecs = true;
        } else {
            r.missing << cap;
        }
    }

    // gdb / size / objcopy 是否存在，也作为能力记一笔（它们不是"文件"能力而是"程序"能力）
    const struct { const char *name; const char *label; const char *fallback; } toolCaps[] = {
        {"gdb",     "gdb",     "无 gdb：只能编译+烧录，不能调试"},
        {"size",    "size",    "无 size：产物体积只能靠 objdump 粗估"},
        {"objcopy", "objcopy", "无 objcopy：生成不了 .hex/.bin"},
    };
    for (const auto &tc : toolCaps) {
        const QString path = r.programPaths.value(QString::fromLatin1(tc.name));
        if (!path.isEmpty()) {
            r.capabilities << QString::fromLatin1(tc.label);
        } else {
            r.missing << QString::fromLatin1(tc.label);
            r.degradations << QString::fromUtf8(tc.fallback);
        }
    }

    // ---- 4. 降级说明（照 §6.12 的降级表说话，别只报"缺失"） ----
    if (!r.capabilities.contains(QStringLiteral("nanoSpecs")))
        r.degradations << QStringLiteral("无 nano.specs：退回全量 newlib，Flash 占用变大（可编译，需提示）");
    if (!r.capabilities.contains(QStringLiteral("nosysSpecs")))
        r.degradations << QStringLiteral("无 nosys.specs：改用模板自带的 syscalls.c 顶上（附录 I.7）");
    if (!r.capabilities.contains(QStringLiteral("libmNano")) &&
        r.capabilities.contains(QStringLiteral("nanoSpecs")))
        r.degradations << QStringLiteral("nano.specs 在，但 libm_nano.a 缺失：浮点运算会拉入全量 libm");

    r.ok = r.missingPrograms.isEmpty() && anySpecs;
    if (!r.ok && r.missingPrograms.isEmpty() && !anySpecs)
        r.degradations << QStringLiteral("nano.specs 与 nosys.specs 都没有：编译能过但链接会缺 _write 等符号");
    return r;
}

} // namespace McuPack::Infra
