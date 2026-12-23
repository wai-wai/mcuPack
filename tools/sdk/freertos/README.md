# FreeRTOS Kernel（受控 SDK 资产）

## 版本与来源

- **版本**：FreeRTOS Kernel **V10.3.1**（`include/FreeRTOS.h` 内 `FreeRTOS Kernel V10.3.1`）。
- **来源**：本机 STM32CubeF1 固件包 `STM32Cube_FW_F1_V1.8.7` 内置中间件
  `Middlewares/Third_Party/FreeRTOS/Source`（ST 官方 Cube 分发，原厂整合的 FreeRTOS 官方源码）。
- **纳入日期**：2026-12-22。
- **许可证**：GPL v2 + FreeRTOS exception（见 `LICENSE/LICENSE`、`License/license.txt`）。
  该例外允许与专有代码组合分发而不强制公开专有部分；商用分发前请自行核对许可证原文。

## 纳入范围（精简，够生成器用）

| 路径 | 内容 |
|---|---|
| `include/` | FreeRTOS 全套头文件（含 `FreeRTOSConfig_template.h` 配置模板） |
| 顶层 `*.c` | 内核 7 个源文件：`croutine` / `event_groups` / `list` / `queue` / `stream_buffer` / `tasks` / `timers` |
| `portable/GCC/ARM_CM0|CM3|CM4F/` | GCC 移植层（`port.c` + `portmacro.h`），对应 Cortex-M0/M3/M4F |
| `portable/MemMang/heap_1..5.c` | 5 种堆管理实现 |
| `LICENSE/` `License/` | 许可证原文 |
| `History.txt` | 上游变更记录 |

未纳入：CMSIS_RTOS / CMSIS_RTOS_V2 适配层（本项目生成器直接产出 FreeRTOS 原生 API，不走 CMSIS-RTOS 包装）、
IAR/Keil/RVDS 其它 port（生成器多方言接线是后续切片，届时再按需纳入）。

### IAR 方言边界

本机 IAR EWARM 8.32（`iccarm`/`ilinkarm`）已由 `tests/data/iar_min` 门验证裸机
REG/LL/HAL 模板与 LVGL 8.3.11/9.5.0 真编译链接，但**未纳入 IAR FreeRTOS port**：
本目录仅有 `portable/GCC/ARM_CMx`，实测其 GNU 内联汇编在 `iccarm` 下报
`Error[Og006]`；AC6 可复用 GCC port，IAR 不可。IAR 的 FreeRTOS 移植层
（`portable/IAR/ARM_CMx`）需另取官方 V10.3.1 资产并补真编译门，不虚报。

### AC6（armclang / armlink）方言说明

本机参考样本 `参考/app_nongji/FreeRTOS/portable/RVDS/` 为 **FreeRTOS V9.0.0 / ARMCC5（RVDS）**
移植层，使用 `__forceinline` 与 ARMCC5 `__asm { ... }` 块语法，AC6 6.16 的 LLVM 前端与
armclang 无法直接编译；同时其内核版本与本目录 V10.3.1 核心源码不一致。因此本目录**不纳入**
RVDS V9 port，AC6 方言复用官方 `portable/GCC/ARM_CM0|CM3|CM4F`（armclang 兼容 GNU 内联汇编
与 CMSIS 内建函数，已由真 armclang/armlink 门实测）。IAR / AC6 专用汇编移植层仍属后续切片。

## 目录约定

- 本目录是**只读受控资产**：生成器集成时从这里拷贝源码/头到目标工程，不修改本目录内容。
- 版本升级：整目录替换 + 更新本文件版本/来源/日期，并重跑 FreeRTOS 真编译门。
- 配置：`FreeRTOSConfig.h` 由生成器按目标时钟/堆/内核动态生成，不直接拷 `include/FreeRTOSConfig_template.h`
  到工程（模板仅作字段参考）。

## 验证

最小 FreeRTOS 工程真交叉编译（CM3 + heap_4 + GCC 12.3.1）见
`.workbuddy/memory/2026-12-22.md` 与 `build.ps1` 的 FreeRTOS 真编译门。
