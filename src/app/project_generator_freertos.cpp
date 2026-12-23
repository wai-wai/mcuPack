// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// FreeRTOS 集成（阶段三）：受控资产收集分相。从 project_generator_assets.cpp 拆出，
// 守 800 行文件护栏（assets.cpp 已近上限）。默认关闭零回归；启用时把 tools/sdk/freertos
// 的官方内核源码 + 板级 FreeRTOSConfig.h 拷进生成工程，登记 extraSources/include。

#include "project_generator_internal.h"

#include "project_generator.h"
#include "mcupacktr.h"
#include "project_renderer.h"
#include "vendor_text_codec.h"

#include <QDir>
#include <QFile>

namespace McuPack::App {
namespace {

// 拷一个 FreeRTOS 资产文件到工程 src/freertos/<rel>，登记 extraSources。
bool copyFrtAsset(RenderCtx &c, const QString &srcRoot, const QString &rel, bool asSource)
{
    const QString abs = ProjectRenderer::toSlash(srcRoot + QLatin1Char('/') + rel);
    QFile in(abs);
    if (!in.open(QIODevice::ReadOnly)) {
        c.res.message = Tr::tr("读 FreeRTOS 资产失败：%1").arg(abs);
        return false;
    }
    const QString dstRel = QStringLiteral("src/freertos/") + rel;
    c.vendorFiles.append({dstRel, Domain::decodeVendorText(in.readAll())});
    if (asSource)
        c.extraSources << dstRel;
    return true;
}

} // namespace

bool collectFreeRtosAssets(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    if (!req.freertosEnabled)
        return true;   // 默认关闭：老工程/调用方零回归

    // 规格校验走组件计划纯函数（单一来源），非法直接给人话，不静默降级；
    // 按目标方言选 port（IAR 走 portable/IAR/ARM_CMx + portasm.s，AC6 复用 GCC port）。
    // HAL 模板的 main.c 自带 SysTick_Handler，与 FreeRTOS port 重映射后的同名向量
    // 冲突；仅 HAL 组合时开启 tick hook 桥接，HAL_IncTick 移入强 vApplicationTickHook。
    Domain::FreeRtosComponentSpec frtSpec = req.freertosSpec;
    if (req.kind == TemplateKind::Hal)
        frtSpec.halTickBridge = true;
    const Domain::FreeRtosComponentPlan plan = Domain::planFreeRtosComponent(frtSpec, c.dialect);
    if (!plan.valid) {
        c.res.message = Tr::tr("FreeRTOS 配置非法：%1").arg(plan.error);
        return false;
    }
    if (req.freertosDir.isEmpty()) {
        c.res.message = Tr::tr("FreeRTOS 已启用但未指定资产根（freertosDir）");
        return false;
    }

    // 核心源 + port.c + heap_N.c 全部进 extraSources。
    for (const QString &src : plan.coreSources) {
        if (!copyFrtAsset(c, req.freertosDir, src, true))
            return false;
    }
    for (const QString &src : plan.portSources) {
        if (!copyFrtAsset(c, req.freertosDir, plan.portDir + QLatin1Char('/') + src, true))
            return false;
    }
    if (!copyFrtAsset(c, req.freertosDir, plan.heapSource, true))
        return false;

    // port 目录的头文件（portmacro.h）：核心源经 portable.h include 它，
    // 核心源不在 port 目录，必须把 portmacro.h 落进工程供 include 找到。
    const QString portIncRoot = ProjectRenderer::toSlash(req.freertosDir + QLatin1Char('/') + plan.portDir);
    const QStringList portHeaders = QDir(portIncRoot).entryList({QStringLiteral("*.h")}, QDir::Files, QDir::Name);
    for (const QString &h : portHeaders) {
        if (!copyFrtAsset(c, req.freertosDir, plan.portDir + QLatin1Char('/') + h, false))
            return false;
    }

    // 头文件：资产 include 全目录（多拷 template 无害）。
    const QString incRoot = ProjectRenderer::toSlash(req.freertosDir + QStringLiteral("/include"));
    const QStringList headers = QDir(incRoot).entryList({QStringLiteral("*.h")}, QDir::Files, QDir::Name);
    for (const QString &h : headers) {
        if (!copyFrtAsset(c, req.freertosDir, QStringLiteral("include/") + h, false))
            return false;
    }
    // portmacro.h 随 port.c 同目录落盘，编译器 include port.c 时相对找到。

    // 板级配置头（数据驱动生成，覆盖 include 目录）。
    c.vendorFiles.append({QStringLiteral("src/freertos/include/FreeRTOSConfig.h"),
                          Domain::renderFreeRtosConfig(plan)});

    // 静态分配开启时的弱默认钩子：AC6/armlink 与 IAR/ilinkarm 全量链接需要，用户可自定义覆盖。
    const QString hooks = Domain::renderFreeRtosApplicationHooks(plan, c.dialect);
    if (!hooks.isEmpty()) {
        c.vendorFiles.append({QStringLiteral("src/freertos/application_hooks.c"), hooks});
        c.extraSources << QStringLiteral("src/freertos/application_hooks.c");
    }

    // include 目录进 SYSTEM PRIVATE（厂商头推演警告不淹没用户代码）。
    c.vendorIncludeDirs << QStringLiteral("src/freertos/include");
    c.vendorIncludeDirs << (QStringLiteral("src/freertos/") + plan.portDir);
    return true;
}

} // namespace McuPack::App
