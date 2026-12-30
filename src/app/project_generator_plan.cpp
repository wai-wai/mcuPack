// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.112：构建计划/元数据 分相 TU（从 project_generator.cpp 逐字搬，仅去 static）。

#include "project_generator_internal.h"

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
#include "compiler_dialect.h"   // 阶段四 T4.4：方言 preset 字段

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

// 阶段五 T5.2：链接脚本扩展名（Gcc=.ld / AC6=.sct / IAR=.icf）。
// 前置到文件顶部，供 probeToolchainCaps（分相 4.5）与 buildMetadata（分相 8）共用。
static QString ldExtFor(Domain::CompilerDialect d)
{
    if (d == Domain::CompilerDialect::ArmClang || d == Domain::CompilerDialect::Clang)
        return QStringLiteral(".sct");
    return d == Domain::CompilerDialect::Iar ? QStringLiteral(".icf") : QStringLiteral(".ld");
}

// ---------------------------------------------------------------- 分相 2/3：内核头 + 中断向量（设备头 IRQn_Type 优先，SVD 兜底，审核问题 11）
void buildVectors(RenderCtx &c)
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
bool buildLinkPlan(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    const QString &projectName = c.projectName;
    // 阶段五 T5.1：从 profile id 推方言（与 emitProjectFiles 同源，统一在此算一次）。
    c.toolchainProfileId = req.toolchainProfileId.isEmpty()
                               ? req.toolchainReport.profileId
                               : req.toolchainProfileId;
    c.dialect = Domain::dialectOf(c.toolchainProfileId);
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
    const bool ac6 = c.dialect == Domain::CompilerDialect::ArmClang
                     || c.dialect == Domain::CompilerDialect::Clang;
    const bool iar = c.dialect == Domain::CompilerDialect::Iar;
    // 阶段五 T5.2：IAR 走 ILINK .icf；AC6 走 scatter；Gcc 走 GNU .ld（逐字节零回归）。
    if (req.partitions.isEmpty()) {
        ld = ac6
            ? Domain::ScatterScriptBuilder::buildFor(*dev, &ldError, req.stackSize, req.heapSize,
                                                     ramSizeOverride, useRam2)
            : iar
            ? Domain::IcfScriptBuilder::buildFor(*dev, &ldError, req.stackSize, req.heapSize,
                                                 ramSizeOverride, useRam2)
            : Domain::LdScriptBuilder::buildFor(*dev, &ldError, req.stackSize, req.heapSize,
                                                ramSizeOverride, useRam2);
    } else if (!Domain::PartitionLayoutValidator::validate(req.partitions, *dev, &ldError)) {
        res.message = Tr::tr("分区布局不合法：%1").arg(ldError);
        return false;
    } else {
        ld = ac6
            ? Domain::ScatterScriptBuilder::buildForLayout(*dev, req.partitions, &ldError,
                                                           req.stackSize, req.heapSize,
                                                           ramSizeOverride, useRam2)
            : iar
            ? Domain::IcfScriptBuilder::buildForLayout(*dev, req.partitions, &ldError,
                                                       req.stackSize, req.heapSize,
                                                       ramSizeOverride, useRam2)
            : Domain::LdScriptBuilder::buildForLayout(*dev, req.partitions, &ldError,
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
void probeToolchainCaps(RenderCtx &c)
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
    // 阶段五 T5.1：profile 按方言加载（Gcc 保持 gccArm，零回归；AC6 用 ac6Arm）。
    if (c.dialect == Domain::CompilerDialect::ArmClang)
        c.tcProfile = Domain::ToolchainProfile::ac6Arm();
    else if (c.dialect == Domain::CompilerDialect::Iar)
        c.tcProfile = Domain::ToolchainProfile::iarArm();
    else
        c.tcProfile = Domain::ToolchainProfile::gccArm();  // JSON 留档用，不探测
    const Domain::ToolchainProfile &tcProfile = c.tcProfile;
    c.tcReport = &req.toolchainReport;
    const Infra::ToolchainReport &tcReport = *c.tcReport;
    const bool tcProbed = req.toolchainProbed;
    if (req.useNanoNosysFromProject) {
        // v2.136（F6-1）：工程 JSON 是权威——首次生成探测出的开关必须原样还原。
        // 不能用 capabilities 反推：未探测工程 useNano=true 但 capabilities=[]。
        c.useNano = req.projectUseNano;
        c.useNosys = req.projectUseNosys;
    } else {
        c.useNano = tcProbed
                                 ? tcReport.capabilities.contains(QStringLiteral("nanoSpecs"))
                                 : true;
        c.useNosys = tcProbed
                                  ? tcReport.capabilities.contains(QStringLiteral("nosysSpecs"))
                                  : true;
    }
    if (tcProbed) {
        if (!useNano)
            res.warnings << Tr::tr("工具链没有 nano.specs：preset 里 MCU_USE_NANO=OFF（退回全量 newlib）");
        if (!useNosys)
            res.warnings << Tr::tr("工具链没有 nosys.specs：preset 里 MCU_USE_NOSYS=OFF（靠模板自带 syscalls.c）");
        if (!tcReport.missingPrograms.isEmpty())
            res.warnings << Tr::tr("工具链缺程序：%1")
                                .arg(tcReport.missingPrograms.join(QStringLiteral(", ")));
    }

    // 阶段五 T5.1/T5.2：AC6 链接脚本是 armlink scatter（.sct），IAR 是 ILINK .icf，
    // Gcc 保持 .ld（逐字节零回归）。
    c.ldName = projectName + ldExtFor(c.dialect);
}

// ---------------------------------------------------------------- 分相 4.6：设备头路线 + 编译宏合并 + 用户宏/警告等级归一（M64/A10）
void mergeDefinesAndWarnLevel(RenderCtx &c)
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


void planPartitionExtras(RenderCtx &c)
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
                else if (family.key == QStringLiteral("air32f103")
                         || family.key == QStringLiteral("mm32f103")
                         || family.key == QStringLiteral("ch32f103")
                         || family.key == QStringLiteral("ch32f203"))
                    // A39：F1 位布局兼容克隆家族内置 Flash 驱动（同 f1 强符号覆盖）。
                    s << QStringLiteral("src/partition_flash_%1.c").arg(family.key);
                else if (family.key == QStringLiteral("apm32f1")
                         || family.key == QStringLiteral("gd32f30x")
                         || family.key == QStringLiteral("at32f403"))
                    // A40：克隆家族第二批（APM32/GD32 宏式/AT32），文件名同 key。
                    s << QStringLiteral("src/partition_flash_%1.c").arg(family.key);
                else if (family.key == QStringLiteral("py32f030")
                         || family.key == QStringLiteral("py32f003")
                         || family.key == QStringLiteral("py32f040"))
                    // A40：PY32F0xx 三档共用 partition_flash_py32.c（SER + 写 0xFF 扇区擦、页缓冲 + PGSTRT）。
                    s << QStringLiteral("src/partition_flash_py32.c");
                else if (family.key == QStringLiteral("hk32f103a")
                         || family.key == QStringLiteral("n32g430")
                         || family.key == QStringLiteral("cw32f030")
                         || family.key == QStringLiteral("gd32f10x")
                         || family.key == QStringLiteral("gd32f1x0")
                         || family.key == QStringLiteral("gd32e23")
                         || family.key == QStringLiteral("apm32e1")
                         || family.key == QStringLiteral("air001"))
                    // A41/A42：HK32/N32/GD32F10x/F1x0/E23x/APM32E1 克隆 + CW32/AIR001 独立驱动（文件名同 key）。
                    s << QStringLiteral("src/partition_flash_%1.c").arg(family.key);
                return s;
            }();
            bootExtraSources << rtSources;
            extraSources << rtSources;
        }
    }
}

