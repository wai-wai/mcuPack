// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// LVGL 组件计划实现（设计见 lvgl_component.h）。
// 版本表是"新增版本只加一行"的单一来源；桩驱动渲染按 API 能力档分支。
// 纯函数：不碰 IO/IDE/生成器，不实际拷贝或写文件。

#include "lvgl_component.h"

namespace McuPack::Domain {
namespace {

// 版本能力表（单一来源）。新增版本 = 加一行，不改渲染逻辑。
// 字段顺序：版本字符串 / API 档 / 配置策略 / 资产子目录 / 显示 API 摘要 / 资产是否就绪。
struct VersionRow {
    const char *version;
    LvglApiLevel apiLevel;
    LvglConfStrategy confStrategy;
    const char *assetSubdir;
    const char *displayApi;
    bool assetReady;
};

const VersionRow kVersions[] = {
    // 当前受控资产：8.3.11（pack 全量，根目录，配置头需 RTE 桩）。
    { "8.3.11", LvglApiLevel::V8, LvglConfStrategy::PackCmsisWithRte,
      "", "disp_drv + draw_buf + flush_ready(drv)", true },
    // 8.4.0：同 V8 API 档，lv_conf_cmsis.h 改条件包含（不需 RTE 桩）；
    // 仅加本行即纳入，验证"新增版本只加一行表项"的兼容层设计。
    { "8.4.0", LvglApiLevel::V8, LvglConfStrategy::PackCmsisNoRte,
      "v8.4.0", "disp_drv + draw_buf + flush_ready(drv)", true },
    // 9.x：受控资产已纳入 tools/sdk/lvgl/v9.5.0（独立子目录，不覆盖 8.x）。
    // 9.5.0 pack 的 lv_conf_cmsis.h 用 #if defined(_RTE_) 包裹，裸机不需 RTE 桩。
    { "9.5.0", LvglApiLevel::V9, LvglConfStrategy::PackCmsisNoRte,
      "v9.5.0", "display_create + set_buffers + set_flush_cb(disp)", true },
};

const VersionRow *findRow(const QString &version)
{
    for (const VersionRow &row : kVersions) {
        if (version == QString::fromLatin1(row.version))
            return &row;
    }
    return nullptr;
}

LvglVersionInfo rowToInfo(const VersionRow &row)
{
    LvglVersionInfo info;
    info.apiLevel = row.apiLevel;
    info.confStrategy = row.confStrategy;
    info.assetSubdir = QString::fromLatin1(row.assetSubdir);
    info.displayApi = QString::fromLatin1(row.displayApi);
    info.assetReady = row.assetReady;
    return info;
}

// 8.x 显示驱动初始化（实测 8.3.11 API，与 tests/data/lvgl_min/main.c 等价）。
QString renderV8Port(const LvglComponentSpec &spec)
{
    return QStringLiteral(
        "#include \"lvgl.h\"\n"
        "\n"
        "void lvgl_port_init(void);   /* IAR --require_prototypes 要求定义前有原型 */\n"
        "\n"
        "static lv_color_t g_buf[%1 * %2];\n"
        "\n"
        "static void stub_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)\n"
        "{\n"
        "    (void)area;   /* stub: no real panel */\n"
        "    (void)color_p;\n"
        "    lv_disp_flush_ready(drv);\n"
        "}\n"
        "\n"
        "void lvgl_port_init(void)\n"
        "{\n"
        "    lv_init();\n"
        "    static lv_disp_draw_buf_t draw_buf;\n"
        "    static lv_disp_drv_t disp_drv;\n"
        "    lv_disp_draw_buf_init(&draw_buf, g_buf, NULL, %1 * %2);\n"
        "    lv_disp_drv_init(&disp_drv);\n"
        "    disp_drv.draw_buf = &draw_buf;\n"
        "    disp_drv.flush_cb = stub_flush;\n"
        "    disp_drv.hor_res = %1;\n"
        "    disp_drv.ver_res = %2;\n"
        "    lv_disp_drv_register(&disp_drv);\n"
        "}\n"
    ).arg(spec.horRes).arg(spec.verRes);
}

// 9.x 显示驱动初始化（实测 9.5.0 API：display_create + set_buffers + set_flush_cb，
// flush_cb 第三参是 uint8_t* px_map；任务调度由 lv_timer_handler 驱动）。
QString renderV9Port(const LvglComponentSpec &spec)
{
    return QStringLiteral(
        "#include \"lvgl.h\"\n"
        "\n"
        "void lvgl_port_init(void);   /* IAR --require_prototypes 要求定义前有原型 */\n"
        "\n"
        "static uint8_t g_buf[%1 * %2 * (%3 / 8)];\n"
        "\n"
        "static void stub_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)\n"
        "{\n"
        "    (void)area;   /* stub: no real panel */\n"
        "    (void)px_map;\n"
        "    lv_display_flush_ready(disp);\n"
        "}\n"
        "\n"
        "void lvgl_port_init(void)\n"
        "{\n"
        "    lv_init();\n"
        "    lv_display_t *disp = lv_display_create(%1, %2);\n"
        "    lv_display_set_buffers(disp, g_buf, NULL, sizeof(g_buf),\n"
        "                           LV_DISPLAY_RENDER_MODE_PARTIAL);\n"
        "    lv_display_set_flush_cb(disp, stub_flush);\n"
        "}\n"
    ).arg(spec.horRes).arg(spec.verRes).arg(spec.colorDepth);
}

// 8.x 与 9.x 共用的源目录（LVGL 全量 src 树，按 pack 实际目录结构）。
// 8.3.11：src/ 下全部子目录；9.5.0：src/ 下全部子目录（含 display/drivers）。
// 生成器按 sourceDirs 递归收集所有 .c（库整体性强，不按组件裁剪）。
QStringList sourceDirsFor(LvglApiLevel level)
{
    Q_UNUSED(level);
    return QStringList{ QStringLiteral("src") };
}

// 顶层聚合头：9.x 的 lvgl.h 额外 include lv_version.h，src/lvgl_private.h 又
// include ../lvgl_private.h；只拷 lvgl.h 会漏头导致生成工程编译失败。
QStringList topLevelHeadersFor(LvglApiLevel level)
{
    if (level == LvglApiLevel::V9)
        return QStringList{ QStringLiteral("lvgl.h"), QStringLiteral("lvgl_private.h"),
                            QStringLiteral("lv_version.h") };
    return QStringList{ QStringLiteral("lvgl.h") };
}

// 精简配置头：关掉 pack 默认启用的绝大多数 widget/字体/监控，只保留
// label + 指定主题。实测（8.3.11 全量 192 源 / CM3 / 64K RAM）：
// pack 默认 bss 约 75K 链接失败，本配置 bss 58.5K 链接成功。
// 数据驱动：颜色深度、默认字体来自 spec，不改死具体工程取值。
QString renderMinimalConf(const LvglComponentSpec &spec)
{
    return QStringLiteral(
        "/* McuPack 生成：LVGL 精简配置（只留 label + 默认主题，控制 bss < 64K RAM）。 */\n"
        "#ifndef MCU_LV_CONF_H\n"
        "#define MCU_LV_CONF_H\n"
        "#define LV_CONF_H   /* 告诉 lv_conf_internal.h 配置头已成功加载，消 pragma 警告 */\n"
        "#define LV_COLOR_DEPTH %1\n"
        "#define LV_COLOR_16_SWAP 0\n"
        "#define LV_USE_LOG 0\n"
        "#define LV_USE_PERF_MONITOR 0\n"
        "#define LV_USE_MEM_MONITOR 0\n"
        "#define LV_IMG_CACHE_DEF_SIZE 0\n"
        "#define LV_USE_USER_DATA 0\n"
        "#define LV_TICK_CUSTOM 0\n"
        "#define LV_FONT_MONTSERRAT_14 1\n"
        "#define LV_FONT_DEFAULT &lv_font_montserrat_14\n"
        "#define LV_USE_FONT_COMPRESSED 0\n"
        "#define LV_USE_FONT_SUBPX 0\n"
        "#define LV_USE_LABEL 1\n"
        "#define LV_USE_ARC 0\n"
        "#define LV_USE_BAR 0\n"
        "#define LV_USE_BTN 0\n"
        "#define LV_USE_BTNMATRIX 0\n"
        "#define LV_USE_CALENDAR 0\n"
        "#define LV_USE_CANVAS 0\n"
        "#define LV_USE_CHECKBOX 0\n"
        "#define LV_USE_CHART 0\n"
        "#define LV_USE_DROPDOWN 0\n"
        "#define LV_USE_IMG 0\n"
        "#define LV_USE_IMGBTN 0\n"
        "#define LV_USE_KEYBOARD 0\n"
        "#define LV_USE_LED 0\n"
        "#define LV_USE_LINE 0\n"
        "#define LV_USE_LIST 0\n"
        "#define LV_USE_MENU 0\n"
        "#define LV_USE_METER 0\n"
        "#define LV_USE_MSGBOX 0\n"
        "#define LV_USE_ROLLER 0\n"
        "#define LV_USE_SLIDER 0\n"
        "#define LV_USE_SPAN 0\n"
        "#define LV_USE_SPINBOX 0\n"
        "#define LV_USE_SPINNER 0\n"
        "#define LV_USE_SWITCH 0\n"
        "#define LV_USE_TEXTAREA 0\n"
        "#define LV_USE_TABLE 0\n"
        "#define LV_USE_TABVIEW 0\n"
        "#define LV_USE_TILEVIEW 0\n"
        "#define LV_USE_WIN 0\n"
        "#define LV_USE_THEME_DEFAULT %2\n"
        "#define LV_USE_THEME_BASIC 0\n"
        "#define LV_USE_THEME_MONO 0\n"
        "#define LV_USE_GROUP 0\n"
        "#define LV_USE_ANIMIMG 0\n"
        "#endif /* MCU_LV_CONF_H */\n"
    ).arg(spec.colorDepth)
     .arg(spec.useDefaultTheme ? QStringLiteral("1") : QStringLiteral("0"));
}

// 9.x 精简配置：9.5.0 的配置宏与 8.x 断裂（LV_USE_BUTTON/IMAGE/WINDOWS、
// LV_USE_THEME_SIMPLE、LV_USE_SYSMON），且内部默认 LV_MEM_SIZE 为 64K，会直接
// 吃满 F103 的 RAM。实测全量 464 源 + 本配置（MEM 12K + 64x64x16 帧缓冲 8K）
// 在 64K RAM 下链接成功：生成工程实测 text 292,599 / bss 21,324 / RAM 21,420 B。
QString renderMinimalConfV9(const LvglComponentSpec &spec)
{
    return QStringLiteral(
        "/* McuPack 生成：LVGL 9.x 精简配置（只留 label + 默认主题，控制 bss < 64K RAM）。 */\n"
        "#ifndef MCU_LV_CONF_H\n"
        "#define MCU_LV_CONF_H\n"
        "#define LV_CONF_H   /* 告诉 lv_conf_internal.h 配置头已成功加载，消 pragma 警告 */\n"
        "#define LV_COLOR_DEPTH %1\n"
        "#define LV_COLOR_16_SWAP 0\n"
        "#define LV_USE_LOG 0\n"
        "#define LV_USE_SYSMON 0\n"
        "#define LV_USE_PERF_MONITOR 0\n"
        "#define LV_USE_MEM_MONITOR 0\n"
        "#define LV_MEM_SIZE (12 * 1024U)\n"
        "#define LV_TICK_CUSTOM 0\n"
        "#define LV_FONT_MONTSERRAT_14 1\n"
        "#define LV_FONT_DEFAULT &lv_font_montserrat_14\n"
        "#define LV_USE_FONT_COMPRESSED 0\n"
        "#define LV_USE_LABEL 1\n"
        "#define LV_USE_ANIMIMG 0\n"
        "#define LV_USE_ARC 0\n"
        "#define LV_USE_ARCLABEL 0\n"
        "#define LV_USE_BAR 0\n"
        "#define LV_USE_BARCODE 0\n"
        "#define LV_USE_BUTTON 0\n"
        "#define LV_USE_BUTTONMATRIX 0\n"
        "#define LV_USE_CALENDAR 0\n"
        "#define LV_USE_CANVAS 0\n"
        "#define LV_USE_CHART 0\n"
        "#define LV_USE_CHECKBOX 0\n"
        "#define LV_USE_DROPDOWN 0\n"
        "#define LV_USE_IMAGE 0\n"
        "#define LV_USE_IMAGEBUTTON 0\n"
        "#define LV_USE_KEYBOARD 0\n"
        "#define LV_USE_LED 0\n"
        "#define LV_USE_LINE 0\n"
        "#define LV_USE_LIST 0\n"
        "#define LV_USE_MENU 0\n"
        "#define LV_USE_METER 0\n"
        "#define LV_USE_MSGBOX 0\n"
        "#define LV_USE_ROLLER 0\n"
        "#define LV_USE_SCALE 0\n"
        "#define LV_USE_SLIDER 0\n"
        "#define LV_USE_SPAN 0\n"
        "#define LV_USE_SPINBOX 0\n"
        "#define LV_USE_SPINNER 0\n"
        "#define LV_USE_SWITCH 0\n"
        "#define LV_USE_TABLE 0\n"
        "#define LV_USE_TABVIEW 0\n"
        "#define LV_USE_TILEVIEW 0\n"
        "#define LV_USE_WIN 0\n"
        "#define LV_USE_WINDOWS 0\n"
        "#define LV_USE_TEXTAREA 0\n"
        "#define LV_USE_THEME_DEFAULT %2\n"
        "#define LV_USE_THEME_SIMPLE 0\n"
        "#define LV_USE_THEME_MONO 0\n"
        "#define LV_USE_GROUP 0\n"
        "#endif /* MCU_LV_CONF_H */\n"
    ).arg(spec.colorDepth)
     .arg(spec.useDefaultTheme ? QStringLiteral("1") : QStringLiteral("0"));
}

} // namespace

QStringList lvglSupportedVersions()
{
    QStringList out;
    for (const VersionRow &row : kVersions) {
        if (row.assetReady)
            out << QString::fromLatin1(row.version);
    }
    return out;
}

QStringList lvglKnownVersions()
{
    QStringList out;
    for (const VersionRow &row : kVersions)
        out << QString::fromLatin1(row.version);
    return out;
}

LvglVersionInfo lvglVersionInfo(const QString &version)
{
    const VersionRow *row = findRow(version);
    if (!row)
        return LvglVersionInfo();   // 未知：assetReady=false，全默认
    return rowToInfo(*row);
}

QString lvglApiLevelToString(LvglApiLevel level)
{
    switch (level) {
    case LvglApiLevel::V8:
        return QStringLiteral("V8");
    case LvglApiLevel::V9:
        return QStringLiteral("V9");
    }
    return QString();
}

bool lvglApiLevelFromString(const QString &text, LvglApiLevel &out)
{
    if (text == QStringLiteral("V8")) { out = LvglApiLevel::V8; return true; }
    if (text == QStringLiteral("V9")) { out = LvglApiLevel::V9; return true; }
    return false;
}

QString lvglConfStrategyToString(LvglConfStrategy strategy)
{
    switch (strategy) {
    case LvglConfStrategy::PackCmsisWithRte:
        return QStringLiteral("PackCmsisWithRte");
    case LvglConfStrategy::PackCmsisNoRte:
        return QStringLiteral("PackCmsisNoRte");
    }
    return QString();
}

bool lvglConfStrategyFromString(const QString &text, LvglConfStrategy &out)
{
    if (text == QStringLiteral("PackCmsisWithRte")) { out = LvglConfStrategy::PackCmsisWithRte; return true; }
    if (text == QStringLiteral("PackCmsisNoRte")) { out = LvglConfStrategy::PackCmsisNoRte; return true; }
    return false;
}

bool validateLvglSpec(const LvglComponentSpec &spec, QString &error)
{
    const VersionRow *row = findRow(spec.version);
    if (!row) {
        error = QStringLiteral("未知 LVGL 版本：%1（支持：%2）")
                    .arg(spec.version, lvglKnownVersions().join(QStringLiteral(", ")));
        return false;
    }
    if (!row->assetReady) {
        error = QStringLiteral("LVGL 版本 %1 的受控资产尚未纳入，暂不可选").arg(spec.version);
        return false;
    }
    if (spec.horRes == 0 || spec.verRes == 0) {
        error = QStringLiteral("显示分辨率须大于 0");
        return false;
    }
    if (spec.colorDepth != 1 && spec.colorDepth != 8 && spec.colorDepth != 16 && spec.colorDepth != 32) {
        error = QStringLiteral("颜色深度须为 1/8/16/32 之一");
        return false;
    }
    return true;
}

LvglComponentPlan planLvglComponent(const LvglComponentSpec &spec)
{
    LvglComponentPlan plan;
    QString error;
    if (!validateLvglSpec(spec, error)) {
        plan.error = error;
        return plan;   // valid=false，清单为空，不产出半套计划
    }

    const VersionRow *row = findRow(spec.version);
    plan.valid = true;
    plan.version = QString::fromLatin1(row->version);
    plan.apiLevel = row->apiLevel;
    plan.confStrategy = row->confStrategy;
    plan.assetSubdir = QString::fromLatin1(row->assetSubdir);
    plan.sourceDirs = sourceDirsFor(row->apiLevel);
    plan.topLevelHeaders = topLevelHeadersFor(row->apiLevel);
    // 精简配置写成 lv_conf.h 放 include 路径，靠 __has_include 找到（不走 pack 的
    // lv_conf_cmsis.h），故无需 RTE 桩。confStrategy 保留供后续版本按需切换。
    plan.confHeaderName = QStringLiteral("lv_conf.h");
    plan.needsRteStub = false;
    plan.confHeaderSource = renderLvglConf(row->confStrategy, spec, row->apiLevel);
    plan.portSource = renderLvglPort(row->apiLevel, spec);
    return plan;
}

QString renderLvglPort(LvglApiLevel level, const LvglComponentSpec &spec)
{
    switch (level) {
    case LvglApiLevel::V8:
        return renderV8Port(spec);
    case LvglApiLevel::V9:
        return renderV9Port(spec);
    }
    return QString();
}

QString renderLvglConf(LvglConfStrategy strategy, const LvglComponentSpec &spec,
                       LvglApiLevel level)
{
    switch (strategy) {
    case LvglConfStrategy::PackCmsisWithRte:
    case LvglConfStrategy::PackCmsisNoRte:
        // 两种 pack 配置策略都用精简配置覆盖（pack 默认 bss 超真实芯片 RAM）。
        // 具体宏名按 API 能力档分支：8.x 与 9.x 配置头不兼容。
        if (level == LvglApiLevel::V9)
            return renderMinimalConfV9(spec);
        return renderMinimalConf(spec);
    }
    return QString();
}

} // namespace McuPack::Domain
