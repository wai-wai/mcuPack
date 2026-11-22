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
        const App::PeripheralModule *m =
            App::TemplateCatalog::peripheralFor(key, fam.key);
        if (!m)
            continue;
        QString line;
        switch (kind) {
        case TemplateKind::Spl:
            if (!m->splSource.isEmpty())
                line = QStringLiteral(" * %1 —— SPL: #include \"%2%3.h\"；库源 src/spl/，conf 已含此头")
                           .arg(m->displayName, fam.splPrefix, key);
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
// 跨相共享状态走 RenderCtx；render() 只剩编排。约定：返回 bool 的分相 false =
// 已写 res.message，编排立即返回；void 分相只产出不失败。分相正文逐字保持原实现。

struct RenderCtx
{
    explicit RenderCtx(const GenerationRequest &r, ProjectGenerator::RenderedProject &rr)
        : req(r), res(rr) {}

    const GenerationRequest &req;
    ProjectGenerator::RenderedProject &res;
    std::unique_ptr<Infra::PackArchive> pack;
    Domain::DeviceIndex deviceIndex;
    QString packPath;
    TemplateSpec spec;
    const Domain::DeviceDescriptor *dev = nullptr;
    FamilyTraits family;
    QString headerName;
    QString regDeviceHeader;
    const Domain::ICoreProfile *coreProfile = nullptr;
    QString coreCpu;
    QString projectName;
    QVector<QString> vectors;
    int peripheralCount = 0;
    bool vectorsFromHeader = false;
    quint32 ramSizeOverride = 0;
    bool useRam2 = false;
    QString ld;
    QString ldName;
    Domain::ToolchainProfile tcProfile;
    const Infra::ToolchainReport *tcReport = nullptr;
    bool useNano = true;
    bool useNosys = true;
    QStringList defines;
    QStringList safeUserDefines;
    QStringList safeUserIncludeDirs;
    QString warnLevel;
    bool useCubeHeader = false;
    QString runtimeHeader;
    QStringList extraSources;
    QStringList extraIncludeDirs;
    QVector<Infra::TextFile> vendorFiles;
    bool bootActive = false;
    bool multiTarget = false;
    QStringList bootExtraSources;
    QVector<Infra::TextFile> files;
};

// ---------------------------------------------------------------- 分相 0/1：请求预检 + 读 pack + 器件事实（M2 render 拆分）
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

// ---------------------------------------------------------------- 分相 2/3：内核头 + 中断向量（设备头 IRQn_Type 优先，SVD 兜底，审核问题 11）
static void buildVectors(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    Infra::PackArchive &pack = *c.pack;
    const Domain::DeviceDescriptor *dev = c.dev;
    const QString &headerName = c.headerName;
    const QString &regDeviceHeader = c.regDeviceHeader;
    const Domain::ICoreProfile *coreProfile = c.coreProfile;
    // ---- 2. 内核/头文件 ----
    res.coreHeader = coreProfile->coreHeader();

    // ---- 3. 中断向量：设备头 IRQn_Type 优先，SVD 兜底（审核问题 11）----
    // SVD 的 <interrupt> 名只是相近不保证同名（F1 高密度 TIM1_UP_IRQn 的 SVD
    // 名是 TIM1_UP_TIM10），弱符号对不上用户手写的 ISR。设备头的枚举才是
    // 编译器实际看到的符号来源，所以先读设备头；读不到再退回 SVD 并告警。
    QVector<QString> &vectors = c.vectors;
    int &peripheralCount = c.peripheralCount;
    bool &vectorsFromHeader = c.vectorsFromHeader;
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
                    && QFileInfo(entry).fileName().compare(regDeviceHeader, Qt::CaseInsensitive) == 0) {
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
                res.warnings << Tr::tr("设备头里抽不出 IRQn_Type（%1），中断向量退回 SVD。")
                                    .arg(irqError.isEmpty() ? Tr::tr("枚举缺失") : irqError);
            }
        } else {
            res.warnings << Tr::tr("pack 内找不到设备头 %1，中断向量退回 SVD。").arg(headerName);
        }
    }
    if (vectors.isEmpty()) {
        QVector<Domain::InterruptEntry> ints;
        if (!dev->svdPath.isEmpty()) {
            QString svdError;
            ints = Domain::SvdInterrupts::parse(pack.read(dev->svdPath), &svdError);
            if (ints.isEmpty())
                res.warnings << Tr::tr("SVD 没抽到中断（%1）：%2")
                                    .arg(dev->svdPath, svdError);
        } else {
            res.warnings << Tr::tr("pdsc 未给出 SVD，startup 只有 16 个系统异常");
        }
        vectors = Domain::SvdInterrupts::vectorNames(ints, &peripheralCount);
    } else {
        for (const QString &v : vectors) {
            if (!v.isEmpty())
                ++peripheralCount;
        }
    }
    res.interruptCount = peripheralCount;
}