// 分相 5.9a（appendPartitionRuntimeFiles）已拆到
// project_generator_partitions_plan.cpp（A27：本文件触 800 行护栏，先拆再合）。

// 阶段四 T4.4：按方言生成 preset 开关串（Gcc 空结构 → 逐字节零回归）。
// 从 emitProjectFiles 抽出，复用已算好的 c.dialect，去掉重复的 profileId 推导。
static Domain::PresetDialectFlags presetDialectFlagsFor(RenderCtx &c)
{
    if (c.dialect == Domain::CompilerDialect::Gcc)
        return {};
    const Domain::ToolchainProfile tp = c.dialect == Domain::CompilerDialect::ArmClang
        ? Domain::ToolchainProfile::ac6Arm()
        : Domain::ToolchainProfile::iarArm();
    return Domain::presetFlagsFor(tp, c.coreProfile->processor(), c.dialect);
}

// 阶段五 T5.1：方言 → 工程元数据里的工具链 kind（Gcc 保持 gcc，零回归）。
static QString toolKindFor(Domain::CompilerDialect d)
{
    if (d == Domain::CompilerDialect::Gcc)
        return QStringLiteral("gcc");
    return d == Domain::CompilerDialect::Iar ? QStringLiteral("iar") : QStringLiteral("ac6");
}

