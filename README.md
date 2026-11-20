# mcu-pack

Qt Creator 20.0.2 的 CMSIS-Pack 单片机插件（工程名 `McuPack`）。

目标：在 Qt Creator 里"选芯片 → 一键生成工程 → 一键编译 → 一键烧录/调试"，不捆绑工具链、不依赖 Keil，Packs 走在线商店按需下载。

## 当前状态（2026-11-18）

> ⚠️ **进度基准校正（2026-11-15）**：下表 v2.67~v2.70 四版是按**助手自维护**的《源码评审与重构规划 v1》附录 E.3 顺序推进的，**不是用户下达的计划**；其中「三后端 resume 语义未真机验收 / 唯一堵点 / 没有板子不盲改」与 git 历史冲突——**v2.48 已真机通过 J-Link@F407 的 `--run`**、**v2.64 已记录 12 MHz 晶振与 COM5 串口验收**。完整历史真机台账与三处表述更正见主规划 **§6.6.17**、评审文档 **附录 E.4**。

| 模块 | 状态 |
|---|---|
| 插件骨架（加载、菜单） | ✅ 已编译安装，IDE 内可点（工具 → MCU Pack → 环境诊断 / 设置… / 解析 Pack / 导出诊断包…（M8，zip 收版本+平台+脱敏设置+诊断缓存+日志）） |
| pdsc 解析层（器件/内存/算法/SVD/宏） | ✅ F1 95 器件、F4 149 器件解析通过 |
| pack 按需读取（Qt6Core 私有 `QZipReader` + 36 字节 extra-field 的 bsdtar 兜底） | ✅ `tools` 下 21 个 pack 实测 17/21 可解析（其余 4 个是无 `<device>` 的驱动/中间件包） |
| 工具链抽象 `ToolchainProfile` + 探测 `ToolchainProbe` | ✅ gcc 10.3 / 12.3 / 15.2 三版本实测通过 |
| 生成工程工具链文件 `cmake/arm-none-eabi.cmake` | ✅ 最小 F103ZE 固件真编真链（elf/bin/hex 均产出） |
| CMSIS 基础资产（`tools\sdk\cmsis`，30 个 Core 头 + 参考 startup/ld） | ✅ 本地已验证，不入库 |
| 部署/探测脚本 `tools/setup/mcupack-setup.ps1` | ✅ 探测/安装/回滚/卸载/解压 五动作 |
| SVD 中断抽取 / 链接脚本生成（domain） | ✅ F1 67 个中断 → 60 项去重向量；`ld` 由器件内存生成 |
| 工程生成器（REG 模板）+ CLI `mcupack_gen` | ✅ F103ZE 生成 17 个文件，`cmake --preset debug` 真编译（FLASH 5588 B / RAM 436 B）；preset 的内核/newlib 开关由工具链探测结果决定 |
| **设置页（5 个子页）+ `SettingsStore`** | ✅ 已注册进 IDE「工具 → 选项 → MCU Pack」；`McuPack/` 前缀键持久化实测生效，**只落用户显式偏离默认的项**（v2.33：写默认 = 删键，默认值改版不会被老键锁住） |
| **Pack 目录扫描 `PackLocator` + `mcupack_packs` CLI** | ✅ 递归扫根目录、器件索引按 (size,mtime) 缓存、跨 pack 查器件（模块在 `infra/pack/`） |
| **环境诊断 `EnvironmentCheck`** | ✅ 13 项分级（Error 阻断 / Warn 只提示），工具链三项来自 `ToolchainProbe`，工具菜单与设置页共用；**M61 起在 worker 线程跑**（GUI 只取设置快照，弹窗在 `finished` 之后） |
| **工具根自动探测** | ✅ 设置项 → 环境变量 `MCUPACK_TOOLS_ROOT` → 扫常见位置（含 `sdk/gcc-*` 即命中） |
| 单测基线（Qt Test + ctest） | ✅ **23 个用例组全部通过（ctest 23/23）、1 skip**（toolcenter 的 aria2 真进程用例在 aria2c.exe 缺席时 QSKIP）（domain 40（A12 页对齐 +1 / A8 自动武装真值表 +2 / i18n 语言解析+.ts 完备门禁+.qm 端到端 +3）/ **partition_upgrade 10**（Trae 需求⑦ 结构升级纯规则：结构分类 / 升级校验 / 用户代码迁移计划）/ **project_layout_record 7**（Trae 需求⑦ 第 4 项：layout 段纯函数读写/比对 + schema 前向兼容）/ **file_ops 7**（Write/Move/Delete 事务 + 失败回滚）/ **upgrade_project 10**（结构升级编排端到端，含 PARAM 运行期表与孤儿生成物清理）/ **build_upgrade_artifacts 7**（真实生成物最小变换 + PARAM 三件套 + 接编排层跑完整升级）/ **upgrade_dialog 6**（独立结构升级对话框 offscreen 接线，含参数区复选框）/ generator 72 / settings 16 / pack_locator 10 / debugserver 29 / probedetector 19 / locator 9 / renderer 25（A12 驱动错误位 +1）/ **core_profile 19** / usecases 27（M8 诊断包打包/脱敏/非法路径 +3）/ settings_ui 7 / layering 12 / partition_page 11 / project_page 8 / packstore 23 / toolcenter 10 / **serial_pane 13**（v2.66 M45 补全：时间戳 + 拔出探测；复核后 +1 例拔出状态行合并回归，11 slot + init/cleanup）；计数统一取 Qt Test 的 `Totals` 行、含 init/cleanup；v2.70 按实跑修正 generator 69→71、debugserver 27→29；v2.72 再核 generator 71→72（A9 报告注入用例）、renderer 21→24（A10 注入回归 + 既有补例）、layering 10→12（A9 无进程断言 + A15/A16 边界断言）、domain 34→35 / renderer 24→25（A12 Flash 页对齐与驱动错误位）、usecases→27（M8 诊断包 3 例））；`debugserver` 29 例里**只有 2 例真起 `cmd` 假 server**（ready+回收 / 静默超时+回收），其余是纯函数与幂等断言；`core_profile` 覆盖 CM3-F1 与 CM4-F4 两个真档案 + 假档案（零改动换内核）；夹具已入库 `tests/data/`；`PackArchive`/`PdscReader` 三道上限各有判红用例；`settings_ui` 用 offscreen 平台**真建控件树**（真 setValue / 真 apply → 读 `SettingsStore` 断言字段落地），`layering` 扫源码断言分层并做过反向验证（注入一条 coreplugin include 立刻红），其中的 `noGodClasses()` 还断言「任何类公有方法 ≤ 12」（反向验证：给 `LogOptions` 注入 13 个假方法立刻红）；`tests/host_sim -Clock` 真跑时钟失败分支 |
| **boot+app 多 target 生成（v2.58 M70-④）** | ✅ 分区布局含 BOOT+双 App → 单工程三目标 boot/app_a/app_b（各链各的 ld，app_a 输出名=工程名接上 F5）；boot 跳转前全量清理（SysTick/NVIC/RCC 外设时钟/时钟树回 HSI + FAULTMASK/CONTROL/PRIMASK 复位态）——与实跑参考工程序列对齐；用户代码只放 src/boot/ 与 src/app/ 两个目录 |
| **分区工程调试三件套（v2.59：M70-⑤-a/b/c）** | ✅ ①F5 软启动进 app：`monitor reset` 停住后从 `__MCUPACK_ACTIVE_BASE` 拨 SP/PC 等价干净上电，绕开板上 boot 的旧参数表（修真机「烧录成功但进不了 main」——boot 按旧表跳去别的槽，断点永远等不到）；②分区页编辑全表联动重排：拖边界/改容量旋钮实时重算（非 param 行紧贴前一行、param 行贴顶）；③多 RC 调试目标：多 target 工程出「主应用 / boot / app_b」三套运行配置，Run 工具栏下拉切换（QtC 原生惯例），调 boot 复位直达、调各 App 槽按各自 ld 锚点软启动。v2.60 修真机根因：gdb 里 `__MCUPACK_ACTIVE_BASE` 是 extern 对象（内容=向量表首字），注入必须 `&` 取址再解引用——原表达式双重解引用静默失效，app_a 能进 main 只是 boot 按旧表恰好跳到它的假象（真机复现：暂停时 PC 落 OTA_A；gdb 批处理复现 → Cannot access memory at 0x20010000 → 修正后 app_b main 断点命中闭环） |
| **tick 带槽名 + 调整分区菜单（v2.61：M70-⑤ 收尾）** | ✅ ①同代码双槽一眼分槽：CMake 给每 target 注入 `MCUPACK_SLOT_NAME`（boot/app_a/app_b 各指各的分区真名），main.c 的 tick 打印 `[OTA_A] tick` / `[OTA_B] tick`（`#ifdef` 兜底，host_sim 与老工程不受影响）——共享 src/app/main.c 不再靠诊断行/线程地址猜槽位；②工具 → MCU Pack → 「调整分区…」：已有工程可视化改分区几何（复用 PartitionPage 拖动+全表联动，结构锁死——数量/类型/启动镜像不变，增删分区引导重新生成），只重写「请勿手改」生成物（多 target 五件：三 ld + partitions.h/.c；单 target 三件），用户代码零接触；完成提示带「分区几何是编译期事实，boot+app 全部重烧才一致」 |
| **调试期外设冻结（v2.62：M48）** | ✅ `SystemInit` 末尾无条件置 DBGMCU 冻结位：F1 在 `DBGMCU->CR`（IWDG/WWDG/STOP/STANDBY 四位全在 CR）、F4 看门狗两位在 `DBGMCU->APB1FZ` + 低功耗两位在 CR——修「断点一停核心，IWDG/WWDG 照跑几毫秒就复位，现象像调试器坏了」；这些位只在调试器挂上时生效，正常运行零影响、无需任何配置开关。host_sim 新增 dbg-freeze 场景断言四位、test_core_profile 四处断言（F1 reachable/fallback、F4 reachable/fallback） |
| **C++ 工程变体（v2.63：M49）** | ✅ 向导工具链页/设置页加「语言」下拉（默认 C，`gen/language` 持久化，mcu_project.json 落 `language` 供重新生成还原）；`--cpp` 时 main 换 `.cpp`、`project(LANGUAGES C CXX ASM)`、用户区 glob 加收 `*.cpp`（与 `.c` 并存可混编），startup/system_clock/syscalls 等生成物保持 .c；四套 main 模板 + boot 样板的跨文件符号声明区统一包 `#ifdef __cplusplus extern "C"`；链接期 `__libc_init_array` 跑静态构造（`.init_array` KEEP 自 v2.31 就位），C++ 标准钉 gnu++17 + `-fno-exceptions -fno-rtti -fno-use-cxa-atexit`（工具链文件）；真编译门新增 reg-cpp / hal-cpp 组合，host_sim 对 main.cpp 用 /TP 编验证 guard 真实生效 |
| **界面语言 i18n（M9，2026-11-18）** | ✅ 中文为 tr 源语言、零代码 churn：`tools/i18n_update.py`（lupdate + context 归一化——`Tr::tr` 运行时 context 是宏参数 `QtC::McuPack`，lupdate 词法记录的 `Tr`/`McuPack::Tr` 在脚本里合并对齐，翻译才能被 QTranslator 加载）产出 `src/i18n/mcupack_en.ts`（613 串 / 24 context 全量英译，`tools/i18n_apply.py` 回填并校验 %1 占位符一致），CMake `lrelease` 出 .qm 经 `qt_add_resources` 挂 `/i18n` 前缀进 DLL；设置项 `McuPack/General/language`（system/zh_CN/en，环境页下拉，重启生效），插件 initialize() 按设置装 QTranslator（zh 免加载）；顺带修 i18n 前置缺陷：ui/ide 126 处中文 `QStringLiteral` 转 `Tr::tr`（tab 标题/工具提示等此前不可翻译），4 个缺 `Q_OBJECT` 的类补上（否则 tr() context 落 "QObject" 永远加载不到）；test_domain +3（语言解析 / .ts 无 unfinished 门禁 / .qm 加载端到端）；生成工程模板里的中文注释不进 .ts |
| **远端 CI 骨架（M11b，2026-11-18）** | 🟠 骨架已落地、待配自有 Windows 主机：`.workflow/MasterPipeline.yml`（push master → shell@agent 跑 `build.ps1 -Clean -Test` + `mcupack_packs` 冒烟 + 上传 dll），`build.ps1` 已参数化（`MCUPACK_*` 环境变量覆盖 VS/SDK/Qt/QtC/路径默认值，本机零变化重建已验证）。Gitee Go 公共 runner 是 Linux 编不了 MSVC+QtC 插件，需在 Gitee Go 接入 Windows 自有主机、把 `hostGroupID` 占位符与 `variables` 路径换成实际值；assets 不入库故默认 `-NoCompile -NoSim`。YAML 结构/变量一致性离线校验通过、冒烟命令本机退出码 0；真正 push 触发待自有主机就位 |
| **串口 printf 终端（v2.64：M45）** | ✅ 输出窗格新增「MCU 串口」（Core::IOutputPane，与编译输出并列）：串口底层走 QSerialPort（ReadOnly 8N1，QtC bin 缺 Qt6SerialPort.dll → setup.ps1 自动部署 + 仓库备件）；infra/serial 的 ISerialLink 抽象 + FakeLink 注入（CI 无真 COM 也能断言渲染/落档/截断），QSerialPortLink 本体由真机验收兜底；行缓冲攒到 '\n' 才解码上屏（UTF-8 跨 readyRead 拼行、剥 CR、无换行 4KB 保尾）、回显 QPlainTextEdit 环形 20000 块；端口/波特率记忆进 SettingsStore（serial/ 分组）；test_serial_pane 四例（跨 chunk 拼行、连接回写+重建回填、长行限界、环形截断），ctest 跑 IDE 库测试需链 mcupack_ide+mcupack_ui 且运行期把 QtC bin/plugins 追加到 PATH 尾部（QtC 自带 Qt 6.11.2 不能压过编译用的 6.11.3） |
| **串口诊断与健壮性（v2.65：M45 后半）** | ✅ ①QSerialPort 错误逐码映射中文（`serialErrorText`，设备不存在/权限拒绝/拔出/读写错/超时…未知码带原话兜底），读/写 IO 错同参数**自动重连一次**（成功发人话提示，失败走拔出收口），拔出=close+状态行提示；②「MCU 串口」窗格 **30ms 批量上屏**（QTimer debounce，bytesReceived 只攒不画，参考 smalleryuan/serial-port 同参，不改主线程模型）；③工具行加**文本/HEX 显示模式**（HEX 两位大写空格分隔、不走行缓冲，切换即落档 `serial/lastDisplayMode` 重建回填，不重放历史）；④窗格内**灰色状态行**：`[已连接 COM5 @115200]` / `[已断开]` / `[连接失败：…]` / `[串口错误] …` 一行说清；test_serial_pane 4→9 例（攒批窗口、hex 渲染、状态行、模式记忆、逐码映射） |
| **串口时间戳 + 拔出探测（v2.66：M45 补全 §6.6.12）** | ✅ ①工具行加「时间戳」复选框（默认关，`serial/showTimestamp` 记忆回填）：文本模式每行行首 `HH:mm:ss.zzz `（戳值=flush 时刻，30ms 攒批内同戳接受）、HEX 模式每批首行一戳；只在显示时加不进缓冲，不重排历史；②修 v2.65 真机验收发现的「拔 CH340 窗格毫无反应」——Windows 对 USB CDC 静默移除不发 ResourceError：`QSerialPortLink` 连接中启 1s 轮询端口名单，消失=`[串口错误] 串口设备已消失（已拔出）`+自动断开；ResourceError 迟到回声加防重复护栏 |
| **评审 A2 处置：`--run` 复位运行判据（v2.67：§6.6.13）** | ✅ 修评审 P0「J-Link/pyOCD 的 `mcupack_debug --run` 必然超时返回 3、成功分支是死代码」：`gdb -batch` 发完 `continue` 后目标持续运行、进程不会退出，旧实现却拿「进程退出」当判据。新增 infra 纯函数 `evaluateFlashRun`（成败只看输出证据：连上 server + `Loading section`/`Transfer rate` + 无失败行；`MIS-MATCH`/连接断开/`Error writing` 一票否决，证据不足报人话不静默成功）与 `flashRunGdbWaitMs`（3~8 s 攒输出窗口，默认 30 s 不再白等）；CLI 超时在 `--run` 下属预期，kill 后补读 stdout 防丢输出。**三后端方言命令序列本版不动**——去掉阻塞式 `continue` 需真机验 `monitor go`/`detach` 的 resume 语义，留下一版带 DWT/串口计数验收再收口。`test_debugserver` +1 例（成功/--no-load/MIS-MATCH/连接断开/空输出/源码 warning 不误伤/窗口边界）；评审缺陷处置进度台账见《源码评审与重构规划 v1》附录 E |
| **评审 A3 处置：F5 调试设置不再说谎（v2.68：§6.6.14）** | ✅ ①`timeoutSec` 真接线：F5 连接命令序列抽成 infra 纯函数 `buildF5ConnectCommands` + `clampRemoteTimeout`（0/负数回落 30、合法值钳 [1,600]），替换硬编码 `set remotetimeout 30`，复位类型/擦除/校验一并进同一份事实；`test_debugserver` +1 例含**逐字节回归基线**（默认输出与 v2.67 完全一致，改超时只动第一行）；②`runAfterFlash` 不再静默忽略：F5 遇「复位运行（纯烧录）」给显式冲突指引，Run 页 tooltip 写明适用范围（真接线依赖未真机验收的 breakOnMain / resume 语义，留项）；③`freezeWatchdog` 三后端均未接线 → Settings 复选框置灰 + tooltip，值仍读写保留兼容；④补齐单测明细里漏列的 `serial_pane 10`。不支持矩阵见 §6.6.14，台账见评审文档附录 E |
| **评审 A4/A5 处置：日志解码 + 回收链有界化（v2.69：§6.6.15）** | ✅ A4：`infra/debugserver` 新增 `splitCompleteByteLines`（字节层按 `\n` 切完整行，防 `QProcess` 分块把 UTF-8 汉字劈成两半）+ `decodeServerLine`（严格 UTF-8 往返校验、非法序列回退本地代码页、只在首次提示解码器），`pumpOutput` 改走字节缓冲，替掉 `fromLocal8Bit` 硬解 utf-8 输出导致的中文乱码；`test_debugserver` +2 例（跨块拼行 / GBK 回退 / ASCII / BOM / CRLF / 多行尾巴）。A5：**回查发现评审前提已过时**——`DebugServerSupervisor` 只在 CLI/测试实例化，IDE 的 F5 由 QtC 自管 server，"停止冻结 GUI"不成立；但 `QProcess::execute(taskkill)` 无超时 + 三段 `waitForFinished` 累计 6 s 确实拖慢 CLI 退出 → 改有界回收（taskkill 500 ms + 800/500/300 ms，总 ≤2.1 s），**保留同步回收契约**防孤儿（既有 `supervisorReportsReadyThenReaps` 断言 stop 后进程消失）。台账如实记 A5 为部分处置（`stop()` 未改成立即返回） |
| **评审 A7/A19 处置 + 真机验收手册（v2.70：§6.6.16）** | ✅ ①A7：`python exec(open(r'%1'))` 内插脚本路径（单引号 / 反斜杠 / 换行会断句且 watcher 静默失效）→ infra 纯函数 `pythonPathLiteral` / `buildGdbPythonScriptCommand` 走十六进制字面量由 Python 还原，F5 补存在性校验与提示；②A19：`toU32` 非法值不再静默变 0 → `readU32Field(U32FieldSpec)` 缺键兼容旧工程、显式非法值报 `link.stackSize` 人话并置 `valid=false`；③A4 同类残留：CLI 4 处 stdout 解码改 `decodeProcessOutput`（逐行 UTF-8 优先 / GBK 回退 / 末尾不丢）；④唯一卡真机的 A2/A3/A5 剩余项整理成 §6.6.16.2 验收手册（测试固件 + 5 步 + 观测→代码决策判定表 + 三后端记录模板）；A7 的脚本资源化仍留 M2；A8 interrupt 改造已于 2026-11-18 完成（事件驱动：`BreakpointArmPolicy` 纯决策 + `McuBreakpointArmer` 听断点 model.rowsInserted 走 `handleExecInterrupt()` 主动停一次；gdb 脚本瘦身为纯 stop hook 只做 tracepoint→真断点落地；自动续跑改 `McuPack/Debug/autoResumeAfterArm` 显式开关默认关；真机验停后保持暂停），`test_debugserver` +2 例、`test_generator` +1 例、`test_domain` +2 例（A8 真值表） |
| **L4 IDE 实测缺陷修复 + OTA 运行侧 v2（v2.70 后 11 个提交；manifest 仍 `2.70.0`）** | ✅ ①分区页：行号捕获过期 / `cellWidget` 不改 `currentRow` / `moveRow` 清 current 三连修复，`FocusIn` 选中 + `selectRow(to)` 焦点跟随，补删除按钮与「至少 1 BOOT + 1 App」守卫；②升级/调整分区：`completeChanged` 防抖刷新预览、删构建缓存 + CMakeLists 自愈段治 `ld: Invalid argument`、parse 兜底清理原生 RC、新增 PARAM 自动补 rt 实现件与 CMake 源、删除分区/孤儿生成物清理；③RWX 噪音：GCC ≥12.2 加 `-Wl,--no-warn-rwx-segments` 并给存量工程补段；④OTA 运行侧：表 v2（48B + attempts）、未确认镜像 3 次失败自动回退、App `confirm/switch_to` API、rt 源 boot+app 双侧挂载。**真机三项已验（2026-11-18 DAP@Air32F103xE/ZET6 兼容板，PC 落点判槽 + 表读回）**：①切镜像 active=OTA_A→PC 落 OTA_A 区、active=OTA_B→PC 落 OTA_B 区；②B_stuck(attempts=3)→自动回退 OTA_A 且表被改写为 active=OTA_A/attempts 重新计数；③App `confirm` 清零 attempts、`switch_to("OTA_A")` 改 active 且复位后跳 OTA_A。造表 magic 须按 u32(0x4D505452) 小端写 `52 54 50 4D`（非 ASCII "MPTR"）。存量工程需重新渲染生成物才吃到新语义 |
| 产物路径 | ✅ `.elf` 后缀由 `set_target_properties` 给定（工具链文件里设 `CMAKE_EXECUTABLE_SUFFIX` 会被 CMake 清掉）；Run 配置先问 `BuildTargetInfo::targetFilePath`，拿不到再退化试 `.elf`/无后缀。证据：`build stm32f103ze.elf:`（ninja）+ FileAPI `artifacts:["stm32f103ze.elf"]` |
| 用例层（§5.2） | ✅ `app/use_cases/`：`createProject`（含"哪个文件算工程"的规则）、`scanDevicePacks` / `loadDeviceIndex`、`runSelfCheck`（结论措辞与分级只在一处）。向导工厂、两个 pack 线程壳、菜单诊断、设置页诊断全部改成调它们，不是"建了没人用" |
| 生成器拆分（v2.31） | ✅ `project_generator.cpp` 1001 行按职责切开：编排 339（`app/project_generator`）、渲染 719（`app/project_renderer`，纯函数，输入输出全是值）、写盘 44（`infra/fs/file_writer`）。新增 `test_renderer` 6 例直接断言单文件内容（preset 的 MCU_USE_NANO、CMakeLists 的 ELF 后缀、ledPort 为空时不生成点灯代码），不再需要生成整个工程 |
| UI/IDE 分层 + 设置页拆分（v2.32） | ✅ `ide/wizard_factory`（`WizardFactoryAdapter`）与 `ide/options_page`（`McuPackOptionsPage` + 内部 `OptionsPageWidgetAdapter`）两个适配器落地；`ui/` 里 IDE 头 include 从 6 处降到 **0 处**，`mcupack_ui` 不再链 `QtCreator::Core`（把纪律变成链接期检查）。设置页 `McuPackSettingsWidget` 585 → 172 行，五子页拆成 5 个 `SettingsTab` 子类（build/load/save 各自成对，556 行）；`QTemporaryDir + QSettings` 换成 app 层 `ScratchSettingsStore`（内存后端）。offscreen 控件测试当场抓出三个真 bug：开页即"有未保存改动"、load→save 把推导值固化成显式值、「探测」对 `sdk/gcc-12.3` 布局什么都不填 |
| `SettingsStore` 拆分（v2.33） | ✅ 按 §5.4 规则 1 裁定：不做豁免，**一组设置一个值对象**（5 个 `*Options` + 5 个分组类，各只有 `read()`/`write()`），`SettingsStore` 公有方法 **76 → 10**（只剩后端 + 键前缀 + 快照 + 信号）。显式值与有效值分成两套 API（`read()` 不推导，`EnvironmentSettings::toolsRoot()` 等四个访问器给业务代码用），根治 v2.32 抓到的「什么都没改、点 OK 就把推导值固化成显式值」；`write()` 只落与默认不同的字段，`rawPut` 把空值一律落成「键不存在」；整组写用 `SettingsBatch` 合并成一次 `changed()`（否则一次保存发 11 次信号、向导页刷 11 遍）。新增 `roundTripIsIdempotent`（干净存储 `read→write` 零键、写非默认只产生一个键、改回默认键消失）与 `noGodClasses()` 断言。单测 115→117 例，`McuPack.dll` 1397.5 KB |
| 插件入口只组装（v2.34） | ✅ §5.4 规则 5：`mcupackplugin.cpp` **271 → 140 行**。四个菜单动作（含两个 worker 线程的编排、`QMessageBox` 图标分级、`QFileDialog`）搬进 `ide/menu_actions`；解析结果的 5 行文案搬进 `app/pack_report`（纯函数，成功 4 行统计 + 摘要、失败只给一行错误，不再留「器件数：0」的空壳），入口只剩 new + register。新增断言 `test_layering::pluginEntryStaysAssemblyOnly()`：扫入口源码，出现 `QMessageBox` / `QFileDialog` / `EnvironmentCheckTask` / `PackParseTask` / `setOverrideCursor` / `new QThread` 即红；反向验证真注入一行 `QMessageBox` 立刻红（打印 `:18`、`:132` 两处命中）。单测 117→120 例，`McuPack.dll` 1401 KB |
| 向导生成去副作用 + 完成后自动打开（v2.36） | ✅ IDE 实测揪出两个真缺陷并修掉：①「覆盖现有文件」每次必弹——适配器 `generateFiles` 先写盘，而 Qt Creator `promptOverwrite` 只看盘上有没有文件。拆出 `ProjectGenerator::render`（纯内存清单不写盘），新增 `use_cases/render_project`，适配器改走渲染 + `GeneratedFile::setContents`，摘掉 `CustomGeneratorAttribute`（带它 writeFiles 反而跳过写盘）与 `ForceOverwrite`；②工程不自动打开——Qt Creator 20 基类不消费 `OpenProjectAttribute`，改调 `CustomProjectWizard::postGenerateOpen`。新增 renderProject 3 例（渲染后目录必须仍为空 / 非空目录放行且不动别人文件 / 失败不写盘），ctest 13 组全绿 |
| 内核档案抽取（M58 / v2.37） | ✅ 生成器去 F1 专用：`domain/core_profile`（`ICoreProfile` + `CoreProfileCatalog::forDevice()` 唯一选档案入口）+ `CM3F1Profile`（时钟树/GPIO/串口/内核参数从生成器搬进档案，M56 限时回退与 USART2 PPRE1 分频原样保留）；渲染器/preset 改收档案。`test_core_profile` 喂假 F4 档案证明产出随档案变、F1 寄存器一个不剩——加 F4 只加档案 + 注册一行、生成器不改（9 slot）。ctest 13→14 组 |
| 调试工具位置解析统一（v2.38） | ✅ 修「填了工具根、pyOCD 目录留空 → 诊断误报 pyOCD 未找到，探针项却真枚举到」的自相矛盾：新增 `Infra::resolveDebugServerExecutable`（显式目录 → `<toolRoot>/sdk/<tool>` → PATH），诊断三后端 / 向导 P5 红字 / `mcupack_debug` 共用一份，不再四处各查各的。回归 `resolverFindsToolRootSdkAndPrefersExplicitDir`（sdk 命中 / 显式优先 / 回落 / 不捏路径）。解锁真机 pyOCD 烧录（B2） |
| 探针枚举（M35） | ✅ `infra/probe/probe_detector`：`pyocd list` / SEGGER `ShowEmuList` 的输出由纯函数解析，**工具没装 / 明确报 0 个 / 输出认不出** 三种状态分开报；已接进环境诊断的 `probes` 项。本机实测：`pyocd: 没有可用探针（工具明确报告 0 个）` → 警告，提示上电接 SWD。J-Link 真跑路径未验（本机未装 SEGGER） |
| 真交叉编译门 | ✅ `build.ps1 -Test` 末尾会用夹具生成一份工程，真跑 `cmake` + `arm-none-eabi-gcc`，**必须有 elf 产出**（实测 35.9 KB）。ctest 全是生成文本断言，「少一张 `system_stm32f10x.h` 就编不过」这类问题它照不出来；`-NoCompile` 可跳 |
| Ctrl+R 调试链路（无硬件） | ✅ `mcupack_debug` + QEMU：`Breakpoint 1, main () at main.c:42`、`pc 0x80001b0`、`taskkill /F /T` 回收 server 与子进程，退出码 0。F5 已在 v2.40 走 Debugger 插件落地（见上） |
| 板级实测（德飞莱 LY-M3S / STM32F103ZET6，PE5 点灯 + USART1 打印） | ✅ `.hex` 15483 B / `.bin` 5480 B，基址 0x08000000 |
| 仿真冒烟（QEMU + 主机桩，无需硬件） | ✅ `scripts\qemu-run.ps1`：F100RB 在 `-M stm32vldiscovery` 3 秒跑出 437 行 tick；`tests/host_sim/run-sim.ps1` 在 PC 上跑生成工程的 `main.c` 与 `system_clock.c` 失败分支 |
| 新建工程向导 6 页（工程 / Pack 与器件 / 模板与时钟 / 工具链 / 调试 / 汇总） | ✅ P0-2 第 3~4 步（v2.20 + v2.22） |
| 芯片系列目录 + 自动 Kit 接管（v2.39 / M62） | ✅ `ChipCatalog` 把 pack 翻译成「ST · STM32F1 系列」（模板核过滤、跨包同名器件去重、异步加载不卡 UI）；向导完成后自动接管 BC 并补 CMake MakeStep（修「构建零反应」），`SetupLog` 落 `<项目>/mcupack/setup_log.txt`；改 BC 一律经事件循环轮询等解析结束（v2.39 实测闪退教训） |
| **F5 真调试（Debugger 插件 + gdbserver，v2.40 / P0-3 全部落地）** | ✅ 官方 When/Do 模式：起 gdbserver（就绪屏障=listening 行解析+超时兜底）→ debuggerRecipe(AttachToRemoteServer)，server 崩溃即中止；复位命令按后端方言解析（J-Link `monitor reset` 只认数字延时的坑真机定位）；kit 调试器自愈优先 gdb-py3；**真机验收通过**（pyOCD / J-Link 双后端） |
| **CM4/F4 内核档案（v2.41）** | ✅ `domain/cm4_f4_{profile,clock,uart,pins}` 注册进 `CoreProfileCatalog`——M58「加内核只加档案」兑现；生成链路去掉 F1 默认假设（内核开关取档案 `-mcpu`、F4 新式头布局、IRQ 头回退）；`chip_catalog` 修「高版本纯 Flash 算法包顶掉带设备头的包」的选包口径。F4 真机（STM32F407VG）已可 F5 调试 + 外设面板（见 v2.42 行），时钟树等外设行为未板测 |
| **调试链路增强（v2.42）** | ✅ `debugserver` 补 OpenOCD target/interface cfg 选型与 xpack `bin/` 布局；`app/svd_parser`（derivedFrom 继承）+ `svd_cache`（SVD 抽到 `<工程>/mcupack` 缓存）；浮动外设面板 / 调试视图 / 浮动工具条；调试启动喂 QtC 内置 Peripheral Registers + pyOCD 注入 DWT 运行时长观察。**真机复验通过（2026-11-13）**：STM32F407VG 上 F5 全链跑通，外设面板展开 GPIOA 实时寄存器值（MODER/ODR/AFRH…）、GPIOE ODR 挂观察，IDE 无崩溃（11-12 的两次崩溃未再复现） |
| Kit 接管收尾（v2.43） | ✅ 接管完成后活动 RC 钉到 `McuPack.RunConfig`（QtC 自动建的通用 CMakeRunConfiguration 不走 McuPack 调试 recipe，F5 会弹 "no GDB binary available"）；接管后切回编辑模式 |
| **P0-4 四套模板（v2.44：reg / SPL / LL / HAL）** | ✅ 同一 STM32F103ZET6 工程四套 `cmake --build` 真编译全过（reg 36.1 KB / spl 58.2 KB / ll 47.3 KB / hal 96.1 KB）。SPL 从 Keil pack 拷 StdPeriph 裁剪集（rcc/gpio/usart + 合成 conf 头）；LL/HAL 从 CubeF1 拷 Inc+Legacy+器件头进 `include/vendor/`（LL 四源 + `USE_FULL_LL_DRIVER`、HAL 七源 + 裁剪版 `stm32f1xx_hal_conf.h` + msp + SysTick tick）；Cube 资产目录解析兼容整包与拆分仓库两种布局（`--cube` / 向导 `tools/sdk/cube`） |
| **烧录擦除选项 + 闪烁修复（v2.45）** | ✅ 全芯片/区域擦除三后端贯通（向导 P5 + 设置页下拉，对标 Keil Utilities→Flash Download）：pyOCD 预擦除进程 `erase --chip`（带 uid 绕冻结版 GBK 崩溃，无 uid 自动扫探针兜底）、J-Link `monitor flash erase`（真机实证 V8.12g 已无 `monitor erase`）、OpenOCD `mass_erase`（前置 reset halt）；`--verify`（compare-sections）CLI+F5 双链路。闪烁根因：`delay(200000u)` 72 MHz 下 25 Hz 不可见 → `delay(SystemCoreClock / 32u)`（≈250 ms 半周期）；真机验收：DAP@F103ZET6 与 J-Link@F407VE 全片擦除→load→verify 全 matched→break main 命中，ODR 采样 `0x20→0x00→0x20` |
| **右键免 cmake + 外设勾选导入 + Run 页换调试器 + VTOR 修复（v2.46）** | ✅ ① `src/user/` 加 `.c` 自动进编译（CMakeLists `file(GLOB CONFIGURE_DEPENDS)`，`main.c` 挪 `src/user/`）；② 向导 P3 外设库勾选区（20 项，SPL 全集 24 对收口：rcc/gpio/usart 在基础集、misc 随行；SPL/LL/HAL 三套候选集按实盘资产），按勾选拷库源 + 补 conf 头/宏 + `mcupack/mcu_project.json` `peripherals` 段 + CLI `--peripherals`，真编译门新增 spl-peri/ll-peri/hal-peri 三组全过（58.4/47.5/96.3 KB）；③ Run 配置页随时改后端/探针/连接模式/擦除/校验，原子写回 `mcu_project.json` debug 段，F5 即时生效；④ M65 VTOR 写死修复：链接脚本 `__MCUPACK_ACTIVE_BASE` 锚点 + `SystemInit` 写 `SCB->VTOR`（原来写死 FLASH_BASE，分区 APP 中断全飞）。真机验收：DAP@F103ZET6 勾选 ADC/CAN/SPI 全片擦除→load→4/4 matched→命中 main；分区工程 APP 镜像 lma 0x08004000、断点处读 `0xE000ED08`=0x08004000 |
| **F4 全模板落地（v2.47：M67 第一站 + M66 家族化实战）** | ✅ `FamilyTraits` 家族特征表驱动（f1/f4：hal 前缀/分发头/Cube 仓库名/SPL 支持/AF 矩阵），模板工厂/外设目录/`resolveCubeDirs`/`missingAssets`/`cubeDeviceDefine`（F4 整线 define：STM32F407VE→`STM32F407xx`）全线参数化；SPL 对 F4 拒绝并报人话（F4 pack 无 StdPeriph_Driver）；外设目录 F4 版（SPL 整族置空、bkp 消失、fsmc→ll_fsmc、i2c 带 _ex、rtc 带 pwr_ex、cec HAL 在）；LL main F4 分支（GPIO 时钟走 `LL_AHB1_GRP1`、TX/RX 挂 AF7、四参 `SetBaudRate`+OVERSAMPLING_16）、HAL main F4 分支（`gpio.Alternate=GPIO_AF7_USARTx`、RX 走 AF）；分频表实盘核对 F1/F4 值一致共用；CubeF4 两仓库入库 `tools/sdk/cube`；`TemplatePage` 外设勾选区按器件家族重建；test_generator 新增 `generateF407Ve`/`splRejectedOnF4`；真编译门新增 **reg-f4/ll-f4/hal-f4/hal-peri-f4** 四组（共 11 组全绿，ctest 14 组全绿）；J-Link@STM32F407VE 真机验收通过 |
| **CM3/F2 内核档案（v2.73：§6.4.4 家族落地第二站）** | ✅ `domain/cm3_f2_{profile,clock,uart}` 注册进 `CoreProfileCatalog`（第三个档案、生成器一行没动）——M58「加内核只加档案」三度兑现。F2 与 F4 寄存器位域同代（GPIO MODER/OTYPER/AFR、时钟 PLLCFGR 的 M/N/P），GPIO/UART 工具复用 `cm4_f4_pins.h`；落地前先做离线真编译验证（F4 生成代码 + F2 原生头，唯一差异 F4 专属的 `PWR_CR_VOS`，F2 固定 120 MHz 档不需要）——同批验证证伪了"国产 F1 兼容芯片沿 cm3-f1 白名单放行"（Geehy 头是自有寄存器 API，见资产清单）。差异全部是参数：M3 无 FPU（soft/v7-m/nofp）、120 MHz 时钟树（HSE÷M×N=240÷P=2、FLASH 3WS、APB1÷2=60/APB2÷1）、evaluate 认 stm32f2xx.h/`STM32F2` 前缀（与 F4 的 `STM32F4` 第 7 字符互斥）；F2 无 Cube 拆分资产，LL/HAL 由 cubeDeviceDefine 为空自动拒绝（只做 REG）。test_core_profile +7 例（身份/门槛/GPIO/UART/时钟 8·12·16·25 MHz/HSI 回退/合成头）、真编译门新增 **reg-f2**（STM32F207ZG，pack 自带 system_stm32f2xx.h）；**真机未板测**——时钟树 120 MHz 与串口波特率为真编译验证，板上实测待有板后补 |
| **CM0+/Air001 内核档案（v2.74：§6.4.4 家族落地第三站）** | ✅ `domain/cm0_air001_{profile,clock,uart}` 注册进 `CoreProfileCatalog`（第四份档案，生成链路只动了「REG 设备头重定向」与「startup 按内核出核心异常段」两处——pdsc 的 air001xx.h include 了 pack 里不存在的 air001xx_hal.h，REG 的 main include/向量抽取/拷贝匹配统一换 air001_dev.h；M0+ 核心异常是 16 项布局（HardFault 与 SVC 之间 7 个保留），硬套 M3 会错位 3 个向量）。落地前先做离线真编译验证：生成形态 + Air001 原生头四源编译 0 警告 + 链接 ELF（armv6s-m）；HSI 24 MHz 固定档 + TRIM 从 0x1fff0f04 厂校区读入的模式由参考工程 air001_cmt2119a_ok 真机实锤；USART1=PA2/PA3 AF1、USART2=PA0/PA1 AF9 取自官方 Arduino core PeripheralPins.c。GPIO 位域与 F4 同代（MODER/OTYPER/AFR）复用 cm4_f4_pins.h，端口时钟在 IOPENR（G0 风）；只做 REG（器件名推不出 Cube define，LL/HAL 自动拒绝）。test_core_profile +6 例（身份/门槛/GPIO/UART 两方案/HSI 24M 时钟树/合成头）+ test_renderer startup 双布局槽 + test_layering 护栏；真编译门新增 **reg-air001**（AIR001Dev，LED PB0）。**真机未板测**——HSI 24 MHz 与波特率为真编译级验证，板上实测待有板后补 |
| **CM7/F7 内核档案（v2.75：§6.4.4 家族落地第四站）** | ✅ `domain/cm7_f7_{profile,clock,uart}` 注册进 `CoreProfileCatalog`（第五份档案，生成链路只动了「CMSIS Core 拷贝清单补 cachel1_armv7.h」与「FamilyTraits 认 STM32F7」两处）。落地前先做离线真编译验证：生成形态 + F746 原生头（stm32f7xx.h + STM32F746xx，DFP 2.13.0 从 keilpack.azureedge.net 直取）四源 -Wall -Wextra 0 警告 + 链接 armv7e-m ELF。三处真实差异全部实锤：216 MHz 必须 PWR **CR1** VOS Scale 1 升压（F4 是 CR）、FLASH ACR 只有 PRFTEN/ARTEN（无 ICEN/DCEN）、USART 是新式 **ISR/TDR/RDR**（F4 老式 SR/DR）——uartCode 必须另写。M7 DP FPU：fpv5-d16 hard（multilib thumb/v7e-m+dp/hard，本机 gcc-12.3 实存）；向量 16 项 v7-M 布局与 M3/M4 同（v2.74 布局表默认分支直接覆盖）；GPIO 与 F4 同代复用 cm4_f4_pins.h；时钟树 432 MHz VCO（HSE÷M×N=432÷P=2）、APB1÷4=54/APB2÷2=108、M56 双限时 + HSI 回退同构。pack 不带 CMSIS Core 头（从本地 sdk/cmsis 补，cachel1_armv7.h 顺带进清单）；LL/HAL 由 cubeDeviceDefine 为空自动拒绝（只做 REG，pack 带完整 CubeF7 资产可后续扩）。test_core_profile +7 例、test_renderer M7 等价锚点、test_layering 护栏；真编译门新增 **reg-f7**（STM32F746ZG）。**真机未板测**——216 MHz 时钟树与波特率为真编译验证，板上实测待有板后补 |
| **CM7/H7 内核档案（v2.76：§6.4.4 家族落地第五站）** | ✅ `domain/cm7_h7_{profile,clock,uart}` 注册进 `CoreProfileCatalog`（第六份档案，生成链路只动了「FamilyTraits 认 STM32H7 + key 反推 probe 补 h7→STM32H743ZGTx」两处，向量/设备头拷贝/IRQ 抽取全走 v2.74/v2.75 泛化路径零改动）。落地前离线真编译实验（tools/h7_exp）：H7 生成形态 + stm32h743xx.h 原生头（DFP 2.4.0，含设备头旧版）四源 -Wall -Wextra 0 警告 + 链接 armv7E-M ELF。七处真实差异全部实锤：480 MHz 必须 **PWR D3CR VOS0**（CR3 SCUEN 解锁供电配置 + 等 VOSRDY；H7 的 PWR **无时钟使能位**——APB4ENR 无 PWREN，F7 是 APB1ENR.PWREN 先开时钟）；PLL1 家族 **M-1/N-1 编码**（PLLCKSELR DIVM1 + PLL1DIVR N-1/P-1/Q-1/R-1，ST HAL 读回全部 +1U 实锤；VCO 960 MHz P=2，宽 VCO 档输入 2~16 MHz、N∈[8,420]，25 MHz 晶振 M=5/N=192 也有整数解）；总线分频挪进 **D1CFGR/D2CFGR/D3CFGR**（CFGR 里没有 HPRE/PPRE：AHB=240、APB1/2/3/4=120）；FLASH ACR 按 **ACLK** 查表 = LATENCY_4WS + WRHIGHFREQ_1（RM0433 表 17 原文实锤，240 MHz 边界非 rust-hal 表的 7WS）；DBGMCU 看门狗冻结位分裂（WWDG1→APB3FZ1、IWDG1→APB4FZ1，F4/F7 同在 APB1FZ）；USART 无 **TXE**（FIFO 版叫 TXFE，发送轮询另写）；USART2/3 时钟位在 **APB1LENR**（APB1 拆 L/H）、GPIO 端口时钟在 **AHB4ENR**；BRR 换算读 D1CFGR.HPRE + D2CFGR.D2PPRE1/2 实际位；HSI 回退基准 64 MHz。向量 16 项同 F7（零改动）；GPIO 位域同代复用 cm4_f4_pins.h（端口范围 A~I = LQFP144 真实端口）。test_core_profile +7 例、test_layering v276 护栏；真编译门新增 **reg-h7**（STM32H743ZGTx）。**真机未板测**——480 MHz 时钟树与波特率为真编译验证，板上实测待有板后补 |
| **CM0/F0 内核档案（v2.77：§6.4.4 家族落地第六站）** | ✅ `domain/cm0_f0_{profile,clock,uart}` 注册进 `CoreProfileCatalog`（第七份档案，生成链路只动了「FamilyTraits 认 STM32F0 + key 反推 probe 补 f0→STM32F030R8Tx」两处；设备头是"壳+分发"结构 stm32f0xx.h→stm32f030x8.h，双拷/向量抽取走 v2.76 泛化路径零改动）。落地前离线真编译实验（tools/f0_exp，DFP 2.1.1 从 keilpack.azureedge.net 直取）：F0 生成形态 + stm32f030x8.h 原生头三源（C 形态 startup）-Wall -Wextra 0 警告 + 链接 armv6S-M ELF。六处真实差异全部实锤：**Cortex-M0 没有 VTOR**（core_cm0.h 无该字段；Air001 是 M0+ 且设备头 __VTOR_PRESENT=1 才能写——SystemInit 不写 VTOR，单镜像向量表天然在 FLASH 基址，分区 App 场景 M0 靠 boot 拷贝向量到 RAM、REG 模板不生成该逻辑）；GPIO 端口时钟在 **AHBENR**（GPIO 挂 AHB2 总线但寄存器叫 AHBENR，非 Air001 的 IOPENR/F4 的 AHB1ENR）；USART 新式 **ISR/TDR**（与 F7 同代——F0 外设是新一代 USART，非 Air001/F1 的经典 SR/DR，writeBody 另写）；时钟树 48 MHz = HSI 8M ÷2（PLLSRC=0）×12（**PLLMUL12**，CFGR 老结构——PLL 全在 CFGR，非 F4 的 PLLCFGR/H7 的 PLLCKSELR）；FLASH ACR 只有 1 位 **LATENCY**（48M=1WS）+ PRFTBE（无 ICEN/DCEN/ARTEN/WRHIGHFREQ）；DBGMCU 结构体成员 **APB1FZ**（无下划线）+ 位宏 **APB1_FZ_\***（带下划线）、CR 有 DBG_STANDBY。单组 PPRE 在 CFGR 位 8..10（Air001 的 PPRE@12）；USART1=PA9/PA10 AF1、USART2=PA2/PA3 AF1（stm32duino F030R8T PeripheralPins.c 实盘）；define 是 STM32F030x8 风格（同 F1 时代命名）。只做 REG（pack 不带 HAL/SPL 源，LL/HAL 自动拒绝）。test_core_profile +6 例、test_layering v277 护栏；真编译门新增 **reg-f0**（STM32F030R8Tx，LED A5）。**真机未板测**——48 MHz 时钟树与波特率为真编译验证，板上实测待有板后补 |
| **CM0+/G0 内核档案（v2.78：§6.4.4 家族落地第七站）** | ✅ `domain/cm0_g0_{profile,clock,uart}` 注册进 `CoreProfileCatalog`（第八份档案，生成链路只动了「FamilyTraits 认 STM32G0 + key 反推 probe 补 g0→STM32G071RBTx」两处；设备头是"壳+分发"结构 stm32g0xx.h→stm32g071xx.h，双拷/向量抽取走 v2.76 泛化路径零改动）。落地前离线真编译实验（tools/g0_exp，DFP 1.4.0 从 keilpack.azureedge.net 直取，新版 1.6.1/1.5.x 已移除设备头）：G0 生成形态 + stm32g071xx.h 原生头三源（C 形态 startup）-Wall -Wextra 0 警告 + 链接 armv6S-M ELF 900B。七处与 Air001/F0 的真实差异全部实锤：**PLL 在 RCC_PLLCFGR 且编码三方向**——PLLM 写 M-1（HAL 读回 +1U）、**PLLN 写直接值**（HAL 读回原值不 +1，与 H7 的 N-1 相反！）、PLLR 写 R-1 + PLLREN@28 使能位（VCO out 96~344 MHz、N∈[8,86]，64 MHz = HSI16 ÷1 ×8 ÷2，官方 UM DM00451807 达标解同款）；SYSCLK **5 值编码** HSISYS=0/HSE=1/PLLRCLK=2/LSI=3/LSE=4（SWS 同序 0x00/0x08/0x10，pack 头无具名宏用位段组合）；CFGR HPRE 4 位@8、PPRE 3 位@**12**（F0 的 PPRE@8 位置不同）；FLASH ACR 3 位 LATENCY（**64 MHz=2WS**，官方 UM 实锤）+ PRFTEN；调试外设叫 **DBG**（不叫 DBGMCU——G0 器件头里 DBGMCU_TypeDef 不存在！），成员 APBFZ1/APBFZ2 + 位宏 DBG_APB_FZ1_DBG_\* + CR 有 DBG_STANDBY；**PWR 复位默认即 Range 1**（RM0444 PWR_CR1 复位值 0x208 → VOS=01b，64 MHz 就绪——固定档不碰 PWR），HSI 16 MHz 固定、无厂校 trim 软件读取（异于 Air001 的 ICSCR 读入）；端口时钟在 **IOPENR**（Air001 同款），外设时钟寄存器改名 **APBENR2/APBENR1**（USART1→APBENR2、USART2→APBENR1，非 F0 的 APB2ENR/APB1ENR）；USART 无裸 TXE——发送轮询位叫 **USART_ISR_TXE_TXFNF**（TXFIFO not empty 合并位）。M0+ 有 VTOR（core_cm0plus.h 有该字段）→ SystemInit 写 SCB->VTOR = 0x08000000（与 Air001 同口径，与 F0 的 M0 相反）。端口范围 **ABCDF**（G071RB 无 GPIOE）；USART1=PA9/PA10 AF1、USART2=PA2/PA3 AF1（stm32duino G0 variants PeripheralPins.c 实盘）。只做 REG（pack 不带 HAL/LL 源，自动拒绝）。test_core_profile +6 例、test_layering v278 护栏；真编译门新增 **reg-g0**（STM32G071RBTx，LED A5）。**真机未板测**——64 MHz 时钟树与波特率为真编译验证，板上实测待有板后补 |
| **CM23/GD32E23x 内核档案（v2.79：§6.4.4 家族落地第八站）** | ✅ `domain/cm23_gd32e23_{profile,clock,uart}` 注册进 `CoreProfileCatalog`（第九份档案，**本项目第一个非 ST 寄存器 API 档案**：GD32E23x 全部外设寄存器是 GD 宏式——REG32(base+offset) 函数宏 + 位宏，无 RCC->/USART-> 结构体写法；与 APM32E1 证伪不同，这次明确按 GD 宏式写专属三件套，GPIO/UART 行不复用 cm4_f4_pins.h）。落地前离线真编译实验（tools/gd32e23_exp，DFP 2.6.0 从官网 gd32mcu.com AddOn 直链取）：GD 宏式生成形态 + gd32e23x.h 原生头三源（C 形态 startup）-Wall -Wextra 0 警告 + 链接 940B armv8-m.base ELF（`__ARM_ARCH_8M_BASE__` 且无 `__ARM_FP` 实锤 nofp 目录）。七处真实差异全部实锤：**内核 M23**（core_cm23.h、armv8-m.base、无 FPU/MPU/TrustZone，multilib thumb/v8-m.base/nofp；**有 VTOR**——SCB->VTOR 写 0x08000000 与 Air001/G0 同口径）；**startup 核心异常 16 项 = M0+ 布局**（HardFault 与 SVC 间 7 保留，v2.74 布局表加 cortex-m23 行——硬套 v7-M 会错位 3 向量）；时钟 **72 MHz = HXTAL 8M ×9**（RCU_CFG0：PLLMF 5 位编码 = **倍频-2**（MUL9=7）、PLLSEL@16、PLLDV@31 清零；SCS 3 值编码 IRC8M=0/HXTAL=1/PLL=2；官方序列 AHB 先 DIV4 低速保护、切 PLL 后 RCU_MODIFY_UP_2 逐步 DIV2→DIV1 提速；APB1=APB2=DIV1——GD32E230 无 F1 的 APB1 36M 上限）；FLASH 等待寄存器叫 **FMC_WS**（WSCNT 3 位@0..2、72M=2WS + PFEN@4 预取，非 ST 的 FLASH_ACR）；调试外设是宏式 **DBG_CTL0/DBG_CTL1**（位宏带下划线 _HOLD，无结构体）；GPIO：模式 2bit/pin 在 **GPIO_CTL**（IN=0/OUT=1/AF=2/ANA=3）、上下拉 GPIO_PUD、AF 4bit/pin 在 **GPIO_AFSEL0/1**（pin<8→AFSEL0）、翻转用 **GPIO_TG**（寄存器式翻转）、端口时钟在 **RCU_AHBEN**（PAEN@17/PBEN@18/PCEN@19/PFEN@22——端口 A/B/C/F）；USART：USART0 在 RCU_APB2EN@14、USART1 在 RCU_APB1EN@17，发送轮询位 **USART_STAT_TBE@7**（经典 SR 风格）、数据口 **USART_TDATA/USART_RDATA**（分离寄存器）、16 过采样 USART_BAUD = (uclk + baud/2)/baud（官方 usart_baudrate_set 实锤）、位名 UEN/TEN/REN；引脚实盘（GD32E230 datasheet AF 表括号编号）：**USART0=PA9/PA10 AF1、USART1=PA2/PA3 AF4**（部分博客写 AF1 是错的，以 datasheet 为准）。设备头是"壳 + 全家桶"：gd32e23x.h include gd32e23x_libopt.h（在 pack Device/Template，不在 Include）→ **FamilyTraits.extraHeaderDirs 补拷** Template + Peripherals/inc 两目录（拷贝机制首用，v2.74 重定向先例后的第二个"头不齐"处理）。软复位工况按官方 SystemInit：SCSS=PLL 时先降速再切回 IRC8M。只做 REG（GD 固件库是自有 API 体系，模板不兼容，LL/HAL 自动拒绝）。test_core_profile +6 例、test_layering v279 护栏（GD 宏式锚点五处）；真编译门新增 **reg-gd32e23**（GD32E230C8T6，LED PC13）。**真机未板测**——72 MHz 时钟树与波特率为真编译验证，板上实测待有板后补 |
| **Keil 配置缺口收口（v2.48：M64 六项 + M63 烧录第二期）** | ✅ M64：用户宏/头目录（P4 输入 + pdsc define 合并去重）、警告等级四档进 preset `MCU_WARN_LEVEL`、RAM 覆写（只许缩，放大忽略+警告）、IRAM2 勾选落 `RAM2` 区 + `.data2/.bss2` 段并追加拷贝/清零表项、附加链接参数 `MCU_EXTRA_LINK_FLAGS` + `.noinit (NOLOAD)` 段恒出；M63：Run 页「下载后（停 main/复位运行）」「复位类型」下拉 + CLI `--run/--reset-type`，F5 同样注入复位类型命令（pyOCD 复位类型置灰）。ctest 14 组全绿（新增 3 slot）、真编译门 13 组全绿（含 m64-f1 werror/m64-f4 RAM2）；真机：J-Link@F407VE `--run` 烧完复位运行 + `--reset-type hw`，DAP@F103ZET6 回归通过 |
| **分区可视化与 Boot/App 分区工程（v2.49：M68-①②）** | ✅ ① 向导 P3 新增拖动分区条（`ui/wizard/partition_bar` 自绘控件）：Flash 代码区画成一条，boot/app/param 三色块 + 空隙灰色，拖边界 1KB 对齐（表格大小列是 KB 旋钮，512B 边界经 KB 取整会漂移）、邻接块粘连联动、点击块选中表格行；表格仍是唯一事实，合法性仍由 PartitionLayoutValidator 把关。 v2.57 尾款：拖动中 liveBlocks() 活尺寸实时重绘（容量跟手，不等松手）+ 跟手容量牌 + 「启动镜像」下拉写清 BOOT=引导/App=应用落槽的口径。② `src/partitions.h` 升级（"MPTB" magic/kind 宏/`mcupack_partition_t` 表类型，boot/app 共享同一份事实）+ 新生成 `src/partitions.c`（`__attribute__((used, section(".partition_table")))` 常量定义，ld 恒出 `.partition_table` 段 KEEP 防 GC）；activeImage=Boot 时 main.c 换 boot 跳转样板：关中断→分区表找第一个 App→校验 SP/Reset 向量→`SCB->VTOR`→`__set_MSP`→跳转，不过关 `boot_fail` WFI 死循环。ctest 14 组全绿（partition_page 9 slot，新增真拖用例）、真编译门 14 组全绿（新增 m68-boot-f1，boot.elf 22.7KB）；真机：DAP@F103ZET6 **boot→app 接力**（boot 全片擦→app 扇区擦保 boot→continue 经 boot 跳转命中 app main，`--no-load` 复位链路复验再次命中）、J-Link@F407VE boot 工程全片擦→load→4/4 matched→break main 命中 |
| **Pack 在线商店第一期（v2.51：M69-①）** | ✅ 在线下载与落库闭环：`infra/pack/pack_index`（Keil `index.pidx` 解析 + `<packsRoot>/store` 缓存，24h 新鲜度按 mtime、强制刷新重下）、`infra/net/pack_downloader`（QNetworkAccessManager 单连接；**https-only 强制**（回环 http 豁免=明说的单测通道）；离线直接拒绝报人话；2GB 上限 readyRead 前把关；超时/网络类错误重试 3 次）；校验链 F.2（大小==索引声明→zip 可开→findPdsc→pdsc 可解析→sha256）任一失败拒绝入库且缓存即删；落库 `packs/<vendor>/<pack>/<version>/` 版本目录并存不覆盖 + `store/installed.json` QSaveFile 读改写；商店对话框（刷新/关键字过滤/树列表 状态=已装·可更新·最新/进度条/「手动 URL…」「从本地文件安装…」兜底）+ 向导 P2「在线下载…」装完自动重扫。ctest **15 组全绿**（新 test_packstore 10 例：QTcpServer 同进程本地 HTTP 夹具 + QZipWriter 造坏包）、真编译门 **15 组全绿**。实测坑：QThread 对象活在主线程，run() 里的事件循环必须用线程内 ctx 收 queued 信号否则卡死 |
| **下载加速与健壮性 + 工具链下载中心（v2.52：M69-②）** | ✅ ①镜像降级链+加速前缀：`PackDownloader::downloadUrls` 多候选逐源尝试（官方→加速前缀改写，`candidateUrls` 只对 github.com/objects.githubusercontent.com 套前缀，前缀本身必须 https），全部失败错误串拼各源原因；设置页「GitHub 加速前缀」输入框（原 mirror 枚举占位改存前缀，老值读入归零）。②代理表单：NetworkOptions 补 proxyHost/proxyPort，manual 时显示两行并映射 QNetworkProxy（none→NoProxy / system→默认），修掉 v2.51「manual 落 system」欠账。③双连接 Range 续传：首响应声明 Accept-Ranges 且 ≥8MB 时拆前后两半并行（分片流式落 QSaveFile，进度按两片之和、上限按全文件把关），任一半失败/长度不符/合并失败整体退回单连接重走（不计最终失败、不二次升级）。④aria2 引擎 `infra/net/aria2_downloader`：RPC 优先（随机端口+随机 secret、addUri 一次提交官方+镜像 URL 数组、tellStatus 轮询、完成即杀进程）→CLI 退化（-x/-s/-c 摘要行解析）→回退 Qt；≥50MB 且 aria2c 可解析（显式路径→tools/sdk/aria2→PATH）才启用；URL 一律 QProcess 参数数组、不开 allow-origin、不监听 0.0.0.0。⑤工具链下载中心 `app/tool_catalog` + `ui/tool_center_dialog`（工具→MCU Pack→工具链下载中心…）：七工具清单、GitHub Releases API 查最新版（限流/缺资产报人话）、本地版本探测复用 ToolchainProbe/既有 resolver、下载走降级链引擎、zip 解压进 tools/sdk（zip-slip 防护）、J-Link 仅官网链接、离线整页降级手动安装。ctest **16 组全绿**（test_packstore +4 例：加速前缀改写/降级链换源/双连接合并/服务器造假回退；新 test_toolcenter 9 例，aria2 真进程用例缺席即 QSKIP）。实测修掉：404 属内容类错误不该吃重试（枚举边界 UnknownContentError→ContentAccessDeniedError）；分片进度双重计数（downloadProgress 与 readyRead 对同一批字节各记一次） |
| **引擎选择器收口 + mdwpack 无器件包提示（v2.53：M69-② 尾款）** | ✅ ①统一引擎选择器 `infra/net/download_engine`：`chooseDownloadEngine` 纯函数收口 v2.52 散在两处的判定（expectedSize ≥50MB 且 aria2c 可解析→Aria2 并附在位路径；否则 Qt 原生自带 ≥8MB 双连接升级；未知大小一律 Qt），加速前缀候选改写一并返回；PackStoreTask 在线下载与工具链下载中心共用。②mdwpack 类无 `<device>` 包（驱动/中间件包，商店里存在）：`PdscReader::parse` 不再把 0 器件当解析错误，安装照常落库但 `InstallPackOutcome.warning`「该包不含器件描述（驱动/中间件包）…」透传 PackStoreTask → 商店完成提示（**不静默**）；本地 pack 扫描状态列 / 向导选包 / 生成器 0 器件拦截同口径人话。ctest **16 组全绿**（test_packstore +2 例：引擎选择纯函数 / 无器件包装成功+警告）、真编译门 **15 组全绿**（真编译步骤限 -j2：机器内存紧张时 HAL 大文件并发 cc1 OOM，编译门要确定性） |
| **OTA 第一期：A/B 槽更新（v2.56：M70-③）** | ✅ §6.4.5 尾定盘兑现（不改 boot 代码）：①domain 纯函数 `rt_table`——`assembleRtRecord` 拼 40 字节记录（MPTR/seq/active/CRC 小端，CRC-32 同源 0xEDB88320）、`decodeRtRecord` 三关解码、`chooseRtSlots`（seq 带符号差取最新，写槽=最新^1、全无效写槽 0/seq=1）、`rtSlotSize(deviceName)`（F1 HD/XL/CL 2KB 其余 1KB，密度位规则与生成器 #if 同条件）。②烧镜像方言进 debugserver：pyocd flash -a（实测冻结版 pyocd 无 --address 选项）/ OpenOCD 单进程 flash write_image erase+verify_image / J-Link commander loadfile+verifybin（`resolveJlinkCommanderExecutable` 与 GDB server 同口径）。③mcupack_debug 两模式：`--flash-image <bin> --address`（不起 gdb，探针直写+verify）、`--read-memory`（server+gdb batch dump，三后端统一读方言）。④编排 `use_cases/ota_slots`：解析生成物 partitions.c + 判槽（活动=表 active 名命中优先、不命中/无表回落第一个 App；单 App/无参数区报人话）。⑤菜单「工具 → MCU Pack → OTA：更新备用槽…」三步一屏（选 bin→检测槽→烧备用槽+写表→「复位后生效，旧槽仍在，异常可回切」；回滚=互换再执行一次）。ctest 16 组全绿（test_domain +5 / test_usecases +2 / test_debugserver +2）；真机验收（切槽/回切/坏镜像回落）留 DAP@F103ZET6 配合时执行 |
| **过期缓存提示 + OTA 定盘（v2.55：M70-②③）** | ✅ ②商店索引过期不再静默：`PackIndexCache::ageMs()` + 纯函数 `formatCacheAge`（「X 分钟/小时/天前」）——离线打开商店与在线重下失败时状态栏报「缓存索引更新于 X 前」（在线重下成功无需提示，不阻塞不改变既有自动刷新）；③**M70-③ OTA 第一期定盘（v2.56 实现）**：经调试探针的 A/B 槽更新——`--flash-image` 烧非活动槽 + 探针写 param 区运行期表切 active（只写最旧槽、seq+1，不改 boot 代码）+ 旧槽保底回滚，设备自更新传输层（串口/CAN）留 M70-④ 远期（§6.4.5 尾定盘）。ctest 16 组全绿（test_packstore +2 例：formatCacheAge 边界 / ageMs 拨老语义） |
| **已装 pack 更新提示（v2.54：M70-①）** | ✅ §6.8.3 更新规则落地（仅提示 + 链接，不自动装）：`use_cases/check_pack_updates` 纯对账两份本地事实（installed.json × 缓存 index.pidx，**全程不碰网络**，离线可查），`isNewerVersion` 按 `.` 分段数值比较（2.10>2.9、缺段补 0、非数字段宁可漏报不误报）；同一 vendor/pack 取已装最高版本对账，过期 → `ui/pack_updates_dialog` 清单「已装 x → 最新 y」+「打开 Pack 商店…」（商店过滤框预设目标 pack 名，打开即见目标行）；菜单「工具 → MCU Pack → 检查 Pack 更新…」；`resolvePacksRoot` 从 PackStoreDialog 提为公共（商店/更新检查共用 pack 根口径，收 `SettingsStore` 走**推导值**访问器——v2.33 教训：read() 不推导）。ctest 16 组全绿（test_packstore +3 例：版本比较 / 对账 / 本地事实缺失分支） |
| **运行期分区表（v2.50：M68-③）** | ✅ 参数区双槽记录 `mcupack_rt_record_t{magic "MPTR"/version/seq/active[24]/crc32}`（CRC-32 反射 0xEDB88320 无表逐位，覆盖前 36 字节），运行期表只存「启动哪个 App」——分区几何仍是编译期事实（`.partition_table`）；读 = 双槽过 magic+version+CRC 三关、seq 带符号差取最大（防回绕），全无效回落第一个 App；写 = `mcupack_rt_save` 永远只写最旧槽（best^1），erase→program→读回比对，最新有效槽永不动——写一半断电只伤旧槽，boot 下次复位仍读得到旧表，**防变砖**；Flash 擦/写走弱符号钩子（`mcupack_partition_flash_erase/program`，无驱动的家族 load 纯读可用）+ F1 生成 `partition_flash_f1.c` 强符号（KEYR 解锁/页擦/半字编程，F1 HD/XL/CL 2KB 页其余 1KB=槽间距）；boot 跳转样板 `#ifdef MCUPACK_RT_BASE` 时 rt_load 取活动名 → 按名找 App 优先、不命中/无表回落第一个 App。ctest 14 组全绿（新增 `runtimePartitionTableStoreF1Flash`：F1 双件收录/F4 只 store/无 Param 全无三段）、真编译门 15 组全绿（新增 m68-rt-f1，26.9KB）；真机：DAP@STM32F103ZET6 **六场景**全过——①无表兜底→OTA_A ②烤 slot0（seq=1）→切到 OTA_B ③烤 slot1（seq=2）→双槽 seq 仲裁 OTA_A 赢 ④坏 CRC 覆写槽 0→丢弃回落槽 1 ⑤真写路径（boot 注入 `mcupack_rt_save`，板上真擦/半字编程/读回）→直跳 OTA_B ⑥`--no-load` 纯复位复验 |
| 调试接入（自研 RunConfiguration + GDB Server） | ✅ P0-3（v2.24~v2.40：Run 配置工厂 → DebugServerSupervisor → Ctrl+R 真停 main → F5 真机验收） |

