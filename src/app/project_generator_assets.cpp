// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.112：资产收集/拷贝 分相 TU（从 project_generator.cpp 逐字搬，仅去 static）。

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

// ------------------------------------------------------- v2.188：旧 GD libopt 的 RTE 兼容头
// F10x/F30x 的 gd32f10x_libopt.h / gd32f30x_libopt.h 是 Keil RTE 形态：
//   #include "RTE_Components.h" 后按 RTE_DEVICE_STDPERIPHERALS_<NAME> 决定
//   是否 include 对应外设头。GCC 工程没有 Keil 生成的 RTE_Components.h，
//   而且 REG 模板的 system_clock.c 直接引用 RCU_/GPIO_ 宏，必须让整条链带齐。
// 按 pack 里真实存在的 inc/gd32f10x_*.h 文件名生成一份"全开"的兼容头
// （与新版 gd32f1x0_libopt.h 无条件 include 全部外设头等价），不改厂商文件。
QString rteComponentsSource(Infra::PackArchive &pack, const FamilyTraits &fam)
{
    QSet<QString> macros;
    const QString incPrefix = fam.splRoot + QStringLiteral("/inc/") + fam.splPrefix;
    for (const QString &entry : pack.filePaths()) {
        if (!entry.startsWith(incPrefix, Qt::CaseInsensitive)
            || !entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive))
            continue;
        const QString stem = QFileInfo(entry).completeBaseName().mid(fam.splPrefix.size());
        if (!stem.isEmpty())
            macros.insert(QStringLiteral("RTE_DEVICE_STDPERIPHERALS_%1").arg(stem.toUpper()));
    }
    QStringList out;
    out << QStringLiteral("/* 由 McuPack 生成：旧 GD DFP 的 libopt.h 需要 Keil RTE 组件宏。 */");
    out << QStringLiteral("#ifndef __MCUPACK_RTE_COMPONENTS_H");
    out << QStringLiteral("#define __MCUPACK_RTE_COMPONENTS_H");
    out << QString();
    QStringList sorted = macros.values();
    sorted.sort(Qt::CaseInsensitive);
    for (const QString &m : sorted)
        out << QStringLiteral("#define %1").arg(m);
    out << QString();
    out << QStringLiteral("#endif /* __MCUPACK_RTE_COMPONENTS_H */");
    return out.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