// 阶段五 T5.1/T5.2：按方言生成单个 target 的链接脚本（多 target 路径调用）。
static QString targetLinkScript(RenderCtx &c, const Domain::PartitionLayout &layout,
                                QString *error)
{
    const GenerationRequest &req = c.req;
    const bool ac6 = c.dialect == Domain::CompilerDialect::ArmClang
                     || c.dialect == Domain::CompilerDialect::Clang;
    const bool iar = c.dialect == Domain::CompilerDialect::Iar;
    return ac6
        ? Domain::ScatterScriptBuilder::buildForLayout(
            *c.dev, layout, error, req.stackSize, req.heapSize,
            c.ramSizeOverride, c.useRam2)
        : iar
        ? Domain::IcfScriptBuilder::buildForLayout(
            *c.dev, layout, error, req.stackSize, req.heapSize,
            c.ramSizeOverride, c.useRam2)
        : Domain::LdScriptBuilder::buildForLayout(
            *c.dev, layout, error, req.stackSize, req.heapSize,
            c.ramSizeOverride, c.useRam2);
}

// 阶段五 T5.1：启动/时钟/syscalls 三个运行期源文件按方言组装。
// 从 emitProjectFiles 抽出，避免该函数越过 120 行护栏；Gcc 分支调用原函数不变。
static void appendRuntimeSources(RenderCtx &c, QVector<Infra::TextFile> &files)
{
    const GenerationRequest &req = c.req;
    const Domain::DeviceDescriptor *dev = c.dev;
    const Domain::ICoreProfile *coreProfile = c.coreProfile;
    const bool ac6Runtime = c.dialect == Domain::CompilerDialect::ArmClang
                            || c.dialect == Domain::CompilerDialect::Clang;
    const bool iarRuntime = c.dialect == Domain::CompilerDialect::Iar;

    files.append({QStringLiteral("src/startup.c"),
                  ac6Runtime ? ProjectRenderer::startupSourcesAc6(c.vectors, dev->name, c.coreCpu)
                  : iarRuntime ? ProjectRenderer::startupSourcesIar(c.vectors, dev->name, c.coreCpu)
                             : ProjectRenderer::startupSources(c.vectors, dev->name, c.coreCpu)});

    QString sysClockSrc = coreProfile->systemClockSource(c.runtimeHeader, req.hseHz, dev->name);
    if (ac6Runtime) {
        // AC6 的 VTOR 锚点绑定 scatter 执行区基址（符号地址即基址）：
        // 单镜像=ER_IROM1；分区=activeImage 分区名。
        const QString active = req.partitions.isEmpty()
            ? QStringLiteral("ER_IROM1")
            : Domain::PartitionLayoutValidator::regionName(req.partitions.activeImage);
        sysClockSrc = ProjectRenderer::systemClockSourceAc6(sysClockSrc, active);
    } else if (iarRuntime) {
        // IAR 的 --require_prototypes 要求定义前先有原型；档案只给定义，补原型。
        sysClockSrc = ProjectRenderer::systemClockSourceIar(sysClockSrc);
    }
    files.append({QStringLiteral("src/system_clock.c"), sysClockSrc});

    files.append({QStringLiteral("src/syscalls.c"),
                  ac6Runtime
                      ? ProjectRenderer::syscallsSourceAc6(*coreProfile, c.runtimeHeader,
                                                           req.printfUart, &c.res.warnings)
                  : iarRuntime
                      ? ProjectRenderer::syscallsSourceIar(*coreProfile, c.runtimeHeader,
                                                           req.printfUart, &c.res.warnings)
                      : ProjectRenderer::syscallsSource(*coreProfile, c.runtimeHeader,
                                                        req.printfUart, &c.res.warnings)});
}

