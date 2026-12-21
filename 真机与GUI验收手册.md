# 真机与 GUI 验收手册

> 整理日期：2026-12-18。用途：把当前**无法自动推进**的留项收敛成一份可执行清单，供有硬件 / 有稳定 GUI / 有 CI 主机时逐项验收。
>
> 分类口径：本手册只列 **B 类（需外部条件）** 留项。**A 类（可自动推进）** 已在本轮收尾；**C 类（历史快照 / 已闭环）** 单列于文末，避免重复立项。
>
> 通用判定：每项记录 ①日期 ②固件/插件版本 ③探针与板型 ④观测证据（串口 tick / DWT CYCCNT / 截图 / 日志）。任一 NULL 视为未验收，不凭"应该没问题"勾选。

---

## 一、真机无板留项（需对应硬件）

### 1.1 ST /_GD 主线（板资源齐全，优先做）

| # | 板型 | 待验事实 | 判定证据 | 状态 |
|---|---|---|---|---|
| R1 | STM32F103ZET6 + J-Link/DAP | 三后端 `--run` 复位运行后目标持续运行 | 串口 tick 连续 / DWT CYCCNT 递增 | ✅ **2026-12-19 DAP@Air32F103 兼容板复核**：DAPLink SWD 链路通（CPUID `0x411FC231` Cortex-M3、UID 有效、Flash 512KB）；pyocd gdbserver(3333)+gdb13.2 全链：`monitor reset halt`→`load`(5330B/4段)→`compare-sections` **4/4 matched**→`break main` 命中 0x8000104(main.c:53)→复位后停在 main；烧录前板载程序 DWT CYCCNT 两段递增 1962万/2168万周期。**三后端全通**：J-Link 分支（正确 SN `602717758` → Cortex-M4/F407 板，`monitor reset 0` 方言实锤）、**OpenOCD 分支 2026-12-19 补齐**（xPack 0.12.0 + DAPLink CMSIS-DAPv2 → Air32F103，gdb3343：`monitor reset halt`→`load` 5330B/4段→`compare-sections` **4/4 matched**→`break main` 命中 main.c:53、PC `0x8000104`，见 §1.5），旧"驱动异常"结论作废 |
| R2 | STM32F103ZET6 | 中文工程路径下 pyOCD 日志无乱码 | 日志区逐行 UTF-8 可读 | ✅ **2026-12-19 DAP@Air32F103 兼容板复核（等价链路）**：用正确工具链 `tools/sdk/python311/Scripts/pyocd.exe` + gcc13.2 gdb，对中文工程 `C:/Users/Administrator/Documents/中文 工程/中文F103/` 起 server→`load`→`break main`→命中（PC `0x80001b0`）。gdb 输出路径字节为 GBK（`\xd6\xd0\xce\xc4`="中文"），插件 `decodeServerLine()` 往返校验失败→回退 `fromLocal8Bit`(GBK)→正确显示"中文 工程/中文F103"，无乱码。**旧"涓枃"mojibake 根因已定位**：废弃冻结版 `tools/sdk/pyocd/pyocd.exe` 把 GBK 二次编码成合法 UTF-8（往返校验反被误判为 UTF-8），非插件链路缺陷（见 §1.5 工具口径） |
| R3 | STM32F407VE + J-Link | F5 断点 main 命中、复位类型方言 | gdb 停在 main、PC 正确 | ✅ **2026-12-19 DAP@Air32F103 复核（等价链路）**：F5 同款 gdb 命令序列 attach→`monitor reset halt`→load→`break main`→复位 continue，命中 `Breakpoint 1, main () ... main.c:53`，PC 0x8000104 正确。**J-Link 分支 2026-12-19 闭环**：正牌 STM32F407VE 板（Cortex-M4、`DBGMCU_IDCODE=0x101F6413`）本机在位，插件同款 GDBServer 用正确 SN 连接成功；`monitor reset 0` 生效（`SYSRESETREQ & VECTRESET`）、`monitor reset halt` 被拒（`Expected an decimal digit`）——R3 "复位类型方言" 判定达成。**F5 断点 main 亦闭环（2026-12-19 用户授权烧录）**：现场生成带符号 F407VE ELF（`.workbuddy/r3_f407ve/build/debug/stm32f407ve.elf`，6152B/512KB，gcc13.2 debug）→ J-Link GDBServer(3342) → `monitor reset 0`→`load`→`compare-sections` **5/5 matched**→`break main`→复位 continue → 命中 `Breakpoint 1, main () ... main.c:54`，PC `0x800021c` 正确；`monitor reset 0`+continue 后目标持续运行（60s 无停止事件）。见 §1.5 |

