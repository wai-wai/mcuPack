// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.2 / M1 / M24：工程生成器的**编排**半边（v2.31 拆分）。
//
// 这个文件现在只回答一个问题：生成一份工程要按什么顺序做——
// 读 pack → 解析器件 → 抽 SVD 中断 → 推链接脚本 → 探工具链能力 → 渲染清单 → 写元数据；
// 全部集中在 render（不写盘）。generate 只多两件事：拦非空目录（CLI 语义）+ 落盘。
// "每个文件长什么样"全部在 `project_renderer`（纯函数，可直接断言），
// "把字节写到磁盘"在 `infra/fs/file_writer`。
//
// 拆分前这个文件 1001 行、生成与渲染混在一起；现在编排 ~280 行。

#include "project_generator.h"

#include "device_resolver.h"
#include "core_profile.h"
#include "header_irqs.h"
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
#include <QRegularExpression>
#include <QStringList>

namespace McuPack::App {

namespace {

bool validProjectName(const QString &name)
{
    static const QRegularExpression allowed(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.-]*$"));
    static const QRegularExpression reserved(
        QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\.|$)"),
        QRegularExpression::CaseInsensitiveOption);
    return allowed.match(name).hasMatch() && !name.endsWith(QLatin1Char('.'))
        && !reserved.match(name).hasMatch();
}

} // namespace