完整设计与决策见仓库根目录的 **`QtCreator_MCU插件开发规划.md`**（v2.70，含缺口表 M1~M70、决策表 D1~D32、P0-1~P0-4 拆分、编译链接全链路、pack 盘点）；源码评审缺陷与处置进度台账见 **`McuPlugin_源码评审与重构规划_v1.md`**（附录 E）。

## 目录

```
QtCreator_MCU插件开发规划.md    规划文档（唯一主产物）
CMakeLists.txt                 工作区顶层（src/ + tests/）
build.ps1                      本机构建脚本（配置/编译/安装）
cmake/arm-none-eabi.cmake      生成的工程用的交叉工具链文件
src/
  McuPack.json                 插件元数据（Id=mcupack）
  mcupackplugin.{h,cpp}        插件入口（只做 new + register；断言见 test_layering）
  domain/                      器件模型、pdsc 解析、SVD 中断、链接脚本生成、工具链数据
  infra/                       pack 只读访问与定位（infra/pack/）、工具链探测、GDB server 起停与回收（infra/debugserver/）、探针枚举（infra/probe/）
  app/                         生成器、模板目录、订购别名、设置、环境诊断、后台任务（pack 索引已归 infra/pack）
  ide/                         IDE 类型只在这里：Run 配置与工厂（v2.24）、向导工厂适配器、选项页适配器（v2.32）
  ui/settings_page/            设置页：控件本体 + 五个子页（settings_tabs），不认识 IDE
  ui/wizard/                   新建工程向导 6 页（工程/Pack 与器件/模板与时钟/工具链/调试/汇总），纯 QWidget
  tools/pdsc_probe             解析层自检
  tools/toolchain_probe        工具链三版本自检
  tools/gen_probe              生成器 CLI（mcupack_gen）
  tools/packs_probe            pack 扫描与器件列举 CLI（mcupack_packs）
tests/                         Qt Test 用例（domain / generator / settings / pack_locator / debugserver / probedetector / locator / renderer / usecases）
tools/setup/mcupack-setup.ps1  部署与探测（Check/Install/Rollback/Uninstall/Extract）
docs 数据（_pack_survey.txt / _pack_detail.txt）  tools 下 21 个 pack 的实测盘点原始数据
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
# 配置 + 编译 + 安装到 IDE 插件目录 + 跑单测
.\build.ps1 -Install -Test

# 只编译
.\build.ps1

# 清理
.\build.ps1 -Clean
```