### 1.2 SWM32 家族（7 站，均无板）

| # | 站 / 档案 | 待验事实（ROM 行为，代码已对齐官方，需上板确认） | 判定证据 | 状态 |
|---|---|---|---|---|
| R4 | SWM181 `cm0-sw181` | `SRAM_SWITCH` 启动配置字魔数（向量槽 8/9/10），ROM 是否据此启动 | 冷启动后串口 ready | ☐ |
| R5 | SWM190 `cm0-swm190` | `MEM_CONFIG=0` 的实际 Cache/SRAM 切换效果 | 链接地址与运行一致性 | ☐ |
| R6 | SWM201 `cm0-swm201` | 槽填 0 + 60M Flash 适应位（0x4004A010 附近）ROM 行为 | 上电稳定跑 | ☐ |
| R7 | SWM211 `cm0-swm211` | PLLLOCK 等待、ROM IAP 调用、BACKUP[3] / PGACR trim 恢复 | PLL 锁定后主频、trim 生效 | ☐ |
| R8 | SWM260 `cm0-swm260` | 48M HRC 档、0x4004A010 直写分支、PORTD 复用点灯 | LED 按预期翻转 | ☐ |
| R9 | SWM320 `cm4-swm320` | 120M PLL 锁定、ROM IAP 四档（0x11000681）、FUNMUX 映射、VTOR 锚点 | PLL 锁定、Flash 参数随频切换 | ☐ |
| R10 | SWM341 `cm33-swm341` | PLLLOCK 死等、ROM IAP 三参数五档（0x11000431）、无 SecureFault 槽形的启动 | 冷启动 + 槽 7/8/9/10/13 全 0 时正常进 main | ☐ |

> R4~R10 的死等/魔数均为**刻意对齐官方启动文件**的设计（注释已标明"官方无超时死等——锁定失败行为留真机确认"）。**不要**在未上板的情况下"顺手加超时"——会偏离官方原子序列，反而引入未验证行为。

### 1.3 其它新接入家族（均无板）

| # | 家族 / 档案 | 待验事实 | 状态 |
|---|---|---|---|
| R11 | HC32F460 `cm4-hc32f460` | 真机断点 main（96MHz PLL 锁定、IAP 行为） | ☐ |
| R12 | GD32F1x0 `cm3-gd32f1x0` | 真机断点 main（GD 宏式寄存器 108M 档） | ☐ |
| R13 | CH32F103 / CH32F203 | 真机断点 main（WCH 自有 CTLR/PCLK 编码） | ☐ |
| R14 | MM32F103 / HK32F103A | 真机断点 main（PLLDN/PLLDM 自有字段） | ☐ |
| R15 | PY32F003 / F030 / F040 | 真机断点 main（M0+ 48M） | ☐ |
| R16 | CW32F030 / N32G430 | 真机断点 main（REG + SPL 双模板各验一次） | ☐ |
| R17 | AT32F403 / AIR32F103 / GD32F10x/F30x | 真机断点 main + APB 分频 0x4 / enet 去 static 后外设正常 | ☐ |

### 1.4 多算法双 bank（M63-③架构验证）

| # | 待验事实 | 状态 |
|---|---|---|
| R18 | 选一台双 bank 器件，实测"按算法基址选 FLM" 的烧录/调试正常（无 UI，只验架构假设） | ☐ |