// ---------------------------------------------------------------- 分相 5.9：工程文件清单组装（ld/startup/system_clock/main/CMakeLists/presets/README/分区文件）
bool emitProjectFiles(RenderCtx &c, const QString &mainSrc)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    const FamilyTraits &family = c.family;
    const Domain::ICoreProfile *coreProfile = c.coreProfile;
    TemplateSpec &spec = c.spec;
    const QString &projectName = c.projectName;
    QStringList &defines = c.defines;
    QStringList &extraSources = c.extraSources;
    QStringList &extraIncludeDirs = c.extraIncludeDirs;
    QStringList &vendorIncludeDirs = c.vendorIncludeDirs;
    QStringList &bootExtraSources = c.bootExtraSources;
    QVector<Infra::TextFile> &vendorFiles = c.vendorFiles;
    const bool multiTarget = c.multiTarget;
    const QString &ld = c.ld;
    const QString &ldName = c.ldName;
    const QString &runtimeHeader = c.runtimeHeader;
    const QString &warnLevel = c.warnLevel;
    const int peripheralCount = c.peripheralCount;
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
        const QString tgtExt = ldExtFor(c.dialect);
        for (const auto &tgtSpec : specs) {
            const QString tgtLd = targetLinkScript(c, layoutFor(tgtSpec.partitionName), &ldError);
            if (tgtLd.isEmpty()) {
                res.message = Tr::tr("生成链接脚本失败：%1").arg(ldError);
                return false;
            }
            files.append({QStringLiteral("ld/") + tgtSpec.target + tgtExt, tgtLd});
        }
        mainPath = QStringLiteral("src/app/main.") + mainExt;
        cmakeLists = ProjectRenderer::cmakeListsMultiTargetSource(
            projectName, defines, extraIncludeDirs, bootExtraSources, extraSources, specs,
            req.cpp, req.gccDir, vendorIncludeDirs, c.dialect);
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
                                                       req.gccDir, vendorIncludeDirs, c.dialect);
    }

    // v2.74：startup 的核心异常段按内核出（M0+ 16 项布局与 M3/M4 不同，
    // 硬套会错位 3 个向量）——cpu 取自档案，M0 映射表在渲染器。
    // 阶段五 T5.1：AC6 走 armlib __main 方言；Gcc 走既有函数（逐字节零回归）。
    appendRuntimeSources(c, files);
    files.append({mainPath, mainSrc});
    files.append({QStringLiteral("CMakeLists.txt"), cmakeLists});
    // 阶段四 T4.4：按方言写 preset 开关串（helper 内 Gcc 空结构 → 逐字节零回归）。
    const Domain::PresetDialectFlags dialectFlags = presetDialectFlagsFor(c);
    files.append({QStringLiteral("CMakePresets.json"),
                  ProjectRenderer::presetsSource(projectName, presetReq, coreCpu,
                                                 coreProfile->processor(), useNano, useNosys,
                                                 multiTarget ? QString() : ldName, dialectFlags)});
    files.append({QStringLiteral("README.md"),
                  ProjectRenderer::readmeSource(projectName, dev->name,
                                                dev->packName + QLatin1Char('@') + dev->packVersion,
                                                spec.displayName, peripheralCount,
                                                spec.kind == TemplateKind::Reg, req.cpp,
                                                useNano)});
    files += vendorFiles;
    appendPartitionRuntimeFiles(c, files);
    c.files = files;
    return true;
}


// 分相 8a：Run 页写回共用的 debug 字段映射，P5 六字段 + M63 两字段在此归一
McuProjectDebug metadataDebugFromRequest(const GenerationRequest &req)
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
    // v2.114（M3 attach）：req 未显式给 startMode 时从 runAfterFlash 推导老口径
    // （halt/run），老调用方（向导/CLI）的既有字段值不变。
    dbgData.startMode = req.startMode.isEmpty()
                            ? (req.runAfterFlash ? QStringLiteral("run")
                                                 : QStringLiteral("halt"))
                            : req.startMode;
    dbgData.speedKhz = req.debugSpeedKhz;   // v2.115（M3 适配器速率）
    return dbgData;
}