// ---------------------------------------------------------------- 分相 5.5b-0：厂商源写入前修正（pack 原文不动）
// v2.189：AIR32F103 官方库 air32f10x_flash.c 的 __GNUC__ 分支把标签写成
// asm("FLAGLABLE")（缺冒号，对照同文件 __ICCARM__/__clang__ 分支都有）——gcc
// 直接报 bad instruction。v2.187 只能隐藏 flash 外设；现在在**生成工程侧**
// 修正这一行（pack 文件永远不碰），flash 外设恢复可选。
// v2.189.3：GigaDevice F10x DFP 2.0.3 的 gd32f10x_enet.h 在头内声明 static 的
// enet_default_init/enet_delay（定义在 enet.c，SPL 裁剪集不编 ENET → 每个包含
// 该头的 TU 一对 -Wunused-function，SPL 12 条/REG 6 条）。厂商自家同类函数
// enet_initpara_reset 头与源都是非 static，这两处是孤例（新版 GD 库已改掉）。
// 生成侧把头 2 行声明与 enet.c 2 处定义的 static 去掉（二者必须成对，否则
// 用户手拷原版 enet.c 会报 "static declaration follows non-static"）。
QString patchVendorSource(const QString &familyKey, const QString &fileName, QString src)
{
    if (familyKey == QLatin1String("air32f103")
        && fileName.compare(QLatin1String("air32f10x_flash.c"), Qt::CaseInsensitive) == 0) {
        if (src.contains(QStringLiteral("asm(\"FLAGLABLE\")")))
            src.replace(QStringLiteral("asm(\"FLAGLABLE\")"),
                        QStringLiteral("asm(\"FLAGLABLE:\")"));
    }
    if (familyKey == QLatin1String("gd32f10x")
        && fileName.compare(QLatin1String("gd32f10x_enet.h"), Qt::CaseInsensitive) == 0) {
        src.replace(QStringLiteral("static void enet_default_init(void);"),
                    QStringLiteral("void enet_default_init(void);"));
        src.replace(QStringLiteral("static void enet_delay(uint32_t ncount);"),
                    QStringLiteral("void enet_delay(uint32_t ncount);"));
    }
    if (familyKey == QLatin1String("gd32f10x")
        && fileName.compare(QLatin1String("gd32f10x_enet.c"), Qt::CaseInsensitive) == 0) {
        // 定义处签名（无分号），文件内各仅一处（3010/3075 行）
        src.replace(QStringLiteral("static void enet_default_init(void)"),
                    QStringLiteral("void enet_default_init(void)"));
        src.replace(QStringLiteral("static void enet_delay(uint32_t ncount)"),
                    QStringLiteral("void enet_delay(uint32_t ncount)"));
    }
    if (familyKey == QLatin1String("cw32f030")) src = patchCw32VendorSource(fileName, src);
    if (familyKey == QLatin1String("n32g430")) src = patchN32VendorSource(fileName, src);
    return src;
}
// ---------------------------------------------------------------- 分相 5.5b：SPL 裁剪集（§6.4.2）
bool collectSplAssets(RenderCtx &c)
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
    // v2.46-B：基础集 + 勾选外设（来源：外设目录；不认识的 key 跳过并记 warning）。
    // v2.186：时钟源文件名按风格——ST/AIR 叫 rcc.c、Geehy 叫 rcm.c、GD 叫 rcu.c；
    // v2.189 抽 splClockStem 同源（makeSpl/renderer conf 共用）。
    const QString clkStem = ProjectRenderer::splClockStem(family);
    const QString splSrcRoot = family.splRoot + QStringLiteral("/src/");
    // 注意：这里存文件名（下方循环按 fileName 匹配），不是 pack 相对路径
    QStringList splSources = {family.splPrefix + clkStem + QStringLiteral(".c"),
                              family.splPrefix + QStringLiteral("gpio.c"),
                              family.splPrefix + ProjectRenderer::splUartStem(family) + QStringLiteral(".c")};
    QStringList confHeaders;
    for (const QString &key : req.selectedPeripherals) {
        const auto m = App::TemplateCatalog::peripheralFor(key, family.key);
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
    // v2.187 自愈防线：confHeaders/splSources 只收 pack 里真实存在的条目——
    // 目录映射的笔误（如 Geehy 的 bkp 实叫 bakpr）此前会变成"conf include 了
    // 不存在的头"直接编译失败；现在剔除 + warning，源头可查。
    QSet<QString> packIncNames;
    QSet<QString> packSrcNames;
    for (const QString &entry : pack.filePaths()) {
        if (entry.startsWith(family.splRoot + QStringLiteral("/inc/"), Qt::CaseInsensitive)
            && entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive))
            packIncNames.insert(QFileInfo(entry).fileName());
        if (entry.startsWith(splSrcRoot, Qt::CaseInsensitive)
            && entry.endsWith(QLatin1String(".c"), Qt::CaseInsensitive))
            packSrcNames.insert(QFileInfo(entry).fileName());
    }
    QStringList validConf;
    for (const QString &h : confHeaders) {
        if (packIncNames.contains(h))
            validConf << h;
        else
            res.warnings << Tr::tr("外设头 %1 在 pack 里不存在，已从 conf 剔除（外设目录映射有误？）").arg(h);
    }
    confHeaders = validConf;
    QStringList validSrc;
    for (const QString &s : splSources) {
        // miscPair 会把 misc.h 也塞进 splSources（历史上无害：下方拷贝循环只
        // 认 .c），校验只对 .c 生效，别对随行头误报
        if (!s.endsWith(QLatin1String(".c"), Qt::CaseInsensitive)
            || packSrcNames.contains(QFileInfo(s).fileName()))
            validSrc << s;
        else
            res.warnings << Tr::tr("SPL 源 %1 在 pack 里不存在，已跳过（外设目录映射有误？）").arg(s);
    }
    splSources = validSrc;
    for (const QString &entry : pack.filePaths()) {
        const QString name = QFileInfo(entry).fileName();
        // D3：pack 条目名不可信——文件名会拼进 add_executable/落盘路径，
        // 非法名（路径穿越 / CMake 元字符）直接跳过并记 warning，不进生成物。
        if (!ProjectRenderer::isSafeVendorFileName(name)) {
            res.warnings << Tr::tr("pack 条目 %1 文件名不合法，已忽略")
                                .arg(entry.left(120));
            continue;
        }
        if (entry.startsWith(splSrcRoot, Qt::CaseInsensitive)
            && entry.endsWith(QLatin1String(".c"), Qt::CaseInsensitive)
            && splSources.contains(name, Qt::CaseInsensitive)) {
            const QByteArray data = pack.read(entry);
            if (data.isEmpty()) {
                res.message = Tr::tr("SPL 源读取失败：%1（%2）").arg(entry, pack.lastError());
                return false;
            }
            vendorFiles.append({QStringLiteral("src/spl/") + name,
                                patchVendorSource(family.key, name,
                                                  Domain::decodeVendorText(data))});
            extraSources << (QStringLiteral("src/spl/") + name);
        } else if (entry.startsWith(family.splRoot + QStringLiteral("/inc/"), Qt::CaseInsensitive)
                   && entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive)) {
            // v2.187：AIR32F103 的 SPL inc/ 里也带分发头 air32f10x.h 与
            // system_air32f10x.h，与 Device/Include 的同名头撞车 →
            // "重复的输出路径"。像 v2.185 核心头那样跳过：这两份由
            // copyDeviceHeaders 统一出（分发头 + system 声明头）。
            if (name.compare(c.headerName, Qt::CaseInsensitive) == 0
                || name.startsWith(QLatin1String("system_"), Qt::CaseInsensitive))
                continue;
            // inc 全 24 头都拷（每个几 KB）：用户往 conf 里加外设头不用再翻 pack
            // v2.189.3：头也过 patchVendorSource（F10x enet.h 静态声明修正）
            vendorFiles.append({QStringLiteral("include/") + name,
                                patchVendorSource(family.key, name,
                                                  Domain::decodeVendorText(pack.read(entry)))});
        }
    }
    // Keil pack 的 conf 模板 include 全外设头还带 RTE_Components.h（pack 专用），
    // 按裁剪集重新生成（基础集 + 勾选外设的头）
    vendorFiles.append({QStringLiteral("include/") + family.splConfHeader,
                        ProjectRenderer::splConfSource(confHeaders, family, req.hseHz)});
    if (family.splFlavor == FamilyTraits::SplFlavor::GdLegacy)
        vendorFiles.append({QStringLiteral("include/RTE_Components.h"),
                            rteComponentsSource(pack, family)});
    return true;
}