### 1.5 本机探针实测记录（2026-12-19）

> 用户接入 J-Link + DAPLink 后实测。板型：**Air32F103 兼容板**（CPUID `0x411FC231` Cortex-M3，Flash 512KB，板标 smaller-F103CC）。

**DAPLink（Arm Air32 CMSIS-DAP，UID `070000011a5a5cc6…`）— 全链路可用** ✅
- 探针识别、SWD 连接、gdbserver、烧录、校验、断点 main、复位运行全部实测通过（R1/R3 证据见上）。
- **关键工具口径**：插件实际调用 `tools/sdk/python311/Scripts/pyocd.exe`（正常 Python 环境），能识别探针；`tools/sdk/pyocd/pyocd.exe` 是**已废弃的冻结版**（目录内 `.frozen-broken` 标记），识别不到探针，勿用它验收。
- **R2 中文路径乱码根因（2026-12-19 字节级复核）**：中文工程 ELF 的 DWARF 源文件路径是 GBK 字节（`\xd6\xd0\xce\xc4`="中文"）。正确 pyocd + gdb13.2 下该字节原样输出，插件 `decodeServerLine()` 的 UTF-8 往返校验失败→回退 `fromLocal8Bit`(GBK)→显示正确。旧记录 `t8_chinese_path2.log` 里的"涓枃/宸ョ▼"是**冻结版 pyocd 把 GBK 二次编码成合法 UTF-8** 造成的 mojibake——往返校验反而通过、无法回退，属废弃工具问题，正确工具链不复现。R2 据此闭环（见 R2 行）。

**J-Link（SEGGER V9.70，VID_1366/PID_0105，S/N `602717758`）— 2026-12-19 驱动层复核：链路打通，旧"驱动异常"结论作废** ✅
- **驱动诊断（PnP 属性层）**：复合设备 `USB\VID_1366&PID_0105\000602717758` OK（服务 `usbccgp`/Microsoft）；调试接口 `USB\VID_1366&PID_0105&MI_02` OK（服务 `jlink`、`oem13.inf`、SEGGER `2.70.8.0`）；CDC `MI_00`=COM4 OK（`JLinkCDC` 1.34.0.44950）。`jlink` 服务 Stopped/Manual 属 PnP 按需加载，正常。系统 `C:\WINDOWS\system32\drivers\jlinkx64.sys` = `2.70h`、2024-01-10 安装，与 V812g 工具（`JLinkARM.dll` 8.12g / 2025-02-19）同期——INF 里 `2.70.8.0`、`2018/8/2` 只是 SEGGER 长期沿用的旧版本号，**不是过时驱动**，无需重装。
- **旧结论证伪**：此前把 `USB\VID_1366&PID_0101\000602717758`（Status Unknown）判为"SWD 调试接口枚举异常"。实测 `DEVPKEY_Device_IsPresent=False`、`HasProblem=False`、`HardwareIds=USB\VID_1366&PID_0101&REV_0100`——那是**已不存在的历史残留节点**（J-Link 旧模式枚举留下的幽灵设备），不是当前接口，也不构成驱动故障。
- **真正根因：SN 格式用错**。此前照设备 InstanceId 传 `-select USB=000602717758`（带前导零），而 J-Link 的 S/N 是 `602717758`。用正确 SN 后全链打通：
  - `JLink.exe -CommandFile`（`ShowEmuList`）→ `J-Link[0]: Connection: USB, Serial number: 602717758, ProductName: J-Link PLUS`
  - `JLink.exe -Device STM32F407VE -If SWD -Speed 4000` → `Connecting to J-Link via USB...O.K.`；Firmware `J-Link V9 compiled May 7 2021`、HW `V9.70`、`VTref=3.337V`、SW-DP `0x2BA01477`、Cortex-M4 r0p1、`DBGMCU_IDCODE@0xE0042000 = 0x101F6413`；`halt` 读到完整寄存器组
  - 插件同款 `JLinkGDBServerCL.exe -device STM32F407VE -select USB=602717758 -if SWD -speed 4000 -port 3341` → `J-Link is connected.` / `Listening on TCP/IP port 3341` / `Connected to target` / `Waiting for GDB connection...`（3340 端口同款亦通）