// ---------------------------------------------------------------- 分相 4：链接脚本（分区布局非空时按分区生成，先过域层校验）
static bool buildLinkPlan(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    const QString &projectName = c.projectName;
    // ---- 4. 链接脚本（分区布局非空时按分区生成，先过域层校验）----
    // v2.48 M64-④⑤：RAM 覆写（只允许缩，放大忽略并记 warning）与 IRAM2 勾选
    //（器件没有第二块 RAM 时忽略并记 warning）。
    c.ramSizeOverride = req.ramSizeOverride;
    quint32 &ramSizeOverride = c.ramSizeOverride;
    c.useRam2 = req.useRam2;
    bool &useRam2 = c.useRam2;
    const Domain::MemoryRegion *devData = dev->dataMemory();
    if (devData) {
        if (ramSizeOverride > 0 && ramSizeOverride >= devData->size) {
            res.warnings << Tr::tr("RAM 覆写 0x%1 不小于器件 RAM 0x%2，已按 pack 默认走（只允许缩小）")
                                    .arg(ramSizeOverride, 8, 16, QLatin1Char('0'))
                                    .arg(devData->size, 8, 16, QLatin1Char('0'));
            ramSizeOverride = 0;
        }
        if (useRam2) {
            bool hasRam2 = false;
            for (const auto &m : dev->memories) {
                if (m.id.compare(devData->id, Qt::CaseInsensitive) == 0)
                    continue;
                if (m.id.startsWith(QLatin1String("IRAM"), Qt::CaseInsensitive) && m.size > 0
                    && m.start != devData->start) {
                    hasRam2 = true;
                    break;
                }
            }
            if (!hasRam2) {
                res.warnings << Tr::tr("器件 %1 没有第二块 RAM（IRAM2/CCM），RAM2 勾选被忽略")
                                    .arg(dev->name);
                useRam2 = false;
            }
        }
    }
    QString ldError;
    QString &ld = c.ld;
    if (req.partitions.isEmpty()) {
        ld = Domain::LdScriptBuilder::buildFor(*dev, &ldError, req.stackSize, req.heapSize,
                                               ramSizeOverride, useRam2);
    } else if (!Domain::PartitionLayoutValidator::validate(req.partitions, *dev, &ldError)) {
        res.message = Tr::tr("分区布局不合法：%1").arg(ldError);
        return false;
    } else {
        ld = Domain::LdScriptBuilder::buildForLayout(*dev, req.partitions, &ldError,
                                                     req.stackSize, req.heapSize,
                                                     ramSizeOverride, useRam2);
    }
    if (ld.isEmpty()) {
        res.message = Tr::tr("生成链接脚本失败：%1").arg(ldError);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- 分相 4.5：工具链能力（M60 / A9，不起进程）+ 产物命名
static void probeToolchainCaps(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const QString &projectName = c.projectName;
    bool &useNano = c.useNano;
    bool &useNosys = c.useNosys;
    // ---- 4.5 工具链能力（M60 / A9）----
    // A9（2026-11-18）：这里**不再起进程**。探测报告由调用方传入——向导用
    // ToolchainProbeTask 在后台线程探完再生成，CLI 显式同步探测；未探测时保持
    // 历史默认（nano/nosys 都开），与没有 gccDir 的旧行为一致。
    c.tcProfile = Domain::ToolchainProfile::gccArm();  // JSON 留档用，不探测
    const Domain::ToolchainProfile &tcProfile = c.tcProfile;
    c.tcReport = &req.toolchainReport;
    const Infra::ToolchainReport &tcReport = *c.tcReport;
    const bool tcProbed = req.toolchainProbed;
    c.useNano = tcProbed
                             ? tcReport.capabilities.contains(QStringLiteral("nanoSpecs"))
                             : true;
    c.useNosys = tcProbed
                              ? tcReport.capabilities.contains(QStringLiteral("nosysSpecs"))
                              : true;
    if (tcProbed) {
        if (!useNano)
            res.warnings << Tr::tr("工具链没有 nano.specs：preset 里 MCU_USE_NANO=OFF（退回全量 newlib）");
        if (!useNosys)
            res.warnings << Tr::tr("工具链没有 nosys.specs：preset 里 MCU_USE_NOSYS=OFF（靠模板自带 syscalls.c）");
        if (!tcReport.missingPrograms.isEmpty())
            res.warnings << Tr::tr("工具链缺程序：%1")
                                .arg(tcReport.missingPrograms.join(QStringLiteral(", ")));
    }

    c.ldName = projectName + QStringLiteral(".ld");
}

// ---------------------------------------------------------------- 分相 4.6：设备头路线 + 编译宏合并 + 用户宏/警告等级归一（M64/A10）
static void mergeDefinesAndWarnLevel(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    const FamilyTraits &family = c.family;
    const QString &regDeviceHeader = c.regDeviceHeader;
    // LL/HAL 的设备头走 Cube（家族分发头按 define 分派），REG/SPL 仍用 pack 设备头。
    // system_clock.c / syscalls.c 的寄存器位名两套头同源（都是 CMSIS 同系列位名），
    // 所以只换 include 的文件名。
    c.useCubeHeader = req.kind == TemplateKind::Ll || req.kind == TemplateKind::Hal;
    const bool useCubeHeader = c.useCubeHeader;
    c.runtimeHeader = useCubeHeader ? family.deviceHeader : regDeviceHeader;
    const QString &runtimeHeader = c.runtimeHeader;

    // LL/HAL 追加 Cube 器件 define（define 推不出已在门槛挡过）。USE_HAL_DRIVER
    // 只给 HAL：器件头 stm32f1xx.h 见到它会拉 stm32f1xx_hal.h → 需要 conf，
    // LL 不用 HAL 就不该背上这条依赖链。
    QStringList &defines = c.defines;
    defines = dev->compileDefines;
    if (useCubeHeader) {
        const QString cubeDefine = TemplateCatalog::cubeDeviceDefine(*dev);
        if (!defines.contains(cubeDefine))
            defines << cubeDefine;
        if (req.kind == TemplateKind::Hal
            && !defines.contains(QLatin1String("USE_HAL_DRIVER")))
            defines << QStringLiteral("USE_HAL_DRIVER");
        // LL：GetSystemClocksFreq 等非内联函数的声明挂在 USE_FULL_LL_DRIVER 下
        //（ll_rcc/ll_gpio/ll_usart/ll_utils 这四份 .c 就是"full 集"），要一并定义
        if (req.kind == TemplateKind::Ll
            && !defines.contains(QLatin1String("USE_FULL_LL_DRIVER")))
            defines << QStringLiteral("USE_FULL_LL_DRIVER");
    }

    // A10：过滤后的用户配置留档——JSON 也写这份，恶意项不能靠"重新生成"复活。
    QStringList &safeUserDefines = c.safeUserDefines;
    QStringList &safeUserIncludeDirs = c.safeUserIncludeDirs;

    // ---- v2.48 M64-①：用户全局宏（Keil C/C++ → Define 对标）----
    // 与 pdsc 的 compile@define 合并；空项丢弃、去重（重复的 warning 一句收口）。
    {
        QStringList cleaned;
        for (const QString &raw : req.userDefines) {
            const QString d = raw.trimmed();
            if (d.isEmpty())
                continue;
            // A10：这里是 CLI / JSON 导入的入口，恶意宏 token 必须在此拒绝并留痕，
            // 不能只靠渲染层静默丢弃（用户需要知道为什么没生效）。
            if (!ProjectRenderer::isSafeCMakeDefine(d)) {
                res.warnings << Tr::tr("用户宏 %1 含非法字符，已忽略（只允许 NAME 或 NAME=VALUE）")
                                    .arg(d.left(80));
                continue;
            }
            if (!cleaned.contains(d))
                cleaned << d;
        }
        for (const QString &d : cleaned) {
            if (!defines.contains(d))
                defines << d;
            else
                res.warnings << Tr::tr("用户宏 %1 与器件/模板宏重复，已合并为一").arg(d);
        }
        safeUserDefines = cleaned;
    }

    // ---- M64-③：警告等级归一化（认不出的回落 all = 历史行为）----
    QString &warnLevel = c.warnLevel;
    warnLevel = req.warnLevel.trimmed().toLower();
    if (warnLevel.isEmpty())
        warnLevel = QStringLiteral("all");
    if (warnLevel != QLatin1String("none") && warnLevel != QLatin1String("normal")
        && warnLevel != QLatin1String("all") && warnLevel != QLatin1String("werror")) {
        res.warnings << Tr::tr("警告等级 %1 认不出（可用 none/normal/all/werror），已回落 all")
                            .arg(req.warnLevel);
        warnLevel = QStringLiteral("all");
    }
}

// ---------------------------------------------------------------- 分相 5.5b：SPL 裁剪集（§6.4.2）
static bool collectSplAssets(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    Infra::PackArchive &pack = *c.pack;
    const FamilyTraits &family = c.family;
    QStringList &defines = c.defines;
    QStringList &extraSources = c.extraSources;
    QVector<Infra::TextFile> &vendorFiles = c.vendorFiles;
    // pack 的分发头只在定义 USE_STDPERIPH_DRIVER 时才 include conf 头
    // （自动定义那步靠 RTE_Components.h，Keil 环境才有），显式补上
    if (!defines.contains(QLatin1String("USE_STDPERIPH_DRIVER")))
        defines << QStringLiteral("USE_STDPERIPH_DRIVER");
    // v2.46-B：基础集 + 勾选外设（来源：外设目录；不认识的 key 跳过并记 warning）
    QStringList splSources = {family.splPrefix + QStringLiteral("rcc.c"),
                              family.splPrefix + QStringLiteral("gpio.c"),
                              family.splPrefix + QStringLiteral("usart.c")};
    QStringList confHeaders;
    for (const QString &key : req.selectedPeripherals) {
        const App::PeripheralModule *m =
            App::TemplateCatalog::peripheralFor(key, family.key);
        if (!m) {
            res.warnings << Tr::tr("勾选的外设 %1 不在外设目录里，已跳过").arg(key);
            continue;
        }
        if (m->splSource.isEmpty()) {
            res.warnings << Tr::tr("SPL 模板没有 %1（%2），已跳过").arg(m->displayName, key);
            continue;
        }
        splSources << QFileInfo(m->splSource).fileName();
        confHeaders << QFileInfo(m->splHeader).fileName();
        for (const QString &extra : m->splExtraSources)
            splSources << QFileInfo(extra).fileName();
    }
    splSources.removeDuplicates();
    confHeaders.removeDuplicates();
    for (const QString &entry : pack.filePaths()) {
        const QString name = QFileInfo(entry).fileName();
        // D3：pack 条目名不可信——文件名会拼进 add_executable/落盘路径，
        // 非法名（路径穿越 / CMake 元字符）直接跳过并记 warning，不进生成物。
        if (!ProjectRenderer::isSafeVendorFileName(name)) {
            res.warnings << Tr::tr("pack 条目 %1 文件名不合法，已忽略")
                                .arg(entry.left(120));
            continue;
        }
        if (entry.startsWith(QLatin1String("Device/StdPeriph_Driver/src/"), Qt::CaseInsensitive)
            && splSources.contains(name, Qt::CaseInsensitive)) {
            const QByteArray data = pack.read(entry);
            if (data.isEmpty()) {
                res.message = Tr::tr("SPL 源读取失败：%1（%2）").arg(entry, pack.lastError());
                return false;
            }
            vendorFiles.append({QStringLiteral("src/spl/") + name, Domain::decodeVendorText(data)});
            extraSources << (QStringLiteral("src/spl/") + name);
        } else if (entry.startsWith(QLatin1String("Device/StdPeriph_Driver/inc/"), Qt::CaseInsensitive)
                   && entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive)) {
            // inc 全 24 头都拷（每个几 KB）：用户往 conf 里加外设头不用再翻 pack
            vendorFiles.append({QStringLiteral("include/") + name,
                                Domain::decodeVendorText(pack.read(entry))});
        }
    }
    // Keil pack 的 conf 模板 include 全外设头还带 RTE_Components.h（pack 专用），
    // 按裁剪集重新生成（基础集 + 勾选外设的头）
    vendorFiles.append({QStringLiteral("include/") + family.splConfHeader,
                        ProjectRenderer::splConfSource(confHeaders)});
    return true;
}

// ---------------------------------------------------------------- 分相 5.5c：Cube 头资产（Inc 全量 + Legacy 保留子目录 + 器件头三件套）
static bool collectCubeIncludeAssets(RenderCtx &c, const CubeDirs &cube, const QString &cubeDefine)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    const FamilyTraits &family = c.family;
    QStringList &extraIncludeDirs = c.extraIncludeDirs;
    QVector<Infra::TextFile> &vendorFiles = c.vendorFiles;
    // 驱动 Inc 全部头 → include/vendor/（头之间互相 include，不猜依赖）；
    // Inc/Legacy/（stm32_hal_legacy.h 等）保留子目录结构，hal_def.h 按相对路径引它
    const QDir incDir(cube.halRoot + QStringLiteral("/Inc"));
    for (const QFileInfo &fi : incDir.entryInfoList({QStringLiteral("*.h")}, QDir::Files)) {
        QFile in(fi.absoluteFilePath());
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = Tr::tr("读 Cube 头失败：%1").arg(fi.absoluteFilePath());
            return false;
        }
        vendorFiles.append({QStringLiteral("include/vendor/") + fi.fileName(),
                            Domain::decodeVendorText(in.readAll())});
    }
    const QDir legacyDir(cube.halRoot + QStringLiteral("/Inc/Legacy"));
    for (const QFileInfo &fi : legacyDir.entryInfoList({QStringLiteral("*.h")}, QDir::Files)) {
        QFile in(fi.absoluteFilePath());
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = Tr::tr("读 Cube Legacy 头失败：%1").arg(fi.absoluteFilePath());
            return false;
        }
        vendorFiles.append({QStringLiteral("include/vendor/Legacy/") + fi.fileName(),
                            Domain::decodeVendorText(in.readAll())});
    }
    // 器件头三件套：分发头 + 按 define 推的器件头（STM32F103xE → stm32f103xe.h、
    // STM32F407xx → stm32f407xx.h）+ system 声明头（只含 extern，与我们的
    // system_clock.c 实现正好配套）
    const QStringList deviceHeaders = {family.deviceHeader,
                                       cubeDefine.toLower() + QStringLiteral(".h"),
                                       family.systemHeader};
    for (const QString &h : deviceHeaders) {
        QFile in(QDir(cube.deviceRoot).filePath(QStringLiteral("Include/") + h));
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = Tr::tr("读 Cube 器件头失败：%1").arg(in.fileName());
            return false;
        }
        vendorFiles.append({QStringLiteral("include/vendor/") + h, Domain::decodeVendorText(in.readAll())});
    }
    extraIncludeDirs << QStringLiteral("include/vendor");
    return true;
}

