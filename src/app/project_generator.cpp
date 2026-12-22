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

#include "project_generator_internal.h"

#include "device_resolver.h"
#include "core_profile.h"
#include "error_codes.h"
#include "header_irqs.h"
#include "ld_script_builder.h"
#include "mcu_project_file.h"
#include "mcupacktr.h"
#include "partitions.h"
#include "pdsc_reader.h"
#include "project_renderer.h"
#include "svd_interrupts.h"
#include "vendor_text_codec.h"   // D18：vendor 拷贝编码解析

#include "fs/file_writer.h"
#include "pack/pack_archive.h"
#include "toolchain_probe.h"
#include "toolchain_profile.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <memory>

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

// v2.46-B：外设导入的 main.c 尾注——只导航（头在哪、库源在哪），不生成假代码。
// 最小用法看库头文件顶部的注释；示例代码不随库拷贝（体积与维护都不划算）。
// 头名按家族前缀拼（M66）：SPL stm32f10x_adc.h / LL stm32f4xx_ll_adc.h / HAL stm32f4xx_hal_adc.h。
// D2：按模板类型选分支——F1 家族 SPL/LL/HAL 三字段全非空，旧实现按字段空否
// 选分支永远命中 SPL 行，LL/HAL 工程尾注指向不存在的 src/spl/。
QString peripheralExamplesComment(const QStringList &keys, const FamilyTraits &fam,
                                  TemplateKind kind)
{
    QStringList out;
    out << QString();
    out << QStringLiteral("/* ===== McuPack 外设导入（向导 P3 勾选）=====");
    for (const QString &key : keys) {
        const auto m = App::TemplateCatalog::peripheralFor(key, fam.key);
        if (!m)
            continue;
        QString line;
        switch (kind) {
        case TemplateKind::Spl:
            // v2.186：头名用外设目录的真实路径基名（Geehy 的 tim 叫 tmr.h、GD 的
            // 叫 timer.h，按逻辑 key 拼会给出错误文件名）
            if (!m->splSource.isEmpty())
                line = QStringLiteral(" * %1 —— SPL: #include \"%2\"；库源 src/spl/，conf 已含此头")
                           .arg(m->displayName, QFileInfo(m->splHeader).fileName());
            break;
        case TemplateKind::Ll:
            if (!m->llSource.isEmpty())
                line = QStringLiteral(" * %1 —— LL: #include \"%2ll_%3.h\"；库源 src/ll/，include/vendor/ 已在搜索路径")
                           .arg(m->displayName, fam.halPrefix, key);
            break;
        case TemplateKind::Hal:
            if (!m->halSource.isEmpty())
                line = QStringLiteral(" * %1 —— HAL: #include \"%2hal_%3.h\"；库源 src/hal/，conf 模块已开")
                           .arg(m->displayName, fam.halPrefix, key);
            break;
        default:
            break;   // Reg 模板不出尾注（调用点已排除）
        }
        if (!line.isEmpty())
            out << line;
    }
    out << QStringLiteral(" * 各外设最小用法见对应头文件顶部注释与参考手册。");
    out << QStringLiteral(" * =========================================== */");
    return out.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

// v2.48 M64-⑥：附加链接参数非空时的 main.c 尾注——.noinit 无初始化段用法示例
//（ld 里已恒出 .noinit (NOLOAD) 段，这里只教用户怎么把变量放进去）。
QString noinitExamplesComment(const QString &extraLinkFlagsStr)
{
    QStringList out;
    out << QString();
    out << QStringLiteral("/* ===== McuPack 附加链接参数与 .noinit 段 =====");
    out << QStringLiteral(" * 无初始化变量（复位不清零、不占 Flash 拷贝表，Boot 传参/掉电保持的经典用法）：");
    out << QStringLiteral(" *   __attribute__((section(\".noinit\"))) uint32_t bootArgs[4];");
    out << QStringLiteral(" * 段定义在 ld/<工程>.ld 的 .noinit (NOLOAD)；符号 __noinit_start__/__noinit_end__");
    out << QStringLiteral(" * 可取段边界。注意：C 启动代码不会清这个段，使用前请自行初始化有效性标记（CRC/magic）。");
    out << QStringLiteral(" * 本工程附加链接参数（CMakePresets.json MCU_EXTRA_LINK_FLAGS）：%1")
               .arg(extraLinkFlagsStr);
    out << QStringLiteral(" * ============================================ */");
    return out.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

// ---------------------------------------------------------------- M2 render 分相（v2.105）
//
// render 原来一个函数 1081 行。按原 `// ---- N.` 的自然分相拆成下面这些自由函数，

static bool openPackResolveDevice(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;

    if (req.packPath.isEmpty() || !QFileInfo::exists(req.packPath)) {
        res.message = Tr::tr("pack 不存在：%1").arg(req.packPath);
        return false;
    }
    // 落盘的 packPath 必须是绝对路径：mcu_project.json 的 --pack 消费端（pyOCD CLI/
    // IDE Run 配置）按各自 cwd 解析相对路径，相对路径已在 CLI 冒烟里真实踩坑。
    c.packPath = QFileInfo(req.packPath).absoluteFilePath();
    const QString &packPath = c.packPath;
    if (req.outputDir.isEmpty()) {
        res.message = Tr::tr("未指定输出目录");
        return false;
    }
    TemplateSpec &spec = c.spec;
    if (!TemplateCatalog::find(req.kind, &spec)) {
        res.message = Tr::tr("未知模板");
        return false;
    }
    if (!spec.implemented) {
        res.message = Tr::tr("%1 模板本期未实现：%2").arg(spec.displayName, spec.implementedNote);
        return false;
    }

    // ---- 1. 读 pack → 器件事实 ----
    c.pack = std::make_unique<Infra::PackArchive>(packPath);
    Infra::PackArchive &pack = *c.pack;
    if (!pack.isOpen()) {
        res.message = Tr::tr("打不开 pack：%1").arg(pack.errorString());
        return false;
    }
    const QString pdscEntry = pack.findPdsc();
    if (pdscEntry.isEmpty()) {
        res.message = Tr::tr("pack 里没有 .pdsc：%1").arg(packPath);
        return false;
    }
    QString parseError;
    c.deviceIndex = Domain::PdscReader::parse(pack.read(pdscEntry), &parseError);
    const Domain::DeviceIndex &idx = c.deviceIndex;
    if (idx.count() == 0) {
        res.message = parseError.isEmpty()
            ? Tr::tr("该 pack 不含器件描述（驱动/中间件包），无法生成工程")   // v2.53 人话
            : Tr::tr("pdsc 解析失败：%1").arg(parseError);
        return false;
    }
    const ResolvedDevice resolved = DeviceResolver::resolve(idx, req.deviceName);
    if (!resolved.device) {
        res.message = Tr::tr("pack 里没有器件 %1（已按器件名/订购型号/前缀三级匹配）")
                          .arg(req.deviceName);
        return false;
    }
    const Domain::DeviceDescriptor *dev = resolved.device;
    c.dev = dev;
    res.device = dev->name;
    if (resolved.strategy.startsWith(QLatin1String("order-code")))
        res.warnings << Tr::tr("订购型号 %1 按前缀匹配到器件 %2")
                            .arg(req.deviceName, dev->name);

    // ---- 1.5 适配与资产门槛（审核问题 6/8）：能解析 ≠ 能生成、更 ≠ 编得过 ----
    c.headerName = QFileInfo(dev->compileHeader).fileName();
    const QString &headerName = c.headerName;
    // M66：器件定了才推得出家族（SPL 对 F4 的拒绝、资产路径、conf 头名都按它走）
    c.family = familyTraitsFor(dev->name);
    const FamilyTraits &family = c.family;
    // v2.74：REG 设备头重定向（FamilyTraits.regDeviceHeader）——pdsc 的头是分发头
    // 却 include 了 pack 里不存在的部件（Air001：air001xx.h → air001xx_hal.h 不随
    // DFP 发布）时，REG/SPL 的 main include、向量抽取、拷贝匹配统一换到真正的
    // CMSIS 设备头（air001_dev.h）。空 = 不重定向，用 pdsc 原名。
    c.regDeviceHeader = family.regDeviceHeader.isEmpty()
        ? headerName
        : family.regDeviceHeader;
    const QString &regDeviceHeader = c.regDeviceHeader;
    return true;
}

// ---------------------------------------------------------------- 分相 1.5：适配与资产门槛（审核问题 6/8）
static bool checkAdaptationGates(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    TemplateSpec &spec = c.spec;
    const FamilyTraits &family = c.family;
    const QString &headerName = c.headerName;
    Infra::PackArchive &pack = *c.pack;
    if (!TemplateCatalog::find(req.kind, &spec, family.key)) {
        res.message = Tr::tr("未知模板");
        return false;
    }
    if (!spec.implemented) {
        res.message = Tr::tr("%1 模板不支持该器件：%2").arg(spec.displayName, spec.implementedNote);
        return false;
    }
    const QString supportError = TemplateCatalog::deviceSupportError(spec, *dev);
    if (!supportError.isEmpty()) {
        res.message = supportError;
        return false;
    }
    // M58：系列特定知识（时钟树/GPIO/串口/内核头）都问档案要，生成器自己不做型号判断。
    // 门槛已过 ⇒ 必有匹配档案；这里再取一次供渲染用（注册表是无状态策略对象，开销可忽略）。
    c.coreProfile = Domain::CoreProfileCatalog::forDevice(*dev);
    const Domain::ICoreProfile *coreProfile = c.coreProfile;
    if (!coreProfile) {
        res.message = Tr::tr("器件 %1 没有匹配的内核档案，无法生成").arg(dev->name);
        return false;
    }
    // 内核开关以档案为准（M58）：req.cpu/device 的 Pname 只是提示，F4 pack 不写
    // Pname，沿用请求默认值会把 cortex-m4 生成成 cortex-m3 的 preset。
    c.coreCpu = coreProfile->processor().cpu;
    const QString &coreCpu = c.coreCpu;
    const QStringList missing =
        TemplateCatalog::missingAssets(spec, *dev, pack.filePaths(), req.cubeDir);
    if (!missing.isEmpty()) {
        res.message = Tr::tr("%1%2 模板的必需资产缺失，拒绝生成：\n  - %3")
                          .arg(Domain::errorTag(QStringLiteral("MCU-E004")),
                               spec.displayName,
                               missing.join(QStringLiteral("\n  - ")));
        return false;
    }
    // 边界校验（审核问题 10）：pack 与请求里的字符串会原样进 CMake / C 源码，
    // 引号、分号这类字符会把生成代码变成另一段语义——宁可不生成。
    for (const QString &define : dev->compileDefines) {
        static const QRegularExpression defineAllowed(
            QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.+=-]*$"));
        if (!defineAllowed.match(define).hasMatch()) {
            res.message = Tr::tr("pdsc 的 compile define 含非法字符，拒绝生成：%1").arg(define);
            return false;
        }
    }
    if (!headerName.isEmpty()
        && !QRegularExpression(QStringLiteral("^[A-Za-z0-9_.+-]+$")).match(headerName).hasMatch()) {
        res.message = Tr::tr("设备头文件名含非法字符，拒绝生成：%1").arg(headerName);
        return false;
    }
    const QString gpioPorts = coreProfile->gpioPortRange();
    if (!req.ledPort.isEmpty() && req.ledPort != QLatin1String("-")
        && (req.ledPort.size() != 1 || !gpioPorts.contains(req.ledPort.toUpper()))) {
        res.message = Tr::tr("ledPort 只支持 %1（当前内核档案的 GPIO），留空或“-”表示不点灯；当前：%2")
                          .arg(gpioPorts, req.ledPort);
        return false;
    }
    if (req.ledPin < 0 || req.ledPin > 15) {
        res.message = Tr::tr("ledPin 必须在 0~15（当前：%1）").arg(req.ledPin);
        return false;
    }

    c.projectName =
        req.projectName.isEmpty() ? dev->name.toLower() : req.projectName;
    const QString &projectName = c.projectName;
    res.projectName = projectName;
    if (!validProjectName(projectName)) {
        res.message = Tr::tr("非法工程名：%1。只允许英文字母、数字、下划线、连字符和点，"
                                     "不能以点开头或结尾，也不能使用系统保留名。")
                          .arg(projectName);
        return false;
    }
    return true;
}



// ---------------------------------------------------------------- 分相 5.7：main.c 渲染（boot 样板或按模板分支 + 导航尾注）
static QString buildMainSource(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    const Domain::DeviceDescriptor *dev = c.dev;
    const FamilyTraits &family = c.family;
    const Domain::ICoreProfile *coreProfile = c.coreProfile;
    const QString &runtimeHeader = c.runtimeHeader;
    const QString &regDeviceHeader = c.regDeviceHeader;
    const bool bootActive = c.bootActive;
    const bool multiTarget = c.multiTarget;
    // D1：boot main / partition_flash_f1 同样只把头名用于 #include（寄存器名
    // 在 pack 头与 Cube 器件头同源），一律用 runtimeHeader——LL/HAL 工程里
    // pack 设备头不落盘（见第 6 步 if(!useCubeHeader)），用 headerName 会
    // include 不存在的文件，生成即编不过。
    QString mainSrc;
    if (bootActive && !multiTarget) {
        mainSrc = ProjectRenderer::bootMainSource(runtimeHeader, false, family.key);
    } else {
    switch (req.kind) {
    case TemplateKind::Reg:
        mainSrc = ProjectRenderer::mainSource(*coreProfile, regDeviceHeader, dev->name, req);
        break;
    case TemplateKind::Spl:
        mainSrc = ProjectRenderer::splMainSource(*coreProfile, regDeviceHeader, dev->name, req, family);
        break;
    case TemplateKind::Ll:
        mainSrc = ProjectRenderer::llMainSource(*coreProfile, runtimeHeader, dev->name, req, family);
        break;
    case TemplateKind::Hal:
        mainSrc = ProjectRenderer::halMainSource(*coreProfile, runtimeHeader, dev->name, req, family);
        break;
    }
    }
    // v2.46-B：勾选了外设就在 main.c 尾部留一份「导入了什么、头在哪」的导航注释
    if (req.kind != TemplateKind::Reg && !req.selectedPeripherals.isEmpty())
        mainSrc += peripheralExamplesComment(req.selectedPeripherals, family, req.kind);
    // v2.48 M64-⑥：填了附加链接参数才给 .noinit 用法示例（ld 恒出该段，但默认用不到）
    if (!req.extraLinkFlags.isEmpty())
        mainSrc += noinitExamplesComment(req.extraLinkFlags.join(QLatin1Char(' ')));
    return mainSrc;
}

// ---------------------------------------------------------------- 分相 5.8：分区工程的额外源/头目录（partitions.c / rt 实现，M68/M70）

} // namespace

// render：只算不写。整个编排（校验 → 器件事实 → 渲染 → 元数据）产出
// （相对路径 + 内容）清单，一个字节都不落盘 —— 覆盖与否是调用方的决定：
// CLI 在 generate 里拦非空目录，IDE 向导把清单交给 Qt Creator 的覆盖对话框逐文件问。
ProjectGenerator::RenderedProject ProjectGenerator::render(const GenerationRequest &req)
{
    RenderedProject res;
    RenderCtx c(req, res);

    if (!openPackResolveDevice(c))
        return res;
    if (!checkAdaptationGates(c))
        return res;
    buildVectors(c);
    if (!buildLinkPlan(c))
        return res;
    probeToolchainCaps(c);
    mergeDefinesAndWarnLevel(c);
    if (!collectVendorAssets(c))
        return res;
    if (!collectFreeRtosAssets(c))
        return res;
    if (!collectLvglAssets(c))
        return res;
    classifyTargets(c);
    const QString mainSrc = buildMainSource(c);
    planPartitionExtras(c);
    if (!emitProjectFiles(c, mainSrc))
        return res;
    if (!copyPackDeviceHeaders(c))
        return res;
    if (!copyCmsisCore(c))
        return res;
    if (!copyToolchainFile(c))
        return res;
    buildMetadata(c);

    res.files = c.files;
    res.ok = true;
    return res;
}

GenerationResult ProjectGenerator::generate(const GenerationRequest &req)
{
    GenerationResult res;

    if (req.outputDir.isEmpty()) {
        res.message = Tr::tr("未指定输出目录");
        return res;
    }
    const QString outDir = QDir(req.outputDir).absolutePath();
    const bool nonEmpty = !QDir(outDir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System
                                                | QDir::NoDotAndDotDot).isEmpty();
    if (nonEmpty && !req.force) {
        res.message = Tr::tr("输出目录非空，未指定 force：%1").arg(outDir);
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
    res.message = Tr::tr("已生成 %1（%2，%3 个外设中断，%4 个文件）")
                      .arg(res.projectName, res.device)
                      .arg(res.interruptCount)
                      .arg(res.files.size());
    return res;
}

} // namespace McuPack::App

