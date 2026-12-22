# LVGL v8.4.0 受控资产（只读）

本目录是 LVGL v8.4.0 官方 CMSIS-Pack 的源码受控副本，供 McuPack 为
**V8 API 能力档**生成工程时拷贝。目录结构与 8.3.11 根目录副本、9.5.0 子目录
刻意隔离：版本表用 `assetSubdir = v8.4.0` 指向这里，升级 8.x 小版本不改
生成器主流程。

## 溯源

- 来源：仓库内 `tools/LVGL.lvgl.8.4.0.pack`（官方 CMSIS-Pack）
- 上游：`https://github.com/lvgl/lvgl`，tag `v8.4.0`
- 许可证：**MIT**（原文 `LICENCE.txt`；仅镜像官方未修改源码；官方 README 见 `README_upstream.md`）
- 组件清单与打包信息：`LVGL.lvgl.pdsc`

## 目录内容

| 路径 | 说明 |
|---|---|
| `src/` | 官方全量源码：192 个 `.c` + 163 个 `.h`（与 8.3.11 目录布局一致：core/draw/extra/font/hal/misc/widgets） |
| `lvgl.h` | 顶层聚合头 |
| `lv_conf_cmsis.h` | pack 自带配置模板（用 `#ifdef _RTE_` 包裹 `RTE_Components.h`，裸机不需 RTE 桩；本链路实际使用生成的精简 `lv_conf.h`） |
| `LVGL.lvgl.pdsc` / `LICENCE.txt` | 溯源与许可证 |

## 与 8.3.11 的差异（兼容层为什么只需加一行表项）

- 显示驱动 API 与配置宏在 8.3.11 → 8.4.0 之间保持兼容（同属 `LvglApiLevel::V8`）。
- `lv_conf_cmsis.h` 的 `RTE_Components.h` 改为条件包含，对应
  `LvglConfStrategy::PackCmsisNoRte`；8.3.11 为 `PackCmsisWithRte`。
- 因此版本表只新增一行：版本字符串 → `V8` + `PackCmsisNoRte` + `v8.4.0`，
  桩驱动与配置渲染逻辑不动，实测全链路真编译通过。

## 只读约定

生成器只拷贝本目录内容到目标工程，不回写。真机显示驱动（flush_cb/tick）
属板级代码，本副本不含。