// ---------------------------------------------------------------- 分相 5.5c：Cube 头资产（Inc 全量 + Legacy 保留子目录 + 器件头三件套）
bool collectCubeIncludeAssets(RenderCtx &c, const CubeDirs &cube, const QString &cubeDefine)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    const Domain::DeviceDescriptor *dev = c.dev;
    const FamilyTraits &family = c.family;
    QStringList &vendorIncludeDirs = c.vendorIncludeDirs;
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
    // M51（v2.165）：include/vendor 进 vendorIncludeDirs（渲染层 SYSTEM PRIVATE 块），
    // 不再混进用户目录的 PRIVATE 块
    if (!vendorIncludeDirs.contains(QStringLiteral("include/vendor")))
        vendorIncludeDirs << QStringLiteral("include/vendor");
    return true;
}

// 分相 5.5d：单个 Cube 源拷贝（原 render 内 copyCubeSource lambda 提升为自由函数）
bool copyCubeSource(RenderCtx &c, const CubeDirs &cube, const QString &dir,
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
bool collectLlSources(RenderCtx &c, const CubeDirs &cube)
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
        const auto m = App::TemplateCatalog::peripheralFor(key, family.key);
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
bool collectHalSources(RenderCtx &c, const CubeDirs &cube)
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
        const auto m = App::TemplateCatalog::peripheralFor(key, family.key);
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
bool collectCubeAssets(RenderCtx &c)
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
bool collectVendorAssets(RenderCtx &c)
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
    // v2.187：AIR32F103 的厂商分发头把 USE_STDPERIPH_DRIVER 守卫注释掉了，
    // 无条件 #include "air32f10x_conf.h"——REG 模板不拷 SPL 资产，必须补一个
    // 空壳 conf（只有守卫）才能让设备头通过预处理。SPL 场景下 conf 由
    // collectSplAssets 生成完整版，不会走这里。
    // v2.188：旧 GD DFP（F10x/F30x）的分发头经 libopt.h 硬 include
    // RTE_Components.h；REG 模板不拷固件库，补一份"全开"兼容头才能让
    // system_clock.c 里的 RCU_/GPIO_/USART_ 宏可见。
    if (c.family.splFlavor == FamilyTraits::SplFlavor::GdLegacy)
        vendorFiles.append({QStringLiteral("include/RTE_Components.h"),
                            rteComponentsSource(*c.pack, c.family)});
    if (c.family.key == QLatin1String("air32f103")) {
        const QString conf = QStringLiteral(
            "/* McuPack 生成：AIR32F103 分发头无条件 include 本文件，REG 模板留空壳。 */\r\n"
            "#ifndef __AIR32F10X_CONF_H\r\n"
            "#define __AIR32F10X_CONF_H\r\n"
            "#endif /* __AIR32F10X_CONF_H */\r\n");
        vendorFiles.append({QStringLiteral("include/") + c.family.splConfHeader, conf});
    }
    if (c.family.key == QLatin1String("hk32f103a")) {   // v2.191：HK32F103A 器件头无条件 include conf；REG 不拷库头，只给晶振常量空壳
        vendorFiles.append({QStringLiteral("include/") + c.family.splConfHeader, QStringLiteral(
            "/* McuPack 生成：HK32F103A 器件头无条件 include 本文件，REG 模板只留晶振常量。 */\r\n"
            "#ifndef __HK32F103XXXXA_CONF_H\r\n#define __HK32F103XXXXA_CONF_H\r\n"
            "#define HSE_VALUE ((uint32_t)8000000u)\r\n#define HSI_VALUE ((uint32_t)8000000u)\r\n"
            "#define HSE_STARTUP_TIMEOUT ((uint16_t)0xFFFFu)\r\n#endif /* __HK32F103XXXXA_CONF_H */\r\n")});
    } else if (c.family.key == QLatin1String("ch32f103") || c.family.key == QLatin1String("ch32f203")) {   // v2.192/193：CH32F103/F203 器件头无条件 include conf；REG 只留空壳
        vendorFiles.append({QStringLiteral("include/") + c.family.splConfHeader, QStringLiteral("/* McuPack 生成：CH32F10x/F20x 器件头无条件 include 本文件，REG 模板留空壳。 */\r\n#ifndef __CH32F10x_CONF_H\r\n#define __CH32F10x_CONF_H\r\n#endif /* __CH32F10x_CONF_H */\r\n")});
    }
    return true;
}

