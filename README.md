# mcu-pack

Qt Creator 20.0.2 的 CMSIS-Pack 单片机插件（工程名 `McuPack`）。

目标：在 Qt Creator 里"选芯片 → 一键生成工程 → 一键编译 → 一键烧录/调试"，不捆绑工具链、不依赖 Keil，Packs 走在线商店按需下载。

## 当前状态（2026-11-09）

| 模块 | 状态 |
|---|---|
| 插件骨架（加载、菜单） | ✅ 已编译安装，IDE 内可点 |
| pdsc 解析层（器件/内存/算法/SVD/宏） | ✅ F1 95 器件、F4 149 器件解析通过 |
| pack 按需读取（Qt6Core 私有 `QZipReader`） | ✅ |
| 工具链抽象 `ToolchainProfile` + 探测 `ToolchainProbe` | ✅ gcc 10.3 / 12.3 / 15.2 三版本实测通过 |
| 生成工程工具链文件 `cmake/arm-none-eabi.cmake` | ✅ 最小 F103ZE 固件真编真链（elf/bin/hex 均产出） |
| CMSIS 基础资产（`tools\sdk\cmsis`，30 个 Core 头 + 参考 startup/ld） | ✅ 本地已验证，不入库 |
| 部署/探测脚本 `tools/setup/mcupack-setup.ps1` | ✅ 探测/安装/回滚/卸载/解压 五动作 |
| SVD 中断抽取 / 链接脚本生成（domain） | ✅ F1 67 个中断 → 68 项向量表；`ld` 由器件内存生成 |
| 工程生成器（REG 模板）+ CLI `mcupack_gen` | ✅ F103ZE 生成 17 个文件，`cmake --preset debug` 真编译（FLASH 5088 B / RAM 432 B） |
| 单测基线（Qt Test + ctest） | ✅ 13 例全通过 |
| 板级实测（德飞莱 LY-M3S / STM32F103ZET6，PE5 点灯 + USART1 打印） | ✅ `.hex` 15483 B / `.bin` 5480 B，基址 0x08000000 |
| 仿真冒烟（QEMU + 主机桩，无需硬件） | ✅ `scripts\qemu-run.ps1`：F100RB 在 `-M stm32vldiscovery` 3 秒跑出 437 行 tick；`tests\host_sim` 验点灯翻转与极性 |
| 设置页与新建工程向导（字段级规格已定，代码待写） | ⬜ P0-2 下一步（规格见规划 §6.13） |

完整设计与决策见仓库根目录的 **`QtCreator_MCU插件开发规划.md`**（v2.11，含缺口表 M1~M55、决策表 D1~D32、编译链接全链路、pack 盘点）。

## 目录

```
QtCreator_MCU插件开发规划.md    规划文档（唯一主产物）
CMakeLists.txt                 工作区顶层（src/ + tests/）
build.ps1                      本机构建脚本（配置/编译/安装）
cmake/arm-none-eabi.cmake      生成的工程用的交叉工具链文件
src/
  McuPack.json                 插件元数据（Id=mcupack）
  mcupackplugin.{h,cpp}        插件入口
  domain/                      器件模型、pdsc 解析、SVD 中断、链接脚本生成、工具链数据
  infra/                       pack 只读访问、工具链探测（进程/文件 IO）
  app/                         生成器、模板目录、订购别名（编排层）
  tools/pdsc_probe             解析层自检
  tools/toolchain_probe        工具链三版本自检
  tools/gen_probe              生成器 CLI（mcupack_gen）
tests/                         Qt Test 用例 + ctest（test_domain / test_generator）
tools/setup/mcupack-setup.ps1  部署与探测（Check/Install/Rollback/Uninstall/Extract）
docs 数据（_pack_survey.txt / _pack_detail.txt）  tools 下 20 个 pack 的实测盘点原始数据
```

分层纪律：`domain`（纯数据与规则）→ `infra`（外部世界：文件/进程）→ `app`（编排）→ `ui`（Qt 界面）→ `ide`（Qt Creator 适配）。上层可依赖下层，反向禁止。

## 环境要求

- Qt Creator **20.0.2**（`D:\Qt\qtcreator-20.0.2`）
- 构建用 Qt **6.11.3 msvc2022_64**
- Visual Studio 2022（MSVC 14.44）、Windows SDK 10.0.26100
- CMake 3.30.5 + Ninja 1.12.1（Qt 自带即可）
- 目标工具链（不入库，按 `tools/setup` 的解压流程放到 `tools\sdk\`）：arm-none-eabi-gcc、pyOCD、OpenOCD、J-Link、CMSIS 头

## 构建

```powershell
# 配置 + 编译 + 安装到 IDE 插件目录
.\build.ps1 -Install

# 只编译
.\build.ps1

# 清理
.\build.ps1 -Clean
```

产物：`build\lib\qtcreator\plugins\McuPack.dll`，另带自检程序 `mcupack_pdsc_probe.exe`、`mcupack_toolchain_probe.exe`（在 `build\src\`）与测试程序 `test_domain.exe`、`test_generator.exe`（在 `build\tests\`）。

三条约定的硬规范（少一条就配不过）：
1. `PLUGIN_DEPENDS` 必须写 `QtCreator::Core`
2. 必须显式 `set(CMAKE_AUTOMOC ON)`
3. 产物必须落 `build\lib\qtcreator\plugins\`

## 自检

```powershell
# 单测（domain 8 例 + 生成器 7 例；需 Qt bin 在 PATH）
$env:Path='D:\Qt\6.11.3\msvc2022_64\bin;'+$env:Path
ctest --test-dir .\build --output-on-failure

# 解析层：给 pack 路径和器件名，打印内存/算法/SVD/宏
& .\build\src\mcupack_pdsc_probe.exe '.\tools\Keil.STM32F1xx_DFP.2.4.0.pack' STM32F103ZE

# 工具链探测：三版本能力对比（预期 "OK 全部断言通过"）
& .\build\src\mcupack_toolchain_probe.exe '.\tools\sdk\gcc-12.3' '.\tools\sdk\gcc-10.3' '.\tools\sdk\gcc-15.2'

# 生成工程（REG），再用 preset 真编译
& .\build\src\mcupack_gen.exe '.\tools\Keil.STM32F1xx_DFP.2.4.0.pack' --device STM32F103ZE --out D:\tmp\f103
cmake --preset debug          # 在 D:\tmp\f103 下
cmake --build --preset debug

# 按本机开发板（德飞莱 LY-M3S / STM32F103ZET6，LED 在 PE5 低电平点亮、HSE 8 MHz）
& .\build\src\mcupack_gen.exe '.\tools\Keil.STM32F1xx_DFP.2.4.0.pack' `
    --device STM32F103ZET6 --out .\out\board-m3s --hse 8000000 --led E5 --led-active-low

# 部署工具：探测 IDE 环境是否齐备
.\tools\setup\mcupack-setup.ps1 -Action Check -IdePath 'D:\Qt\qtcreator-20.0.2' -ToolsRoot '.'
```

## 许可

待定（规划中倾向 GPLv3 兼容，见决策 D9）。第三方资产（CMSIS、厂商 pack、SPL/HAL）各自的许可证随包保留，不并入本仓库。

## 说明

- 本仓库**不包含**工具链与 pack（合计约 4 GB），只包含源码、脚本、规划与分析数据。
- `tools\sdk\`、`build\`、pack 文件均已在 `.gitignore` 中排除。
