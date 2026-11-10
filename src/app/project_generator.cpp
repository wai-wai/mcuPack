// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.2 / M1 / M24：工程生成器的**编排**半边（v2.31 拆分）。
//
// 这个文件现在只回答一个问题：生成一份工程要按什么顺序做——
// 读 pack → 解析器件 → 抽 SVD 中断 → 推链接脚本 → 探工具链能力 → 落文件 → 写元数据。
// "每个文件长什么样"全部在 `project_renderer`（纯函数，可直接断言），
// "把字节写到磁盘"在 `infra/fs/file_writer`。
//
// 拆分前这个文件 1001 行、生成与渲染混在一起；现在编排 ~280 行。

#include "project_generator.h"

#include "device_resolver.h"
#include "ld_script_builder.h"
#include "pdsc_reader.h"
#include "project_renderer.h"
#include "svd_interrupts.h"

#include "fs/file_writer.h"
#include "pack/pack_archive.h"
#include "toolchain_probe.h"
#include "toolchain_profile.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace McuPack::App {

namespace {

// 落盘 + 记账：写盘本身在 infra，这里只负责把路径记进 result.files
bool writeText(const QString &path, const QString &text, GenerationResult &res)
{
    QString error;
    if (!Infra::writeTextFile(path, text, &error)) {
        res.message = error;
        return false;
    }
    res.files << ProjectRenderer::toSlash(path);
    return true;
}

} // namespace

