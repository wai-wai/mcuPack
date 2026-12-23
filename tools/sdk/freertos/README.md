# FreeRTOS Kernel（受控 SDK 资产）

## 版本与来源

- **版本**：FreeRTOS Kernel **V10.3.1**（`include/FreeRTOS.h` 内 `FreeRTOS Kernel V10.3.1`）。
- **来源**：核心与 GCC port 来自本机 STM32CubeF1 固件包 `STM32Cube_FW_F1_V1.8.7` 内置中间件
  `Middlewares/Third_Party/FreeRTOS/Source`（ST 官方 Cube 分发，原厂整合的 FreeRTOS 官方源码）；
  IAR port 来自 FreeRTOS 官方 `FreeRTOS-Kernel` tag `V10.3.1-kernel-only`
  （commit `88e32327e975ddde97c390bc5b6c1f8e7d9d239e`，`portable/IAR/ARM_CM0|CM3|CM4F`，
  与核心同为 V10.3.1，MIT 许可证与 `License/LICENSE` 一致）。
- **纳入日期**：2026-12-22（核心/GCC port）；2026-12-23（IAR port）。
- **许可证**：GPL v2 + FreeRTOS exception（见 `LICENSE/LICENSE`、`License/license.txt`）。
  该例外允许与专有代码组合分发而不强制公开专有部分；商用分发前请自行核对许可证原文。

## 纳入范围（精简，够生成器用）

| 路径 | 内容 |
|---|---|
| `include/` | FreeRTOS 全套头文件（含 `FreeRTOSConfig_template.h` 配置模板） |
| 顶层 `*.c` | 内核 7 个源文件：`croutine` / `event_groups` / `list` / `queue` / `stream_buffer` / `tasks` / `timers` |
| `portable/GCC/ARM_CM0|CM3|CM4F/` | GCC 移植层（`port.c` + `portmacro.h`），对应 Cortex-M0/M3/M4F；AC6 方言复用本层 |
| `portable/IAR/ARM_CM0|CM3|CM4F/` | IAR EWARM 官方移植层（`port.c` + `portasm.s` + `portmacro.h`），对应 Cortex-M0/M3/M4F |
| `portable/MemMang/heap_1..5.c` | 5 种堆管理实现 |
| `LICENSE/` `License/` | 许可证原文 |
| `History.txt` | 上游变更记录 |

未纳入：CMSIS_RTOS / CMSIS_RTOS_V2 适配层（本项目生成器直接产出 FreeRTOS 原生 API，不走 CMSIS-RTOS 包装）、
Keil/RVDS 其它 port（生成器多方言接线是后续切片，届时再按需纳入）。

### IAR 方言说明

本机 IAR EWARM 8.32（`iccarm`/`ilinkarm`）已由 `tests/data/iar_min` 门验证裸机
REG/LL/HAL 模板与 LVGL 8.3.11/9.5.0 真编译链接。FreeRTOS 集成按方言选 port：
`--profile iar` 走官方 `portable/IAR/ARM_CMx`（`port.c` + `portasm.s`，由工程内
`iasmarm.exe` 汇编），GCC port 的 GNU 内联汇编在 `iccarm` 下报 `Error[Og006]`，
不能复用。静态分配弱钩子在 IAR 下改用 `#pragma weak` + 函数原型（`--require_prototypes`），
GCC/AC6 保持 `__attribute__((weak))`。

### AC6（armclang / armlink）方言说明

本机参考样本 `参考/app_nongji/FreeRTOS/portable/RVDS/` 为 **FreeRTOS V9.0.0 / ARMCC5（RVDS）**
移植层，使用 `__forceinline` 与 ARMCC5 `__asm { ... }` 块语法，AC6 6.16 的 LLVM 前端与
armclang 无法直接编译；同时其内核版本与本目录 V10.3.1 核心源码不一致。因此本目录**不纳入**
RVDS V9 port，AC6 方言复用官方 `portable/GCC/ARM_CM0|CM3|CM4F`（armclang 兼容 GNU 内联汇编
与 CMSIS 内建函数，已由真 armclang/armlink 门实测）；IAR 走官方 `portable/IAR/ARM_CMx`
（已由真 iccarm/ilinkarm 门实测）。

## 目录约定

- 本目录是**只读受控资产**：生成器集成时从这里拷贝源码/头到目标工程，不修改本目录内容。
- 版本升级：整目录替换 + 更新本文件版本/来源/日期，并重跑 FreeRTOS 真编译门。
- 配置：`FreeRTOSConfig.h` 由生成器按目标时钟/堆/内核动态生成，不直接拷 `include/FreeRTOSConfig_template.h`
  到工程（模板仅作字段参考）。

## 验证

最小 FreeRTOS 工程真交叉编译见 `build.ps1` 的 FreeRTOS 九门（GCC / AC6 / IAR
三方言 × CM0(SWM181xC) / CM3(F103ZE) / CM4F(F407VE) 三内核，heap_4），及
`.workbuddy/memory/2026-12-22.md` / `2026-12-23.md`：GCC 门断言
`arm-none-eabi-nm` ELF 符号，AC6 门断言 `fromelf --text -s` 符号与 `.sct` scatter，
IAR 门断言 `iccarm/iasmarm/ilinkarm` 三工具链产物（ELF/HEX/BIN + `portasm.o`
+ `.icf` + `#pragma weak` 钩子）。