// 分相 5.5d：单个 Cube 源拷贝（原 render 内 copyCubeSource lambda 提升为自由函数）
static bool copyCubeSource(RenderCtx &c, const CubeDirs &cube, const QString &dir,
                           const QString &name, const QString &relPrefix)
{
    QFile in(QDir(cube.halRoot).filePath(dir + QLatin1Char('/') + name));
    if (!in.open(QIODevice::ReadOnly)) {
        c.res.message = Tr::tr("读 Cube 源失败：%1").arg(in.fileName());
        return false;
    }
    c.vendorFiles.append({relPrefix + QLatin1Char('/') + name, Domain::decodeVendorText(in.readAll())});
    c.extraSources << (relPrefix + QLatin1Char('/') + name);
    return true;
}

// ---------------------------------------------------------------- 分相 5.5e：LL 库源（full 集 + 勾选外设 + 分频表）
static bool collectLlSources(RenderCtx &c, const CubeDirs &cube)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const FamilyTraits &family = c.family;
    QStringList &extraSources = c.extraSources;
    QVector<Infra::TextFile> &vendorFiles = c.vendorFiles;
    for (const QString &name : {family.halPrefix + QStringLiteral("ll_rcc.c"),
                                family.halPrefix + QStringLiteral("ll_gpio.c"),
                                family.halPrefix + QStringLiteral("ll_usart.c"),
                                family.halPrefix + QStringLiteral("ll_utils.c")}) {
        if (!copyCubeSource(c, cube, QStringLiteral("Src"), name, QStringLiteral("src/ll")))
            return false;
    }
    // v2.46-B：勾选外设的 ll_*.c（目录里 LL 无的模块跳过并记 warning）
    for (const QString &key : req.selectedPeripherals) {
        const App::PeripheralModule *m =
            App::TemplateCatalog::peripheralFor(key, family.key);
        if (!m) {
            res.warnings << Tr::tr("勾选的外设 %1 不在外设目录里，已跳过").arg(key);
            continue;
        }
        if (m->llSource.isEmpty()) {
            res.warnings << Tr::tr("LL 模板没有 %1（%2），已跳过")
                            .arg(m->displayName, key);
            continue;
        }
        if (!copyCubeSource(c, cube, QStringLiteral("Src"), QFileInfo(m->llSource).fileName(),
                            QStringLiteral("src/ll")))
            return false;
    }
    // ll_rcc.c 的 GetSystemClocksFreq 也要那两张分频表（同 HAL）
    vendorFiles.append({QStringLiteral("src/ll/mcu_presc_tables.c"),
                        ProjectRenderer::halPrescTablesSource(family.deviceHeader)});
    extraSources << QStringLiteral("src/ll/mcu_presc_tables.c");
    return true;
}