// FreeRTOS 集成（阶段三）：freertos 段 JSON 构造。抽 helper 把 buildMetadata 压回
// 120 行护栏。core/heap 用 domain 层字符串映射（与 parse/CLI/向导单一来源）。
QJsonObject buildFreertosJson(const GenerationRequest &req)
{
    const Domain::FreeRtosComponentSpec &fs = req.freertosSpec;
    QJsonObject frt;
    frt[QStringLiteral("enabled")] = true;
    frt[QStringLiteral("core")] = Domain::freertosCoreToString(fs.core);
    frt[QStringLiteral("heap")] = Domain::freertosHeapToString(fs.heap);
    frt[QStringLiteral("cpuClockHz")] = static_cast<double>(fs.cpuClockHz);
    frt[QStringLiteral("tickRateHz")] = static_cast<double>(fs.tickRateHz);
    frt[QStringLiteral("totalHeapSize")] = static_cast<double>(fs.totalHeapSize);
    frt[QStringLiteral("maxPriorities")] = static_cast<double>(fs.maxPriorities);
    frt[QStringLiteral("minimalStackSize")] = static_cast<double>(fs.minimalStackSize);
    frt[QStringLiteral("usePreemption")] = fs.usePreemption;
    frt[QStringLiteral("supportStatic")] = fs.supportStatic;
    frt[QStringLiteral("supportDynamic")] = fs.supportDynamic;
    frt[QStringLiteral("startScheduler")] = fs.startScheduler;
    return frt;
}

// 多 target 时取第一个 boot target 的 ld 名（留档用）。抽 helper 压 buildMetadata 行数。
QString resolveArchiveBootLd(Domain::CompilerDialect dialect, bool multiTarget,
                             const Domain::PartitionLayout &partitions)
{
    const QString ldExt = ldExtFor(dialect);
    if (!multiTarget)
        return QStringLiteral("boot") + ldExt;
    const auto specs = ProjectRenderer::multiTargetSpecs(partitions);
    for (const auto &s : specs) {
        if (s.isBoot)
            return s.target + ldExt;
    }
    return QStringLiteral("boot") + ldExt;
}

// ---------------------------------------------------------------- 分相 8：工程元数据 mcu_project.json（重新生成/Run 配置的事实来源）
void buildMetadata(RenderCtx &c)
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
    // 阶段五 T5.1：kind 跟随方言（Gcc 仍是 gcc，零回归）。
    const QString toolKind = toolKindFor(c.dialect);
    tool[QStringLiteral("kind")] = toolKind;
    tool[QStringLiteral("dialect")] = toolKind;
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
    // M70-④ / v2.66：多 target 留档给第一个 boot target 的 ld（resolveArchiveBootLd 同款口径）
    ldObj[QStringLiteral("script")] = QStringLiteral("ld/%1")
                                          .arg(multiTarget ? resolveArchiveBootLd(c.dialect, true, req.partitions)
                                                           : ldName);
    ldObj[QStringLiteral("stackSize")] = static_cast<double>(req.stackSize);
    ldObj[QStringLiteral("heapSize")] = static_cast<double>(req.heapSize);
    // v2.48 M64-④⑤ 落档；v2.124 起 McuProject::parse 已回读这两键，
    // 再生成经 backfillRequestFromProject 原样还原（A18 闭环，2026-12-03 复核）。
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
    // v2.46-B 落档；v2.124 起 McuProject::parse 已回读（A18 闭环），
    // 再生成经 backfillRequestFromProject 还原勾选，不再只是"留档待回读"。
    root[QStringLiteral("peripherals")] = QJsonArray::fromStringList(req.selectedPeripherals);
    // v2.48 M64 落档；v2.124 起已回读，backfill 见 project_document.h。
    root[QStringLiteral("userDefines")] = QJsonArray::fromStringList(safeUserDefines);
    root[QStringLiteral("userIncludeDirs")] = QJsonArray::fromStringList(safeUserIncludeDirs);
    root[QStringLiteral("extraLinkFlags")] = QJsonArray::fromStringList(req.extraLinkFlags);

    // FreeRTOS 集成（阶段三）：仅在启用时落段——默认关闭的老工程/调用方字节不变。
    if (req.freertosEnabled)
        root[QStringLiteral("freertos")] = buildFreertosJson(req);
    // LVGL 集成（全链路）：仅启用时落段，默认关闭零回归。
    if (req.lvglEnabled)
        root[QStringLiteral("lvgl")] = buildLvglJson(req);

    const QString json = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented))
                             .replace(QLatin1String("\n"), ProjectRenderer::crlf());
    files.append({QLatin1String(McuPack::App::kMcuProjectJsonRelPath), json});
}

} // namespace McuPack::App