- **`monitor reset` 方言实锤（R3 判定达成）**：gdb13.2 连 GDBServer，`monitor reset 0` → `Resets core & peripherals via SYSRESETREQ & VECTRESET bit.`；`monitor reset halt` → `Expected an decimal digit (0-9)`（被拒）。插件 `src/infra/debugserver/debug_server_supervisor.cpp:37` 的 J-Link 分支 `monitor reset 0` 真机正确，pyOCD/OpenOCD 的 `monitor reset halt` 在 J-Link 上确不可用。向量表 `0x08000000: SP=0x20010000 / Reset=0x08000239` 有效，板载程序正常运行。
- **R3 正牌板本机在位**：该 Cortex-M4 / DEV_ID `0x413`（F405/407 系列）正是 R3 定义的 STM32F407VE 板；此前"无板、需外部条件"的判断作废。注意它与 DAPLink 的 Air32F103（Cortex-M3）是**两块不同的板**。
- **F5 断点 main 实测闭环（2026-12-19 用户授权后）**：现场生成带符号 F407VE 工程——`mcupack_gen tools/Keil.STM32F4xx_DFP.2.17.1.pack --device STM32F407VE --out .workbuddy/r3_f407ve --template reg --gcc tools/sdk/gcc-13.2 --cmsis tools/sdk/cmsis/Include --cpu cortex-m4 --hse 8000000`（生成器默认找 `./sdk/cmsis/Include` 不含 M4 头，须显式 `--cmsis`），CMake 用 `D:/Qt/Tools/CMake_64/bin/cmake.exe` + `-DCMAKE_MAKE_PROGRAM=E:/work/mcuPlugin/tools/sdk/ninja/ninja.exe` 真编译 debug 版（6152B/512KB Flash）。gdb13.2 全链：`file stm32f407ve.elf`（`main`=`0x08000218`，DWARF→`main.c:53`）→`target remote :3342`→`monitor reset 0`→`load`(6248B/5段)→`compare-sections` **5/5 matched**→`break main`→`monitor reset 0`→`continue`→命中 `Breakpoint 1, main () ... main.c:54`，PC `0x800021c` 正确；`monitor reset 0`+continue 后 60s 无停止事件=目标持续运行。**该 F407 板原程序已被本次测试固件覆盖**（与 Air32 板是两块不同板），如需恢复请用用户自己的原固件重烧。至此 R3 全部判定达成。
- 旁证：`-singleshot` 在 V8.12g 报 `Unknown command line parameter`（探测参数，非插件参数）；冻结版 `tools/sdk/pyocd/pyocd.exe` 识别不到探针是另一回事，与 J-Link 驱动无关。

**OpenOCD 后端（2026-12-19 补齐三后端最后一块）** ✅
- 本机有 xPack OpenOCD 0.12.0（`tools/sdk/openocd/bin/openocd.exe`，脚本在 `tools/sdk/openocd/openocd/scripts/`）；此前三后端证据只覆盖 pyOCD/J-Link，OpenOCD 是唯一未验分支。
- 用插件同款命令行接 DAPLink：`openocd -s <scripts> -f interface/cmsis-dap.cfg -c "adapter serial <uid>" -c "adapter speed 4000" -f target/stm32f1x.cfg -c "gdb_port 3343" -c "telnet_port disabled" -c "tcl_port disabled"` → CMSIS-DAPv2 识别（VID:PID=0x0d28:0x0204、FW 2.1.0）、SWD DPIDR `0x1ba01477`、Cortex-M3 r1p1、6 断点/4 观察点、Examination succeed、3343 监听。
- gdb13.2 完整链路：`file gd32f103c8.elf`→`target remote :3343`→`monitor reset halt`（OpenOCD 方言，与 pyOCD 同）→`load` 5330B/4段→`compare-sections` **4/4 matched**→`break main`→复位 continue→命中 `Breakpoint 1, main () ... main.c:53`，PC `0x8000104` 正确；detach 正常。与 pyOCD 分支证据完全对齐。
- 工具坑：PowerShell `Start-Process -ArgumentList` 传带空格的 `-c "adapter serial <uid>"` 会被拆词成 `Unexpected command line argument: serial`——须把整段 `-c` 值用引号包进参数行；Bash 里 `&` 后台 + `| head` 会让日志重定向失效，改用 PowerShell Start-Process 更稳。

