// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "environment_check.h"

#include "error_codes.h"
#include "generation_defaults.h"
#include "mcupacktr.h"
#include "settings_store.h"

#include "toolchain_profile.h"
#include "toolchain_probe.h"
#include "probe/probe_detector.h"
#include "debugserver/debug_server_supervisor.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QThread>

namespace McuPack::App {

using Infra::ProbeBackend;
using Infra::ProbeDetector;
using Infra::ProbeKind;
using Infra::ProbeScanResult;

namespace {

CheckItem make(const char *id, const QString &label, CheckLevel level, const QString &detail)
{
    CheckItem item;
    item.id = QString::fromLatin1(id);
    item.label = label;
    item.level = level;
    item.detail = detail;
    return item;
}

} // namespace

QString CheckItem::levelText() const
{
    switch (level) {
    case CheckLevel::Ok:
        return QStringLiteral("OK");
    case CheckLevel::Warn:
        return Tr::tr("警告");
    case CheckLevel::Error:
        return Tr::tr("错误");
    }
    return QStringLiteral("?");
}

QString CheckItem::oneLine() const
{
    return Tr::tr("[%1] %2：%3").arg(levelText(), label, detail);
}

int EnvironmentReport::errors() const
{
    int n = 0;
    for (const CheckItem &i : items) {
        if (i.level == CheckLevel::Error)
            ++n;
    }
    return n;
}

int EnvironmentReport::warnings() const
{
    int n = 0;
    for (const CheckItem &i : items) {
        if (i.level == CheckLevel::Warn)
            ++n;
    }
    return n;
}

QString EnvironmentReport::toPlainText() const
{
    QStringList lines;
    for (const CheckItem &i : items)
        lines << i.oneLine();
    lines << QString();
    lines << Tr::tr("结论：%1 个错误，%2 个警告。%3")
                 .arg(errors())
                 .arg(warnings())
                 .arg(ok() ? Tr::tr("可以生成工程。")
                           : Tr::tr("先修掉错误项再生成。"));
    return lines.join(QLatin1Char('\n'));
}

const CheckItem *EnvironmentReport::find(const QString &id) const
{
    for (const CheckItem &i : items) {
        if (i.id == id)
            return &i;
    }
    return nullptr;
}

EnvironmentRequest EnvironmentRequest::from(SettingsStore &settings)
{
    EnvironmentRequest r;
    r.toolsRoot = settings.env().toolsRoot();
    r.gccDir = settings.env().gccDir();
    r.cmsisIncludeDir = settings.env().cmsisIncludeDir();
    r.packRoots = settings.env().packRoots();
    r.pyocdDir = settings.env().read().pyocdDir;
    r.jlinkDir = settings.env().read().jlinkDir;
    r.openocdDir = settings.env().read().openocdDir;
    return r;
}

EnvironmentReport EnvironmentCheck::run(SettingsStore &settings)
{
    return run(EnvironmentRequest::from(settings));
}

EnvironmentReport EnvironmentCheck::run(const EnvironmentRequest &request)
{
    EnvironmentReport report;

    // ---- tools 根目录 ----
    const QString toolsRoot = request.toolsRoot;
    if (toolsRoot.isEmpty()) {
        report.items << make("toolsRoot", Tr::tr("工具根目录"), CheckLevel::Warn,
                             Tr::tr("未设置（设置项 McuPack/paths/toolsRoot 或环境变量 "
                                            "MCUPACK_TOOLS_ROOT）；pack/gcc/cmsis 的默认值无从推导"));
    } else if (!QFileInfo(toolsRoot).isDir()) {
        report.items << make("toolsRoot", Tr::tr("工具根目录"), CheckLevel::Error,
                             Tr::tr("%1目录不存在：%2")
                                 .arg(Domain::errorTag(QStringLiteral("MCU-E010")), toolsRoot));
    } else {
        report.items << make("toolsRoot", Tr::tr("工具根目录"), CheckLevel::Ok, toolsRoot);
    }

    // ---- pack 根目录 ----
    const QStringList roots = request.packRoots;
    if (roots.isEmpty()) {
        report.items << make("packRoots", Tr::tr("Pack 根目录"), CheckLevel::Error,
                             Tr::tr("%1没有任何 pack 根目录；生成器拿不到器件事实")
                                 .arg(Domain::errorTag(QStringLiteral("MCU-E011"))));
    } else {
        QStringList missing;
        int packCount = 0;
        for (const QString &root : roots) {
            const QFileInfo fi(root);
            if (!fi.isDir()) {
                missing << root;
                continue;
            }
            const QDir dir(fi.absoluteFilePath());
            packCount += dir.entryList({QStringLiteral("*.pack")}, QDir::Files).size();
        }
        if (!missing.isEmpty()) {
            report.items << make("packRoots", Tr::tr("Pack 根目录"), CheckLevel::Error,
                                 Tr::tr("%1不存在：%2")
                                     .arg(Domain::errorTag(QStringLiteral("MCU-E011")),
                                          missing.join(Tr::tr("；"))));
        } else if (packCount == 0) {
            report.items << make("packRoots", Tr::tr("Pack 根目录"), CheckLevel::Warn,
                                 Tr::tr("目录可访问，但没找到 *.pack：%1")
                                     .arg(roots.join(Tr::tr("；"))));
        } else {
            report.items << make("packRoots", Tr::tr("Pack 根目录"), CheckLevel::Ok,
                                 Tr::tr("%1 个目录，%2 个 .pack").arg(roots.size()).arg(packCount));
        }
    }

    // ---- 工具链 ----
    // M60：一律走 Infra::ToolchainProbe，本层不再自己起 QProcess 跑 --version，
    // 也不再手写 exe 名单——程序表与能力候选都来自 Domain::ToolchainProfile（D27）。
    // 生成器用的是同一份探针结果，所以这里报的"能不能用"与真生成时一致。
    const QString gccDir = request.gccDir;
    const QString gccExe = QDir(gccDir).filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe"));
    const bool gccPresent = !gccDir.isEmpty() && QFileInfo(gccExe).isFile();

    const Domain::ToolchainProfile profile = Domain::ToolchainProfile::gccArm();
    Infra::ToolchainReport tc;
    if (gccPresent)
        tc = Infra::ToolchainProbe::probe(gccDir, profile);

    if (gccDir.isEmpty()) {
        report.items << make("gccDir", Tr::tr("arm-none-eabi 工具链"), CheckLevel::Error,
                             Tr::tr("%1未探测到；请指定 gcc 根目录（其下有 bin/ 与 arm-none-eabi/）")
                                 .arg(Domain::errorTag(QStringLiteral("MCU-E002"))));
    } else if (!gccPresent) {
        report.items << make("gccDir", Tr::tr("arm-none-eabi 工具链"), CheckLevel::Error,
                             Tr::tr("%1缺少 bin/arm-none-eabi-gcc.exe：%2")
                                 .arg(Domain::errorTag(QStringLiteral("MCU-E002")), gccDir));
    } else {
        const QString ver = tc.compilerVersion.isEmpty()
                                ? Tr::tr("版本未取到")
                                : QStringLiteral("gcc %1").arg(tc.compilerVersion);
        const QString triple = tc.targetTriple.isEmpty()
                                   ? QString()
                                   : Tr::tr(" · %1").arg(tc.targetTriple);
        report.items << make("gccDir", Tr::tr("arm-none-eabi 工具链"),
                             tc.compilerVersion.isEmpty() ? CheckLevel::Warn : CheckLevel::Ok,
                             Tr::tr("%1%2（%3）").arg(ver, triple, gccDir));
    }

    if (gccPresent) {
        report.items << make("gccPrograms", Tr::tr("工具链程序完整性"),
                             tc.missingPrograms.isEmpty() ? CheckLevel::Ok : CheckLevel::Error,
                             tc.missingPrograms.isEmpty()
                                 ? Tr::tr("必需程序齐全（%1 个：cc/cxx/ar/ld/objcopy/size）")
                                       .arg(profile.requiredPrograms().size())
                                 : Tr::tr("缺少：%1")
                                       .arg(tc.missingPrograms.join(QStringLiteral(", "))));

        const bool nano = tc.capabilities.contains(QStringLiteral("nanoSpecs"));
        const bool nosys = tc.capabilities.contains(QStringLiteral("nosysSpecs"));
        QStringList caps;
        caps << (nano ? Tr::tr("nano.specs 有") : Tr::tr("nano.specs 缺"));
        caps << (nosys ? Tr::tr("nosys.specs 有") : Tr::tr("nosys.specs 缺"));
        for (const QString &d : tc.degradations)
            caps << d;
        report.items << make("gccCaps", Tr::tr("newlib 能力（生成器据此开关）"),
                             (nano && nosys) ? CheckLevel::Ok : CheckLevel::Warn,
                             caps.join(Tr::tr("；")));
    }

    // ---- CMSIS Core ----
    // 探 core_cm3.h 也提示 core_cm3.h（D2-L：原实现查 cm3、警告文案说 cm4，口径打架；
    // F1 系默认工程 include 的是 cm3，cm4 属 M4 内核工程的加分项）
    const QString cmsis = request.cmsisIncludeDir;
    const QString coreHeader = QDir(cmsis).filePath(QStringLiteral("core_cm3.h"));
    if (cmsis.isEmpty()) {
        report.items << make("cmsis", Tr::tr("CMSIS Core 头"), CheckLevel::Warn,
                             Tr::tr("未设置（M3 内核的工程会用到 core_cm3.h）"));
    } else if (!QFileInfo(coreHeader).isFile()) {
        report.items << make("cmsis", Tr::tr("CMSIS Core 头"), CheckLevel::Warn,
                             Tr::tr("目录里没有 core_cm3.h：%1").arg(cmsis));
    } else {
        report.items << make("cmsis", Tr::tr("CMSIS Core 头"), CheckLevel::Ok, cmsis);
    }

    // ---- 构建工具（presets 要 Ninja；configure 要 cmake）----
    // ninja 口径与 GenerationDefaults::resolveNinja 一致（此处只是把结果画进诊断）
    const QString ninja = GenerationDefaults::resolveNinja(toolsRoot);
    if (!ninja.isEmpty()) {
        report.items << make("ninja", QStringLiteral("Ninja"), CheckLevel::Ok, ninja);
    } else {
        report.items << make("ninja", QStringLiteral("Ninja"), CheckLevel::Warn,
                             Tr::tr("PATH、工具目录与插件资源里都没有 ninja.exe；generator 为 Ninja 时会失败"));
    }

    const QString cmake = QStandardPaths::findExecutable(QStringLiteral("cmake"));
    report.items << make("cmake", QStringLiteral("CMake"),
                         cmake.isEmpty() ? CheckLevel::Warn : CheckLevel::Ok,
                         cmake.isEmpty() ? Tr::tr("PATH 里没有 cmake；生成后无法一键构建")
                                         : cmake);

    // ---- 下载/烧录工具（可选，缺了只是对应功能不可用）----
    auto optionalTool = [&report](const char *id, const QString &label, const QString &dir,
                                  const QString &exe, const QString &hint) {
        const QString candidate = QDir(dir).filePath(exe);
        if (!dir.isEmpty() && QFileInfo(candidate).isFile()) {
            report.items << make(id, label, CheckLevel::Ok, candidate);
            return;
        }
        const QString inPath = QStandardPaths::findExecutable(exe);
        if (!inPath.isEmpty()) {
            report.items << make(id, label, CheckLevel::Ok, inPath);
            return;
        }
        report.items << make(id, label, CheckLevel::Warn, hint);
    };

    // 三个调试后端的位置解析与探针/调试共用 resolveDebugServerExecutable（显式目录 →
    // <toolRoot>/sdk/<tool> → PATH）。只查"设置目录+PATH"会把 sdk/pyocd 下真在用的
    // pyocd 误报成"未找到"（工具根已填、但 pyocd 不在 PATH）。
    auto backendTool = [&report, &request](const char *id, const QString &label,
                                           Infra::DebugBackend backend, const QString &dir,
                                           const QString &hint) {
        const QString path = Infra::resolveDebugServerExecutable(backend, dir, request.toolsRoot);
        report.items << make(id, label, path.isEmpty() ? CheckLevel::Warn : CheckLevel::Ok,
                             path.isEmpty() ? hint : path);
    };
    backendTool("pyocd", QStringLiteral("pyOCD"), Infra::DebugBackend::PyOcd, request.pyocdDir,
                Tr::tr("未找到（默认烧录后端）；可用 pip 安装或指定目录"));
    backendTool("jlink", QStringLiteral("J-Link GDB Server"), Infra::DebugBackend::JLink,
                request.jlinkDir, Tr::tr("未找到（J-Link 探针需要它；只影响该后端）"));
    backendTool("openocd", QStringLiteral("OpenOCD"), Infra::DebugBackend::OpenOcd,
                request.openocdDir, Tr::tr("未找到（兜底后端）"));
    optionalTool("aria2", QStringLiteral("aria2"), QString(), QStringLiteral("aria2c.exe"),
                 Tr::tr("未找到（下载器；缺了走 Qt 原生下载）"));

    // ---- 探针（M35）：文件在不在是一回事，"真能枚举到探针"是另一回事 ----
    // 只读、只跑一次 list。没有探针按 Q11 判 Warn（界面标黄、用预填默认值），
    // 不是 Error —— 没插板子时整个工具链照样可用。
    {
        QList<ProbeBackend> backends = ProbeDetector::defaultBackends(request.toolsRoot);
        if (!request.pyocdDir.isEmpty()) {
            for (ProbeBackend &b : backends) {
                if (b.kind != ProbeKind::PyOcd)
                    continue;
                // pyocdDir 可能指 venv 根（pip 布局 exe 在 Scripts/ 下）
                const QString flat = QDir(request.pyocdDir).filePath(QStringLiteral("pyocd.exe"));
                b.exe = QFileInfo::exists(flat)
                            ? flat
                            : QDir(request.pyocdDir).filePath(QStringLiteral("Scripts/pyocd.exe"));
            }
        }

        QList<ProbeScanResult> results;
        ProbeDetector detector(backends);
        for (const ProbeBackend &b : backends) {
            // 上面 optionalTool 已经为"没装"报过 Warn，这里只枚举真装了的，
            // 免得同一个"未找到"出现两遍
            const bool hasDirPart = b.exe.contains(QLatin1Char('/'))
                                    || b.exe.contains(QLatin1Char('\\'));
            const bool present = hasDirPart ? QFileInfo::exists(b.exe)
                                            : !QStandardPaths::findExecutable(b.exe).isEmpty();
            if (!present)
                continue;
            // 诊断被停（析构走 stopThread：requestInterruption + wait）：不再逐个
            // 起 pyocd/J-Link 枚举，按已收集项返回报告——否则请求打断是空话，
            // 析构仍要堵满 20s 等待后落到 terminate 强杀。
            if (QThread::currentThread()->isInterruptionRequested())
                break;
            results << detector.scan(b);
        }

        int total = 0;
        for (const ProbeScanResult &r : results)
            total += r.probes.size();

        QStringList detailParts;
        for (const ProbeScanResult &r : results)
            detailParts << r.summary();
        const QString detail = detailParts.isEmpty()
                ? Tr::tr("没有可用的枚举工具（pyOCD / J-Link 都没装）")
                : detailParts.join(Tr::tr("；"));

        report.items << make("probes", Tr::tr("调试探针（真枚举）"),
                             total > 0 ? CheckLevel::Ok : CheckLevel::Warn,
                             total > 0 ? Tr::tr("%1 个：%2").arg(total).arg(detail)
                                       : detail + Tr::tr("（上电并接好 SWD 后再试）"));
    }

    return report;
}

} // namespace McuPack::App
