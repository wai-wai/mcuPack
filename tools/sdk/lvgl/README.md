# LVGL 受控资产（只读）

本目录是 LVGL (Light and Versatile Graphics Library) 官方源码的受控副本，
供 McuPack 插件在生成工程时拷贝使用。**只读，不在此目录做题外修改。**

## 版本与溯源

- 版本：**LVGL v8.3.11**（根目录，2023-12-05 发布）、**LVGL v8.4.0**（`v8.4.0/`
  子目录）与 **LVGL v9.5.0**（`v9.5.0/` 子目录）。三版各自保留官方 LICENSE 与
  pdsc，按版本表 `assetSubdir` 隔离。
- 来源：官方 CMSIS-Pack `LVGL.lvgl.8.3.11.pack` / `LVGL.lvgl.8.4.0.pack` /
  `LVGL.lvgl.9.5.0.pack`（仓库内原件：`tools/LVGL.lvgl.*.pack`；上游 URL 见下方 pdsc）
- 上游：`https://github.com/lvgl/lvgl`，tag `v8.3.11` / `v8.4.0` / `v9.5.0`
- pack 发布 URL：`https://github.com/lvgl/lvgl/raw/<tag>/env_support/cmsis-pack/LVGL.lvgl.<tag>.pack`
- 原始 pdsc 随包保留在各自目录的 `LVGL.lvgl.pdsc`（含 `<component>` 组件定义与完整文件清单，供溯源核对）

## 许可证

- **MIT License**（LVGL 官方许可证）。原文见 `LICENCE.txt`。
- 本目录仅镜像官方未修改源码，未引入第三方库（pack 内 extra/libs 下的第三方库未纳入本受控副本）。

## 目录内容

| 路径 | 说明 |
|---|---|
| `src/` | LVGL 核心源码（192 个 `.c` + 163 个 `.h`，含 core/draw/font/hal/misc/widgets/extra） |
| `lvgl.h` | 顶层聚合头（用户代码 `#include "lvgl.h"` 的入口） |
| `lv_conf_cmsis.h` | pack 自带配置模板（CMSIS-Pack 场景，依赖 `RTE_Components.h`） |
| `RTE_Components.h` | 空桩头：裸机 GCC 无 RTE 时满足 `lv_conf_cmsis.h` 的 include；无实际定义 |
| `LVGL.lvgl.pdsc` | 官方组件描述文件（溯源 + `<component>` 清单） |
| `LICENCE.txt` | 官方 MIT 许可证原文 |

## 8.4.0 子目录

`v8.4.0/` 是 8.4.0 官方 pack 的全量源码（192 个 `.c` + 163 个 `.h`），与
8.3.11 同属 `V8` API 能力档，仅 `lv_conf_cmsis.h` 改为 `#ifdef _RTE_` 条件包含
（`PackCmsisNoRte`）。版本表只加一行表项即纳入，详见该目录 `README.md`。

## 9.5.0 子目录

`v9.5.0/` 是 9.5.0 官方 pack 的全量源码（464 个 `.c` + 574 个 `.h`），
顶层额外带 `lvgl_private.h`（`src/lvgl_private.h` 会引用）与 `lv_version.h`
（聚合头会引用）。详见该目录自带的 `README.md`。9.x 的显示驱动 API 与配置宏
与 8.x 断裂，由 `domain/lvgl_component` 的 API 能力档 + 版本表吸收。

## 为什么选 8.3.11 作为默认

- 用户指定；8.3.11 保留根目录作为默认，9.5.0 通过版本/档位显式选择。
- 已实测：GCC 12.3.1 / Cortex-M3 下 192 个源全编译通过、链接成 ELF（约 216 KB），
  离线闭环可行（见 `tests/data/lvgl_min` 真编译门）。

## IAR EWARM 方言实测（iccarm 8.32）

`iccarm` 8.32 不提供 `__has_include`，且 `--require_prototypes` 要求函数定义前有原型。
生成器因此显式注入 `LV_CONF_INCLUDE_SIMPLE`（让 `lv_conf_internal.h` 从 include 目录
直接找精简 `lv_conf.h`），并在桩驱动 `lvgl_port.c` 顶部补 `void lvgl_port_init(void);`
原型；8.3.11 / 8.4.0（V8 档）与 9.5.0（V9 档）的单组件与 FreeRTOS CM3/Heap4 组合
共六门均已在真 `iccarm`/`ilinkarm` 下编译链接通过（见 `build.ps1` 的 IAR LVGL 门，
64K RAM 适配）。8.4.0 的 `lv_conf_cmsis.h` 为 `#ifdef _RTE_` 条件包含
（`PackCmsisNoRte`），跨方言零额外桩改动。

## ARM Compiler 6 方言实测（armclang 6.16 / armlink）

`--profile ac6` 生成时 CLI 自动把 `MCU_AC6_DIR` 注入 preset（未显式传 `--gcc` 时按
方言取 `MCU_AC6_DIR` 环境变量或默认 AC6 根，不再误填 GCC 根），工程开箱即用无需
外部 `-D`。8.3.11 / 8.4.0（V8 档）与 9.5.0（V9 档）的单组件与 FreeRTOS CM3/Heap4
组合共六门均在真 `armclang`/`armlink` + scatter(`.sct`) 下编译链接通过（64K RAM 适配，
见 `build.ps1` 的 AC6 LVGL 门）。

## 与 FreeRTOS 受控资产的差异

- LVGL 库整体性强：`extra/themes/default` 会引用全部 widget class，
  故本副本按 pack 全量纳入（`src/` 全目录），不像 FreeRTOS 那样按 Essential 子集裁剪。
- 配置头：8.3.11 的 `lv_conf_cmsis.h` 无条件 include `RTE_Components.h`，
  已随副本提供空桩；组件计划层另有数据驱动的精简配置头生成（见 `domain/lvgl_component`）。

## 只读约定

生成器拷贝本目录内容到目标工程，不回写本目录。真机显示驱动（flush_cb / tick）
属硬件相关，由目标工程提供，本副本不含任何板级驱动。