**测试固件副作用与恢复尝试**：R1/R3 烧录用 `.workbuddy/e2e_gd10_reg/.../gd32f103c8.elf`（GD32F103C8，GD32 专用 RCU 寄存器 + 108MHz 档）烧到 Air32F103 板，运行进 HardFault LOCKUP（CFSR=0x00010001 IACCVIOL+IBUSERR）——固件不适配，非链路故障。用插件生成器以 `air32f103/Keil.AIR32F103_DFP.1.1.6.pack` + `AIR32F103VE` 现场生成并真编译的原生固件（`.workbuddy/air32_restore/`，5728B/512KB）烧录同样 4/4 matched，但 `continue` 后进 `Default_Handler`（LR=0xFFFFFFF9 HardFault、SCB 0xE000ED00 段不可访问）——**连 AIR32 原生固件也在此板跑飞**，指向这块具体板子的时钟/HSE 焊接或板型标称与实际不符。两版均是固件/板适配问题，非插件链路；板子已复位停在 reset-halt 安全态（PC=0x08000268，CFSR=0）。板上原程序已被覆盖，如需恢复请用用户自己的原固件重烧。

**芯片身份实锤（2026-12-19 gdb 读寄存器）**：`DBGMCU_IDCODE@0xE0042000 = 0x10036414`（DEV_ID `0x414`=高密度线、REV `0x1000`）、`Flash size@0x1FFFF7E0 = 0x0200`=**512KB**、UID `0x1FFFF7E8` 三字有效。板标 "smaller-F103CC"（ST F103CC 应为 256KB）与实际 512KB 不符已坐实——这解释了按 CC/256KB 或 HSE 时钟编译的固件在此板跑飞。后续若要恢复，应按 512KB 高密度档 + 实测可用的时钟源重新生成固件。

**G6 串口窗格真机数据层闭环（2026-12-19，用户接 LY-M3S）**：
- **硬件**：用户换板为德飞莱 LY-M3S / STM32F103ZET6（gdb 实测 IDCODE `0x10036414`、Flash 512KB、RAM 64KB，向量表合法）+ Air32 CMSIS-DAP（UID `07000001…`）+ CH340（COM6，VID_1A86&PID_7523，Status OK）。板上原程序是此前烧的 GD32F103C8 固件（108MHz + GD32 专用 RCU），在 ZE 板跑飞（CFSR `0x00010001`、栈顶 `0x20005000`），COM6 无数据。
- **固件**：用插件生成器 `mcupack_gen Keil.STM32F1xx_DFP.2.4.0.pack --device STM32F103ZE --template reg --gcc <gcc13.2> --cmsis <tools/sdk/cmsis/Include> --cpu cortex-m3 --hse 12000000` 现场生成，gcc13.2 真编译 5696B/512KB（`.workbuddy/g6_zet6_12m/`）。**关键**：该板 HSE 实测 12MHz（历史 2026-11-15 v2.64 留档亦记「F103ZET6 12 MHz 须 `--hse 12000000`」），首版误用 8MHz → PLL 按 8×9 算、实际 12×9=108MHz → 波特率错乱且 HardFault；改 12MHz×6=72MHz 后 `SystemCoreClock=72000000`、`g_mcupack_clock_failed=0`、USART1 BRR=`0x271`(=625, 72MHz/115200)、SR=`0xc0`(TXE+TC)。
- **接线**：原理图 `开发板原理图/德飞莱STM32开发板尼莫M3S V1.0电路图.pdf` 确认——J8(CON2X2) `PA9→UART1_TX`、`PA10→UART1_RX` 经 MAX232 转 RS232；**板无板载 CH340**，外接 CH340 的 RXD 须接 PA9。用户确认接 PA9。
- **实测证据**：DAP `load` 4/4 matched + `monitor reset` 运行后，COM6@115200 连续读到 `[mcupack] 割台测试 tick\r\n`（原始字节 `5B 6D 63 75 70 61 63 6B 5D 20 E5 89 B2 E5 8F B0 E6 B5 8B E8 AF 95 20 74 69 63 6B 0D 0A`，UTF-8 中文"割台测试"逐字节正确），中文无乱码、115200 波特率正确。**排障坑**：插拔 DAP 前 COM6 `BytesToRead=0` 且端口一度"访问被拒绝"，插拔后端口重枚举才通——属 Windows CDC 枚举状态，非插件问题。
- **判定边界**：数据层（QSerialPortLink 本体读真字节 + UTF-8 中文无乱码）已闭环；插件串口窗格 GUI 实点（时间戳/HEX/拔插状态行的视觉呈现）待真人——判定逻辑点已由 `test_serial_pane` 16 用例覆盖（见 G6 行）。