// ---------------------------------------------------------------- 分相 5.5f：HAL 库源（基础集 + 勾选外设硬依赖随行 + conf 裁剪）
static bool collectHalSources(RenderCtx &c, const CubeDirs &cube)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const FamilyTraits &family = c.family;
    QStringList &extraSources = c.extraSources;
    QVector<Infra::TextFile> &vendorFiles = c.vendorFiles;
    for (const QString &name : {family.halPrefix + QStringLiteral("hal.c"),
                                family.halPrefix + QStringLiteral("hal_rcc.c"),
                                family.halPrefix + QStringLiteral("hal_gpio.c"),
                                family.halPrefix + QStringLiteral("hal_uart.c"),
                                family.halPrefix + QStringLiteral("hal_dma.c"),
                                family.halPrefix + QStringLiteral("hal_cortex.c"),
                                family.halPrefix + QStringLiteral("hal_flash.c")}) {
        if (!copyCubeSource(c, cube, QStringLiteral("Src"), name, QStringLiteral("src/hal")))
            return false;
    }
    // v2.46-B：勾选外设的 hal_*.c + 硬依赖随行（rtc→pwr(+pwr_ex@F4)、_ex 配套）
    QStringList confMacros;
    for (const QString &key : req.selectedPeripherals) {
        const App::PeripheralModule *m =
            App::TemplateCatalog::peripheralFor(key, family.key);
        if (!m) {
            res.warnings << Tr::tr("勾选的外设 %1 不在外设目录里，已跳过").arg(key);
            continue;
        }
        if (m->halSource.isEmpty()) {
            res.warnings << Tr::tr("HAL 模板没有 %1（%2），已跳过")
                            .arg(m->displayName, key);
            continue;
        }
        if (!copyCubeSource(c, cube, QStringLiteral("Src"), QFileInfo(m->halSource).fileName(),
                            QStringLiteral("src/hal")))
            return false;
        for (const QString &extra : m->halExtraSources) {
            if (!copyCubeSource(c, cube, QStringLiteral("Src"), QFileInfo(extra).fileName(),
                                QStringLiteral("src/hal")))
                return false;
        }
        if (!m->halConfMacro.isEmpty())
            confMacros << m->halConfMacro;
    }
    confMacros.removeDuplicates();
    // conf：拿 Cube 的模板裁模块开关（基础集 + 勾选外设的模块宏）
    const QString confTemplate = family.halPrefix + QStringLiteral("hal_conf_template.h");
    QFile confIn(QDir(cube.halRoot).filePath(QStringLiteral("Inc/") + confTemplate));
    if (!confIn.open(QIODevice::ReadOnly)) {
        res.message = Tr::tr("读 Cube conf 模板失败：%1").arg(confIn.fileName());
        return false;
    }
    vendorFiles.append({QStringLiteral("include/vendor/")
                            + family.halPrefix + QStringLiteral("hal_conf.h"),
                        ProjectRenderer::halConfSource(QString::fromUtf8(confIn.readAll()),
                                                       confMacros)});
    vendorFiles.append({QStringLiteral("src/hal/")
                            + family.halPrefix + QStringLiteral("hal_msp.c"),
                        ProjectRenderer::halMspSource(family.halPrefix + QStringLiteral("hal.h"))});
    vendorFiles.append({QStringLiteral("src/hal/mcu_presc_tables.c"),
                        ProjectRenderer::halPrescTablesSource(family.deviceHeader)});
    extraSources << QStringLiteral("src/hal/") + family.halPrefix + QStringLiteral("hal_msp.c")
                 << QStringLiteral("src/hal/mcu_presc_tables.c");
    return true;
}

// ---------------------------------------------------------------- 分相 5.5g：Cube 资产编排
static bool collectCubeAssets(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    const CubeDirs cube = TemplateCatalog::resolveCubeDirs(c.req.cubeDir, c.family.key);
    const QString cubeDefine = TemplateCatalog::cubeDeviceDefine(*c.dev);
    if (!collectCubeIncludeAssets(c, cube, cubeDefine))
        return false;
    if (c.req.kind == TemplateKind::Ll)
        return collectLlSources(c, cube);
    return collectHalSources(c, cube);
}

// ---------------------------------------------------------------- 分相 5.5a：模板库资产编排（SPL 从 pack 裁剪，LL/HAL 从 cubeDir 拷）
static bool collectVendorAssets(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    QStringList &safeUserIncludeDirs = c.safeUserIncludeDirs;
    // ---- 5.5 模板各自的库资产 ----
    // SPL 从 pack 拷裁剪集（§6.4.2），LL/HAL 从 cubeDir 拷。统一先算成
    // vendorFiles（相对路径 + 内容），下面与常规文件一起进清单。
    QStringList &extraSources = c.extraSources;
    QStringList &extraIncludeDirs = c.extraIncludeDirs;
    // v2.48 M64-②：用户头目录（Keil Include Paths 对标）。相对工程根，反斜杠归一；
    // 绝对路径原样透传（用户指向工程外的库目录是合法场景，CMakeLists 里不做前缀拼接
    // 会由 renderer 判断）。这里先做去重与反斜杠归一。
    for (const QString &raw : req.userIncludeDirs) {
        QString dir = ProjectRenderer::toSlash(raw.trimmed());
        if (dir.isEmpty())
            continue;
        // A10：换行 / 引号 / $ / 分号会断句或展开，直接拒绝并记 warning。
        if (!ProjectRenderer::isSafeCMakeDir(dir)) {
            res.warnings << Tr::tr("头目录 %1 含非法字符，已忽略").arg(dir.left(80));
            continue;
        }
        while (dir.endsWith(QLatin1Char('/')) && dir.size() > 1)
            dir.chop(1);
        if (!extraIncludeDirs.contains(dir))
            extraIncludeDirs << dir;
        if (!safeUserIncludeDirs.contains(dir))
            safeUserIncludeDirs << dir;
    }
    QVector<Infra::TextFile> &vendorFiles = c.vendorFiles;

    if (req.kind == TemplateKind::Spl)
        return collectSplAssets(c);
    if (c.useCubeHeader)
        return collectCubeAssets(c);
    return true;
}

