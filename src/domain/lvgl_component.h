// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// LVGL 集成（版本兼容层 + 组件计划纯函数）：按 LVGL 版本产出"要拷哪些源、
// 用哪个配置头策略、桩驱动代码怎么写"的计划。纯函数：只吃规格 + 输出清单，
// 不碰 IO/IDE/生成器，不实际拷贝或写文件。
//
// 设计动机（用户要求）：后期要支持 LVGL 9 及以上版本，且要"方便后续增加
// 其他版本"。LVGL 8.x 与 9.x 的 API 断裂点（实测本地 pack 坐实）：
//   - 显示驱动：8.x 用 lv_disp_drv_t + lv_disp_draw_buf_init + lv_disp_drv_register
//               + lv_disp_flush_ready(drv)；
//               9.x 用 lv_display_create + lv_display_set_buffers
//               + lv_display_set_flush_cb + lv_display_flush_ready(disp)，
//               flush_cb 第三参从 lv_color_t* 变 uint8_t* px_map。
//   - 屏幕获取：8.x lv_scr_act()，9.x lv_screen_active()（9.x 官方 lv_api_map_v8.h
//               有 #define 映射，但显示驱动结构体/调用形态无法用宏名抹平）。
//   - 目录结构：8.x src/hal/，9.x src/display/ + src/drivers/；9.x 头文件数
//               574（8.x 163）。
// 因此兼容层抽象为"API 能力档"(LvglApiLevel)：同一档内桩驱动渲染代码共用，
// 新增版本只需在版本表里加一行（版本字符串 → 能力档 + 资产目录 + 配置策略），
// 不改核心渲染逻辑（§5.4 规则 7 数据驱动）。
//
// 资产依据：tools/sdk/lvgl（8.3.11 在根目录）与 tools/sdk/lvgl/v8.4.0、
// tools/sdk/lvgl/v9.5.0（各版官方 pack 全量源码，各含 LICENSE 与 pdsc）。
// 多版同表管理、按 assetSubdir 隔离；本层不碰文件系统，资产存在性由生成器/门禁保证。

#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