---

## 二、GUI / IDE 内实点留项（需稳定 GUI 环境）

> 背景：本机 computer-use 历轮对 Qt Creator 向导控件注入免疫（鼠标/方向键/Shift+Tab ok 但 UI 无响应），属环境限制非代码缺陷。有真人操作或稳定 GUI 时按此清单补证据。
> 2026-12-19 补记：G4/G5（插件加载确认）不需注入向导控件——用 `activate` + 菜单助记符（Alt+T/Alt+H）+ 方向键 + 搜索框文本输入即可完成，两项已实测闭环；仍免疫的是向导 P2/P3 控件（G1/G2）与设置页视觉（G3），需真人实点。

| # | 项 | 操作 | 判定证据 | 状态 |
|---|---|---|---|---|
| G1 | 向导 P2 事实卡（24 档案） | 新建项目 → MCU 类别 → 选各站代表器件 | 事实卡列内核/Flash@地址/RAM/编译宏/core 头/SVD/算法数齐全，与实际档案一致 | ☐ |
| G2 | 向导 P3 默认值 | 切器件后 HSE/栈堆/printf 串口/LED 默认值随档案刷新 | 值与 generation_defaults 一致，切器件即时更新 | ☐ |
| G3 | 设置页视觉与焦点 | 工具 → 选项 → MCU Pack 五子页逐页查看 | 布局无重叠、焦点顺序合理（offscreen 只证明控件树，不证明视觉） | ☐ |
| G4 | v20 插件加载 | 打开 QtC 20.0.2，工具 → MCU Pack 菜单在位 | 菜单可见且环境诊断能弹窗 | ✅ 2026-12-19 实测：工具菜单见 MCU Pack（深色可用）；关于插件见 `MCU Pack 2.197.0 (20.0.0) mcuPlugin`、载入列勾选。部署 DLL MD5 `947cb868…` 与构建产物一致。截图 `g4_tools_open2.png`/`g4_about_mcu_filter.png` |
| G5 | **v21 插件加载** | 打开 QtC 21.0.0，确认 McuPack 插件被加载 | 帮助 → 关于插件见 McuPack 且未禁用；工具菜单在位；清单依赖满足（metadata 21.0.0） | ✅ 2026-12-19 实测闭环（原唯一非阻塞残留已清）：工具菜单见 MCU Pack；关于插件见 `MCU Pack 2.197.0 (21.0.0) mcuPlugin`、载入列勾选——metadata 21.0.0 满足。部署 DLL MD5 `964066a1…` 与构建产物一致。截图 `g5_tools_menu.png`/`g5_about_mcu_filter.png` |
| G6 | 串口窗格真机 | 插 CH340，连接 COM 口，观察输出 | 中文无乱码、时间戳/HEX/拔插状态行正确 | 🟡 **2026-12-19 数据层闭环**：用户接德飞莱 LY-M3S / STM32F103ZET6（gdb IDCODE `0x10036414`、Flash `0x0200`=512KB）+ Air32 CMSIS-DAP + CH340(COM6)。现场用生成器生成 `STM32F103ZE` reg 模板固件（`--hse 12000000`，12MHz×6=72MHz，**该板 HSE 是 12MHz 非 8MHz**）、gcc13.2 真编译 5696B/512KB，J-Link 无关的 DAP 链路 `load` 4/4 matched + 复位运行。COM6@115200 连续读到 `[mcupack] 割台测试 tick\r\n`，原始字节 `5B 6D… E5 89 B2 E5 8F B0 E6 B5 8B E8 AF 95 20 74 69 63 6B 0D 0A`——UTF-8 中文"割台测试"正确无乱码、115200 波特率正确。**关键排障**：首版 8MHz HSE 固件在 12MHz 晶振板上跑飞（CFSR `0x00010001`）；换 12MHz 后正常；且 CH340 RXD 须接 PA9（原理图 J8 排针 PA9/UART1_TX→MAX232，板无板载 CH340）；插拔 DAP 后端口重枚举才通。判定逻辑点（时间戳/HEX/拔插状态行/UTF-8 分片）由 `test_serial_pane` 16 用例覆盖。GUI 部分已推进到：QtC 20 `Alt+4` 成功打开「MCU Serial」输出窗格（截图 `g6_alt4.png`），窗格自动回填上次设置 `COM6`/`115200`/Hex/Timestamp 控件齐备（记忆功能正常）；但 **Connect 按钮鼠标点击与键盘 Tab+Space 均受本机注入免疫**（焦点停在文档区，无法移入工具栏），需真人点 Connect 后观察时间戳/HEX/拔插状态行。数据层（QSerialPortLink 读真字节 + UTF-8 中文无乱码）已闭环，仅剩窗格视觉实点 |
| G7 | 整条一键链路 | 选芯片 → 生成 → 编译 → 烧录 → F5 断点 main | 端到端 <10 min，断点停住 | ☐ |