// ---------------------------------------------------------------- 分相 5.6：启动镜像与多 target 判定（M68-② / M70-④ / v2.66 定盘）
static void classifyTargets(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    // M68-②：启动镜像 = Boot 分区时，main.c 换成 boot 跳转样板（其余文件不变）
    bool &bootActive = c.bootActive;
    if (!req.partitions.isEmpty()) {
        for (const auto &p : req.partitions.partitions) {
            // 与校验器同口径：activeImage 匹配不区分大小写
            if (p.kind == Domain::PartitionKind::Boot
                && p.name.compare(req.partitions.activeImage, Qt::CaseInsensitive) == 0) {
                bootActive = true;
                break;
            }
        }
    }

    // M70-④ / v2.66 泛化定盘：多 target = 出现第二个 BOOT 或第二个 App
    //（双 bank 引导 / 双 App OTA）；恰好 1 BOOT + 1 App 保持「分区单镜像」
    //（PartitionedSingle：单 target、启动镜像下拉有语义、src/user 不迁移）。
    bool &multiTarget = c.multiTarget;
    if (!req.partitions.isEmpty()) {
        int bootCount = 0;
        int appCount = 0;
        for (const auto &p : req.partitions.partitions) {
            if (p.kind == Domain::PartitionKind::Boot)
                ++bootCount;
            else if (p.kind == Domain::PartitionKind::App)
                ++appCount;
        }
        multiTarget = bootCount >= 1 && appCount >= 1 && (bootCount > 1 || appCount > 1);
    }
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
        mainSrc = ProjectRenderer::splMainSource(*coreProfile, regDeviceHeader, dev->name, req);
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
static void planPartitionExtras(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    const FamilyTraits &family = c.family;
    QStringList &extraSources = c.extraSources;
    QStringList &extraIncludeDirs = c.extraIncludeDirs;
    const bool multiTarget = c.multiTarget;
    // M68-②：分区工程额外带 src/partitions.c（.partition_table 常量定义）——
    // 必须在 CMakeLists 渲染前进 extraSources，显式列表才收得到；
    // 同时把 src/ 加进头目录（partitions.h 被 boot 跳转样板/用户代码直接 include）
    QStringList &bootExtraSources = c.bootExtraSources;
    if (!req.partitions.isEmpty()) {
        if (!extraIncludeDirs.contains(QStringLiteral("src")))
            extraIncludeDirs << QStringLiteral("src");
        if (multiTarget) {
            // M70-⑤：partitions.c boot + app 双侧都挂——app 侧的
            // mcupack_rt_switch_to/confirm（partition_store.c）要读编译期分区表
            // 校验名字/自报告；vendor 源（hal_msp 等）留在 extraSources 归 app 目标
            bootExtraSources << QStringLiteral("src/partitions.c");
            extraSources << QStringLiteral("src/partitions.c");
        } else {
            extraSources << QStringLiteral("src/partitions.c");
        }
        // M68-③：有参数区就带运行期活动镜像表的读/写实现；F1 家族再加内置
        // Flash 驱动（页擦 + 半字编程，强符号覆盖 weak 钩子）——其它家族
        // save 返回 -1，load 纯读不受影响。
        bool hasParam = false;
        for (const auto &p : req.partitions.partitions) {
            if (p.kind == Domain::PartitionKind::Param) {
                hasParam = true;
                break;
            }
        }
        if (hasParam) {
            // M70-⑤：rt 实现件 boot + app 双侧都挂——boot 查表/计数/回退，
            // app 侧 confirm/switch_to 也要写表（同一 store，写路径自带关中断）。
            const QStringList rtSources = [&family] {
                QStringList s{QStringLiteral("src/partition_store.c")};
                if (family.key == QStringLiteral("f1"))
                    s << QStringLiteral("src/partition_flash_f1.c");
                return s;
            }();
            bootExtraSources << rtSources;
            extraSources << rtSources;
        }
    }
}

// 分相 5.9a：分区工程的运行期文件（partitions 表 + 参数区读写 + F1 Flash 驱动）
static void appendPartitionRuntimeFiles(RenderCtx &c, QVector<Infra::TextFile> &files)
{
    const GenerationRequest &req = c.req;
    const FamilyTraits &family = c.family;
    const QString &runtimeHeader = c.runtimeHeader;
    if (!req.partitions.isEmpty()) {
        files.append({QStringLiteral("src/partitions.h"),
                      ProjectRenderer::partitionsHeader(req.partitions)});
        files.append({QStringLiteral("src/partitions.c"),
                      ProjectRenderer::partitionsTableSource(req.partitions)});
        // M68-③：参数区在 → 运行期表读写；F1 再带 Flash 驱动（与 extraSources 一致）
        bool hasParam = false;
        for (const auto &p : req.partitions.partitions) {
            if (p.kind == Domain::PartitionKind::Param) {
                hasParam = true;
                break;
            }
        }
        if (hasParam) {
            files.append({QStringLiteral("src/partition_store.c"),
                          ProjectRenderer::partitionStoreSource()});
            if (family.key == QStringLiteral("f1")) {
                files.append({QStringLiteral("src/partition_flash_f1.c"),
                              ProjectRenderer::partitionFlashF1Source(runtimeHeader)});
            }
        }
    }
}

// ---------------------------------------------------------------- 分相 5.9：工程文件清单组装（ld/startup/system_clock/main/CMakeLists/presets/README/分区文件）
static bool emitProjectFiles(RenderCtx &c, const QString &mainSrc)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    const FamilyTraits &family = c.family;
    const Domain::ICoreProfile *coreProfile = c.coreProfile;
    TemplateSpec &spec = c.spec;
    const QString &projectName = c.projectName;
    QVector<QString> &vectors = c.vectors;
    QStringList &defines = c.defines;
    QStringList &extraSources = c.extraSources;
    QStringList &extraIncludeDirs = c.extraIncludeDirs;
    QStringList &bootExtraSources = c.bootExtraSources;
    QVector<Infra::TextFile> &vendorFiles = c.vendorFiles;
    const bool multiTarget = c.multiTarget;
    const QString &ld = c.ld;
    const QString &ldName = c.ldName;
    const QString &runtimeHeader = c.runtimeHeader;
    const QString &warnLevel = c.warnLevel;
    const int peripheralCount = c.peripheralCount;
    const quint32 ramSizeOverride = c.ramSizeOverride;
    const bool useRam2 = c.useRam2;
    const bool useNano = c.useNano;
    const bool useNosys = c.useNosys;
    const QString &coreCpu = c.coreCpu;
    // M64-③：preset 用归一化后的警告等级（req 本体保持用户原样，落档用归一值）
    GenerationRequest presetReq = req;
    presetReq.warnLevel = warnLevel;

    // M70-④：多 target 的 ld 三份——每 target 一份，ACTIVE anchor 各指各的分区
    //（system_clock 的 __MCUPACK_ACTIVE_BASE 随链接脚本自动落到正确基址，源码不用动）
    QVector<Infra::TextFile> files;
    // M49：C++ 变体只换 main 的扩展名——startup/system_clock/syscalls 等生成物保持 .c
    const QString mainExt = req.cpp ? QStringLiteral("cpp") : QStringLiteral("c");
    QString mainPath = QStringLiteral("src/user/main.") + mainExt;
    QString cmakeLists;
    if (multiTarget) {
        auto layoutFor = [&req](const QString &active) {
            Domain::PartitionLayout l = req.partitions;
            l.activeImage = active;
            return l;
        };
        // v2.66 泛化：每 BOOT/App 分区一个 target（boot|boot_a|boot_b / app_a|app_b）
        const QVector<ProjectRenderer::MultiTargetSpec> specs =
            ProjectRenderer::multiTargetSpecs(req.partitions);
        QString ldError;
        // D2-L：循环里的 spec/ld 与外层引用（c.spec/c.ld）同名遮蔽——改名去歧义
        for (const auto &tgtSpec : specs) {
            const QString tgtLd = Domain::LdScriptBuilder::buildForLayout(
                *dev, layoutFor(tgtSpec.partitionName), &ldError, req.stackSize, req.heapSize,
                ramSizeOverride, useRam2);
            if (tgtLd.isEmpty()) {
                res.message = Tr::tr("生成链接脚本失败：%1").arg(ldError);
                return false;
            }
            files.append({QStringLiteral("ld/") + tgtSpec.target + QStringLiteral(".ld"),
                          tgtLd});
        }
        mainPath = QStringLiteral("src/app/main.") + mainExt;
        cmakeLists = ProjectRenderer::cmakeListsMultiTargetSource(
            projectName, defines, extraIncludeDirs, bootExtraSources, extraSources, specs,
            req.cpp, req.gccDir);
        // boot 的 main 单独落 src/boot/main.c（C++ 变体随 mainExt，M49）
        files.append({QStringLiteral("src/boot/main.") + mainExt,
                      ProjectRenderer::bootMainSource(runtimeHeader, req.cpp, family.key)});
    } else {
        files.append({QStringLiteral("ld/") + ldName, ld});
        // v2.61 ⑥：分区工程的启动镜像槽名进编译定义（main.c 的 tick 打印带槽名）
        const QString slotName = req.partitions.isEmpty()
                                     ? QString()
                                     : Domain::PartitionLayoutValidator::regionName(
                                           req.partitions.activeImage);
        cmakeLists = ProjectRenderer::cmakeListsSource(projectName, defines, extraSources,
                                                       extraIncludeDirs, slotName, req.cpp,
                                                       req.gccDir);
    }

    // v2.74：startup 的核心异常段按内核出（M0+ 16 项布局与 M3/M4 不同，
    // 硬套会错位 3 个向量）——cpu 取自档案，M0 映射表在渲染器。
    files.append({QStringLiteral("src/startup.c"),
                  ProjectRenderer::startupSources(vectors, dev->name, coreCpu)});
    files.append({QStringLiteral("src/system_clock.c"),
                  coreProfile->systemClockSource(runtimeHeader, req.hseHz)});
    files.append({QStringLiteral("src/syscalls.c"),
                  ProjectRenderer::syscallsSource(*coreProfile, runtimeHeader, req.printfUart,
                                                  &res.warnings)});
    files.append({mainPath, mainSrc});
    files.append({QStringLiteral("CMakeLists.txt"), cmakeLists});
    files.append({QStringLiteral("CMakePresets.json"),
                  ProjectRenderer::presetsSource(projectName, presetReq, coreCpu,
                                                 coreProfile->processor(), useNano, useNosys,
                                                 multiTarget ? QString() : ldName)});
    files.append({QStringLiteral("README.md"),
                  ProjectRenderer::readmeSource(projectName, dev->name,
                                                dev->packName + QLatin1Char('@') + dev->packVersion,
                                                spec.displayName, peripheralCount,
                                                spec.kind == TemplateKind::Reg, req.cpp)});
    files += vendorFiles;
    appendPartitionRuntimeFiles(c, files);
    c.files = files;
    return true;
}

