# LVGL v9.5.0 受控资产（只读）

本目录是 LVGL v9.5.0 官方 CMSIS-Pack 的源码受控副本，供 McuPack 为
**V9 API 能力档**生成工程时拷贝。目录结构与 8.x 根目录副本刻意隔离：
版本表用 `assetSubdir = v9.5.0` 指向这里，8.3.11 仍留在根目录，互不覆盖。

## 溯源

- 来源：仓库内 `tools/LVGL.lvgl.9.5.0.pack`（官方 CMSIS-Pack）
- 上游：`https://github.com/lvgl/lvgl`，tag `v9.5.0`
- 许可证：**MIT**（原文 `LICENCE.txt`；仅镜像官方未修改源码）
- 组件清单与打包信息：`LVGL.lvgl.pdsc`

## 目录内容

| 路径 | 说明 |
|---|---|
| `src/` | 官方全量源码：464 个 `.c` + 574 个 `.h`（含 display/drivers/layouts/themes/libs 等 9.x 新目录） |
| `lvgl.h` | 顶层聚合头 |
| `lvgl_private.h` | 9.x 顶层私有聚合头（`src/lvgl_private.h` 会 `../lvgl_private.h` 引用） |
| `lv_version.h` | 9.x 顶层版本宏（聚合头 `#include "lv_version.h"`） |
| `lv_conf_cmsis.h` | pack 自带配置模板（本链路用生成的精简 `lv_conf.h`，不依赖它） |
| `LVGL.lvgl.pdsc` / `LICENCE.txt` | 溯源与许可证 |

## 与 8.3.11 的差异（兼容层为什么分档）

9.x 显示驱动 API 从 `lv_disp_drv_t` 改为 `lv_display_create` /
`lv_display_set_buffers` / `lv_display_set_flush_cb`，flush 第三参由
`lv_color_t*` 改为 `uint8_t* px_map`；配置宏也改名（`LV_USE_BUTTON`、
`LV_USE_IMAGE`、`LV_USE_WINDOWS`、`LV_USE_THEME_SIMPLE`、`LV_USE_SYSMON`）。
这些差异由 `domain/lvgl_component` 的 API 能力档 + 版本表吸收，
新增版本只加一行表项，不改生成器逻辑。

## 只读约定

生成器只拷贝本目录内容到目标工程，不回写。真机显示驱动（flush_cb/tick）
属板级代码，本副本不含。