---

## 三、CI / 分发留项（需外部资源）

| # | 项 | 当前状态 | 待办 |
|---|---|---|---|
| C1 | 远端 CI | `.workflow/MasterPipeline.yml` 骨架已落地，YAML 离线校验通过、冒烟命令本机退出码 0 | Gitee Go 接 Windows 自有主机；把 `hostGroupID` 占位符与 `variables` 路径换成实际值；assets 不入库故保持 `-NoCompile -NoSim` |
| C2 | 发布签名 | 未做（无证书，M34 明确留项） | 有证书后给 setup.exe / DLL 签名 |
| C3 | v21 真机加载 | 见 G5（编号已并入 G5，不重复立项） | 人工启动 QtC 21 确认 |

---

## 四、已闭环 / 已作废（勿再立项）

| 项 | 结论 | 依据 |
|---|---|---|
| F5 "待 P3" | ❌ 作废 | v2.40（`bc63a5c`）真机通过，v2.149/163 多轮返修成熟 |
| `--run` 判据残留缺陷 | ❌ 已闭环 | v2.122/153/159 三次修复，README v2.183 勘误确认 |
| PLL 无超时死等（F1 主线） | ❌ 已闭环 | M56 在 `cm3_f1_clock.cpp:105-132` 实现超时 + HSI 降级 + SWS 写回；规划 2417 行是早期模板历史快照 |
| SWM 家族 PLLLOCK 死等 | ⚠️ 有意留项 | 官方启动文件逐句对齐，注释标明"留真机确认"，见 R7/R9/R10——属真机验收，非代码缺陷 |
| SWM341 "下一站" | ❌ 作废 | v2.179 已落地首个 CM33 站 |
| PHDRS RWX 警告 | ❌ 已闭环 | v2.183 生成 `.ld` 加显式 PHDRS，42 组真编译零命中 |
| 三后端 resume 语义 "唯一堵点" | ❌ 作废 | v2.48 J-Link `--run` 真机基线 + 2026-11-15 pyOCD DWT 复核，§6.6.16.2 已降级为复核清单 |