// ---------------------------------------------------------------- 分相 6a：pack 设备头条目收集（旧布局/新式布局 + v2.76 同名正身去重）
static QStringList collectPackHeaderEntries(RenderCtx &c)
{
    Infra::PackArchive &pack = *c.pack;
    const Domain::DeviceDescriptor *dev = c.dev;
    const QString &headerName = c.headerName;
    QStringList headerEntries;
    for (const QString &entry : pack.filePaths()) {
        if (entry.startsWith(QLatin1String("Device/Include/"), Qt::CaseInsensitive)
            && entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive)
            && ProjectRenderer::isSafeVendorFileName(QFileInfo(entry).fileName())) {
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
            if (!ProjectRenderer::isSafeVendorFileName(name))
                continue;   // D3：非法文件名不进生成物
            if (name.compare(headerName, Qt::CaseInsensitive) == 0) {
                headerEntries << entry;   // 主头（分发头 stm32f4xx.h）
                continue;
            }
            for (const QString &define : dev->compileDefines) {
                if (name.compare(define.toLower() + QStringLiteral(".h"), Qt::CaseInsensitive) == 0)
                    headerEntries << entry;   // define 推出的器件头（stm32f407xx.h）
            }
        }
        // v2.76：同名头在 pack 里可能有多份（H7 的 CMSIS/Flash 下 Flasher/CM4/CM7/
        // H7A-B3 例程副本与 Drivers/CMSIS/Device 正身各一份 stm32h7xx.h/system_
        // stm32h7xx.h）。全收会映射到同一 include/<basename> 目标路径 → "重复的
        // 生成路径"。正身 = 与 pdsc compileHeader 同目录的那份，优先保留；其余
        // 同名只取第一份。旧布局（Device/Include 命中或单份）不受影响。
        if (headerEntries.size() > 1 && !dev->compileHeader.isEmpty()) {
            const QString canonicalDir = QFileInfo(dev->compileHeader).path();
            QVector<QString> unique;
            QStringList seenNames;
            for (const QString &e : headerEntries) {
                if (QFileInfo(e).path().compare(canonicalDir, Qt::CaseInsensitive) == 0) {
                    unique << e;
                    seenNames << QFileInfo(e).fileName();
                }
            }
            for (const QString &e : headerEntries) {
                const QString name = QFileInfo(e).fileName();
                if (unique.contains(e) || seenNames.contains(name))
                    continue;
                seenNames << name;
                unique << e;
            }
            headerEntries = unique;
        }
    }
    return headerEntries;
}

