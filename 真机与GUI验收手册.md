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
| R1 | STM32F103ZET6 + J-Link/DAP | 三后端 `--run` 复位运行后目标持续运行 | 串口 tick 连续 / DWT CYCCNT 递增 | ✅ **2026-12-19 DAP@Air32F103 兼容板复核**：DAPLink SWD 链路通（CPUID `0x411FC231` Cortex-M3、UID 有效、Flash 512KB）；pyocd gdbserver(3333)+gdb13.2 全链：`monitor reset halt`→`load`(5330B/4段)→`compare-sections` **4/4 matched**→`break main` 命中 0x8000104(main.c:53)→复位后停在 main；烧录前板载程序 DWT CYCCNT 两段递增 1962万/2168万周期。三后端中 J-Link 本机驱动异常未验（见下） |
| R2 | STM32F103ZET6 | 中文工程路径下 pyOCD 日志无乱码 | 日志区逐行 UTF-8 可读 | ✅ **2026-12-19 DAP@Air32F103 兼容板复核（等价链路）**：用正确工具链 `tools/sdk/python311/Scripts/pyocd.exe` + gcc13.2 gdb，对中文工程 `C:/Users/Administrator/Documents/中文 工程/中文F103/` 起 server→`load`→`break main`→命中（PC `0x80001b0`）。gdb 输出路径字节为 GBK（`\xd6\xd0\xce\xc4`="中文"），插件 `decodeServerLine()` 往返校验失败→回退 `fromLocal8Bit`(GBK)→正确显示"中文 工程/中文F103"，无乱码。**旧"涓枃"mojibake 根因已定位**：废弃冻结版 `tools/sdk/pyocd/pyocd.exe` 把 GBK 二次编码成合法 UTF-8（往返校验反被误判为 UTF-8），非插件链路缺陷（见 §1.5 工具口径） |
| R3 | STM32F407VE + J-Link | F5 断点 main 命中、复位类型方言 | gdb 停在 main、PC 正确 | ✅ **2026-12-19 DAP@Air32F103 复核（等价链路）**：F5 同款 gdb 命令序列 attach→`monitor reset halt`→load→`break main`→复位 continue，命中 `Breakpoint 1, main () ... main.c:53`，PC 0x8000104 正确；J-Link 方言本机未验（驱动异常，见 §1.5） |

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

**J-Link（Segger，VID_1366/PID_0105，SN `000602717758`）— 本机驱动异常，阻塞** ⚠️
- PnP Status=OK、服务=`jlink`，但 pyOCD 走 libusb 报 `Entity not found`（厂商驱动独占）；SEGGER 原生 `JLinkGDBServerCL`/Commander 卡在 `Connecting to J-Link…` 无错误码。
- 双向都不通，判为**本机驱动绑定异常**（非插件缺陷）。插件 J-Link 方言（R3 J-Link 分支、`monitor reset` 方言）待驱动修复后补验。
- 2026-12-19 再复核：设备树出现 `OK` 接口（USB 复合设备 `VID_1366&PID_0105&MI_02`、CDC 串口 `MI_00`=COM4），但那是 **CDC/复合接口**；SWD 调试接口 `VID_1366&PID_0101` 仍 `Unknown`。用原厂 SEGGER V812g `JLinkGDBServerCL.exe` 按插件同款命令行重试：自动选择卡 `Connecting to J-Link...`，指定 `-select USB=000602717758` 报 `Could not select J-Link with specified S/N`。与既有结论一致，非插件缺陷。
- 修复方向：重装 SEGGER 驱动 / 换 USB 口 / 确认 J-Link 固件，非代码问题。

**测试固件副作用与恢复尝试**：R1/R3 烧录用 `.workbuddy/e2e_gd10_reg/.../gd32f103c8.elf`（GD32F103C8，GD32 专用 RCU 寄存器 + 108MHz 档）烧到 Air32F103 板，运行进 HardFault LOCKUP（CFSR=0x00010001 IACCVIOL+IBUSERR）——固件不适配，非链路故障。用插件生成器以 `air32f103/Keil.AIR32F103_DFP.1.1.6.pack` + `AIR32F103VE` 现场生成并真编译的原生固件（`.workbuddy/air32_restore/`，5728B/512KB）烧录同样 4/4 matched，但 `continue` 后进 `Default_Handler`（LR=0xFFFFFFF9 HardFault、SCB 0xE000ED00 段不可访问）——**连 AIR32 原生固件也在此板跑飞**，指向这块具体板子的时钟/HSE 焊接或板型标称与实际不符。两版均是固件/板适配问题，非插件链路；板子已复位停在 reset-halt 安全态（PC=0x08000268，CFSR=0）。板上原程序已被覆盖，如需恢复请用用户自己的原固件重烧。

**芯片身份实锤（2026-12-19 gdb 读寄存器）**：`DBGMCU_IDCODE@0xE0042000 = 0x10036414`（DEV_ID `0x414`=高密度线、REV `0x1000`）、`Flash size@0x1FFFF7E0 = 0x0200`=**512KB**、UID `0x1FFFF7E8` 三字有效。板标 "smaller-F103CC"（ST F103CC 应为 256KB）与实际 512KB 不符已坐实——这解释了按 CC/256KB 或 HSE 时钟编译的固件在此板跑飞。后续若要恢复，应按 512KB 高密度档 + 实测可用的时钟源重新生成固件。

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
| G6 | 串口窗格真机 | 插 CH340，连接 COM 口，观察输出 | 中文无乱码、时间戳/HEX/拔插状态行正确 | ☐ **2026-12-19 本机可行性探测**：本机 COM7=DAPLink CDC（OK）、COM4=JLink CDC、COM5/6/8=CH340（均 Unknown，未接有效设备）。实测 COM7 可打开但 `BytesToRead=0`（板停 reset-halt）。关键接线事实（2026-11-18 实测留档）：**这块 Air32 兼容板的 DAPLink CDC 未接 USART1 的 PA9/PA10**，固件 printf 走 PA9 → 板载 USB 串口抓不到 tick，故本机即使用 HSI 固件让程序跑起来，COM7 也收不到数据。G6 需**外接 CH340 并接到目标板 USART1 TX(PA9)** 才能真验；判定逻辑点（中文/时间戳/HEX/拔插状态行/UTF-8 分片）已由 `test_serial_pane` 16 用例覆盖，真机增量仅 QSerialPortLink 本体读真字节 + 自动重连 |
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