GenerationResult ProjectGenerator::generate(const GenerationRequest &req)
{
    GenerationResult res;

    if (req.packPath.isEmpty() || !QFileInfo::exists(req.packPath)) {
        res.message = QStringLiteral("pack 不存在：%1").arg(req.packPath);
        return res;
    }
    if (req.outputDir.isEmpty()) {
        res.message = QStringLiteral("未指定输出目录");
        return res;
    }
    TemplateSpec spec;
    if (!TemplateCatalog::find(req.kind, &spec)) {
        res.message = QStringLiteral("未知模板");
        return res;
    }
    if (!spec.implemented) {
        res.message = QStringLiteral("%1 模板本期未实现：%2").arg(spec.displayName, spec.implementedNote);
        return res;
    }

    // ---- 1. 读 pack → 器件事实 ----
    Infra::PackArchive pack(req.packPath);
    if (!pack.isOpen()) {
        res.message = QStringLiteral("打不开 pack：%1").arg(pack.errorString());
        return res;
    }
    const QString pdscEntry = pack.findPdsc();
    if (pdscEntry.isEmpty()) {
        res.message = QStringLiteral("pack 里没有 .pdsc：%1").arg(req.packPath);
        return res;
    }
    QString parseError;
    const Domain::DeviceIndex idx = Domain::PdscReader::parse(pack.read(pdscEntry), &parseError);
    if (idx.count() == 0) {
        res.message = QStringLiteral("pdsc 解析失败：%1").arg(parseError);
        return res;
    }
    const ResolvedDevice resolved = DeviceResolver::resolve(idx, req.deviceName);
    if (!resolved.device) {
        res.message = QStringLiteral("pack 里没有器件 %1（已按器件名/订购型号/前缀三级匹配）")
                          .arg(req.deviceName);
        return res;
    }
    const Domain::DeviceDescriptor *dev = resolved.device;
    res.device = dev->name;
    if (resolved.strategy.startsWith(QLatin1String("order-code")))
        res.warnings << QStringLiteral("订购型号 %1 按前缀匹配到器件 %2")
                            .arg(req.deviceName, dev->name);

    const QString projectName =
        req.projectName.isEmpty() ? dev->name.toLower() : req.projectName;
    res.projectName = projectName;

    const QString outDir = QDir(req.outputDir).absolutePath();
    const bool nonEmpty = !QDir(outDir).isEmpty();
    if (nonEmpty && !req.force) {
        res.message = QStringLiteral("输出目录非空，未指定 force：%1").arg(outDir);
        return res;
    }

    // ---- 2. 内核/头文件 ----
    QString cpu = req.cpu;
    if (!dev->processorName.isEmpty())
        cpu = dev->processorName.toLower();
    res.coreHeader = ProjectRenderer::coreHeaderFor(cpu);

    // ---- 3. SVD → 中断向量 ----
    QVector<Domain::InterruptEntry> ints;
    if (!dev->svdPath.isEmpty()) {
        QString svdError;
        ints = Domain::SvdInterrupts::parse(pack.read(dev->svdPath), &svdError);
        if (ints.isEmpty())
            res.warnings << QStringLiteral("SVD 没抽到中断（%1）：%2")
                                .arg(dev->svdPath, svdError);
    } else {
        res.warnings << QStringLiteral("pdsc 未给出 SVD，startup 只有 16 个系统异常");
    }
    int peripheralCount = 0;
    const QVector<QString> vectors = Domain::SvdInterrupts::vectorNames(ints, &peripheralCount);
    res.interruptCount = peripheralCount;

    // ---- 4. 链接脚本 ----
    QString ldError;
    const QString ld = Domain::LdScriptBuilder::buildFor(*dev, &ldError, req.stackSize, req.heapSize);
    if (ld.isEmpty()) {
        res.message = QStringLiteral("生成链接脚本失败：%1").arg(ldError);
        return res;
    }

    // ---- 4.5 工具链能力（M60）----
    // 一次探测同时决定 preset 里的 MCU_USE_NANO / MCU_USE_NOSYS：工具链缺 specs 就当场关掉，
    // 别让用户拿着"配置通过、链接报 _write 未定义"的工程去猜。探不到（没设 gccDir）时保持默认开。
    const Domain::ToolchainProfile tcProfile = Domain::ToolchainProfile::gccArm();
    Infra::ToolchainReport tcReport;
    bool tcProbed = false;
    const QString tcGcc = QDir(req.gccDir).filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe"));
    if (!req.gccDir.isEmpty() && QFileInfo(tcGcc).isFile()) {
        tcReport = Infra::ToolchainProbe::probe(req.gccDir, tcProfile, 10000);
        tcProbed = !tcReport.programPaths.value(QStringLiteral("cc")).isEmpty();
    }
    const bool useNano = tcProbed
                             ? tcReport.capabilities.contains(QStringLiteral("nanoSpecs"))
                             : true;
    const bool useNosys = tcProbed
                              ? tcReport.capabilities.contains(QStringLiteral("nosysSpecs"))
                              : true;
    if (tcProbed) {
        if (!useNano)
            res.warnings << QStringLiteral("工具链没有 nano.specs：preset 里 MCU_USE_NANO=OFF（退回全量 newlib）");
        if (!useNosys)
            res.warnings << QStringLiteral("工具链没有 nosys.specs：preset 里 MCU_USE_NOSYS=OFF（靠模板自带 syscalls.c）");
        if (!tcReport.missingPrograms.isEmpty())
            res.warnings << QStringLiteral("工具链缺程序：%1")
                                .arg(tcReport.missingPrograms.join(QStringLiteral(", ")));
    }

    // ---- 5. 落文件 ----
    const QString ldName = projectName + QStringLiteral(".ld");
    if (!writeText(outDir + QStringLiteral("/ld/") + ldName, ld, res))
        return res;
    // 器件头在 pack 里是 `Device/Include/stm32f10x.h`，拷出来后是 `include/stm32f10x.h`，
    // 生成的源码必须用 basename（用 pack 里的相对路径会 include 不到，实测编译失败）。
    const QString headerName = QFileInfo(dev->compileHeader).fileName();

    if (!writeText(outDir + QStringLiteral("/src/startup.c"),
                   ProjectRenderer::startupSources(vectors, dev->name), res))
        return res;
    if (!writeText(outDir + QStringLiteral("/src/system_clock.c"),
                   ProjectRenderer::systemClockSource(headerName, req.hseHz), res))
        return res;
    if (!writeText(outDir + QStringLiteral("/src/syscalls.c"),
                   ProjectRenderer::syscallsSource(headerName, req.printfUart, &res.warnings), res))
        return res;
    if (!writeText(outDir + QStringLiteral("/src/main.c"),
                   ProjectRenderer::mainSource(headerName, dev->name, req), res))
        return res;
    if (!writeText(outDir + QStringLiteral("/CMakeLists.txt"),
                   ProjectRenderer::cmakeListsSource(projectName, dev->compileDefines), res))
        return res;
    if (!writeText(outDir + QStringLiteral("/CMakePresets.json"),
                   ProjectRenderer::presetsSource(projectName, req, cpu, useNano, useNosys), res))
        return res;
    if (!writeText(outDir + QStringLiteral("/README.md"),
                   ProjectRenderer::readmeSource(projectName, dev->name,
                                dev->packName + QLatin1Char('@') + dev->packVersion,
                                peripheralCount),
                   res))
        return res;

    // ---- 6. 拷资产：设备头 + CMSIS Core ----
    QStringList headerEntries;
    for (const QString &entry : pack.filePaths()) {
        if (entry.startsWith(QLatin1String("Device/Include/"), Qt::CaseInsensitive)
            && entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive)) {
            headerEntries << entry;
        }
    }
    if (headerEntries.isEmpty())
        res.warnings << QStringLiteral("pack 的 Device/Include 下没有头文件，生成工程可能编不过");
    for (const QString &entry : headerEntries) {
        const QString name = QFileInfo(entry).fileName();
        if (!writeText(outDir + QStringLiteral("/include/") + name, QString::fromUtf8(pack.read(entry)), res))
            return res;
    }

    // ---- 6.1 器件头会无条件 #include "system_stm32f10x.h"，但不少 pack（以及本项目
    // 的测试夹具）的 Device/Include 里只有器件头。缺它的话，生成成功、configure 成功，
    // 第一次编译就 fatal error，而生成日志里一条警告都没有（M63）。
    // SystemInit / SystemCoreClockUpdate 本来就是我们在 src/system_clock.c 里自己写的，
    // 所以这张头的声明顺势由生成器给出，不去引 ST 原版文件（会和自写实现重复定义）。
    const QString systemHeaderPath = outDir + QStringLiteral("/include/system_stm32f10x.h");
    if (!QFileInfo::exists(systemHeaderPath)) {
        if (!writeText(systemHeaderPath, ProjectRenderer::systemHeaderSource(headerName), res))
            return res;
        res.warnings << QStringLiteral("pack 的 Device/Include 里没有 system_stm32f10x.h，"
                                       "已按 src/system_clock.c 的实现合成一份声明头");
    }

    const QString cmsisDir = req.cmsisIncludeDir;
    const QStringList coreFiles = {res.coreHeader, QStringLiteral("cmsis_gcc.h"),
                                   QStringLiteral("cmsis_compiler.h"),
                                   QStringLiteral("cmsis_version.h"),
                                   QStringLiteral("mpu_armv7.h")};
    for (const QString &f : coreFiles) {
        const QString src = ProjectRenderer::toSlash(cmsisDir + QLatin1Char('/') + f);
        if (!QFileInfo::exists(src)) {
            res.warnings << QStringLiteral("CMSIS Core 头缺失：%1").arg(src);
            continue;
        }
        QFile in(src);
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = QStringLiteral("读 CMSIS 头失败：%1").arg(src);
            return res;
        }
        if (!writeText(outDir + QStringLiteral("/include/") + f, QString::fromUtf8(in.readAll()), res))
            return res;
    }

    // ---- 7. 拷贝工具链文件 ----
    if (!req.toolchainFile.isEmpty() && QFileInfo::exists(req.toolchainFile)) {
        QFile in(req.toolchainFile);
        if (in.open(QIODevice::ReadOnly)) {
            if (!writeText(outDir + QStringLiteral("/cmake/arm-none-eabi.cmake"),
                           QString::fromUtf8(in.readAll()), res))
                return res;
        }
    } else {
        res.warnings << QStringLiteral("没找到工具链文件（%1），生成工程无法交叉编译").arg(req.toolchainFile);
    }

    // ---- 8. 工程元数据 ----
    QJsonObject root;
    root[QStringLiteral("schema")] = QStringLiteral("mcupack/1");
    root[QStringLiteral("generatedBy")] = QStringLiteral("McuPack 0.1.0");
    root[QStringLiteral("generatedAt")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    root[QStringLiteral("projectName")] = projectName;
    QJsonObject deviceObj;
    deviceObj[QStringLiteral("name")] = dev->name;
    deviceObj[QStringLiteral("variants")] = QJsonArray::fromStringList(dev->variants);
    deviceObj[QStringLiteral("vendor")] = dev->vendor;
    deviceObj[QStringLiteral("family")] = dev->family;
    deviceObj[QStringLiteral("subFamily")] = dev->subFamily;
    deviceObj[QStringLiteral("cpu")] = cpu;
    deviceObj[QStringLiteral("coreHeader")] = res.coreHeader;
    deviceObj[QStringLiteral("pack")] = dev->packName + QLatin1Char('@') + dev->packVersion;
    deviceObj[QStringLiteral("svd")] = dev->svdPath;
    deviceObj[QStringLiteral("clockHz")] = static_cast<double>(dev->clockHz);
    root[QStringLiteral("device")] = deviceObj;
    root[QStringLiteral("template")] = spec.id;
    QJsonObject tool;
    tool[QStringLiteral("kind")] = QStringLiteral("gcc");
    tool[QStringLiteral("profile")] = tcProfile.id;
    tool[QStringLiteral("version")] = tcReport.compilerVersion;
    tool[QStringLiteral("gccDir")] = ProjectRenderer::toSlash(req.gccDir);
    tool[QStringLiteral("cpu")] = cpu;
    tool[QStringLiteral("std")] = req.cStd;
    tool[QStringLiteral("optLevelDebug")] = req.optLevelDebug;
    tool[QStringLiteral("optLevelRelease")] = req.optLevelRelease;
    tool[QStringLiteral("useNano")] = useNano;
    tool[QStringLiteral("useNosys")] = useNosys;
    tool[QStringLiteral("capabilities")] = QJsonArray::fromStringList(tcReport.capabilities);
    root[QStringLiteral("toolchain")] = tool;
    QJsonObject ldObj;
    ldObj[QStringLiteral("script")] = QStringLiteral("ld/%1").arg(ldName);
    ldObj[QStringLiteral("stackSize")] = static_cast<double>(req.stackSize);
    ldObj[QStringLiteral("heapSize")] = static_cast<double>(req.heapSize);
    root[QStringLiteral("link")] = ldObj;
    QJsonObject rt;
    rt[QStringLiteral("hseHz")] = static_cast<double>(req.hseHz);
    rt[QStringLiteral("interrupts")] = peripheralCount;
    rt[QStringLiteral("printfUart")] = req.printfUart;
    QJsonObject led;
    led[QStringLiteral("port")] = req.ledPort;
    led[QStringLiteral("pin")] = req.ledPin;
    led[QStringLiteral("activeLow")] = req.ledActiveLow;
    rt[QStringLiteral("led")] = led;
    root[QStringLiteral("runtime")] = rt;

    // §6.13.3 P5 的 6 个字段在这里落地。P0-3 的 RunConfiguration 读这一段，
    // 不再从 QSettings 里猜（工程跟着人走，设置跟着机器走，别混）。
    QJsonObject dbg;
    dbg[QStringLiteral("backend")] = req.debugBackend;
    dbg[QStringLiteral("probeSerial")] = req.probeSerial;
    dbg[QStringLiteral("portBase")] = req.portBase;
    dbg[QStringLiteral("freezeWatchdog")] = req.freezeWatchdog;
    dbg[QStringLiteral("flashVerify")] = req.flashVerify;
    dbg[QStringLiteral("timeoutSec")] = req.debugTimeoutSec;
    root[QStringLiteral("debug")] = dbg;

    const QString json = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented))
                             .replace(QLatin1String("\n"), ProjectRenderer::crlf());
    if (!writeText(outDir + QStringLiteral("/mcupack/mcu_project.json"), json, res))
        return res;

    res.ok = true;
    res.message = QStringLiteral("已生成 %1（%2，%3 个外设中断，%4 个文件）")
                      .arg(projectName, dev->name)
                      .arg(peripheralCount)
                      .arg(res.files.size());
    return res;
}

} // namespace McuPack::App