// render：只算不写。整个编排（校验 → 器件事实 → 渲染 → 元数据）产出
// （相对路径 + 内容）清单，一个字节都不落盘 —— 覆盖与否是调用方的决定：
// CLI 在 generate 里拦非空目录，IDE 向导把清单交给 Qt Creator 的覆盖对话框逐文件问。
ProjectGenerator::RenderedProject ProjectGenerator::render(const GenerationRequest &req)
{
    RenderedProject res;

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

    // ---- 1.5 适配与资产门槛（审核问题 6/8）：能解析 ≠ 能生成、更 ≠ 编得过 ----
    const QString headerName = QFileInfo(dev->compileHeader).fileName();
    const QString supportError = TemplateCatalog::deviceSupportError(spec, *dev);
    if (!supportError.isEmpty()) {
        res.message = supportError;
        return res;
    }
    // M58：系列特定知识（时钟树/GPIO/串口/内核头）都问档案要，生成器自己不做型号判断。
    // 门槛已过 ⇒ 必有匹配档案；这里再取一次供渲染用（注册表是无状态策略对象，开销可忽略）。
    const Domain::ICoreProfile *coreProfile = Domain::CoreProfileCatalog::forDevice(*dev);
    if (!coreProfile) {
        res.message = QStringLiteral("器件 %1 没有匹配的内核档案，无法生成").arg(dev->name);
        return res;
    }
    // 内核开关以档案为准（M58）：req.cpu/device 的 Pname 只是提示，F4 pack 不写
    // Pname，沿用请求默认值会把 cortex-m4 生成成 cortex-m3 的 preset。
    const QString coreCpu = coreProfile->processor().cpu;
    const QStringList missing = TemplateCatalog::missingAssets(spec, *dev, pack.filePaths());
    if (!missing.isEmpty()) {
        res.message = QStringLiteral("%1 模板的必需资产缺失，拒绝生成：\n  - %2")
                          .arg(spec.displayName, missing.join(QStringLiteral("\n  - ")));
        return res;
    }
    // 边界校验（审核问题 10）：pack 与请求里的字符串会原样进 CMake / C 源码，
    // 引号、分号这类字符会把生成代码变成另一段语义——宁可不生成。
    for (const QString &define : dev->compileDefines) {
        static const QRegularExpression defineAllowed(
            QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.+=-]*$"));
        if (!defineAllowed.match(define).hasMatch()) {
            res.message = QStringLiteral("pdsc 的 compile define 含非法字符，拒绝生成：%1").arg(define);
            return res;
        }
    }
    if (!headerName.isEmpty()
        && !QRegularExpression(QStringLiteral("^[A-Za-z0-9_.+-]+$")).match(headerName).hasMatch()) {
        res.message = QStringLiteral("设备头文件名含非法字符，拒绝生成：%1").arg(headerName);
        return res;
    }
    const QString gpioPorts = coreProfile->gpioPortRange();
    if (!req.ledPort.isEmpty() && req.ledPort != QLatin1String("-")
        && (req.ledPort.size() != 1 || !gpioPorts.contains(req.ledPort.toUpper()))) {
        res.message = QStringLiteral("ledPort 只支持 %1（当前内核档案的 GPIO），留空或“-”表示不点灯；当前：%2")
                          .arg(gpioPorts, req.ledPort);
        return res;
    }
    if (req.ledPin < 0 || req.ledPin > 15) {
        res.message = QStringLiteral("ledPin 必须在 0~15（当前：%1）").arg(req.ledPin);
        return res;
    }

    const QString projectName =
        req.projectName.isEmpty() ? dev->name.toLower() : req.projectName;
    res.projectName = projectName;
    if (!validProjectName(projectName)) {
        res.message = QStringLiteral("非法工程名：%1。只允许英文字母、数字、下划线、连字符和点，"
                                     "不能以点开头或结尾，也不能使用系统保留名。")
                          .arg(projectName);
        return res;
    }

    // ---- 2. 内核/头文件 ----
    res.coreHeader = coreProfile->coreHeader();

    // ---- 3. 中断向量：设备头 IRQn_Type 优先，SVD 兜底（审核问题 11）----
    // SVD 的 <interrupt> 名只是相近不保证同名（F1 高密度 TIM1_UP_IRQn 的 SVD
    // 名是 TIM1_UP_TIM10），弱符号对不上用户手写的 ISR。设备头的枚举才是
    // 编译器实际看到的符号来源，所以先读设备头；读不到再退回 SVD 并告警。
    QVector<QString> vectors;
    int peripheralCount = 0;
    bool vectorsFromHeader = false;
    if (!dev->compileHeader.isEmpty()) {
        QString headerEntry;
        const QStringList packEntries = pack.filePaths();
        for (const QString &entry : packEntries) {
            if (entry.compare(dev->compileHeader, Qt::CaseInsensitive) == 0) {
                headerEntry = entry;
                break;
            }
        }
        if (headerEntry.isEmpty()) {
            for (const QString &entry : packEntries) {
                if (entry.startsWith(QLatin1String("Device/Include/"), Qt::CaseInsensitive)
                    && QFileInfo(entry).fileName().compare(headerName, Qt::CaseInsensitive) == 0) {
                    headerEntry = entry;
                    break;
                }
            }
        }
        if (!headerEntry.isEmpty()) {
            // 分发头里没有 IRQn_Type（stm32f4xx.h 只按 define #include 真器件头）：
            // 顺 define 推出的器件头再读一遍（STM32F407xx → stm32f407xx.h）
            QByteArray headerData = pack.read(headerEntry);
            if (!headerData.contains("IRQn_Type")) {
                for (const QString &define : dev->compileDefines) {
                    const QString candidate = define.toLower() + QStringLiteral(".h");
                    for (const QString &entry : packEntries) {
                        if (QFileInfo(entry).fileName().compare(candidate, Qt::CaseInsensitive) == 0) {
                            const QByteArray data = pack.read(entry);
                            if (data.contains("IRQn_Type")) {
                                headerData = data;
                                break;
                            }
                        }
                    }
                    if (headerData.contains("IRQn_Type"))
                        break;
                }
            }
            QString irqError;
            const QStringList names =
                Domain::HeaderIrqs::externalNames(headerData, dev->compileDefines, &irqError);
            if (!names.isEmpty()) {
                vectors = names;
                vectorsFromHeader = true;
            } else {
                res.warnings << QStringLiteral("设备头里抽不出 IRQn_Type（%1），中断向量退回 SVD。")
                                    .arg(irqError.isEmpty() ? QStringLiteral("枚举缺失") : irqError);
            }
        } else {
            res.warnings << QStringLiteral("pack 内找不到设备头 %1，中断向量退回 SVD。").arg(headerName);
        }
    }
    if (vectors.isEmpty()) {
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
        vectors = Domain::SvdInterrupts::vectorNames(ints, &peripheralCount);
    } else {
        for (const QString &v : vectors) {
            if (!v.isEmpty())
                ++peripheralCount;
        }
    }
    res.interruptCount = peripheralCount;

    // ---- 4. 链接脚本（分区布局非空时按分区生成，先过域层校验）----
    QString ldError;
    QString ld;
    if (req.partitions.isEmpty()) {
        ld = Domain::LdScriptBuilder::buildFor(*dev, &ldError, req.stackSize, req.heapSize);
    } else if (!Domain::PartitionLayoutValidator::validate(req.partitions, *dev, &ldError)) {
        res.message = QStringLiteral("分区布局不合法：%1").arg(ldError);
        return res;
    } else {
        ld = Domain::LdScriptBuilder::buildForLayout(*dev, req.partitions, &ldError,
                                                     req.stackSize, req.heapSize);
    }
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

    const QString ldName = projectName + QStringLiteral(".ld");
    QVector<Infra::TextFile> files{
        {QStringLiteral("ld/") + ldName, ld},
        {QStringLiteral("src/startup.c"), ProjectRenderer::startupSources(vectors, dev->name)},
        {QStringLiteral("src/system_clock.c"), coreProfile->systemClockSource(headerName, req.hseHz)},
        {QStringLiteral("src/syscalls.c"),
         ProjectRenderer::syscallsSource(*coreProfile, headerName, req.printfUart, &res.warnings)},
        {QStringLiteral("src/main.c"), ProjectRenderer::mainSource(*coreProfile, headerName, dev->name, req)},
        {QStringLiteral("CMakeLists.txt"),
         ProjectRenderer::cmakeListsSource(projectName, dev->compileDefines)},
        {QStringLiteral("CMakePresets.json"),
         ProjectRenderer::presetsSource(projectName, req, coreCpu,
                                        coreProfile->processor(), useNano, useNosys)},
        {QStringLiteral("README.md"),
         ProjectRenderer::readmeSource(projectName, dev->name,
                                      dev->packName + QLatin1Char('@') + dev->packVersion,
                                      peripheralCount)}
    };
    if (!req.partitions.isEmpty()) {
        files.append({QStringLiteral("src/partitions.h"),
                      ProjectRenderer::partitionsHeader(req.partitions)});
    }

    // ---- 6. 拷资产：设备头 + CMSIS Core ----
    QStringList headerEntries;
    for (const QString &entry : pack.filePaths()) {
        if (entry.startsWith(QLatin1String("Device/Include/"), Qt::CaseInsensitive)
            && entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive)) {
            headerEntries << entry;
        }
    }
    // 新式布局（F4 DFP 2.13+ 等）：头在 Drivers/CMSIS/Device/<厂商>/<系列>/Include，
    // pdsc 的 compile@header 直接指向那里。拷主头 + 按 define 推出的器件头
    // （F4 的 Include 目录 25 个头 17 MB，不全拷）。
    if (headerEntries.isEmpty() && !dev->compileHeader.isEmpty()) {
        for (const QString &entry : pack.filePaths()) {
            if (!entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive))
                continue;
            const QString name = QFileInfo(entry).fileName();
            if (name.compare(headerName, Qt::CaseInsensitive) == 0) {
                headerEntries << entry;   // 主头（分发头 stm32f4xx.h）
                continue;
            }
            for (const QString &define : dev->compileDefines) {
                if (name.compare(define.toLower() + QStringLiteral(".h"), Qt::CaseInsensitive) == 0)
                    headerEntries << entry;   // define 推出的器件头（stm32f407xx.h）
            }
        }
    }
    // 审核问题 8：设备头是必需资产——没有它工程当场编不过，缺失必须拒绝而不是带病生成
    if (headerEntries.isEmpty()) {
        res.message = QStringLiteral("pack 的 Device/Include 下没有头文件，REG 模板没有可编译的设备头");
        return res;
    }
    bool copiedDeviceHeader = false;
    bool hasSystemHeader = false;
    for (const QString &entry : headerEntries) {
        const QString name = QFileInfo(entry).fileName();
        const QByteArray data = pack.read(entry);
        if (data.isEmpty()) {
            res.message = QStringLiteral("设备头为空或读取失败：%1（%2）").arg(entry, pack.lastError());
            return res;
        }
        files.append({QStringLiteral("include/") + name, QString::fromUtf8(data)});
        if (name.compare(headerName, Qt::CaseInsensitive) == 0)
            copiedDeviceHeader = true;
        if (name.compare(coreProfile->systemHeaderName(), Qt::CaseInsensitive) == 0)
            hasSystemHeader = true;
    }
    // compileHeader 写的是 pack 内完整路径但不落 Device/Include 的罕见布局：
    // 只要 main.c include 的那个头没被拷进去，就从它在 pack 里的原始路径补拷。
    if (!copiedDeviceHeader && !headerName.isEmpty()) {
        const QByteArray data = pack.read(dev->compileHeader);
        if (data.isEmpty()) {
            res.message = QStringLiteral("设备头读取失败：%1（%2）").arg(dev->compileHeader, pack.lastError());
            return res;
        }
        files.append({QStringLiteral("include/") + headerName, QString::fromUtf8(data)});
    }

    if (!hasSystemHeader) {
        const QString sysHeaderName = coreProfile->systemHeaderName();
        files.append({QStringLiteral("include/") + sysHeaderName,
                      coreProfile->systemHeaderSource(headerName)});
        res.warnings << QStringLiteral("pack 的 Device/Include 里没有 %1，"
                                       "已按 src/system_clock.c 的实现合成一份声明头")
                            .arg(sysHeaderName);
    }

    const QString cmsisDir = req.cmsisIncludeDir;
    // 审核问题 8：前四个头缺任何一个工程都当场编不过——必需资产缺失即失败；
    // mpu_armv7.h 只被带 MPU 的内核引用，缺了降级为警告。
    const QStringList requiredCoreFiles = {res.coreHeader, QStringLiteral("cmsis_gcc.h"),
                                           QStringLiteral("cmsis_compiler.h"),
                                           QStringLiteral("cmsis_version.h")};
    for (const QString &f : requiredCoreFiles) {
        if (!QFileInfo::exists(ProjectRenderer::toSlash(cmsisDir + QLatin1Char('/') + f))) {
            res.message = QStringLiteral("CMSIS Core 必需头缺失：%1（目录 %2）")
                              .arg(f, ProjectRenderer::toSlash(cmsisDir));
            return res;
        }
    }
    const QStringList coreFiles = requiredCoreFiles + QStringList{QStringLiteral("mpu_armv7.h")};
    for (const QString &f : coreFiles) {
        const QString src = ProjectRenderer::toSlash(cmsisDir + QLatin1Char('/') + f);
        if (!QFileInfo::exists(src)) {
            res.warnings << QStringLiteral("CMSIS Core 头缺失（按需手动补）：%1").arg(src);
            continue;
        }
        QFile in(src);
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = QStringLiteral("读 CMSIS 头失败：%1").arg(src);
            return res;
        }
        const QByteArray data = in.readAll();
        if (in.error() != QFileDevice::NoError) {
            res.message = QStringLiteral("读 CMSIS 头失败：%1（%2）").arg(src, in.errorString());
            return res;
        }
        files.append({QStringLiteral("include/") + f, QString::fromUtf8(data)});
    }

    // ---- 7. 拷贝工具链文件 ----
    // 审核问题 8：工具链文件同样是必需资产——没有它 preset 指向的文件不存在，
    // cmake --preset 当场失败，宁可拒绝生成。
    if (!req.toolchainFile.isEmpty() && QFileInfo::exists(req.toolchainFile)) {
        QFile in(req.toolchainFile);
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = QStringLiteral("读工具链文件失败：%1（%2）").arg(req.toolchainFile, in.errorString());
            return res;
        }
        const QByteArray data = in.readAll();
        if (in.error() != QFileDevice::NoError) {
            res.message = QStringLiteral("读工具链文件失败：%1（%2）").arg(req.toolchainFile, in.errorString());
            return res;
        }
        files.append({QStringLiteral("cmake/arm-none-eabi.cmake"), QString::fromUtf8(data)});
    } else {
        res.message = QStringLiteral("工具链文件缺失（%1）：没有它生成的工程无法交叉编译").arg(req.toolchainFile);
        return res;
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
    deviceObj[QStringLiteral("cpu")] = coreCpu;
    deviceObj[QStringLiteral("coreHeader")] = res.coreHeader;
    deviceObj[QStringLiteral("coreProfile")] = coreProfile->id();
    deviceObj[QStringLiteral("pack")] = dev->packName + QLatin1Char('@') + dev->packVersion;
    // pyOCD 不认没有 pack 支撑的目标名（F1 实测 "Target type not recognized"），
    // 把绝对路径落盘，Run 配置据此传 --pack，消灭第二份事实来源。
    deviceObj[QStringLiteral("packPath")] = req.packPath;
    deviceObj[QStringLiteral("svd")] = dev->svdPath;
    deviceObj[QStringLiteral("clockHz")] = static_cast<double>(dev->clockHz);
    root[QStringLiteral("device")] = deviceObj;
    root[QStringLiteral("template")] = spec.id;
    QJsonObject tool;
    tool[QStringLiteral("kind")] = QStringLiteral("gcc");
    tool[QStringLiteral("profile")] = tcProfile.id;
    tool[QStringLiteral("version")] = tcReport.compilerVersion;
    tool[QStringLiteral("gccDir")] = ProjectRenderer::toSlash(req.gccDir);
    tool[QStringLiteral("cpu")] = coreCpu;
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
    rt[QStringLiteral("vectorSource")] = vectorsFromHeader ? QStringLiteral("header") : QStringLiteral("svd");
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
    dbg[QStringLiteral("connectMode")] = req.connectMode;
    dbg[QStringLiteral("portBase")] = req.portBase;
    dbg[QStringLiteral("freezeWatchdog")] = req.freezeWatchdog;
    dbg[QStringLiteral("flashVerify")] = req.flashVerify;
    dbg[QStringLiteral("timeoutSec")] = req.debugTimeoutSec;
    root[QStringLiteral("debug")] = dbg;

    const QString json = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented))
                             .replace(QLatin1String("\n"), ProjectRenderer::crlf());
    files.append({QStringLiteral("mcupack/mcu_project.json"), json});
    res.files = files;
    res.ok = true;
    return res;
}

