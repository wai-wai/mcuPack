// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// LVGL 集成（全链路）：受控资产收集 + lvgl 段落档构造。独立 TU 守
// project_generator_plan.cpp 的 800 行护栏（plan 已近上限）。默认关闭零回归；
// 启用时把 tools/sdk/lvgl 的全量源码 + 精简 lv_conf.h + 桩驱动拷进生成工程，
// 登记 extraSources/includeDirs，并在 mcu_project.json 落 lvgl 段。

#include "project_generator_internal.h"

#include "project_generator.h"
#include "mcupacktr.h"
#include "project_renderer.h"
#include "vendor_text_codec.h"

#include <QDir>
#include <QFile>
#include <functional>

namespace McuPack::App {
namespace {

// 拷一个 LVGL 资产到工程 src/lvgl/<rel>，登记 extraSources（源文件）/头只登记文件。
bool copyLvglAsset(RenderCtx &c, const QString &srcRoot, const QString &rel, bool asSource)
{
    const QString abs = ProjectRenderer::toSlash(srcRoot + QLatin1Char('/') + rel);
    QFile in(abs);
    if (!in.open(QIODevice::ReadOnly)) {
        c.res.message = Tr::tr("读 LVGL 资产失败：%1").arg(abs);
        return false;
    }
    const QString dstRel = QStringLiteral("src/lvgl/") + rel;
    c.vendorFiles.append({dstRel, Domain::decodeVendorText(in.readAll())});
    if (asSource)
        c.extraSources << dstRel;
    return true;
}

// 递归收集 src 目录下所有 .c（LVGL 库整体性强，不按组件裁剪）。
QStringList collectCSources(const QString &root, const QString &relDir, RenderCtx &c)
{
    const QString abs = ProjectRenderer::toSlash(root + QLatin1Char('/') + relDir);
    const QDir dir(abs);
    if (!dir.exists()) {
        c.res.message = Tr::tr("LVGL 源目录不存在：%1").arg(abs);
        return {};
    }
    QStringList out;
    const auto entries = dir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : entries) {
        const QString rel = relDir + QLatin1Char('/') + fi.fileName();
        if (fi.isDir())
            out << collectCSources(root, rel, c);
        else if (fi.fileName().endsWith(QStringLiteral(".c")))
            out << rel;
    }
    return out;
}

} // namespace

QJsonObject buildLvglJson(const GenerationRequest &req)
{
    const Domain::LvglComponentSpec &s = req.lvglSpec;
    QJsonObject lv;
    lv[QStringLiteral("enabled")] = true;
    lv[QStringLiteral("version")] = s.version;
    lv[QStringLiteral("horRes")] = static_cast<double>(s.horRes);
    lv[QStringLiteral("verRes")] = static_cast<double>(s.verRes);
    lv[QStringLiteral("colorDepth")] = static_cast<double>(s.colorDepth);
    lv[QStringLiteral("useDefaultTheme")] = s.useDefaultTheme;
    return lv;
}