产物：`build\lib\qtcreator\plugins\McuPack.dll`，另带自检程序 `mcupack_pdsc_probe.exe`、`mcupack_toolchain_probe.exe`、`mcupack_gen.exe`、`mcupack_packs.exe`（在 `build\src\`）与测试程序 `test_domain.exe`、`test_generator.exe`、`test_settings.exe`、`test_pack_locator.exe`（在 `build\tests\`）。

三条约定的硬规范（少一条就配不过）：
1. `PLUGIN_DEPENDS` 必须写 `QtCreator::Core`
2. 必须显式 `set(CMAKE_AUTOMOC ON)`
3. 产物必须落 `build\lib\qtcreator\plugins\`

## 自检

```powershell
# 单测（domain 11 + generator 9 + settings 13 + pack_locator 10 = 43 例，0 skip）
# -Test 还会用夹具生成工程真交叉编译（必须有 elf），再跑 host_sim 两个模式；-NoSim 跳仿真、-NoCompile 跳真编译
.\build.ps1 -Test
# 或手工：
$env:Path='D:\Qt\6.11.3\msvc2022_64\bin;'+$env:Path
ctest --test-dir .\build --output-on-failure

# 解析层：给 pack 路径和器件名，打印内存/算法/SVD/宏
& .\build\src\mcupack_pdsc_probe.exe '.\tools\Keil.STM32F1xx_DFP.2.4.0.pack' STM32F103ZE