GenerationResult ProjectGenerator::generate(const GenerationRequest &req)
{
    GenerationResult res;

    if (req.outputDir.isEmpty()) {
        res.message = QStringLiteral("未指定输出目录");
        return res;
    }
    const QString outDir = QDir(req.outputDir).absolutePath();
    const bool nonEmpty = !QDir(outDir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System
                                                | QDir::NoDotAndDotDot).isEmpty();
    if (nonEmpty && !req.force) {
        res.message = QStringLiteral("输出目录非空，未指定 force：%1").arg(outDir);
        return res;
    }

    const RenderedProject rendered = render(req);
    res.warnings = rendered.warnings;
    if (!rendered.ok) {
        res.message = rendered.message;
        return res;
    }
    res.device = rendered.device;
    res.coreHeader = rendered.coreHeader;
    res.interruptCount = rendered.interruptCount;
    res.projectName = rendered.projectName;

    if (!Infra::writeTextFiles(outDir, rendered.files, req.force, &res.message))
        return res;
    for (const Infra::TextFile &file : std::as_const(rendered.files))
        res.files.append(ProjectRenderer::toSlash(QDir(outDir).filePath(file.relativePath)));

    res.ok = true;
    res.message = QStringLiteral("已生成 %1（%2，%3 个外设中断，%4 个文件）")
                      .arg(res.projectName, res.device)
                      .arg(res.interruptCount)
                      .arg(res.files.size());
    return res;
}

} // namespace McuPack::App