bool collectLvglAssets(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    if (!req.lvglEnabled)
        return true;   // 默认关闭：老工程/调用方零回归

    const Domain::LvglComponentPlan plan = Domain::planLvglComponent(req.lvglSpec);
    if (!plan.valid) {
        c.res.message = Tr::tr("LVGL 配置非法：%1").arg(plan.error);
        return false;
    }
    if (req.lvglDir.isEmpty()) {
        c.res.message = Tr::tr("LVGL 已启用但未指定资产根（lvglDir）");
        return false;
    }

    // 帧缓冲 RAM 预估（2026-12-24 AC6/IAR 分区探测实锤：320x240x16 全帧缓冲
    // ≈150KB 超 F103ZE 64K RAM，链接期才报 L6406E/section 溢出这类晦涩错误——
    // 生成期直接给出可读原因与出路；告警不拦生成，保留超界实验的自由）。
    // 字节数与 lvgl_port.c 的 g_buf 定义同源：V8 按 lv_color_t 取整字节，
    // V9 按生成代码 g_buf[hor*ver*(depth/8)] 精确计。
    const Domain::LvglComponentSpec &s = req.lvglSpec;
    if (const Domain::MemoryRegion *ram = c.dev ? c.dev->dataMemory() : nullptr) {
        const quint64 bytesPerPixel = plan.apiLevel == Domain::LvglApiLevel::V9
                                          ? quint64(s.colorDepth / 8)
                                          : quint64((s.colorDepth + 7) / 8);
        const quint64 fbBytes = quint64(s.horRes) * quint64(s.verRes) * bytesPerPixel;
        if (fbBytes > ram->size) {
            c.res.warnings << Tr::tr("LVGL 帧缓冲 %1×%2×%3bpp 约 %4 字节，超过器件 %5 的 RAM 0x%6，链接必然溢出；请缩小分辨率/色深，或改用更大 RAM 器件/RAM 覆写腾空间")
                                  .arg(s.horRes)
                                  .arg(s.verRes)
                                  .arg(s.colorDepth)
                                  .arg(fbBytes)
                                  .arg(c.dev->name)
                                  .arg(ram->size, 8, 16, QLatin1Char('0'));
        }
    }

    // 资产根：版本子目录（预留 9.x 用 v9.5.0/），当前 8.3.11 在根目录。
    const QString assetRoot = plan.assetSubdir.isEmpty()
                                  ? req.lvglDir
                                  : req.lvglDir + QLatin1Char('/') + plan.assetSubdir;

    // 全量 .c 源（含 src 各子目录），全部进 extraSources。
    for (const QString &dir : plan.sourceDirs) {
        const QStringList sources = collectCSources(assetRoot, dir, c);
        if (!c.res.message.isEmpty())
            return false;
        for (const QString &src : sources) {
            if (!copyLvglAsset(c, assetRoot, src, true))
                return false;
        }
    }

    // 全量 .h 头（src 树下），只拷文件不登记源（include 目录进 vendorIncludeDirs）。
    const QString srcRoot = ProjectRenderer::toSlash(assetRoot + QStringLiteral("/src"));
    std::function<bool(const QString &)> visitHeaders = [&](const QString &dir) {
        const QDir d(dir);
        const auto entries = d.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &fi : entries) {
            if (fi.isDir()) {
                visitHeaders(fi.absoluteFilePath());
            } else if (fi.fileName().endsWith(QStringLiteral(".h"))) {
                const QString rel = QStringLiteral("src/")
                                    + QDir(srcRoot).relativeFilePath(fi.absoluteFilePath());
                if (!copyLvglAsset(c, assetRoot, rel, false))
                    return false;
            }
        }
        return true;
    };
    if (!visitHeaders(srcRoot))
        return false;

    // 顶层聚合头：8.x 只有 lvgl.h；9.x 还要 lvgl_private.h / lv_version.h
    // （lvgl.h 会 include 它们）。清单来自兼容层的版本表，不在这里写死版本。
    for (const QString &header : plan.topLevelHeaders) {
        if (!copyLvglAsset(c, assetRoot, header, false))
            return false;
    }

    // 精简配置头（数据驱动渲染）：放 src/lvgl/lv_conf.h，显式定义
    // LV_CONF_INCLUDE_SIMPLE 让 lv_conf_internal.h 走 include 目录查找，
    // 不依赖 __has_include（iccarm 8.32 无此内建，实测 LVGL 门会找不到配置头）。
    // 不走 pack 的 lv_conf_cmsis.h，避免 RTE 桩与全量 widget 超 RAM。
    if (!c.defines.contains(QLatin1String("LV_CONF_INCLUDE_SIMPLE")))
        c.defines << QStringLiteral("LV_CONF_INCLUDE_SIMPLE");
    c.vendorFiles.append({QStringLiteral("src/lvgl/") + plan.confHeaderName,
                          plan.confHeaderSource});

    // 桩驱动显示初始化（按 API 能力档渲染），独立 C 文件，含 lvgl_port_init()。
    c.vendorFiles.append({QStringLiteral("src/lvgl/lvgl_port.c"), plan.portSource});
    c.extraSources << QStringLiteral("src/lvgl/lvgl_port.c");

    // include 目录进 SYSTEM PRIVATE（LVGL 头推演警告不淹没用户代码）。
    c.vendorIncludeDirs << QStringLiteral("src/lvgl");
    return true;
}

} // namespace McuPack::App