namespace McuPack::Domain {

// API 能力档：决定桩驱动的显示初始化调用形态。新增大版本走新增档。
enum class LvglApiLevel {
    V8,   // 8.x：lv_disp_drv_t / draw_buf / drv_register / flush_ready(drv)
    V9    // 9.x：lv_display_create / set_buffers / set_flush_cb / flush_ready(disp)
};

// 配置头策略：决定生成器如何提供 lv_conf.h。
enum class LvglConfStrategy {
    PackCmsisWithRte,   // 用 pack 自带 lv_conf_cmsis.h，需 RTE_Components.h 桩（8.3.11 实测）
    PackCmsisNoRte      // pack 配置头用 #ifdef _RTE_ 包裹，裸机不需桩（8.4.0 实测）
};

// 版本描述（版本表的一行）。新增版本 = 加一行描述，不改渲染代码。
struct LvglVersionInfo
{
    LvglApiLevel apiLevel = LvglApiLevel::V8;
    LvglConfStrategy confStrategy = LvglConfStrategy::PackCmsisWithRte;
    QString assetSubdir;    // 相对 tools/sdk/lvgl 的版本资产子目录，空=根目录（默认 8.3.11）
    QString displayApi;     // 人类可读的显示 API 摘要（UI/诊断用）
    bool assetReady = false; // 受控资产是否已纳入（未纳入的版本不出现在可选列表）
};

// 组件规格（全部由调用方给出，本层不猜目标值）。
struct LvglComponentSpec
{
    QString version = QStringLiteral("8.3.11");  // 版本字符串，见 lvglSupportedVersions()
    quint16 horRes = 64;              // 桩显示水平分辨率（>0）
    quint16 verRes = 64;              // 桩显示垂直分辨率（>0）
    quint32 colorDepth = 16;          // 颜色深度 1/8/16/32（>0，常见 16）
    bool useDefaultTheme = true;      // 是否启用默认主题（影响 RAM 占用）
};

// 组件计划：相对资产根的路径清单 + 策略 + 桩驱动代码。
struct LvglComponentPlan
{
    bool valid = false;                 // 规格合法且版本受支持
    QString error;                      // 非法时的人话提示，合法时为空
    QString version;                    // 归一后的版本字符串
    LvglApiLevel apiLevel = LvglApiLevel::V8;
    LvglConfStrategy confStrategy = LvglConfStrategy::PackCmsisWithRte;
    QString assetSubdir;                // 资产子目录（相对 tools/sdk/lvgl）
    QStringList sourceDirs;             // 需递归编译的源目录（相对资产根）
    QStringList topLevelHeaders;        // 顶层聚合头（8.x 只有 lvgl.h；9.x 另需私有头/版本头）
    QString confHeaderName;             // 配置头文件名（如 lv_conf_cmsis.h）
    bool needsRteStub = false;          // 是否需生成空 RTE_Components.h
    QString confHeaderSource;           // 渲染出的精简 lv_conf.h 内容（数据驱动，控制 bss）
    QString portSource;                 // 渲染出的桩驱动 C 代码（含显示初始化）
};

// 受支持版本列表（仅 assetReady=true 的可用版本），供 UI 下拉/CLI 校验复用。
QStringList lvglSupportedVersions();

// 所有已知版本（含未纳入资产的预留版本），供规划/诊断；不可用版本 assetReady=false。
QStringList lvglKnownVersions();

// 版本 → 描述。未知版本返回 assetReady=false 的描述（error 由调用方据 assetReady 判断）。
LvglVersionInfo lvglVersionInfo(const QString &version);

// 字符串 ↔ API 能力档（JSON 落档 / CLI / 向导取值的单一来源）。
QString lvglApiLevelToString(LvglApiLevel level);
bool lvglApiLevelFromString(const QString &text, LvglApiLevel &out);
QString lvglConfStrategyToString(LvglConfStrategy strategy);
bool lvglConfStrategyFromString(const QString &text, LvglConfStrategy &out);

// 规格校验：版本须已知且 assetReady、分辨率/色深须 > 0。
// 返回 false 时 error 给人话提示（§9.5 不虚报）。
bool validateLvglSpec(const LvglComponentSpec &spec, QString &error);

// 制定组件计划：先校验，再按版本能力档选源目录/配置策略、渲染桩驱动代码。
// 任何非法项返回 valid=false + error，清单为空，不产出半套计划。
LvglComponentPlan planLvglComponent(const LvglComponentSpec &spec);

// 按能力档渲染桩驱动显示初始化代码（纯字符串拼接，不写文件）。
// 8.x 档产出 lv_disp_drv_t + draw_buf + drv_register；9.x 档产出
// lv_display_create + set_buffers + set_flush_cb。新增档在此加分支。
QString renderLvglPort(LvglApiLevel level, const LvglComponentSpec &spec);

// 按 API 能力档 + 配置策略渲染精简 lv_conf.h 内容（纯字符串拼接，不写文件）。
// 动机：pack 默认配置全量 widget 的 bss 超 F103 的 64K RAM，生成的工程链接失败。
// 精简配置只保留 label + 默认主题、关掉其余 widget/字体；8.x 与 9.x 的配置宏名
// 不同（9.x 用 LV_USE_BUTTON/LV_USE_IMAGE/LV_USE_WINDOWS/LV_USE_SYSMON），按档渲染。
// level 默认 V8 保持既有调用方兼容；新增版本若配置头机制不同，在此加分支。
QString renderLvglConf(LvglConfStrategy strategy, const LvglComponentSpec &spec,
                       LvglApiLevel level = LvglApiLevel::V8);

} // namespace McuPack::Domain