// ---------------------------------------------------------------- 分相 5.6：启动镜像与多 target 判定（M68-② / M70-④ / v2.66 定盘）
void classifyTargets(RenderCtx &c)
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

// ---------------------------------------------------------------- 分相 6a：pack 设备头条目收集（旧布局/新式布局 + v2.76 同名正身去重）
QStringList collectPackHeaderEntries(RenderCtx &c)
{
    Infra::PackArchive &pack = *c.pack;
    const Domain::DeviceDescriptor *dev = c.dev;
    const QString &headerName = c.headerName;
    QStringList headerEntries;
    for (const QString &entry : pack.filePaths()) {
        if (entry.startsWith(QLatin1String("Device/Include/"), Qt::CaseInsensitive)
            && entry.endsWith(QLatin1String(".h"), Qt::CaseInsensitive)
            && ProjectRenderer::isSafeVendorFileName(QFileInfo(entry).fileName())) {
            // v2.189：SPL 场景跳过 splConfHeader（AT32 的 at32f403_conf.h 在
            // Device/Include 批量拷贝里）——渲染版 conf 接管，防"重复的输出路径"。
            if (c.req.kind == TemplateKind::Spl
                && QFileInfo(entry).fileName().compare(c.family.splConfHeader, Qt::CaseInsensitive) == 0)
                continue;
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

// v2.79：REG 额外头目录（GD32E23x 首用）——pdsc 正身 include 了 Device/Include
// 之外的部件（gd32e23x.h → gd32e23x_libopt.h 在 Device/Template，libopt 又
// include Peripherals/inc 的外设头），按 FamilyTraits.extraHeaderDirs 的目录
// 前缀把 .h 一并补拷进 include/；已拷过的名字跳过（防同名重复路径）。
// v2.189：SPL 场景跳过与 splConfHeader 同名的头（AT32 的 at32f403_conf.h
// 恰好也在 Device/Include）——collectSplAssets 渲染版 conf 接管；REG 场景
// 不渲染 conf，仍拷 pack 原版全量 include。
// v2.189.3：从 copyPackDeviceHeaders 抽出（函数长度护栏 ≤120 行），三处头出口
// 都要过 patchVendorSource。
static void appendExtraHeaderDirHeaders(RenderCtx &c, bool splConfTaken)
{
    Infra::PackArchive &pack = *c.pack;
    const FamilyTraits &family = c.family;
    QVector<Infra::TextFile> &files = c.files;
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
            if (splConfTaken && name == family.splConfHeader)
                continue;
            const QByteArray data = pack.read(entry);
            if (data.isEmpty())
                continue;
            // v2.189.3：头过 patchVendorSource（F10x enet.h 静态声明修正，
            // 与 SPL inc 出口同源；REG/SPL 两模板都要收敛）
            files.append({QStringLiteral("include/") + name,
                          patchVendorSource(family.key, name, QString::fromUtf8(data))});
            copiedNames.insert(name);
        }
    }
}

// ---------------------------------------------------------------- 分相 6b：pack 设备头拷贝 + 重定向兜底 + 系统头合成 + 额外头目录（v2.74/v2.79）
bool copyPackDeviceHeaders(RenderCtx &c)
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
        // v2.185：CMSIS Core 头由 copyCmsisCore 统一从 CMSIS 目录出（必需 4 头
        // 校验），pack 自带的同名 core 头跳过不重复拷——APM32E1 pack 的
        // core_cm3.h 就在 Device/Include 里，不跳会"重复的输出路径"当场失败。
        if (name.compare(coreProfile->coreHeader(), Qt::CaseInsensitive) == 0)
            continue;
        // v2.189：家族声明接管 system 头（AT32 官方头的 SystemCoreClock 宏与
        // 生成代码命名冲突）——pack 原版跳过，走下方合成版。
        if (family.overridesPackSystemHeader
            && name.compare(coreProfile->systemHeaderName(), Qt::CaseInsensitive) == 0)
            continue;
        const QByteArray data = pack.read(entry);
        if (data.isEmpty()) {
            res.message = Tr::tr("设备头为空或读取失败：%1（%2）").arg(entry, pack.lastError());
            return false;
        }
        // v2.189.3：头过 patchVendorSource（F10x enet.h 静态声明修正，与 SPL inc
        // 出口同源；REG/SPL 两模板都要收敛）
        files.append({QStringLiteral("include/") + name,
                      patchVendorSource(family.key, name, QString::fromUtf8(data))});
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

    // v2.79/v2.189/v2.189.3：额外头目录补拷见 appendExtraHeaderDirHeaders
    const bool splConfTaken = c.req.kind == TemplateKind::Spl;
    if (!family.extraHeaderDirs.isEmpty())
        appendExtraHeaderDirHeaders(c, splConfTaken);
    return true;
}

// ---------------------------------------------------------------- 分相 6c：CMSIS Core 头拷贝（必需 4 头缺失即拒，按需 3 头降级警告）
bool copyCmsisCore(RenderCtx &c)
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
bool copyToolchainFile(RenderCtx &c)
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


} // namespace McuPack::App
