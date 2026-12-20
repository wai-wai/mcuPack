// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "toolchain_probe.h"

#include "mcupacktr.h"

#include "toolchain_profile.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QThread>

namespace McuPack::Infra {

namespace {

// R-P2：stopThread（app 层收尾）强停前先 requestInterruption；被停线程里的
// QProcess 阻塞等待必须能感知打断，否则只能等 stopThread 20s 超时后 terminate——
// 线程栈直接死掉、QProcess 析构不跑，gcc/pyocd 子进程变孤儿继续占探针/串口。
bool threadStopRequested()
{
    QThread *t = QThread::currentThread();
    return t && t->isInterruptionRequested();
}

// 等价 waitForFinished(timeoutMs)：200ms 分片轮询，打断或到点都 kill + 收尸
// 后早退（与原超时口径一致）。正常退出返回 true。
bool waitFinishedInterruptible(QProcess &p, int timeoutMs)
{
    QElapsedTimer clock;
    clock.start();
    while (!p.waitForFinished(200)) {
        if (threadStopRequested() || clock.elapsed() >= timeoutMs) {
            p.kill();
            p.waitForFinished(2000);
            return false;
        }
    }
    return true;
}

} // namespace

QString ToolchainReport::summary() const
{
    QStringList lines;
    lines << QStringLiteral("root      : ") + root;
    lines << QStringLiteral("profile   : ") + profileId;
    lines << QStringLiteral("version   : ") + (compilerVersion.isEmpty() ? Tr::tr("(未取到)") : compilerVersion);
    lines << QStringLiteral("triple    : ") + (targetTriple.isEmpty() ? Tr::tr("(未取到)") : targetTriple);

    QStringList caps;
    for (const QString &c : capabilities)
        caps << (c + QStringLiteral("=OK"));
    for (const QString &c : missing)
        caps << (c + QStringLiteral("=-"));
    lines << QStringLiteral("caps      : ") + caps.join(QStringLiteral(" "));

    if (!missingPrograms.isEmpty())
        lines << Tr::tr("缺程序    : ") + missingPrograms.join(QStringLiteral(", "));
    for (const QString &d : degradations)
        lines << Tr::tr("降级      : ") + d;
    lines << Tr::tr("结论      : ") + (ok ? Tr::tr("可用") : Tr::tr("不可用"));
    return lines.join(QLatin1Char('\n'));
}

QString ToolchainProbe::runCapture(const QString &exe, const QStringList &args, int timeoutMs, bool *ok)
{
    if (ok)
        *ok = false;
    if (!QFileInfo::exists(exe))
        return {};
    if (threadStopRequested())   // 已打断：不再起新子进程
        return {};

    QProcess p;
    p.setProgram(exe);
    p.setArguments(args);
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start();
    if (!p.waitForStarted(timeoutMs)) {
        // F9-5：超时返回前必须收尸——waitForStarted 超时只说明还没进 Running，
        // 进程可能正在启动，栈上 QProcess 析构会留下 gcc 孤儿 + Qt 运行期警告。
        if (p.state() != QProcess::NotRunning) {
            p.kill();
            p.waitForFinished(2000);
        }
        return {};
    }
    if (!waitFinishedInterruptible(p, timeoutMs))
        return {};
    // 必须同时看 exitStatus 与 exitCode：armclang -dumpfullversion 返回 rc=1 但属
    // NormalExit，且把 "fatal error: no target architecture given" 写进 stdout——
    // 只看 exitStatus 会把这行错误当成版本号（真机实测）。非零退出一律视为失败，
    // 让调用方的参数回退链继续尝试下一个。
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        return {};

    const QString out = QString::fromLocal8Bit(p.readAll()).trimmed();
    // 编译器把警告写进 stderr 时合并通道会一并返回；进程成功退出即算成功，
    // 内容交给调用方判断（版本回退链只取首个非空输出）。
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
        // 参数回退链来自 profile 数据（D27）：GCC 三件套 / AC6·IAR 只给 --version。
        // runCapture 已要求 exitCode=0 且输出非空，首个非空结果即有效版本。
        for (const QString &arg : profile.versionProbeArgs) {
            const QString out = runCapture(cc, {arg}, timeoutMs);
            if (!out.isEmpty()) {
                r.compilerVersion = out.section(QLatin1Char('\n'), 0, 0);
                break;
            }
        }
        // AC6 的 -dumpmachine 返回 "unspecified-arm-none-unspecified"、IAR 不支持，
        // 两者 profile 留空此字段 → 不探测，UI 诚实显示"(未取到)"。
        if (!profile.tripleProbeArg.isEmpty()) {
            const QString triple = runCapture(cc, {profile.tripleProbeArg}, timeoutMs);
            if (!triple.isEmpty())
                r.targetTriple = triple.section(QLatin1Char('\n'), 0, 0);
        }
    }

