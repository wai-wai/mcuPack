# LVGL 受控资产（只读）

本目录是 LVGL (Light and Versatile Graphics Library) 官方源码的受控副本，
供 McuPack 插件在生成工程时拷贝使用。**只读，不在此目录做题外修改。**

## 版本与溯源

- 版本：**LVGL v8.3.11**（2023-12-05 发布）
- 来源：官方 CMSIS-Pack `LVGL.lvgl.8.3.11.pack`
  （仓库内原件：`tools/LVGL.lvgl.8.3.11.pack`；上游 URL 见下方 pdsc）
- 上游：`https://github.com/lvgl/lvgl`，tag `v8.3.11`
- pack 发布 URL：`https://github.com/lvgl/lvgl/raw/v8.3.11/env_support/cmsis-pack/LVGL.lvgl.8.3.11.pack`
- 原始 pdsc 随包保留在 `LVGL.lvgl.pdsc`（含 `<component>` 组件定义与完整文件清单，供溯源核对）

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

## 为什么选 8.3.11

- 用户指定；与 8.4.0 / 9.5.0 同在仓库 `tools/` 备查。
- 已实测：GCC 12.3.1 / Cortex-M3 下 192 个源全编译通过、链接成 ELF（约 216 KB），
  离线闭环可行（见 `tests/data/lvgl_min` 真编译门）。

## 与 FreeRTOS 受控资产的差异

- LVGL 库整体性强：`extra/themes/default` 会引用全部 widget class，
  故本副本按 pack 全量纳入（`src/` 全目录），不像 FreeRTOS 那样按 Essential 子集裁剪。
- 配置头：8.3.11 的 `lv_conf_cmsis.h` 无条件 include `RTE_Components.h`，
  已随副本提供空桩；组件计划层另有数据驱动的精简配置头生成（见 `domain/lvgl_component`）。

## 只读约定

生成器拷贝本目录内容到目标工程，不回写本目录。真机显示驱动（flush_cb / tick）
属硬件相关，由目标工程提供，本副本不含任何板级驱动。