// ---------------------------------------------------------------- 分相 6b：pack 设备头拷贝 + 重定向兜底 + 系统头合成 + 额外头目录（v2.74/v2.79）
static bool copyPackDeviceHeaders(RenderCtx &c)
{
    auto &res = c.res;
    // LL/HAL 的设备头来自 Cube（已在 5.5 拷进 include/vendor），pack 设备头只
    // 服务 REG/SPL——但中断向量仍从 pack 设备头抽（第 3 步，纯内存不走盘）。
    if (c.useCubeHeader)
        return true;

    Infra::PackArchive &pack = *c.pack;
    const Domain::DeviceDescriptor *dev = c.dev;
    const QString &headerName = c.headerName;
    const QString &regDeviceHeader = c.regDeviceHeader;
    const Domain::ICoreProfile *coreProfile = c.coreProfile;
    const FamilyTraits &family = c.family;
    QVector<Infra::TextFile> &files = c.files;
    const QStringList headerEntries = collectPackHeaderEntries(c);
    // 审核问题 8：设备头是必需资产——没有它工程当场编不过，缺失必须拒绝而不是带病生成
    if (headerEntries.isEmpty()) {
        res.message = Tr::tr("pack 的 Device/Include 下没有头文件，REG 模板没有可编译的设备头");
        return false;
    }
    bool copiedDeviceHeader = false;
    bool hasSystemHeader = false;
    for (const QString &entry : headerEntries) {
        const QString name = QFileInfo(entry).fileName();
        const QByteArray data = pack.read(entry);
        if (data.isEmpty()) {
            res.message = Tr::tr("设备头为空或读取失败：%1（%2）").arg(entry, pack.lastError());
            return false;
        }
        files.append({QStringLiteral("include/") + name, QString::fromUtf8(data)});
        // v2.74：拷贝匹配按重定向后的头名比——REG main include 的是
        // regDeviceHeader（air001_dev.h），不是 pdsc 原名（air001xx.h）。
        if (name.compare(regDeviceHeader, Qt::CaseInsensitive) == 0)
            copiedDeviceHeader = true;
        if (name.compare(coreProfile->systemHeaderName(), Qt::CaseInsensitive) == 0)
            hasSystemHeader = true;
    }
    // v2.74 重定向兜底：重定向头不在 Device/Include 批量拷贝里（罕见布局）时，
    // 先按 basename 在 pack 全表里找重定向头；找到补拷，找不到再走原 pdsc 路径
    // 兜底（此时工程会带病生成——重定向头缺失是档案表与 pack 不符，罕见于实盘）。
    if (!copiedDeviceHeader && regDeviceHeader.compare(headerName, Qt::CaseInsensitive) != 0
        && !regDeviceHeader.isEmpty()) {
        for (const QString &entry : pack.filePaths()) {
            if (QFileInfo(entry).fileName().compare(regDeviceHeader, Qt::CaseInsensitive) == 0) {
                const QByteArray data = pack.read(entry);
                if (!data.isEmpty()) {
                    files.append({QStringLiteral("include/") + regDeviceHeader,
                                  QString::fromUtf8(data)});
                    copiedDeviceHeader = true;
                }
                break;
            }
        }
    }
    // compileHeader 写的是 pack 内完整路径但不落 Device/Include 的罕见布局：
    // 只要 main.c include 的那个头没被拷进去，就从它在 pack 里的原始路径补拷。
    if (!copiedDeviceHeader && !headerName.isEmpty()) {
        const QByteArray data = pack.read(dev->compileHeader);
        if (data.isEmpty()) {
            res.message = Tr::tr("设备头读取失败：%1（%2）").arg(dev->compileHeader, pack.lastError());
            return false;
        }
        files.append({QStringLiteral("include/") + headerName, QString::fromUtf8(data)});
    }

    if (!hasSystemHeader) {
        const QString sysHeaderName = coreProfile->systemHeaderName();
        files.append({QStringLiteral("include/") + sysHeaderName,
                      coreProfile->systemHeaderSource(regDeviceHeader)});
        res.warnings << Tr::tr("pack 的 Device/Include 里没有 %1，"
                                       "已按 src/system_clock.c 的实现合成一份声明头")
                            .arg(sysHeaderName);
    }

    // v2.79：REG 额外头目录（GD32E23x 首用）——pdsc 正身 include 了 Device/Include
    // 之外的部件（gd32e23x.h → gd32e23x_libopt.h 在 Device/Template，libopt 又
    // include Peripherals/inc 的外设头），按 FamilyTraits.extraHeaderDirs 的目录
    // 前缀把 .h 一并补拷进 include/；已拷过的名字跳过（防同名重复路径）。
    if (!family.extraHeaderDirs.isEmpty()) {
        QSet<QString> copiedNames;
        for (const Infra::TextFile &gf : files) {
            if (gf.relativePath.startsWith(QLatin1String("include/")))
                copiedNames.insert(gf.relativePath.mid(8));
        }
        for (const QString &dir : family.extraHeaderDirs) {
            for (const QString &entry : pack.filePaths()) {
                if (!entry.startsWith(dir, Qt::CaseInsensitive)
                    || !entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive))
                    continue;
                const QString name = QFileInfo(entry).fileName();
                if (!ProjectRenderer::isSafeVendorFileName(name) || copiedNames.contains(name))
                    continue;
                const QByteArray data = pack.read(entry);
                if (data.isEmpty())
                    continue;
                files.append({QStringLiteral("include/") + name, QString::fromUtf8(data)});
                copiedNames.insert(name);
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------- 分相 6c：CMSIS Core 头拷贝（必需 4 头缺失即拒，按需 3 头降级警告）
static bool copyCmsisCore(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    QVector<Infra::TextFile> &files = c.files;
    const QString cmsisDir = req.cmsisIncludeDir;
    // 审核问题 8：前四个头缺任何一个工程都当场编不过——必需资产缺失即失败；
    // mpu_armv7.h 只被带 MPU 的内核引用，cachel1_armv7.h 只被 M7 的
    // core_cm7.h 无条件引用（v2.75）——缺了都降级为警告（M3/M0+ 用不到）。
    // v2.80：mpu_armv8.h 被 M33 的 core_cm33.h 无条件 include（同 cachel1
    // 先例，但 ARMv8-M 版），缺了 core_cm33.h 当场编不过，故进按需拷贝列表。
    const QStringList requiredCoreFiles = {res.coreHeader, QStringLiteral("cmsis_gcc.h"),
                                           QStringLiteral("cmsis_compiler.h"),
                                           QStringLiteral("cmsis_version.h")};
    for (const QString &f : requiredCoreFiles) {
        if (!QFileInfo::exists(ProjectRenderer::toSlash(cmsisDir + QLatin1Char('/') + f))) {
            res.message = Tr::tr("%1CMSIS Core 必需头缺失：%2（目录 %3）")
                              .arg(Domain::errorTag(QStringLiteral("MCU-E004")),
                                   f, ProjectRenderer::toSlash(cmsisDir));
            return false;
        }
    }
    const QStringList coreFiles = requiredCoreFiles
                                  + QStringList{QStringLiteral("mpu_armv7.h"),
                                                QStringLiteral("mpu_armv8.h"),
                                                QStringLiteral("cachel1_armv7.h")};
    for (const QString &f : coreFiles) {
        const QString src = ProjectRenderer::toSlash(cmsisDir + QLatin1Char('/') + f);
        if (!QFileInfo::exists(src)) {
            res.warnings << Tr::tr("CMSIS Core 头缺失（按需手动补）：%1").arg(src);
            continue;
        }
        QFile in(src);
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = Tr::tr("读 CMSIS 头失败：%1").arg(src);
            return false;
        }
        const QByteArray data = in.readAll();
        if (in.error() != QFileDevice::NoError) {
            res.message = Tr::tr("读 CMSIS 头失败：%1（%2）").arg(src, in.errorString());
            return false;
        }
        files.append({QStringLiteral("include/") + f, QString::fromUtf8(data)});
    }
    return true;
}

// ---------------------------------------------------------------- 分相 7：工具链文件拷贝（缺它 preset 当场失败，宁可拒绝生成）
static bool copyToolchainFile(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    QVector<Infra::TextFile> &files = c.files;
    // ---- 7. 拷贝工具链文件 ----
    // 审核问题 8：工具链文件同样是必需资产——没有它 preset 指向的文件不存在，
    // cmake --preset 当场失败，宁可拒绝生成。
    if (!req.toolchainFile.isEmpty() && QFileInfo::exists(req.toolchainFile)) {
        QFile in(req.toolchainFile);
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = Tr::tr("读工具链文件失败：%1（%2）").arg(req.toolchainFile, in.errorString());
            return false;
        }
        const QByteArray data = in.readAll();
        if (in.error() != QFileDevice::NoError) {
            res.message = Tr::tr("读工具链文件失败：%1（%2）").arg(req.toolchainFile, in.errorString());
            return false;
        }
        files.append({QStringLiteral("cmake/arm-none-eabi.cmake"), QString::fromUtf8(data)});
    } else {
        res.message = Tr::tr("%1工具链文件缺失（%2）：没有它生成的工程无法交叉编译")
                          .arg(Domain::errorTag(QStringLiteral("MCU-E002")), req.toolchainFile);
        return false;
    }
    return true;
}

// 分相 8a：Run 页写回共用的 debug 字段映射，P5 六字段 + M63 两字段在此归一
static McuProjectDebug metadataDebugFromRequest(const GenerationRequest &req)
{
    McuProjectDebug dbgData;
    dbgData.backend = req.debugBackend;
    dbgData.probeSerial = req.probeSerial;
    dbgData.connectMode = req.connectMode;
    dbgData.portBase = req.portBase;
    dbgData.freezeWatchdog = req.freezeWatchdog;
    dbgData.flashVerify = req.flashVerify;
    dbgData.eraseMode = req.eraseMode;
    dbgData.timeoutSec = req.debugTimeoutSec;
    dbgData.runAfterFlash = req.runAfterFlash;   // v2.48 M63-①
    dbgData.resetType = req.resetType;           // v2.48 M63-②
    return dbgData;
}

// ---------------------------------------------------------------- 分相 8：工程元数据 mcu_project.json（重新生成/Run 配置的事实来源）
static void buildMetadata(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    const Domain::ICoreProfile *coreProfile = c.coreProfile;
    TemplateSpec &spec = c.spec;
    const QString &projectName = c.projectName;
    const QString &packPath = c.packPath;
    const QString &coreCpu = c.coreCpu;
    const Domain::ToolchainProfile &tcProfile = c.tcProfile;
    const Infra::ToolchainReport &tcReport = *c.tcReport;
    const QString &warnLevel = c.warnLevel;
    const bool useNano = c.useNano;
    const bool useNosys = c.useNosys;
    const bool multiTarget = c.multiTarget;
    const QString &ldName = c.ldName;
    const quint32 ramSizeOverride = c.ramSizeOverride;
    const bool useRam2 = c.useRam2;
    const bool vectorsFromHeader = c.vectorsFromHeader;
    const int peripheralCount = c.peripheralCount;
    const QStringList &safeUserDefines = c.safeUserDefines;
    const QStringList &safeUserIncludeDirs = c.safeUserIncludeDirs;
    QVector<Infra::TextFile> &files = c.files;
    // ---- 8. 工程元数据 ----
    QJsonObject root;
    root[QStringLiteral("schema")] = QStringLiteral("mcupack/1");
    root[QStringLiteral("generatedBy")] = QStringLiteral("McuPack " MCUPACK_PLUGIN_VERSION);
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
    deviceObj[QStringLiteral("packPath")] = packPath;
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
    // M49：语言落档——「重新生成」按它还原 C/C++ 变体
    tool[QStringLiteral("language")] = req.cpp ? QStringLiteral("cpp") : QStringLiteral("c");
    tool[QStringLiteral("optLevelDebug")] = req.optLevelDebug;
    tool[QStringLiteral("optLevelRelease")] = req.optLevelRelease;
    tool[QStringLiteral("warnLevel")] = warnLevel;   // v2.48 M64-③
    tool[QStringLiteral("useNano")] = useNano;
    tool[QStringLiteral("useNosys")] = useNosys;
    tool[QStringLiteral("capabilities")] = QJsonArray::fromStringList(tcReport.capabilities);
    root[QStringLiteral("toolchain")] = tool;
    QJsonObject ldObj;
    // M70-④ / v2.66：多 target 无单一 script——留档给第一个 boot target 的 ld
    //（1 boot → boot.ld；2 boot → boot_a.ld，与 ld/ 下产物一致，各 target 由
    // CMakeLists 的 target_link_options 各挂各的）
    QString archiveBootLd = QStringLiteral("boot.ld");
    if (multiTarget) {
        const auto specs = ProjectRenderer::multiTargetSpecs(req.partitions);
        for (const auto &s : specs) {
            if (s.isBoot) {
                archiveBootLd = s.target + QStringLiteral(".ld");
                break;
            }
        }
    }
    ldObj[QStringLiteral("script")] = QStringLiteral("ld/%1").arg(multiTarget
                                                                      ? archiveBootLd
                                                                      : ldName);
    ldObj[QStringLiteral("stackSize")] = static_cast<double>(req.stackSize);
    ldObj[QStringLiteral("heapSize")] = static_cast<double>(req.heapSize);
    // v2.48 M64-④⑤：留档（重新生成回显用）
    ldObj[QStringLiteral("ramSizeOverride")] = static_cast<double>(ramSizeOverride);
    ldObj[QStringLiteral("useRam2")] = useRam2;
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
    // v2.46-C：字段映射收进 debugSectionToJson（Run 页写回共用，改名只改一处）
    root[QStringLiteral("debug")] = debugSectionToJson(metadataDebugFromRequest(req));
    // v2.46-B：勾选的外设 key 留档（重新生成时可以回显，后续版本回读）
    root[QStringLiteral("peripherals")] = QJsonArray::fromStringList(req.selectedPeripherals);
    // v2.48 M64：目标配置留档（重新生成回显用）
    root[QStringLiteral("userDefines")] = QJsonArray::fromStringList(safeUserDefines);
    root[QStringLiteral("userIncludeDirs")] = QJsonArray::fromStringList(safeUserIncludeDirs);
    root[QStringLiteral("extraLinkFlags")] = QJsonArray::fromStringList(req.extraLinkFlags);

    const QString json = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented))
                             .replace(QLatin1String("\n"), ProjectRenderer::crlf());
    files.append({QLatin1String(McuPack::App::kMcuProjectJsonRelPath), json});
}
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