    // ---- 3. 能力：按服务端给的候选文件是否至少存在一个 ----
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
        if (found)
            r.capabilities << cap;
        else
            r.missing << cap;
    }

    // gdb / size / objcopy 是否存在，也作为能力记一笔（它们不是"文件"能力而是"程序"能力）
    const struct { const char *name; const char *label; QString fallback; } toolCaps[] = {
        {"gdb",     "gdb",     Tr::tr("无 gdb：只能编译+烧录，不能调试")},
        {"size",    "size",    Tr::tr("无 size：产物体积只能靠 objdump 粗估")},
        {"objcopy", "objcopy", Tr::tr("无 objcopy：生成不了 .hex/.bin")},
    };
    for (const auto &tc : toolCaps) {
        const QString path = r.programPaths.value(QString::fromLatin1(tc.name));
        if (!path.isEmpty()) {
            r.capabilities << QString::fromLatin1(tc.label);
        } else {
            r.missing << QString::fromLatin1(tc.label);
            r.degradations << tc.fallback;
        }
    }

    // ---- 4. 降级与结论：纯判定抽成 finalizeReport，可离线单测 ----
    finalizeReport(profile, r);
    return r;
}

void ToolchainProbe::finalizeReport(const Domain::ToolchainProfile &profile, ToolchainReport &r)
{
    // GCC 仍以 nano/nosys specs 为可用性判据（零回归）；AC6/IAR 的 profile 没有
    // 这两个 key，改以其运行时能力（armlib/dlib）为准，不再永远判"不可用"。
    const bool hasNewlibModel = profile.capabilityCandidates.contains(QStringLiteral("nanoSpecs"))
                             || profile.capabilityCandidates.contains(QStringLiteral("nosysSpecs"));
    const bool anySpecs = r.capabilities.contains(QStringLiteral("nanoSpecs"))
                       || r.capabilities.contains(QStringLiteral("nosysSpecs"));

    // newlib 话术只对声明了 newlib 能力的 profile 说；AC6/IAR 用各自的运行时。
    if (hasNewlibModel) {
        if (!r.capabilities.contains(QStringLiteral("nanoSpecs")))
            r.degradations << Tr::tr("无 nano.specs：退回全量 newlib，Flash 占用变大（可编译，需提示）");
        if (!r.capabilities.contains(QStringLiteral("nosysSpecs")))
            r.degradations << Tr::tr("无 nosys.specs：改用模板自带的 syscalls.c 顶上（附录 I.7）");
        if (!r.capabilities.contains(QStringLiteral("libmNano")) &&
            r.capabilities.contains(QStringLiteral("nanoSpecs")))
            r.degradations << Tr::tr("nano.specs 在，但 libm_nano.a 缺失：浮点运算会拉入全量 libm");
    } else if (r.capabilities.isEmpty()) {
        r.degradations << Tr::tr("运行时库缺失（%1）：编译可能过但链接会失败")
                          .arg(profile.capabilityNames().join(QStringLiteral(", ")));
    }

    const bool capabilityOk = hasNewlibModel ? anySpecs : !r.capabilities.isEmpty();
    r.ok = r.missingPrograms.isEmpty() && capabilityOk;
    if (!r.ok && r.missingPrograms.isEmpty() && hasNewlibModel && !anySpecs)
        r.degradations << Tr::tr("nano.specs 与 nosys.specs 都没有：编译能过但链接会缺 _write 等符号");
}

} // namespace McuPack::Infra