# pack 扫描：列出根目录下所有 pack 与器件数；--devices / --find 进一步查看
& .\build\src\mcupack_packs.exe '.\tools'
& .\build\src\mcupack_packs.exe --devices '.\tools\Keil.STM32F4xx_DFP.3.1.0.pack'
& .\build\src\mcupack_packs.exe '.\tools' --find STM32F103

# 工具链探测：三版本能力对比（预期 "OK 全部断言通过"）
& .\build\src\mcupack_toolchain_probe.exe '.\tools\sdk\gcc-12.3' '.\tools\sdk\gcc-10.3' '.\tools\sdk\gcc-15.2'

# 生成工程（REG），再用 preset 真编译
& .\build\src\mcupack_gen.exe '.\tools\Keil.STM32F1xx_DFP.2.4.0.pack' --device STM32F103ZE --out D:\tmp\f103
cmake --preset debug          # 在 D:\tmp\f103 下
cmake --build --preset debug

# 按本机开发板（德飞莱 LY-M3S / STM32F103ZET6，LED 在 PE5 低电平点亮、HSE 8 MHz）
& .\build\src\mcupack_gen.exe '.\tools\Keil.STM32F1xx_DFP.2.4.0.pack' `
    --device STM32F103ZET6 --out .\out\board-m3s --hse 8000000 --led E5 --led-active-low

# 主机桩仿真（不需要硬件/模拟器）：点灯翻转 + 波特率 + 端口时钟
.\tests\host_sim\run-sim.ps1 -Project .\out\board-m3s

# 时钟失败分支回归（PLL 不锁 / SWS 切不过 → 必须回退 HSI 且把 SW 写回 HSI）
.\tests\host_sim\run-sim.ps1 -Project .\out\board-m3s -Clock

# 部署工具：探测 IDE 环境是否齐备
.\tools\setup\mcupack-setup.ps1 -Action Check -IdePath 'D:\Qt\qtcreator-20.0.2' -ToolsRoot '.'
```

## 硬件口径

- **上板实测只做 STM32F103ZET6**（LQFP144/512K，德飞莱 LY-M3S）。
- **STM32F103VCT6**（LQFP100/256K）无板，只验"生成 + 编译"，不上板。

## 许可

本仓库源码以 **GPL-3.0-or-later** 发布（全文见 `LICENSE`）。第三方组件与测试夹具的许可、条款副本见
`THIRD-PARTY.md`：Arm CMSIS 头为 Apache-2.0（`LICENSES/Apache-2.0.txt`），`tests/data/packs/mini-f1.pack`
内的 ST 器件头与 SVD 适用 **ST SLA0044 Rev5**（全文随仓库提供 `tests/data/ST-SLA0044.txt`）。

注意：仓库托管在公开 Gitee，**推送即分发**，所以夹具按上述条款随附副本，不能再用"仅内部使用"免责。

## 说明

- 本仓库**不包含**工具链与 pack（合计约 4 GB），只包含源码、脚本、规划与分析数据。
- `tools\sdk\`、`build\`、pack 文件均已在 `.gitignore` 中排除。