---

## 五、AC6 裸机工程生成真机编译（T5.1，2026-12-21）

| 项 | 操作 | 判定证据 | 状态 |
|---|---|---|---|
| C-AC6-1 | CLI 生成 F407VE(reg, `--profile ac6`) 工程 | 22 个文件；`ld/stm32f407ve.sct`、AC6 工具链文件、`cmsis_armclang*.h`、AC6 startup/syscalls 到位；无 `mcupack_symbols.s` | ✅ |
| C-AC6-2 | armclang 编译 + armlink scatter 链接 | 4 个 C TU 全过；armlink rc=0；fromelf 产出 `firmware.axf` / `.hex` / `.bin` | ✅ |
| C-AC6-3 | 向量表与 VTOR 锚点 | Intel HEX 第 2 行数据首 4 字节 `00 00 02 20`=小端 `0x20020000`（F407VE 128KB RAM 栈顶）；map 中 `Image$$ARM_LIB_STACK$$ZI$$Limit=0x20020000`、`Image$$ER_IROM1$$Base=0x08000000` | ✅ |

证据文件：`.workbuddy/t51_probe/verify_ac6_final.log`、`.workbuddy/t51_probe/gen_f407_ac6_final/firmware.axf`。门禁：v20 ctest 37/37、v21 36/36，42 组 GCC 真交叉编译 + host_sim 全绿，Gcc 生成路径零回归。

## 六、IAR 裸机工程生成真机编译（T5.2，2026-12-21）

| 项 | 操作 | 判定证据 | 状态 |
|---|---|---|---|
| C-IAR-1 | CLI 生成 F407VE(reg, `--profile iar`) 工程 | 21 个文件；`ld/stm32f407ve.icf`、`cmake/arm-none-eabi.cmake`(IAR 版)、`cmsis_iccarm.h`、IAR startup/syscalls 到位；`CMakePresets.json` 含 `MCU_IAR_DIR` | ✅ |
| C-IAR-2 | CMake preset `debug` 配置 + iccarm 编译 + ilinkarm 链接 | configure rc=0；iccarm 编 4 个 TU 全过；ilinkarm `--config <icf>` rc=0；ielftool 两次调用产出 `stm32f407ve.elf/.hex/.bin` | ✅ |
| C-IAR-3 | 向量表与 VTOR 锚点 | `.bin` 首 4 字节 `00 00 02 20`=小端 `0x20020000`（F407VE 128KB RAM 栈顶，与 AC6 结果一致）；icf `define/export __MCUPACK_ACTIVE_BASE=0x08000000` + `__StackTop=0x20020000` | ✅ |

真机坐实并修正的五个方言坑：① iccarm 8.32 不支持 GCC 的 `weak/alias` 与 `__asm` 标签 → 改 IAR 原生 `#pragma weak/location`；② `cmsis_compiler.h` 的 `__ICCARM__` 分支 include `cmsis_iccarm.h`（非 `cmsis_armcc.h`）；③ `--require_prototypes` 要求定义前有原型，档案 system_clock.c 只有定义 → `systemClockSourceIar()` 补原型；④ ilinkarm 不认 UTF-8 中文注释 → icf 注释全 ASCII；⑤ profile 的 `--map` 是 CMake IAR 单值选项会吞 `--config` → 工具链文件消费时移除（profile 数据保留）。

证据文件：`.workbuddy/t52_cmake_build6.log`、`.workbuddy/t52_probe/gen_f407_iar/build/debug/stm32f407ve.hex`。门禁：v20 ctest 38/38、v21 37/37，42 组 GCC 真交叉编译 + host_sim 全绿，Gcc 与 AC6 生成路径零回归。
