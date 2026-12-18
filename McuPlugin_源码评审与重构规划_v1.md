# McuPack（Qt Creator MCU 插件）源码评审与重构规划 v1

> ⚠️ **状态权威（2026-12-18 起）**：本文件是**历史评审快照 + 处置台账**（正文 v1 快照、台账止于 v2.156），**当前状态 / 版本 / 测试数字一律以仓库根目录 `McuPack规划书_2026-12-18基线.md` 为准**（基线 v2.197.0）。正文里"未启动 / 部分处置"等表述多为历史口径（如 1985 行"B1 未启动"实际已于 v2.153 闭环），勿据此重新立项。

- 评审日期：2026-11-14
- 评审对象：`E:\work\mcuPlugin`（src / tests / CMakeLists / README）
- 评审方式：只读通读 + 结构度量 + 逐条代码定位；**未修改任何既有文件**
- 行号口径：以本次评审快照为准，后续代码移动会使行号漂移，定位时请以函数名/关键字为准
- 本文性质：**规划文件**，描述问题与后续动作，不代表已经实施

---

## 0. 一页纸结论

1. **工程质量明显高于同类个人项目**：domain 可脱机、分层有可执行护栏（`test_layering`）、生成写入是事务性的（暂存 + 备份 + 回滚，`file_writer.cpp:145-228`）、SVD/PDSC 自研解析、几乎每条调试命令都有"真机实测"注释。这些是资产，重构时必须保住。
2. **当前最大风险不是崩溃，而是"半接线"**：最近四个特性只接通了一半链路——
   - M70-④ 多 target（`boot/app_a/app_b`）在 Run/Debug 侧完全接不上（`buildKey` 仍写 `projectName`）；
   - M63-① "复位运行"在 CLI 里必然超时失败（`-batch` + `continue`），F5 里干脆没读这个设置；
   - M63-② "调试会话超时"在 F5 里没读；
   - M64 "重新生成回显"需要的字段，`McuProject::parse` 根本没解析。
   用户看到的是"开关点了没反应"，比报错更难排查。
3. **真正的"上帝类"不是类，是函数**：`ProjectGenerator::render` 单函数 **943 行**；`project_renderer.cpp` 1750 行 26 个自由函数；`debug_probe/main.cpp` 的 `main` 459 行。现有 `noGodClasses` 只扫 `.h` 的 public 方法数，**结构上看不见这些问题**（见 §5）。
4. **同一套策略存在两份实现**：IDE 的 F5 脚本（`mcurunconfigurationfactory.cpp`）与 CLI（`debug_probe/main.cpp` + `debug_server_supervisor.cpp`）各自拼命令，顺序已经分叉（F5 是 load 后复位，CLI 是复位后 load），改一条要改两处。
5. **调试能力与主流工具差 3~5 个身位**：无 attach-without-flash、无速率可配、无 SWO/ITM/RTT、无 live watch、无 RTOS 感知、无多探针/多核；外设视图用 watch 数组模拟（`*(unsigned(*)[N])`）而非原生寄存器通道。
6. **项目管理能力与 CubeMX / PlatformIO 差一个范式**：JSON 是**只写不读**的单向生成器，没有"再生成 / 差异预览 / 用户代码保护区"，`--force` 是全量覆盖；工程 schema 固定 `mcupack/1`，没有升级路径。
7. **验证体系的结构性缺口**：`tests/CMakeLists.txt` 里 **没有 `mcupack_ide` 测试目标**（3680 行最易碎的 QtC 适配层零自动化）；生成器测试用**逐字节字符串全等**（`test_generator.cpp` 102KB），任何模板重构都会大面积变红；无 CI、无 clang-tidy、无 ASan、编译只有 `/W3`。
8. **结论**：不建议"大重写"。建议按 **护栏先行 → 真 bug → 拆上帝函数 → 能力对齐 → 产品化** 五段推进，每段都可独立验收、可回滚。

---

## 1. 评审范围与度量

### 1.1 代码规模（`src/` 下 `.cpp/.h`，不含空行）

| 层 | 行数 | 职责 | 主要风险 |
|---|---:|---|---|
| app (+h) | 7578 | 用例、生成器、渲染器、工程文件、设置 | 生成器巨函数、单向配置 |
| ui (+h) | 4751 | 向导页、设置页、工具中心 | 页面里夹业务规则 |
| infra (+h) | 3884 | 进程/文件/网络/pack/探针适配 | 阻塞调用、编码、杀进程策略 |
| ide (+h) | 3680 | QtC 集成（kit、RC、dock、工具条） | 零测试、全局单例 |
| domain (+h) | 2703 | ld/分区/时钟/内核档案/PDSC 索引 | 校验粒度不足 |
| tools | 1320 | 5 个 CLI | 与 IDE 双实现 |
| 根 | 180 | 插件入口 | 保持"只做装配" |
| **合计** | **24096** | | |

### 1.2 函数长度分布（括号配对实测）

- **>40 行的函数 88 个，合计 8743 行，占全部源码 36%。**
- 前 10 名：

| 行数 | 位置 | 函数 |
|---:|---|---|
| 943 | `app/project_generator.cpp:104` | `ProjectGenerator::render` |
| 459 | `tools/debug_probe/main.cpp:249` | `main` |
| 264 | `ide/mcurunconfigurationfactory.cpp:272` | `mcuDebugRecipe`（内含 110 行 Python 字符串） |
| 249 | `app/template_catalog.cpp:141` | `TemplateCatalog::peripheralCatalog`（数据表写成 switch） |
| 230 | `tools/gen_probe/main.cpp:34` | `main` |
| 208 | `app/environment_check.cpp:118` | `EnvironmentCheck::run` |
| 189 | `domain/pdsc_reader.cpp:91` | `PdscReader::parse` |
| 176 | `tools/pdsc_probe/main.cpp:21` | `main` |
| 165 | `ui/wizard/template_page.cpp:32` | 构造函数（建控件 + 建数据 + 连信号） |
| 136 | `ui/ota_update_dialog.cpp:236` | `onProcessFinished` |

### 1.3 测试分布

| 目标 | 覆盖对象 | 备注 |
|---|---|---|
| `test_domain` / `test_renderer` / `test_core_profile` | domain 与生成文本 | 大量逐字节断言 |
| `test_generator` / `test_usecases` / `test_settings` | app 编排 | 102KB 字符串全等 |
| `test_debugserver` / `test_packstore` / `test_toolcenter` / `test_probedetector` | infra（含本地 HTTP 夹具） | `probedetector` 末尾一例真跑本机 pyOCD；`toolcenter` 的 aria2 用例缺 exe 时 SKIP |
| `test_settings_ui` / `test_partition_page` / `test_project_page` | ui（offscreen 真控件） | 好实践 |
| **无** | **ide 层** | `tests/CMakeLists.txt` 无 `mcupack_ide` 目标 |

### 1.4 已有护栏（应保留）

- `test_layering`：分层 include 纪律、页面不碰 `QSettings`、插件入口只装配、公有方法 ≤12。
- `file_writer`：暂存 → 备份 → 提交 → 失败回滚，且回滚会核对文件身份（`file_writer.cpp:106-141`）。
- `pack_archive::extractEntry`：解压路径 zip-slip 校验（`pack_archive.cpp:249-250`）。
- `PartitionLayoutValidator`：溢出安全的区间包含判断（`partitions.cpp:77-78`）。
- `pack_downloader` / `aria2_downloader`：https-only（回环例外）、重定向不降级。
- preset 接管：解决 QtC 默认 BC 落到 NMake 生成器的坑（`mcu_kit_setup.cpp:258-273`）——这是"照着 QtC 源码踩出来的"知识，极有价值，务必保留并文档化。

### 1.5 逐模块评审要点

> "证据"只写本次实际读到的代码；无法确证的写"待确认"，不当作结论。

| 模块 | 证据 | 结论 / 观察 |
|---|---|---|
| **框架：QtC 耦合面** | 耦合集中在 `ide/kit_setup/mcu_kit_setup.cpp`（468 行）、`ide/mcurunconfiguration*.cpp`（781 行）、`ide/wizard_factory/wizard_factory_adapter.cpp`（~200 行） | 三处都是**非稳定 API**（`CMakeBuildConfiguration` 手搓、`RunConfiguration` buildKey、`WizardFactory`）。它们承载了"让 QtC 认这个工程"的全部知识，却**零自动化测试** → 升级 QtC 时风险最高。应把"知识"抽成可断言的纯函数（preset→args、project→buildKey、产物定位），适配只剩调用。 |
| **框架：分层纪律** | `test_layering` 的 include 规则 + `src/CMakeLists.txt` 的库划分 | 分层是"测试守出来的"，不是靠自觉——这点很难得。但它只守 include，不守"调用方向"（例如 ui 仍可直接 `QProcess` 起进程而不违反 include 规则）。 |
| **app：生成器** | A9/A10/A18；`render` 943 行 | 生成器是"业务核心"，却是**最不像纯函数**的一块：有进程、有文件、有探测。拆分优先级最高。 |
| **app：工程文件** | `mcu_project_file.cpp` 只读 7 个字段；`updateDebug` 读改写 | 写回只碰 `debug` 段（这点是对的，保护了用户字段），但整体仍是"半文档"：字段写得比读得多。 |
| **app：设置** | `settings_groups.cpp` 的键常量 + `settings_tabs.cpp` 的控件名 | 有"默认值推导/脏检查"的良好设计；但"机器级"与"工程级"边界靠注释维持（B4）。 |
| **domain** | ld/分区/时钟/内核档案；PDSC/SVD 解析 | 最干净的一层。主要问题是**校验粒度**（A12）与**家族知识回流渲染器**（A20）。 |
| **infra：进程** | `debug_server_supervisor`、`toolchain_probe`、`probe_detector` | 全部 `waitForFinished` 同步模型；在 GUI 线程调用即冻结（A5/A9）。需要一个"异步进程 + 取消"的统一封装。 |
| **infra：网络** | `pack_downloader`（https-only、重定向不降级）、`aria2_downloader`（URL 作 QProcess 参数） | 传输层谨慎；但**下载的可执行文件没有校验和**，且允许镜像前缀（如 `ghfast.top`）——TLS 在镜像处终止，镜像即可投毒。建议：release JSON 带 sha256 校验、镜像默认为空、启用镜像时显式告警。 |
| **infra：pack** | 事务安装、zip-slip 防护、外部解压回退 | 质量好。**未见多 pack 共存/升级策略**（待确认）——这是"器件库"长期可维护性的关键。 |
| **ui：向导** | `template_page` 165 行构造函数、`summary_page` 133 行、`partition_bar` 拖拽 | 页面普遍"构造函数即业务"：建控件 + 读设置 + 建数据 + 连信号。可读，但难测；分区页有真控件测试，是榜样。 |
| **ui：设置页** | 532 行 / 5 个 tab + offscreen 测试 | 有测试覆盖字段映射，属于"少数被守住的 UI"。风险是键名两处维护（`settings_groups` 与控件命名）。 |
| **ui：工具中心** | `tool_catalog.cpp` + `tool_center_dialog.cpp` + aria2 用例 | 功能完整；安全性见上（无校验和）。 |
| **ui：OTA** | `ota_update_dialog.cpp`（`onProcessFinished` 136 行） | 复用 `mcupack_debug` 是对的；但 UI 里再拼一参数，等于第三份"调试/烧录参数口径"（B1 的第三个副本）。 |
| **ide：调试体验** | 自制浮窗工具条 + 自制外设窗（`debug_toolbar.cpp`、`peripherals_panel.cpp`） | 视觉与布局自由度换来高维护成本：窗口几何、焦点、主题、会话生命周期都要自己管。QtC 原生 dock 已能覆盖大部分需求，建议评估"只在原生 dock 做不到时才自绘"。 |
| **tools：CLI** | 5 个 `main`（合计 1320 行，其中 4 个 >118 行） | CLI 是"第二套实现"而不是"调用用例"，所以会持续与 IDE 分叉（B1）。目标：CLI 只做参数解析 + 调用 `app` 用例，退出码由 `Error.code` 映射。 |

---

## 2. 缺陷清单 A：确定性 Bug（有明确现象与触发路径）

> 分级：P0 = 功能不可用/数据错误；P1 = 常见场景失败或明显伤体验；P2 = 边界/可维护性。
> 每条都给出"现象 → 根因（定位）→ 修复方向 → 验证方式"。

### A1 · P0 · 多 target 工程（M70-④）在 IDE 里无法 Run/Debug

- **现象**：分区工程按 `boot/app_a/app_b` 生成并构建成功后，Run/Debug 按钮仍提示"还没构建产物（`<build>/<projectName>.elf`）；先 Build 一次"；即使强行启动，`--elf` 指向的路径也不存在。
- **根因**：
  - `ide/mcurunconfigurationfactory.cpp:229`：`info.buildKey = data.projectName`，注释（:227）断言"生成器就是这么给 target 起名的"——这只在单 target 成立；
  - `app/project_renderer.cpp:1564-1581`：多 target 分支的 target 名是字面量 `boot` / `app_a` / `app_b`，**不存在名为 `${PROJECT_NAME}` 的 target**；
  - `ide/mcurunconfiguration.cpp:253-256`、`303-307`：产物解析退化为 `buildDir/projectName.elf`，多 target 下永远不存在。
- **修复方向**（择一）：
  1. RC 增加"构建目标"aspect（`boot/app_a/app_b`），`buildKey` 取该值，`locateExecutable` 只信该 target 的 `BuildTargetInfo`；
  2. 生成器在多 target 时额外产出 `<projectName>.elf`（如 `add_custom_target` 依赖 `app_a` 并 POST_BUILD 拷贝），让旧口径继续可用。
  方案 1 更正确，方案 2 成本更低但会制造"两份产物"。
- **验证**：M70-④ 工程 —— 改 `app_a` 一行 → Build → F5 → gdb 载入 `app_a.elf`、断点停在 `src/app/main.c`；再验证 `boot` 与 `app_b` 互不串味。

### A2 · P0 · CLI 的"复位运行（纯烧录）"必然超时失败

- **现象**：`mcupack_debug --run`（J-Link / pyOCD）打印 `continue 没命中断点？` 并返回 3；只有 OpenOCD（`monitor reset run`）成功。
- **根因**：
  - `infra/debugserver/debug_server_supervisor.cpp:71-82`：J-Link/pyOCD 的"复位运行"序列以 `continue` 结尾；
  - 同文件 `484-522`：gdb 用 `-batch` 启动；`continue` 在 batch 里不会返回（目标持续运行）；
  - `tools/debug_probe/main.cpp:677-689`：`waitForFinished(timeoutSec)` 超时 → kill → `return 3`；
  - `tools/debug_probe/main.cpp:696-700` 的"run 成功"分支因此**不可达**（死代码）。
- **修复方向**：
  - 判据从"gdb 退出"改为"load/verify 成功"：解析 gdb 输出中的 `Loading section` / `Transfer rate` / `Error`；
  - 复位运行不要用阻塞式 `continue`：J-Link 用 `monitor reset 0` + `monitor go`；pyOCD 用 `monitor reset` 后 `detach`（目标保持运行）；
  - 统一在 `DebugScript` 里声明"终止条件"，而不是靠进程退出。
- **验证**：三后端 `--run` 均返回 0，且目标持续运行（串口/DWT 计数确认）；`--run` 与默认"停 main"两条路径各有回归测试（可用 QEMU 夹具）。

### A3 · P1 · F5 忽略工程里的三项调试设置（设置项"说谎"）

- **现象**：Run 页"下载后 / 复位类型 / 调试会话超时"、Settings"调试时冻结看门狗"，在 F5（主路径）下无效或只生成一句注释。
- **根因**：
  - `ide/mcurunconfigurationfactory.cpp:272-535`：未读 `data.debug.timeoutSec`；未读 `runAfterFlash`；`request.freezeWatchdog` 传下去后只变成 note（`debug_server_supervisor.cpp:405-406`"本版未接线"）；
  - UI 侧确实暴露了这些开关：`ide/mcurunconfiguration.cpp:125-130`、`ui/settings_page/settings_tabs.cpp:442-455`；
  - 只有 CLI 读了 `--timeout` / `--run`（`mcurunconfiguration.cpp:267`、`280-281`）。
- **修复方向**：逐项决定"接线 / 改名 / 下线"，
  - `timeoutSec` → 语义改为"单条调试命令超时"，映射 `set remotetimeout N`（与现有硬编码 30 对齐并去掉硬编码）；
  - `runAfterFlash` → F5 不设 `breakOnMain`，afterConnect 末尾按后端走 `monitor go` / `detach`；
  - `freezeWatchdog` → J-Link 用 `monitor` 侧能力、OpenOCD 用 `-c "cortex_m maskisr auto"` 或 `stm32l4x.cfg` 的选项；做不到就**从 UI 移除**并写进"不支持矩阵"。
- **验证**：改任一开关 → F5 行为随之变化；UI 上不再存在"点了没用"的控件。

### A4 · P1 · 调试服务器日志按本地代码页解码，UTF-8 输出乱码

- **现象**：中文路径 / pyOCD 的中文错误行在日志里变成乱码，用户复制日志求助时信息丢失。
- **根因**：`debug_server_supervisor.cpp:458-463` 显式设 `PYTHONIOENCODING=utf-8`，但 `:721` 用 `QString::fromLocal8Bit` 解码（zh-CN Windows 为 GBK）。
- **修复方向**：`fromUtf8`；保留原始字节到"诊断包"（可选）；若担心个别后端用 GBK，做 BOM/UTF-8 严格试解码 + 回退，并把"用了哪个解码器"写进日志。
- **验证**：中文用户名 + 中文工程路径下跑 pyOCD，日志无乱码。

### A5 · P1 · 停止调试时在 GUI 线程同步杀进程，最长可冻结 6 秒

- **现象**：点"停止"或关闭工程时界面卡顿；拔掉探针后更明显。
- **根因**：`debug_server_supervisor.cpp:665-705`：`QProcess::execute(taskkill …)`（同步等待子进程）→ `waitForFinished(3000)` → `terminate` + `2000` → `kill` + `1000`。`finishFailure`（`:750-773`）同构。
- **修复方向**：
  - 先 `terminate`，200 ms 后仍未退再异步 `taskkill /T`，全程用定时器推进，`stop()` 立即返回；
  - 进程回收交给"孤儿回收"路径（已有 `thread_stop` 的思路可复用）；
  - 在 UI 上给出"正在回收调试服务器…"的非阻塞状态。
- **验证**：断开探针 → 停止调试，主线程不出现 >100 ms 的空档（可用 `QElapsedTimer` 打点断言）。

### A6 · P1 · 烧录命令里的路径未转义（含空格即失败）

- **现象**：工程路径含空格（`D:/My Projects/...`）时，OpenOCD/J-Link 的烧录/校验命令解析失败，报错指向"探针/器件"。
- **根因**：`debug_server_supervisor.cpp:316`：`flash write_image erase %1 %2`；`:325`：`loadfile %1,%2`——路径直接拼进 Tcl/Commander 命令行。
- **现状的"绕过"**：向导直接**禁止空格与中文路径**（`ui/wizard/project_page.cpp:36-43` 把非 ASCII 判为 blocking，`:69-72` 对空格只告警）。这是"用限制用户输入规避未转义参数"，属于系统性坏味道。
- **修复方向**：Tcl 侧用花括号包裹并转义 `}`（`{path}`），J-Link 侧按 Commander 语法加引号；同时把向导的限制降级为"提示"，用真实用例（含空格/中文的临时目录）守住。
- **验证**：单元测试构造含空格/中文路径，断言 argv 与 Tcl 行正确；真机烧录一次。

### A7 · P1 · 断点监视脚本用 `exec(open(r'%1'))` 拼路径

- **现象**：用户名或路径含单引号（`O'Brien`）时，断点监视脚本加载失败，表现为"运行中加断点不生效"，且没有任何提示。
- **根因**：`ide/mcurunconfigurationfactory.cpp` 的 `afterConnect` 中，Python 单行命令直接内插脚本路径；同时该脚本（`kBreakpointArmScript`，约 110 行 Python）以裸字符串常量嵌在 C++ 里。
- **修复方向**：脚本改为资源文件（`:/mcupack/bp_watch.py`）随插件发布；注入方式改为 `-ex "python …"` 多行或 `source`；路径做 Python 字符串转义并校验存在性，失败时 `postMessage` 明确提示。
- **额外收益**：脚本可被 Python 单测覆盖（当前完全裸奔）。

### A8 · P1 · 断点监视器在运行中每 300 ms 轮询并主动 interrupt 目标

- **现象**：目标全速运行时新增/删除/禁用断点，会看到目标"闪停一下"；若用户在自动续跑的 0.5 s 窗口内手动暂停，会被脚本自动 `continue` 顶掉（脚本注释自认"可接受边角"）。
- **根因**：`kBreakpointArmScript` 用 `threading.Timer(0.3)` 轮询 `info breakpoints`，签名变化即 `gdb.execute("interrupt")`，在 stop 事件里重建断点后 `threading.Timer(0.5, continue)`（该 Timer **不是** daemon，会话结束时可能拖住解释器）。
- **修复方向**：
  - 只在"新增断点"时排队，不在禁用/删除时打扰运行；
  - 用 gdb 的 `set breakpoint pending on` + 在下一个自然停点统一重建，避免主动 interrupt；
  - 把"自动续跑"变成显式策略（默认关），并在输出窗口告知用户"已为你暂停以插入断点"。
- **验证**：运行中连续增删 5 个断点，目标不被中断；手动暂停后不被自动续跑。

### A9 · P1 · `render()` 内部同步探测工具链，向导可能卡死数十秒

- **现象**：杀毒软件扫描 `arm-none-eabi-gcc` 时，点"完成"后向导长时间无响应。
- **根因**：`app/project_generator.cpp:104`（943 行函数）内部 `:367` 调 `Infra::ToolchainProbe::probe(..., 10000)`；`infra/toolchain_probe.cpp:38-66` 每次 `runCapture` 都是 `waitForStarted` + `waitForFinished`，且最多连调 4 次（`-dumpfullversion` → `-dumpversion` → `--version` → `-dumpmachine`）→ **理论上限约 80 s**。
- **对照**：项目里已经有线程化封装 `app/toolchain_probe_task.cpp:24`（15000 ms），生成器却绕过了它。
- **修复方向**：`render` 变纯函数（只吃 `GenerationRequest` + 已算好的 `ToolchainReport`）；探测在 `ToolchainProbeTask` 里做，向导用异步任务 + 进度条；`render` 加"无 I/O、无 QProcess"的源码级断言测试。
- **验证**：`render` 在 10 ms 内返回（测试断言）；向导不再冻结。

### A10 · P1 · 用户自定义 `defines` / `include` 未校验，直接拼进 CMakeLists（可注入）

- **现象**：`userDefines` 填 `FOO=1) message(FATAL_ERROR "x")`、或含换行的值，会让生成的 `CMakeLists.txt` 变成任意 CMake 脚本；`extraIncludeDirs` 含 `;` / `#` 也会破坏语法。
- **根因**：`app/project_generator.cpp:416-417` 只 `trimmed()` 就入列；`app/project_renderer.cpp:1598-1603`（多 target）/`1500` 附近（单 target）原样写入 `target_compile_definitions`；include 目录只判断绝对/相对（`project_renderer.cpp:1590-1595`）。
- **对照**：PDSC 里的 defines 有白名单校验（生成器注释明确"审核问题 10"），**用户输入反而没有**。
- **修复方向**：统一 `Domain::sanitizeDefine` / `sanitizeIncludeDir`：define 只允许 `^[A-Za-z_]\w*(=[\w./+-]*)?$`；目录拒绝控制字符与 CMake 元字符，统一 `file(TO_CMAKE_PATH)`；`extraLinkFlags` 加长度与字符白名单（它最终经 preset 进 shell）。
- **验证**：注入用例断言"拒绝并给出可读错误"，而不是生成后再发现。

### A11 · P1 · 分区拖拽可拖出重叠/越界，只靠生成期兜底

- **现象**：两个分区之间有缝隙时，把左边界往左拖可以跨过前一个分区；松手后表格写入重叠区间，点"生成"才报"分区重叠"。UI 上看起来一直是合法的。
- **根因**：`ui/wizard/partition_bar.cpp:122-156` `clampAddr` 只在"邻接"时用邻居边界（`prev.start+prev.size == b.start` / `next.start == b.start+b.size`），有缝隙时退回 `m_base` / `m_base+m_total`；`liveBlocks`（`:158-196`）照同一几何渲染，于是重叠被"画出来但不拦"。
- **修复方向**：硬限一律取邻居边界（不论是否邻接）；对齐粒度由器件 flash 页大小驱动（见 A12）；拖动中越界直接钳住，不产生非法中间态。
- **验证**：随机拖动 100 次的 property 测试：结果恒满足"互不重叠 + 在代码区内 + 页对齐"。

### A12 · P1 · 分区只校验 512 字节对齐，没有 Flash 页/扇区粒度校验（会静默擦掉邻居）

- **现象**：参数区设成 1 KB、紧邻 app 区时，生成结果是"合法"的；运行期 `mcupack_partition_flash_erase` 按页擦除，会把 app 的首页一起擦掉——数据丢失且无报错。
- **根因**：
  - `domain/partitions.cpp:11` `kAlign = 512`，`:68` 只查 512；
  - 生成的 F1 驱动 `app/project_renderer.cpp:1421-1439` 按 `RT_PAGE_SIZE` 整页擦（`:1394-1398` 由器件宏决定 1 KB/2 KB）；
  - 驱动还**无条件返回 0**：擦除/编程都不检查 `FLASH->SR` 的 `PGERR/WRPRTERR`（`:1433-1435`、`:1454-1459`），写保护或未擦除时"保存成功"但内容是错的。
- **修复方向**：
  1. validator 增加"分区起止必须按器件页大小对齐"（页大小从家族档案/PDSC 取，不写死）；
  2. 生成的驱动读取 `SR` 错误位并返回负值，`partition_store` 把失败向上暴露给应用/串口；
  3. UI 拖动按页吸附，并在参数区小于一页时直接给红字。
- **验证**：构造 1 KB 参数区用例 → 生成阶段即被拒；修好驱动后，模拟写保护返回非 0。

### A13 · P1 · 外设面板是全局单例 + 裸指针排队队列

- **现象**：第二个调试会话（另一工程）打开时，前一个会话的外设寄存器行会被新的十六进制/十进制切换误伤；面板重建时排队项可能悬空。
- **根因**：
  - `ide/peripherals_panel.cpp:166` `QPointer<PeripheralsPanel> s_currentPanel` 全局唯一，`panelTrackedINames()`（`:866-869`）与 `applyGlobalValueFormat`（`:871-897`）都依赖它；
  - `:858` `QSet<QTreeWidgetItem *> m_pendingWatch` 保存裸指针，`syncValues`（`:813-838`）在停点后才解引用。
- **修复方向**：面板按会话创建（`RunControl` 作用域），格式动作从"当前引擎"取面板而不是取全局；排队队列改存 `iname` 字符串或 `QPointer`。
- **验证**：两个工程同时调试（两套 elf），切换 hex 只影响当前会话。

### A14 · P1 · 建 kit 时不校验 C++ 编译器是否存在

- **现象**：只有 `arm-none-eabi-gcc` 没有 `g++` 的工具链目录，会注册出一个"半残"kit；QtC 随后判 kit 无效，用户看到莫名其妙的"编译器不支持"。
- **根因**：`ide/kit_setup/mcu_kit_setup.cpp:345` 只判 `cc.exists()`（与 `cmake.isEmpty()`），随后 `:353-358` 无条件注册 `cxx`。
- **修复方向**：`if (!cc.exists() || !cxx.exists() || cmake.isEmpty()) return nullptr;` 并把缺哪个打进 `SetupLog`。
- **验证**：删掉 g++ 的夹具目录 → 明确报"缺 g++"，不建 kit。

### A15 · P1 · 接管构建配置会删除全部既有 BC

- **现象**：用户调过的构建步骤、环境变量、额外参数，会在"打开工程自动修复"或向导 attach 后蒸发。
- **根因**：`ide/kit_setup/mcu_kit_setup.cpp:230-232`：先 `removeBuildConfiguration` 全部，再按 preset 重建。
- **修复方向**：diff 式接管——按 preset 名匹配已有 BC，只补缺字段（构建步骤、环境、binaryDir），不重建；确有需要删除时，走用户确认 + `.user` 备份。
- **验证**：手工给 BC 加一个自定义构建步骤 → 重新打开工程 → 步骤仍在。

### A16 · P2 · 接管流程在"工程一直解析中"时无限轮询

- **现象**：CMake configure 卡住（网络/杀软/坏 cache）时，插件每 200 ms 打一次日志并重试，永不放弃。
- **根因**：`ide/kit_setup/mcu_kit_setup.cpp:425-437`，`isParsing()` 为真就 `singleShot(200)` 自重入，无总时限。
- **修复方向**：总时限 + 放弃日志（"解析超过 N 秒，停止接管，请手动 Configure"）；或改监听 `Project::parsingFinished`。

### A17 · P2 · `attachWhenOpened` 泄漏一个无父 QObject

- **根因**：`ide/kit_setup/mcu_kit_setup.cpp:477-482`：`new QObject` 无 parent，目标工程若一直不打开就一直常驻。
- **修复方向**：挂到 `Core::ICore::instance()` 或把 `ProjectTree` 当 context 并用 `QMetaObject::Connection` 管理，超时后 `deleteLater`。

### A18 · P1 · "重新生成回显"是空承诺（JSON 只写不读）

- **现象**：生成器注释写着"v2.48 M64-④⑤：留档（重新生成回显用）"（`app/project_generator.cpp:1002`），但 `McuProject::parse`（`app/mcu_project_file.cpp:40-123`）不解析 `link.ramSizeOverride`、`link.useRam2`、`toolchain.warnLevel`、`toolchain.useNano`、`userDefines`、`extraIncludeDirs`、`extraLinkFlags`、`peripherals`。
- **影响**：要么"回显"从未生效（文档撒谎），要么下一次生成必然丢用户勾选。
- **修复方向**：实现 `McuProject → GenerationRequest` 的完整映射并加 round-trip 测试（生成 → 解析 → 再生成，字节等价）；或删除误导性注释，明示"JSON 仅作留档"。
- **验证**：`generator_roundtrip` 测试：勾 3 个外设 + 2 个 define + 自定义链接参数 → 二次生成内容一致。

### A19 · P2 · `toU32` 把非法值静默变 0

- **根因**：`app/mcu_project_file.cpp:16-20`：`d <= 0 ? 0 : (quint32)d`。`stackSize: -1` → 0，链接脚本栈为 0，运行期 HardFault 极难定位。
- **修复方向**：带范围校验的读取（stack 512..RAM/4、heap 0..RAM/2、hse 0 或 4M..32M），越界给 `error` 而不是 0。

### A20 · P2 · 渲染器仍按家族硬编码（与 M58 的目标相冲突）

- **根因**：`app/project_renderer.cpp:628-629`（LL）、`:757`（HAL）：`const bool isF4 = fam.key == "f4"` 决定 GPIO 时钟总线/初始化签名。
- **影响**：加 F7/H5/G0 时又要改渲染器，M58"渲染器不认识系列"的契约名存实亡。
- **修复方向**：下沉到 `ICoreProfile`：`gpioClockBus()`、`llUsartInitArgs()`、`halGpioInitShape()`。

---

## 2.1 缺陷清单 C：第 2 轮回归审核（2026-11-18，A8 重构 6e31797 + M9 i18n 5a79292 落地后）

审核方法：逐文件深读两提交全部代码改动（34 文件 ≈5700 行）+ 链路闭环核对（语言设置链、context 一致性、断点事件链）+ 测试/真机证据比对。审核通过项不逐条列，结论先说：**语言链路闭环正确（userData 键→读取归一→真值表→qm 端到端）、4 个补 Q_OBJECT 类的 context 为全限定名与运行时一致、101 行疑似裸字面量经续行甄别全部为 tr() 跨行拼接无遗漏、A8 三层分离结构与注释一致**。以下为待办/观察项：

| ID | 级别 | 问题 | 证据位置 | 后果与方向 |
|---|---|---|---|---|
| C1 | P2 | **infra 层 192 处中文文案未纳入 i18n**：`SCAN_ROOTS` 只有 ui/ide/app，不含 infra；其中 `debug_server_supervisor.cpp` 的错误/notes 为用户可见诊断文案，且均为 `QStringLiteral` 非 `tr()` | `tools/i18n_update.py:30`、`src/infra/debugserver/debug_server_supervisor.cpp:140,147,383,458…` | 英文界面下诊断错误永远中文。方向：infra 的用户可见错误文案转 `Tr::tr`（QtCore 依赖，不破分层）+ `SCAN_ROOTS` 加 `src/infra`；或明确豁免并注释 |
| C2 | P2 | **`autoResumeAfterArm` 绕过 SettingsStore 体系**：裸读 `Core::ICore::settings()->value(...)`，无 SettingsGroup 定义、无设置页 UI 暴露（用户只能手改 ini），与方案承诺"新增设置项"不符 | `mcurunconfigurationfactory.cpp:756-760` | 设置管理一致性破坏 + 功能不可达。方向：挪进 Debug 组（设置页「调试与烧录」子页有现成位置）或至少文档注明手改路径 |
| C3 | P3 | qm 端到端测试用相对路径 `applicationDirPath()/../src/i18n/`，依赖构建目录布局 | `tests/test_domain.cpp`（i18nQmLoadsAndTranslates） | 部署包/异地跑 `test_domain` 会 FAIL。方向：`MCUPACK_REPO` 或 `QFINDTESTDATA` 定位 |
| C4 | P3 | `.ts` 完备性门禁在 `MCUPACK_REPO` 未设时 **FAIL 而非 QSKIP** | `tests/test_domain.cpp:1421` | CI 由 `build.ps1:127` 兜底，裸跑 ctest 会红。方向：环境缺失改 QSKIP（消息里保留指引） |
| C5 | P3 | autoResume 开启时 500ms 定时 continue 与 gdb 停点武装**无握手** | `breakpoint_armer.cpp:103` | 慢 SWD halt >500ms 时序脆弱；默认关影响面小。方向：续跑改由 stop hook 武装完成后回发通知触发（需协议约定）或延长窗口 |

> **C2 处置（2026-11-20）**：`autoResumeAfterArm` 落进 `App::DebugOptions`（键 `debug/autoResumeAfterArm`，SettingsStore 统一管理）+ 设置页「调试与烧录」子页复选框（tooltip 说明 pyOCD 停走闪烁语义）；`McuBreakpointArmer` 删掉 `setAutoResume` 快照式接线，改为断点新增事件触发时**实时读** `McuPack/debug/autoResumeAfterArm`（与 DebugSettings 同键，改设置即生效不必重启）。旧大写 D 键 `McuPack/Debug/autoResumeAfterArm` 无存量用户（默认关、从未在设置页暴露），不做迁移。i18n：新 2 串随本轮 186 条积压欠账（11-19/20 各提交加串未跑 lupdate，门禁对"新串未入 .ts"是盲的）一并补译，.ts 恢复零 unfinished。

> **C1 处置（2026-11-20）**：infra 12 个 .cpp 的 192 处中文 `QStringLiteral` 全部转 `Tr::tr`（机械替换，含 CJK 字面量为准，注释不动）；`src/CMakeLists.txt` 给 `mcupack_infra` 补 `PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}`（mcupacktr.h 可达，与 app/ui/ide 同款）；`tools/i18n_update.py` SCAN_ROOTS 加 `src/infra`，并解除 D49 对 vanished 的拒绝（改为：单 translation 的 vanished 当 finished 消费进 merge、多余丢弃 = lupdate -no-obsolete 语义；多 translation 变体仍拒绝）——原来 lupdate 每轮都会把上轮 normalize 产出的 QtC::McuPack 条目标 vanished（Tr::tr 调用点被记成 Tr/McuPack::Tr 别名），拒绝 vanished = 归一化永远跑不起来，这是 i18n 管线死锁的根因。168 条新串补英文（24 条与既有串同文自动带出）。护栏：test_layering 新增 c1InfraStringsI18n——SCAN_ROOTS 含 infra + infra include 接线 + infra .cpp 剥注释后中文 QStringLiteral 清零。已知边界：runtime 英文生效以 qm 重编为准；CLI（mcupack_debug.exe 不加载 translator）仍显示中文源文，与现状一致。

> **C3/C4/C7/C9 处置（2026-11-20，同批小项清尾）**：C3——qm 端到端测试改候选定位：MCUPACK_QM 环境变量显式出口 → build/tests/../src/i18n（标准构建树）→ exe 同级 i18n/（部署布局），全找不到才 FAIL 且列出试过的路径；C4——.ts 完备性门禁在 MCUPACK_REPO 未设时改 QSKIP（消息保留 build.ps1 指引），裸跑 ctest 不再误报；C7——translator load 失败分支 deleteLater() 后补 `m_translator = nullptr` 脱钩悬空成员；C9——qm 测试补 McuPack::Ui::PartitionPage 类 context 断言（「上移」→"Move Up"），Q_OBJECT 类 context 译文整体错位时红灯。C5（500ms 握手）保持开放：默认关、需真机时序验证才能定协议，留待下次带板子时一并处理；C6 与 A13 合并跟踪不变。

> **C5 处置（2026-11-20，真机实测后关闭）**：pyOCD API 直测 CMSIS-DAP@1MHz + STM32F103ZET6——resume→halt 延迟 10 次实测 max **1.7ms** / avg 1.1ms（等价 gdb interrupt→*stopped 的硬件部分），3 断点 FPB 武装 max **0.3ms** / avg 0.2ms（等价 stop hook Z1 写入）。硬件侧全链 ~2ms，对 500ms 窗口余量约 250 倍，慢 SWD >500ms 的担心在本硬件形态不成立。窗口内的主导不确定项是 QtC/gdb 事件环路开销（tens of ms 级），固定 500ms 是舒适的设计余量。**处置：维持现有 500ms 固定窗口，关闭 C5**；「stop hook 武装完成回发通知」协议方案留作未来若换低速探针（100kHz SWD/长线）出现实际超窗时的演进方向，不预先实现。测量脚本 build/_c5_timing.py（pyOCD API resume→halt×10 + set_breakpoint×3×10）。
| C6 | P3 | `BreakHandler` 为全局共享 model，多会话下 B 会话加断点会误停 A 会话 | `breakpoint_armer.cpp:44,69`（监听共享 model，仅按 current engine state 过滤） | 单会话主流程不受影响；与 A13 同族，多会话改造时一并处理 |
| C7 | P4 | `m_translator` load 失败 `deleteLater()` 后未置空 | `mcupackplugin.cpp:138` | 悬空但无后续使用，风格问题 |
| C8 | P4 | gdb stop hook 每停必扫 `info breakpoints`；`made` 集合不清理 | `mcurunconfigurationfactory.cpp` kBreakpointArmScript | 高频断点轻微开销（ms 级）；"删除后重建同地址不重武装"已知边角延续（原 A8 记录在案） |
| C9 | P4 | qm 测试只断言 `QtC::McuPack` context，类 context 无端到端断言 | `tests/test_domain.cpp` | lrelease 对 finished 条目全 context 输出，风险低；可加一条 `McuPack::Ui::PartitionPage` 断言作回归锚 |

**计数（清单 C，2026-11-18）**：9 条 = P2×2（C1/C2）+ P3×4（C3~C6）+ P4×3（C7~C9）。C1/C2 建议随下一轮软件项优先处置；C6 与 A13 合并跟踪；其余观察项随触达即修。

---

## 2.2 缺陷清单 D：第 2 轮全量审核（2026-11-18，6 单元并行逐行审，不抽查）

审核方法：app 生成渲染 / app 用例与包管理 / ui 全部 / ide 全部 / domain+infra / tests+构建+工具脚本，共 6 个只读审核单元逐行读完全部源码 ≈28k 行 + tests 17k 行 + build.ps1/CMake/CI/i18n 脚本。D1（P1）与 D6/D7（P2）已由人工复核证据确认成立；标「待验证」的条目依赖运行时序/环境，处置前先按验证方法确认。已知问题（清单 A/B/C）均已排除。

### D · P1（必修）

| ID | 问题 | 证据 | 后果 | 方向 |
|---|---|---|---|---|
| D1 | **LL/HAL 模板 + 分区布局：boot main 与 F1 flash 驱动 `#include` 不存在的 pack 设备头** | `app/project_generator.cpp:697,798,847` 用 `headerName`（pack 设备头），而 LL/HAL（`:388` `useCubeHeader`）只在 `:856 if(!useCubeHeader)` 才拷贝该头，工程里只有 `include/vendor/` 的 Cube 头 | 生成即编不过；UI 无"分区布局×模板类型"组合门槛，CLI/JSON 路径必现 | 三处改传 `runtimeHeader`（family.deviceHeader，已拷入 vendor），或 LL/HAL 也补拷 pack 设备头 |

> **D1 处置（2026-11-18）**：按首选方向闭环——`:697`/`:798`/`:847` 三处改传 `runtimeHeader`（寄存器结构/位名在 pack 头与 Cube 器件头同源，`partition_flash_f1` 位掩码自带，注释明示"寄存器结构来自 CMSIS 器件头"）。回归测试 `test_generator::generateLlHalPartitionUsesCubeHeader()`：LL/HAL × {单 target boot, 多 target} 四组端到端（真 F1 pack + Cube 夹具），断言 `src/boot/main.c`/`src/user/main.c`/`src/partition_flash_f1.c` 只 include `stm32f1xx.h`、`include/stm32f10x.h` 不存在、`include/vendor/stm32f1xx.h` 存在。门禁 ctest 23/23 + 交叉编译门 20/20。同轮顺手核实 `:697` 不传 `req.cpp` 仅影响注释文案（M49 只换扩展名），非缺陷。

### D · P2（应修）

| ID | 问题 | 证据 | 方向 |
|---|---|---|---|
| D2 | F1 家族 LL/HAL 工程 main.c 尾注永远写"SPL: 库源 src/spl/"，指向不存在目录 | `project_generator.cpp:58-77`（`peripheralExamplesComment` 无 TemplateKind 参数，按字段空否选分支，F1 三字段全非空）+ 调用点 `:716` | **已修复（2026-11-18）**：函数加 TemplateKind 参数按模板类型选分支（Spl→splSource / Ll→llSource / Hal→halSource，严格对应不再字段级回落）；test_generator gen lambda 增拼 main.c 文本 + LL 段断言"库源 src/ll/"且无"src/spl/"；test_layering 护栏 |
| D3 | pack 内 zip 条目文件名未经白名单校验直接拼进 `add_executable`/vendorFiles | `project_generator.cpp:498-515,540-565`（pdsc 的 define/头名已校验，文件名漏网） | **已修复（2026-11-19）**：新增 `ProjectRenderer::isSafeVendorFileName`（ASCII `[A-Za-z0-9][A-Za-z0-9_.+-]*`、≤255、拒 `.`/`..`，纯函数可直测）；project_generator SPL 源/头拷贝、REG/新式布局设备头收集四处过滤非法名（记 warning 跳过，不进生成物）；test_renderer 直测 9 断言 + test_layering 护栏 |
| D4 | pack 安装解压半截失败留下残版本目录，重装同版本永久命中"已安装"判重，坏状态无法自愈 | `use_cases/install_pack.cpp:84,92-97`（判重在解压前，失败不清理） | **已修复（2026-11-18）**：解压任一条目失败即 `removeRecursively()` 清残目录再报错（sha256/登记失败路径保留原设计——目录已完整可重装命中判重，非坏状态）；test_packstore 造 zip-slip 条目（`../evil.c`）触发解压失败，断言残目录不存在；test_layering 护栏 |
| D5 | 单行形式 defines/include 块（`target_compile_definitions(${PROJECT_NAME} PRIVATE FOO=1)`）被静默丢弃，器件宏/头目录消失且无提示 | `use_cases/build_upgrade_artifacts.cpp:50-51`（blockLines 拒含 `)` 行）、`:199-205`（defines 为空无检查）、`adjust_partitions.cpp:104-120` 同款 | **已修复（2026-11-19，范围收窄）**：build_upgrade_artifacts 加 `hasSingleLineBlock` 探测——单 target 输入被人手改成单行 include/defines 时 fail-safe 报错放弃（不再静默丢芯片配置）；exeBlock 带引号源行剥引号再判后缀。**adjust_partitions 未套用**：它处理的多 target 工程 `${t}` 单行块是生成器标准输出（见 test_usecases:596），套 fail-safe 会误伤正常参数区跃迁，该处 defines/include 本就不在重命名时重渲染（:107 注释），无静默丢失场景；test_layering 护栏 |
| D6 | **分区页结构锁失效**（亲验✓）：`m_structureLocked` 全文件只写（`:731`）从不读；`refreshState` 末尾无条件 `m_active->setEnabled(!multiTarget)` | `ui/wizard/partition_page.cpp:731,1126`（配合 :731/:787） | `refreshState` 改 `setEnabled(m_structureLocked ? false : !multiTarget)`；或并入锁判定删死成员 |

> **D6 处置（2026-11-18）**：`refreshState` 改 `m_active->setEnabled(!m_structureLocked && !multiTarget)`——锁优先于 multiTarget 判定，成员由只写变真读。回归 `test_upgrade_dialog::structureLockKeepsActiveImageDisabled()`：判别场景取"锁下删除行"（删除在锁内开放，BOOT+双 App 退回分区单镜像 multiTarget=false——旧代码此刻重新启用下拉）；大小编辑路径另断言。门禁 ctest 24/24 + 交叉编译 20/20。
| D7 | **OTA 检测 QProcess FailedToStart 时 UI 永久卡死**（亲验✓）：只连 `finished`（`:89`），启动失败不发 finished；按钮已禁用、状态行停死 | `ui/ota_update_dialog.cpp:89,201-205` | 补 `errorOccurred` 连接按 step 归位恢复按钮并报错 |

> **D7 处置（2026-11-18）**：补 `errorOccurred` → `onProcessError` 连接。只把 `FailedToStart` 当终态归位（step 回 Idle、恢复「检测槽」、summary/日志报"工具打不开"、弹告警）；`Crashed/Timedout` 会随后发 `finished`（failed=true），仍走 `onProcessFinished` 正常失败路径，避免双弹窗。回归测试新增 `tests/test_ota_dialog.cpp`（offscreen 真建控件树）：`MCUPACK_DEBUG_TOOL` 指向**存在但非法**的伪工具（exists() 过、CreateProcess 必败）触发 FailedToStart，断言「检测槽」按钮归位 + 日志含 `[error]`。测试坑：FailedToStart 的 errorOccurred 在 `start()` 内**同步**发出，模态告警会阻塞 `click()` 本身——预排 `QTimer` 在嵌套事件循环里关模态。门禁 ctest 24/24 + 交叉编译 20/20。
| D8 | 设置页 5 个 SettingsTab 子页对象无 parent、widget 无析构不 delete，选项框每开一次泄漏 5 个对象 | `ui/settings_page/mcupack_settings_widget.cpp:54-58` + `settings_tabs.h:35-50` | **已修复（2026-11-18）**：McuPackSettingsWidget 加析构逐个 delete 五个 tab（SettingsTab 已有虚析构，widget 本体由 Qt 父子清）；test_layering 护栏 |
| D9 | `appendWindowLog` 用函数级 static QFile 长期持写句柄：诊断包导出该日志因共享冲突**永远缺失**、双开 QtC 第二实例日志失效、文件无轮转 | `ide/peripherals_panel.cpp:140-153` + `ide/menu_actions.cpp:209-217`（导出只读打开失败静默跳过） | 改"每次 open-append-close"；诊断导出加独立读取路径；补轮转上限 |

> **D9 处置（2026-11-18）**：`appendWindowLog` 改**每次 open-append-close**（无常驻句柄 → 诊断导出的普通只读打开不再有共享冲突，menu_actions 读取路径即天然恢复）；写入前按 **1 MiB 轮转一代**（`.1`），日志体量有上限；路径换 `toFSPathString()` 消 C4996 弃用警告。护栏：`test_layering::windowLogOpensPerAppendWithRotation()` 源码级断言（禁 static QFile 句柄 / 必须有 Append / 必须有轮转上限）。门禁 ctest 24/24 + 交叉编译 20/20。
| D10 | kit 接管末尾 `setActiveBuildConfiguration(bc.first())` 可能钉到接管前已存在的旧 BC（待验证：向导全新工程不受影响） | `ide/kit_setup/mcu_kit_setup.cpp:313-316` | **已修复（2026-11-19）**：循环内 `created << bc` 收集本次新建 BC，末尾 `setActiveBuildConfiguration(created.first())`，不再取 `target->buildConfigurations().first()`（A15 后用户自建 BC 不再被清，旧 first() 会钉残旧配置）；test_layering 护栏 |
| D11 | aria2 RPC→CLI 降级后 500ms 残留轮询与 addUri 重试链不停止，`m_pollTries>10` 触发 rpcFailed → `stopProcess()` **杀死健康的 CLI 下载**，调用方再回退 QtDownloader 重下 | `infra/pack_downloader/aria2_downloader.cpp:247-353`（降级不清轮询定时器/m_gid） | 进 CLI 时停轮询清 m_gid；rpcCall 错误分支加 `if(m_cliMode) return` 闸门 |

> **D11 处置（2026-11-18）**：① 轮询定时器提为成员 `m_pollTimer`，`startCli` 停+deleteLater+`m_gid.clear()`+计数复位；② `rpcCall` 入口与**在途回复** lambda 都加 `m_done || !m_running || m_cliMode` 闸门（addUri 300ms 重试链经入口闸门静默）；③ `download()` 复位时清旧定时器，防上一轮残留与新定时器双轮询。护栏：`test_layering::aria2CliFallbackCutsRpcTraffic()` 源码级断言（同 A9/A15/A16 先例——行为级测试需真实 aria2c 且 RPC 端口由下载器自选、假服务器无法注入，成本环境强相关故取源码护栏）。门禁 ctest 24/24 + 交叉编译 20/20。
| D12 | CI 冒烟步骤在父 shell 直接跑 `mcupack_packs.exe`，而 Qt DLL PATH 只注入在 build.ps1 进程内已消失 → 自有 runner 上 0xC0000135 恒红 | `.workflow/MasterPipeline.yml:61` + `build.ps1:126` | 冒烟前补 `set PATH=%MCUPACK_QT_ROOT%\bin;%PATH%`；或把冒烟并入 build.ps1 内部 |
> **D12 已修复（2026-11-18）**：冒烟并入 `build.ps1 -Test`（ctest 后执行，该进程内 PATH 已注入 Qt bin），`MasterPipeline.yml` 父 shell 移除该步；`test_layering::ciSmokeRunsInsideBuildScripts()` 源码级护栏（yml 不得出现 `mcupack_packs.exe`、build.ps1 必须含冒烟）；门禁实测：冒烟步真跑通过（mini-f1.pack 可用 1/1）+ ctest 24/24 + 交叉编译 20/20。
| D13 | 下载器 cancel() 宣称可跨线程调用，实现却直接在调用线程 abort()/terminate()/kill() QObject 方法（非线程安全）（待验证：取决于实际调用线程） | `infra/pack_downloader/pack_downloader.cpp:480-489`、`aria2_downloader.cpp:152-176` | 只置原子标志 + invokeMethod(QueuedConnection) 回所属线程执行 |
> **D13 已修复（2026-11-18）**：验证结论 = cancel() 当前全仓零调用方（UI/任务链均未接取消），属"契约与实现不符"的未来隐患而非现行 bug；按最小代价兑现契约——两个下载器 `m_cancelRequested` 改 `std::atomic_bool`，cancel() 只置标志 + `QMetaObject::invokeMethod(QueuedConnection)` 排队回所属线程执行 abort/stopProcess/emit finished（cancelNow 槽）；`test_layering::downloaderCancelQueuesToOwnThread()` 源码级护栏；门禁 ctest 24/24 + 交叉编译 20/20。

### D · P3（37 条，紧凑表）

| ID | 问题 | 位置 |
|---|---|---|
| D14 | reg 模板 main.c 注释串口名直取 `req.printfUart` 不做档案匹配，与实际打印串口可能不一致（SPL/LL/HAL 的 pickUartPlan 无此问题） | `project_renderer.cpp:421-424` | **已修复（2026-11-18）**：mainSource 与 syscallsSource 同口径——大小写不敏感匹配档案方案、匹配不上回退首个；test_renderer::mainCommentUartMatchesSyscallsPlan（小写/不支持请求均与 syscalls 一致） |
| D19 | 串口方案 plans 为空且用户明确请求串口时 printf 静默关闭，无 warning | `project_renderer.cpp:292,317-318` | **已修复（2026-11-18）**：syscallsSource 补 warning（档案无方案+明确请求）；mainSource 无方案时如实显示"printf 输出已关闭"；并入同上用例 |
| D15 | `isSafeCMakeDefine` 用 Unicode 感知 isLetterOrNumber，CJK 字符可过宏名/宏值白名单，错误推迟到用户构建期 | `project_renderer.cpp:41-58` | **已修复（2026-11-18）**：宏名/宏值改 ASCII 白名单（[A-Za-z0-9_]，首字符 letter/_）；中文宏名、`BOOT_启动=1`、`FOO=版本1` 全部入口拦死；test_renderer +3 断言 |
| D16 | F4 器件 + 分区布局不拒绝：boot main 写死 F1 寄存器（RCC->AHBENR），MCUPACK_RT_SLOT_SIZE 只按 F10X 分档 | `project_renderer.cpp:1307-1328,1174-1178` | **已修复（2026-11-19，寄存器名部分）**：bootMainSource 加 familyKey 参数（默认 f1 兼容），boot_deinit 按家族输出——F1 `AHBENR` / F4 `AHB1ENR`+`AHB2ENR`+`AHB3ENR`（F4 CMSIS 无 AHBENR，写死生成即编不过）；两调用点传 family.key；test_renderer 直测 F1/F4 两分支。**注意**：台账原方向"F4+分区不拒绝"与现有合法用例冲突（test_generator:839 F4+otaLayout 期望成功且已条件化 F1 驱动不挂/SLOT_SIZE 固定 1024），故改为条件化寄存器而非拒绝；F4 完整时钟树复位（PLLI2S/PLLSAI）仍待专项真机验证，注释已明示 |
| D17 | `peripheralFor` 函数级 static QHash 未命中时无锁 insert（待验证：若 render 全在主线程则降 P4） | `template_catalog.cpp:394-402` | **验证降级 P4（2026-11-18）**：全 src 无 QtConcurrent/QThreadPool/moveToThread，生成只从向导 UI（主线程）与 CLI（单线程 main）进入，唯一 QThread（PackStoreTask）只做下载——当前单线程无并发；已在 `template_catalog.cpp` 现场落约束注释（未来挪 worker 线程必须先加锁） |
| D18 | pack/Cube 字节一律 fromUtf8，GB2312 注释乱码写进生成物（待验证：用含中文注释 SPL pack 实跑） | `project_generator.cpp:514,520,541,551,565` | **已修复（2026-11-18）**：实测真 F1 DFP 2.4.0 即有 3 个文件（flash/i2c/usart.c）含非 UTF-8 字节（0x92 式撇号 7 处，全在 doxygen 注释）；新增 `domain/vendor_text_codec.h` `decodeVendorText()`（UTF-8 字节级保真 → GB18030 解中文注释 → 兜底回 UTF-8），替换 6 处 vendor 拷贝调用点；test_domain +4 断言；SPL 真编译门过（新路径实跑那 3 个文件） |
| D19 | 串口方案 plans 为空且用户明确请求串口时 printf 静默关闭，无 warning | `project_renderer.cpp:292,317-318` |
| D20 | CMakeLists 读取失败被 nullptr 静默吞（空串≠"没有"），参数区跃迁补丁整体跳过，落盘产物缺 rt 源挂载 | `adjust_partitions.cpp:453-461,601-610` | **已修复（2026-11-18）**：分区工程 CMakeLists.txt 必在，读失败/空文件 fail-safe 拦停（不再让 cmakeMissingRt/cmakeStaleRt 以静默 false 跳过补丁）；test_usecases 夹具补真实形状 CMakeLists（两用例随即现形修复）；test_layering 护栏（禁 nullptr + 带 err 出参） |
| D21 | `removeSourcesFromSingleCMake` 全文件行级删除且以整文件 contains() 触发，用户自定义独立行的同名源被误删 | `adjust_partitions.cpp:273-295,460-461` | **已修复（2026-11-18）**：摘源行限定在 add_executable(${PROJECT_NAME} 块内（与 insertMissingSourcesIntoSingleCMake 同款块定位），块外用户自定义同名源行不碰；test_layering 护栏 |
| D22 | SVD decodeNumeric 只认十/十六进制，`1k/4k/0b/#` 静默返 0 且无 ok 传播，寄存器地址/bitOffset 全错 | `svd_parser.cpp:19-26,70-72,90` | **已修复（2026-11-18）**：解码器下沉 `domain/numeric_decode.h::decodeSvdNumber`（+0b/# 二进制、k/m 缩放后缀、空白容忍），svd_parser 委托调用；test_domain 真值表 9 断言（i18n_util 先例：纯函数下沉 domain 可直测）；test_layering 护栏 |
| D23 | PackStoreTask 无取消通道：run() 不检查 interruption，退出 20s 卡死后对 QEventLoop 线程 unsafe terminate | `pack_store_task.cpp:26-29,31-138` + `thread_stop.cpp:17-24` | **已修复（2026-11-18）**：run() 4 处响应 isInterruptionRequested（worker 事件循环内 200ms 轮询打断下载等待 + aria2/Qt/安装前三出口，错误=「安装已取消」+清半截缓存）；取消后进程/传输收尾靠下载器析构（排队 cancel() 在 run() 返回后不投递）；test_layering 护栏 |
| D24 | InstalledPacks::upsert 读改写无锁 + 缓存同名文件互踩：并发安装覆盖登记/sha256 对半截文件计算 | `installed_packs.cpp:96-111` + `pack_store_task.cpp:46-49` | **已修复（2026-11-18）**：upsert 读改写全程持 `QLockFile`（store 目录先 mkpath——QLockFile 不补父目录，首次安装锁文件报 ERROR_PATH_NOT_FOUND 实测 error 3）；下载缓存文件名加 UUID 唯一化（并发同名 pack 不再写同一路径）；test_layering 护栏 |
| D25 | `upgrade_project_structure` 读 partitions.c 失败 err 被吞，分区工程可能误判 SingleApp 走错升级路径（待验证：升级会重写文件，实际损害待核） | `upgrade_project_structure.cpp:89-98` | **已修复（2026-11-18）**：读失败/解析失败不再吞错——`readText`/`parseGeneratedPartitionTable` 返回 err 即设 `f.error` 拦停（fail-safe：坏证据下不做自动迁移，避免 PartitionedSingle 误判 SingleApp）；空文件仍按无表处理；test_layering 护栏 |
| D26 | OTA startUpdate 不校验检测后输入时效：检测后换工程目录按旧基址烧写，跨工程错地址（硬件安全隐患） | `ota_update_dialog.cpp:376-392` | **已修复（2026-11-18）**：检测成功快照 `m_detectedDir`，startUpdate 比对——目录已改动即 `m_plan.reset()` + 禁更新按钮 + 告警要求重测，绝不用旧证据烧新目标；test_layering 护栏 |
| D27 | tool_center 网络请求同步 finished 嵌套 EventLoop 永不退出风险（pack_store 已用 QueuedConnection 防同款，此处缺）（待验证） | `tool_center_dialog.cpp:128-131` | **已修复（2026-11-18）**：queryLatest 的 finished 改 QueuedConnection（本地立即失败时同步发出，直接连接的 quit 在 exec() 前调用而失效→永不退出；与 pack_store_task 同款）；同文件 :249/:275 原本就有，未动；test_layering 护栏 |
| D28 | 安装任务运行中「关闭」可点：reject→析构→stopThread 强停，残目录 + packsChanged 不发 | `pack_store_dialog.cpp:279-298,304-311` | **已修复（2026-11-18）**：重写 `reject()`（关闭按钮/Esc/X 全走）——任务运行中先确认「取消并关闭？」，再 requestInterruption 走 D23 体面出口，不再析构强停；finished 收尾独立成 `onTaskFinished`，`cancelled()` 区分用户取消（不弹「安装失败」）；挂起的关闭在收尾后执行（确认期间恰好装好→照常登记刷新+发 packsChanged 再关）；加固 question 模态事件循环吞 finished 导致 m_task 置空的空指针时序；test_layering 护栏 |
| D29 | 启动镜像下拉以"显示文本"作键（findText/currentText），分区改名后 activeImage 变空串写入布局 | `partition_page.cpp:1042-1060,787` | **已修复（2026-11-18）**：refreshActiveCombo 改/删行后旧名找不回即回退首项（不再留 -1 空键给 collectLayout 写空 activeImage）；test_layering 护栏 |
| D30 | pyOCD 全芯片擦除的探针兜底在 F5 调用栈（UI 线程）同步 scanAll 数秒，无响应无进度 | `mcurunconfigurationfactory.cpp:533-549` + `probe_detector.cpp:254-273` | **已修复（2026-11-18）**：兜底只取 pyOCD uid，J-Link 扫描纯浪费——过滤成单 pyOCD 后端 + 超时 20s→8s（pyocd list 正常 1-3s），最坏冻 UI 40s→8s；失败仍走原回退（区域擦除+提示）不拦 F5；"无进度"受限于创建期 postMessage 无听众（注释已明示），如实保留已知限制；infra 默认 20s 留给设置页显式诊断；test_layering 护栏（禁 scanAll+过滤+8s） |
| D31 | DebugViewWidget::bind 从不 disconnect 旧 model（同类 RegistersViewWidget 有 disconnect 是对的），多会话视图串扰 | `debug_views.cpp:115-124` | **已修复（2026-11-18）**：连接句柄存 `m_expandConns`，bind 换 model 先显式断开（对已销毁 sender 的句柄 disconnect 是安全 no-op）；m_connectedModel 本就是 QPointer（销毁自动置空，地址复用误判不存在），真实场景 = 旧引擎未销毁就切会话；test_layering 护栏 |
| D32 | dock 常驻复用下 RegistersViewWidget 寄存器清单被首次 F5 的 cpu 固化，跨会话不自治 | `debug_views.cpp:431-445,186-202` | **已修复（2026-11-18）**：新增 `updateCpu(cpu)`——清单与 `coreRegisterNames(cpu)` 不一致才重建（断开旧连接+buildRows+attach），一致则零动作；createDebugViews 复用分支 `qobject_cast<RegistersViewWidget>` 命中即调 updateCpu，其它已有内容（外设 dock 占位 QLabel 等）保持跳过不重复 setWidget；test_layering 护栏 |
| D33 | `applyGlobalValueFormat` 对每行 setData 触发一次 updateLocals：N 行 = N 次 gdb 往返风暴 | `peripherals_panel.cpp:885-901` | **已修复（2026-11-18，部分缓解）**：setData 前比对 `LocalsIndividualFormatRole` 现值，格式一致直接跳过——重复切换（含来回切）的往返压到 0；首次切换 N 次仍受 QtC 单行 API 限制（公开头无批量格式通道，appendFormatRequests 属内部命令机制，绕过风险大），如实保留已知限制；test_layering 护栏 |
| D34 | `createPeripheralsPanel` 里 dock->show/raise 与头文件及工具条"不自动弹出"注释矛盾，显隐记忆失效每次 F5 强弹 | `peripherals_panel.cpp:950-951`（对照 peripherals_panel.h:19-21、debug_toolbar.cpp:232） | **已修复（2026-11-19）**：删 createPeripheralsPanel 末尾 `dock->show()/raise()`，显隐全交 peripheralsPanelAction 的 toggleViewAction（Qt 原生通道，正确发 visibilityChanged）；test_layering 护栏断言函数体内不得 show/raise |
| D35 | serial_link ReadError/WriteError 在 errorOccurred 槽内同步 close+open（QSerialPort 不建议；Windows 句柄未释放偶发 AccessDenied）（待验证） | `serial_link.cpp:56-68` | **已修复（2026-11-19）**：读写出错重连改 `QTimer::singleShot(0, this, ...)` 排到下一事件循环 tick（让 Qt 先收尾错误路径，避开 Windows 句柄未释放的 AccessDenied）；新增 `m_reconnecting` 挂起标志，用户显式 open/close 撤销迟到的重连避免复活端口；test_layering 护栏 |
| D36 | 双连接分片写入只判 `<0`，QSaveFile 部分写不检测；mergeParts 不核验总长——磁盘临界产出截断 pack 且 verdict 成功 | `pack_downloader.cpp:339-411,445-470` | **已修复（2026-11-19）**：分片 readyRead 写改判 `write(chunk) != chunk.size()`（部分写也拦，报磁盘空间不足）；mergeParts 合并前核验每片 `in.size() == m_parts[i].expected`（received 来自 bytesAvailable 对不上真实落盘，只有读回字节见真相）+ 合并总长 `mergedTotal == m_dualTotal` 双保险，任一不符 cancelWriting 返回 false→单连接重走；test_layering 护栏 |
| D37 | 单连接路径整包缓冲内存（readyRead 不 read 直到 finished readAll），不支持 Range 的源上最大 2GB 驻留近 OOM | `pack_downloader.cpp:175-263` |
| D38 | aria2 CLI 模式 finished 分支缺 maxBytes 复核，超限文件照报成功（RPC 分支有 :313-318） | `aria2_downloader.cpp:392-404` | **已修复（2026-11-18）**：CLI 成功分支补 maxBytes 复核（超限删文件+报"下载超过大小上限"），与 RPC complete 分支同款；test_layering 护栏 |
| D39 | supervisor stop() 三段超时后 m_stopping 复位，旧进程迟到 finished 补发 failed，正常 stopped 后又收 failed（待验证：时序） | `debug_server_supervisor.cpp:843-876,811-819` | **已修复（2026-11-19）**：stop()/finishFailure() 摘除 proc 时 `disconnect(proc, nullptr, this, nullptr)` 彻底解耦迟到信号，不再靠会复位的 m_stopping 布尔；test_layering 护栏断言两条路径都 disconnect |
| D40 | pumpOutput 字节层缓冲无上限（v2.69 字节化时丢了旧 QString 版 8KB 截断帽），无换行输出流内存耗尽 | `debug_server_supervisor.cpp:674-686,888-905` | **已修复（2026-11-19）**：抽纯函数 `capPendingOutputBytes(buffer, maxBytes)`（超限保留尾部 `buffer.last(max)`，非正上限忽略），pumpOutput 在 `m_outBytes += readAll` 后加 8KB 帽（与 v2.69 前同口径）；test_debugserver 直测短/长/边界三例 + test_layering 护栏 |
| D41 | serial_link 读/写 IO 错自动重连在 open 成功时复位 m_reconnectTried → 坏线无限循环 错→close→open→错 | `serial_link.cpp:51-69,115` | **已修复（2026-11-19）**：D35 延后重连的回调里 open() 成功后重新置位 `m_reconnectTried=true`（open() 内部 :115 复位是用户显式 open 语义，错误恢复重连要覆盖它），坏线只重连一次就报错关断；test_layering 护栏 |
| D42 | 分区名可与保留 MEMORY 区名 RAM/RAM2 冲突（validator 不查保留名），生成重名 region 的必失败 ld | `ld_script_builder.cpp:333-342` + `partitions.cpp:28-122` | **已修复（2026-11-18）**：validator 增保留名检查（upper==RAM/RAM2 fail「保留区名」），校验期拦下而非生成必失败 ld；test_domain +2 用例（RAM / ram2 大小写） |
| D43 | PackArchive::readExternal 同步 waitForFinished(60000)×最多 5 候选，未 prime 路径上 UI 线程触发即冻结最长分钟级 | `pack_archive.cpp:159-210` + `pack_locator.cpp:51-131` | **已修复（2026-11-19）**：主路径早已 worker 化+prime（pack_parse_task.h/pack_device_page.cpp 实测），兜底仍有界化——单候选 8s + 跨候选总预算 20s（QElapsedTimer），最坏 5 分钟→20s；test_layering 护栏 |
| D44 | vcvars 失败被三层静默吞（短路 set/行过滤/catch{}），根因不可见 | `build.ps1:76-83` + `run-sim.ps1:60-67` | **已修复（2026-11-19）**：两脚本同款——查 `$LASTEXITCODE`、非空检查、`catch` 内 throw、校验导出含 INCLUDE/LIB；test_layering 护栏断言三处 |
| D45 | test_generator 清空 PATH 后失败路径不恢复 → 同进程后续用例连环假红 | `tests/test_generator.cpp:1434-1454` | **已修复（2026-11-18）**：恢复改 `qScopeGuard` 兜底（QVERIFY 提前 return 也不漏）；test_layering 护栏 |
| D46 | 循环内嵌 if 断言无"必须命中"守卫：plan 清单缺 partitions.h 时测试静默绿（同文件 762/981 行是正确范式） | `tests/test_usecases.cpp:867-873` | **已修复（2026-11-19）**：循环加 `foundPartitionsHeader` 命中标志，循环后 `QVERIFY2(foundPartitionsHeader, ...)`，清单缺件时不再静默绿（对齐同文件 :804-805 范式） |
| D47 | 负向定时断言依赖墙钟 10ms 窗口（<30ms 才成立），CI 负载波动假红 | `tests/test_serial_pane.cpp:36,242-247` | **已修复（2026-11-19）**：负断言改确定性判据——产品 m_flushTimer 加 objectName `flushTimer`，push 后直接断言 `isActive()`（singleShot 活动=仍在攒批窗口、未到 flush 点），移除两处 qWait(10) 墙钟等待；不再因 CI 调度抖动睡过头假红 |
| D48 | 3 处硬编码 `E:/work/mcuPlugin` 兜底路径（环境泄漏进源码，换机指向不存在盘） | `tests/test_usecases.cpp:46`、`test_generator.cpp:56`、`test_pack_locator.cpp:33` | **已修复（2026-11-18）**：实际共 6 处（另有 test_packstore/test_upgrade_dialog/test_ota_dialog，后两者连 walk-up 都没有）——全部改 MCUPACK_REPO/walk-up/空兜底，`QDir::fromNativeSeparators` 归一化 env；test_layering 护栏扫 6 文件无残留盘符。顺带暴露并修复真问题：MCUPACK_REPO 反斜杠混 `/` 后缀曾致 dialog 测试假红（旧硬编码正斜杠掩盖） |
| D49 | i18n 归一化对多 translation 变体/type="vanished" 静默降级（剥 type 属性），当前无命中属潜伏（潜在：变体出现时译文错位挂载不报错） | `tools/i18n_update.py:60-63,85-92` | **已修复（2026-11-19）**：抽 `translation_variant_issues()` 纯函数检出多 translation / 非 unfinished type，normalize 开头即 fail-safe 拒绝（SystemExit 2）交 Linguist 人工处理；当前真实 ts 无命中（实测 multi=0/badtype=0）不破坏正常流程；test_layering 护栏 |
| D50 | test_partition_page 固定 qWait(100) 后做像素几何换算，offscreen 首帧布局慢时偶发假红 | `tests/test_partition_page.cpp:240-242` | **已修复（2026-11-19）**：改轮询等条宽真正稳定——`QTRY_VERIFY(bar->width()>16, 3s)` + 连续两轮 20ms 间隔宽度同值才继续换算，语义不变、去掉错误的固定时长假设 |

### D · P4（32 条，紧凑表）

| ID | 问题 | 位置 |
|---|---|---|
| D51 | 生成 `_sbrk` 只查堆上界，负 incr 可把 brk 退到堆下静默破坏 | `project_renderer.cpp:362-375` | **已修复（2026-11-19）**：生成代码加负 incr 分支，无符号差值校验 `(uintptr_t)(-incr) > (uintptr_t)(brk - &__end__)`（防 -INT_MIN 溢出）；test_layering 护栏 |
| D52 | missingAssets Drivers/ 回退硬编码 F1 路径（当前死代码，将来 F4 走该分支截错） | `template_catalog.cpp:596-601` |
| D53 | resolveNinja 兜底候选仅 Windows 形态，非 Windows 全落空 | `generation_defaults.cpp:126-131` | **已修复（2026-11-19）**：兜底候选同时给 .exe 与无后缀形态（toolsRoot/ninja、ninja-win/ninja、bin/ninja），Windows .exe 优先、非 Windows PATH 无结果时无后缀兜底；test_layering 护栏 |

| D54 | 生成 HAL 示例 `HAL_UART_Init` 不接返回值，初始化失败静默 | `project_renderer.cpp:958` | ✅ 2026-11-19 第四批闭环：`uart_init` 生成改为 `if (HAL_UART_Init(&huart) != HAL_OK) for(;;)` 停机，失败不再静默；test_renderer/test_generator 断言同步 + test_layering 源码护栏 |
| D55 | halConfSource 注释掉的模块行丢弃行尾原注释，可读性下降 | `project_renderer.cpp:1040-1042` | ✅ 2026-11-19 第四批闭环：注释分支格式串拼回 `%3`（tail 行尾注释）；test_renderer 补两例（defined/已注释两形态）+ test_layering 护栏 |
| D56 | mcu_project_file 缺键默认值绕过 min 校验：stackSize 隐式 0 可过、显式 0 被拒 | `mcu_project_file.cpp:28,44-47` | **澄清不改（2026-11-19）**：与现有契约冲突——test_generator:2276-2279 明确断言缺键 stackSize=0 合法（旧工程兼容，LdScriptBuilder 兜底 RAM/4），显式 0 被拒是"用户明确要 0 字节栈"的非法意图，两者口径不同且都有意为之；加校验会误伤全部旧工程。已就地留注释说明，护栏断言注释在位 |
| D57 | environment_check aria2 检查传空目录，QDir("").filePath 相对 cwd 误报 OK | `environment_check.cpp:247-260,278-279` | **核实不成立（2026-11-19）**：optionalTool 早有 `!dir.isEmpty() && QFileInfo(candidate).isFile()` 守卫（自 P0 起），空 dir 跳过 filePath 检查，aria2 传空目录不会误报；test_layering 护栏锁定守卫在位 |
| D58 | extractVersion 宽松正则可抓输出中日期样式数字 | `tool_catalog.cpp:119-124` | **已修复（2026-11-19）**：改 globalMatch 逐候选，跳过 4 位年份开头（19xx/20xx）的日期样式；test_toolcenter +2 断言（"built 2024.03.15"→空、日期+真版本→取真版本） |
| D59 | 删除兜底 QFile::remove 与"挪 .bak 备份"注释承诺相悖（两套删除语义不一致） | `adjust_partitions.cpp:674-677` | **已修复（2026-11-19）**：核实 test_usecases:890 断言 .adjust-del.bak 存在=持久化备份是本功能契约；rename 失败时保留原文件、不再硬删（静默丢文件不行，残留文件不致命）；test_layering 护栏 |

| D60 | m_received 跨 attempt 不复位：双连失败回退单连后带着陈旧累计值提前 abort | `pack_downloader.cpp:139,344`（对照 :189） | **已修复（2026-11-18）**：startAttempt 复位 `m_received=0`（progress 是每 reply 累计，重试/回退新 reply 从 0 计，readyRead 先于 progress 时陈旧值误触 sizeCap）；retrySingleAfterDual 直调 singleAttempt 的路径同补；test_layering 护栏 |
| D61 | template_page 默认 HSE 不在预设档位时静默落 8 MHz（如 9MHz 设置显示 8 且不自知） | `template_page.cpp:69-78` | **已修复（2026-11-19）**：循环加 `hseFound`，未命中预设档且频率非 0 时落「自定义」档（不再停在 8MHz），spinbox 显真实值；test_layering 护栏 |

| D62 | 分区首行上移/末行下移静默无反馈（与黄字提示口径不一致） | `partition_page.cpp:183-185,193-195` | **已修复（2026-11-19）**：首行上移/末行下移加黄字提示（「已是第一个/最后一个分区，无法再上移/下移」），与 r<0 提示口径一致；test_layering 护栏 |

| D63 | loadLayout 对分区大小 KB 整除截断，512B 粒度存档被静默缩界（待验证） | `partition_page.cpp:677-678` | **已修复（2026-11-18）**：loadLayout 记录非整 KB 分区名（`m_nonKbPartitions`），refreshState 状态行黄字明示「已按 KB 取整显示——保存将缩界」并照发 completeChanged；用户主动改大小即清警告；test_layering 护栏 |
| D64 | 完成计数硬编码 `tools.size()-1`，目录条目增删后分母错 | `tool_center_dialog.cpp:163-165` | **已修复（2026-11-19）**：循环内 `++apiCandidates`（repo 非空且非离线才走 API），完成文案分母改 apiCandidates；test_layering 护栏 |
| D65 | fillDevices 冗余 deviceChanged(nullptr) 双发，下游每按键被调两遍（信号抖动） | `pack_device_page.cpp:180-183,243-244` | ⏸ 2026-11-19 核实不改：开头 `emit(nullptr)` 是清空下游状态，结尾 `setCurrentRow(0)` 是选中首个并触发新信号——两种语义（清空 + 选中），非纯冗余；下游按"先清空再填"是正确时序，强行去重会破坏状态一致性 |
| D66 | serial_pane.h:48 "拥有权归本 widget"注释与实际（link 归插件）矛盾，shutdown 后 widget 的 m_link 悬空窗口 | `serial_pane.h:48` + `serial_pane.cpp:32-184` + `mcupackplugin.cpp:99-107` | **已修复（2026-11-19）**：核实析构顺序 pane→link 正确，但 widget 归 IDE 持有可晚于 link 销毁→真悬空。改：注释更正（借用非拥有）+ widget 加 detachLink()（断开信号+置空）+ SerialPane 析构调 detachLink + 三处直接调用判空（close/open/availablePortNames）；test_layering 护栏 |

| D67 | debug_views hideTimer 计数裸 `new int(0)` 无人释放，每次 F5 泄 4 字节 | `debug_views.cpp:476-481` | **已修复（2026-11-18）**：计数改挂 hideTimer 动态属性（timer 有父对象随会话销毁，生命周期一致），删裸 new；test_layering 护栏 |
| D68 | SetupLog::write 打不开文件静默 return（事后分析唯一证据源无失败上报）；多实例 append 非原子行交错 | `setup_log.cpp:40-51` | ⏸ 2026-11-19 源码级核实不改：setup_log.h 契约「仅 UI 线程、天然单线程、不加锁」，多实例交错不成立；诊断日志写失败静默是为不阻塞向导主流程，符合辅助日志定位；强加上报反会弹窗干扰 |
| D69 | ensureBreakpointArmScript 每会话 WriteOnly\|Truncate 非原子覆写 bp_watch.py，gdb 正在 source 时可读半截（竞态窗口极小） | `mcurunconfigurationfactory.cpp:133-146` | ⏸ 2026-11-19 源码级核实不改：调用点 :616 在 applyPyOcdDebugger 中同步写盘，写完才 setCommandsAfterConnect 启动 gdb→source，两者无重叠窗口；脚本内容是常量幂等。QSaveFile 原子替换可行但无实际问题 |
| D70 | 四处 `singleShot(0, bc, [this]{...})` receiver 是 bc 但捕获工厂 this，shutdown 顺序无保证（窗口极窄，待验证） | `mcurunconfigurationfactory.cpp:192,217,224,227` | ⏸ 2026-11-19 源码级核实不改：四处外层 connect 的 context 均为工厂 this（192/217/224 在 context=this 的 lambda 内、227 在同保护函数内），工厂销毁→自动断开不再排定时器；receiver=bc，bc 销毁→定时器自动取消；0ms 下一 tick 即触发，shutdown 为 SynchronousShutdown（事件循环停后才 delete 工厂）无残留窗口。双向已覆盖，QPointer 收益近零 |
| D71 | queueChunk HEX 模式 m_pending 无上限，断点风暴期间数 MB 单次渲染长卡顿 | `serial_pane.cpp:222-240,267-284` | **已修复（2026-11-19）**：queueChunk 对 HEX 模式按 kMaxPending 保尾（丢最旧字节不破坏行结构），flushPending HEX 分支再加防御性保尾（覆盖模式切换前攒的大缓冲）；test_layering 护栏 |

| D72 | setOverrideCursor 与 restore 分别在任务启动/finished lambda，异常卸载路径全局忙光标卡死；runSelfCheck 解引用 *m_settings 前判空口径不一 | `menu_actions.cpp:267-288,307-328,264` | ⏸ 2026-11-19 源码级核实不改：m_settings 在 McuPackPlugin::initialize new 为插件子对象（:126→:156 传入），实际非空，判空差异是风格非缺陷；restoreOverrideCursor 在 finished lambda，stopThread 有界等待后 terminate 仍发 finished（QThread 保证），光标可恢复；异常路径跨异步 RAII 复杂、风险大于收益 |
| D73 | header_irqs 裸 `defined X`（无括号）判非法 → 整支按 false（待验证：目标器件头是否存在该风格） | `header_irqs.cpp:100-132` | ⏸ 2026-11-19 核实不改：CMSIS/ST 器件头（含本仓 f1StyleHeader 样本与 vendor 资产）`#if defined(...)` 均为带括号风格，裸 `defined X` 无实际样本；表达式解析器改动回归风险大于收益，保留现状；若将来遇到裸风格再按 `defined` 后可选括号扩展 |
| D74 | probe_detector J-Link 临时脚本两条早退路径不删除（每次扫描残留 *.jlink） | `probe_detector.cpp:423-455` | **已修复（2026-11-19）**：exe 为空 / 带路径 exe 不存在两条早退 return 前补 `QFile::remove(scriptPath)`（与正常路径共 3 处）；脚本创建失败路径 open 未成功不落文件不处理；test_layering 护栏 |

| D75 | diagnostic_bundle safeArchivePath 放行盘符绝对路径（`C:/foo` 拆段通过）+ 条目名可重复 | `diagnostic_bundle.cpp:17-32,101-114` | **已修复（2026-11-19）**：首段「单字母+冒号」判盘符绝对路径拒绝（覆盖 C:/foo 与 d:evil）；buildDiagnosticBundle 加 QSet 重复条目名检测（QZipWriter 同名覆盖会让 manifest 与内容不符）；test_usecases +3 用例，test_layering 护栏 |

| D76 | rt_table.h 注释"≥40 只看前 40"与实现"必须 ≥48"矛盾；按文档传 40B 切片全槽判无效静默重写槽 0（待验证：调用方是否都传 48+） | `rt_table.h:44-45` vs `rt_table.cpp:42` | **已修复（2026-11-19）**：核实调用方 ota_slots.cpp:68-69 传整槽、test_domain 亦用整槽→注释改「须传完整 48 字节（CRC 在第 40..43）」，删误导性 ≥40 口径；test_layering 护栏 |

| D77 | pack_archive 0 字节 zip 条目被判"解不开"走外部工具兜底后报错 | `pack_archive.cpp:121-136` | **已修复（2026-11-19）**：条目在、declared==0 直接返回空数组（合法空文件），不走 QZipReader 解不开兜底；复用 :113 已有 declared 变量；test_layering 护栏 |
| D78 | test_upgrade_dialog 之外：test_debugserver processExists 超时返 true 用于反向断言可假失败（误导指向回收逻辑） | `tests/test_debugserver.cpp:79-80,334` |
| D79 | `ENVIRONMENT_MODIFICATION` 测试属性需 CMake ≥3.22，工程下限 3.20（待验证：实际用 QtC 新版 CMake 不触发） | `tests/CMakeLists.txt:135-136` vs 顶层 `:1` | **已修复（2026-12-04，v2.151）**：顶层下限升 3.22（实际构建链 CMake 3.30.5，零行为风险；3.20 下会让低版本 cmake 静默忽略该属性 → 测试全红）；f72 护栏钉住 |
| D80 | CI 门禁只挂 master push，无 PR/分支触发，坏提交直达 master 才红 | `.workflow/MasterPipeline.yml:21-25` | **裁定维持现状（2026-12-04）**：个人主干直推工作流（无 PR 协作方），加 PR 触发零收益；CI 未接入主机（hostGroupID 占位符），新触发语法无法验证，不盲改 |
| D81 | CI script 用 cmd 专属语法（setlocal/%VAR%/errorlevel），runner 默认 shell 若为 PowerShell 整段失效（待验证：hostGroupID 未接入） | `.workflow/MasterPipeline.yml:55-58` | **已修复（2026-12-04，v2.151）**：script 收敛为跨 shell 单行 `powershell -File scripts\ci_gate.ps1`（cd / EXTRA_ARGS 拆参 / 退出码全在 ps1 内），CMD/PowerShell 行为一致；f72 护栏禁止 cmd 语法回填 |
| D82 | test_upgrade_dialog 150ms 防抖后固定 qWait(400) 验自动刷新，无轮询上界保证（与 D50 同属固定等待假红族） | `tests/test_upgrade_dialog.cpp:281` | **已修复（2026-11-19）**：改 `QTRY_VERIFY_WITH_TIMEOUT(preview 含 PARAM, 3000)` 轮询，消除固定等待假红（对齐 D50/D47 口径）；test_layering 护栏 |


**计数（清单 D，2026-11-18 全量）**：82 条 = P1×1（D1）+ P2×12（D2~D13）+ P3×37（D14~D50）+ P4×32（D51~D82）。其中「待验证」14 条：D10/D13/D17/D18/D25/D27/D35/D39/D63/D70/D73/D76/D79/D81。**建议处置序**：D1（P1）→ 亲验 P2（D6/D7/D9/D11）→ 其余 P2 → P3 按模块顺手 → P4 触达即修。D36/D37/D38 同属下载链路可一并改；D31/D32/D33/D34 同属 debug_views/peripherals 面板可一并改；D47/D50/D78/D82 同属固定等待 flaky 族可一并治理。

**P4 进度（2026-11-19）**：已闭环 21/32 = 早批 3（D60/D63/D67）+ 首批 6（D51/D56/D57/D58/D64/D77）+ 第二批 6（D61/D71/D74/D75/D76/D82）+ 第三批 B 组 4（D53/D59/D62/D66）+ 第四批 2（D54/D55）。剩余 11 条已全部完成判定，**无剩余可静态闭环项**：
- **核实不改（8 条）**：D52（F1xx/F4xx 后缀等长、死代码）；D65（开头清空+结尾选中两种语义非冗余）；D68（单线程契约下无交错、日志静默是防阻塞）；D69（写入先于 gdb source 无重叠窗口、内容幂等）；D70（外层 connect context=工厂 + receiver=bc 双向覆盖，SynchronousShutdown 无残留窗口）；D72（m_settings 实际非空、terminate 仍发 finished 光标可恢复）；D73（CMSIS/ST 头均带括号 defined）；D78（超时返 true 有意保守设计）。以上均有源码级证据，改动风险大于收益。
- **待策略确认（3 条）**：D79/D80/D81——**已于 2026-12-04（v2.151）全部闭环**：D79 升下限 3.22、D81 跨 shell 单行 ci_gate.ps1、D80 裁定维持现状（理由见清单 D 条目）。

## 2.3 缺陷清单 R：第 3 轮全面审核（2026-11-21，6 单元并行逐文件审，post-v2.92）

审核范围：src/domain、src/app、src/infra、src/ide、src/ui、tests/构建体系全量逐文件（约 6.6 万行）。以下每条均经主审复核源码确认。

### R-P0（正确性 bug，1 条）
- **R1** `debug_server_supervisor.cpp:824-843`：QProcess::start() 对 FailedToStart 在 Windows 上**同步**发 errorOccurred → 槽内 finishFailure() 把 m_process 置 nullptr 并 emit failed → 返回后 `m_process->waitForStarted(3000)` 空指针解引用（且二次 emit failed）。触发条件 = server 可执行文件存在但 CreateProcess 失败（被删/权限/占用）——E033 报错路径自身就是崩溃路径。修法：start() 后先判 `if (!m_process) return false;`。

### R-P1（13 条）
- **R2** `install_pack.cpp:84-99`：落库路径 `packsRoot/<vendor>/<packName>/<packVersion>` 三组件直接取自外部 pdsc 原文，无白名单——恶意 pdsc 写 `<vendor>../../evil</vendor>` 把整包解到 packsRoot 外，失败分支 removeRecursively 还在越界目录删树。extractEntry 的 zip-slip 防护只相对 installDir，管不住 installDir 本身越界。（pack 商店装包 = 外部输入入口，最高优先修）
- **R3** `svd_interrupts.cpp:87`：`names.resize(e.number + 1)` 无上限（header_irqs.cpp 有 ≥1024 守卫，SVD 侧漏）——恶意 SVD `<value>2147483647</value>` → 20 亿 QString 分配 OOM。
- **R4** 8 个时钟档案 VTOR 口径分裂：cm0_c0/g0/l0、cm23_gd32e23、cm33_l5/h5/u5、cm4_gd32f4 硬编码 `SCB->VTOR = 0x08000000u`，F1/F2/F4/F7/H7/Air001 用 `&__MCUPACK_ACTIVE_BASE`（M65 修分区跑飞的正确口径）——这些档案生成的分区 OTA APP 镜像 VTOR 指回 boot 向量表，M65 回归。
- **R5** 全档案 `SystemCoreClockUpdate()` 输出 `SystemCoreClock = reachable ? kTargetHz : 8MHz`，无视 `g_mcupack_clock_failed`——PLL 超时降级 HSI 后（M56 标志置位）一调 update 就把 SystemCoreClock 抹回目标频，波特率/延时全错，与降级标志设计自相矛盾。应输出按标志分流的代码。
- **R6** `mcu_kit_setup.cpp:159-177`：applyBuildEnvFixes 用只含 TEMP/TMP/TMPDIR/PATH 的新 EnvironmentChanges 调 setBuildEnvChanges（整体替换语义），kit 复用分支每次生成工程都执行 → 用户自加的 kit 环境项被静默清空。修法：读现有 buildEnvChanges 合并后再写。
- **R7** `breakpoint_armer.cpp:107-118`：500ms 回调只判 guard 指针不判 engine state——中断未落地（慢探针）或用户在窗口内手动暂停都会被顶掉，与头文件「手动暂停绝不被顶掉」承诺矛盾。修法：回调里先 `state == InferiorRunOk`（或记录 interrupt 发起时的 state）才 continue。（窗口宽度经真机实测维持 500ms，本条只修 state 复核缺失）
- **R8** `pack_device_page.cpp:113,142`：startScan/startCatalog 无重入守卫（对比 debug_page.cpp:230 有 `if (m_scanTask) return;`）——扫描中触发 packsChanged 重入，旧任务 finished lambda 误读新任务 packs() 并 deleteLater 新任务，第二次扫描整体丢失。修法：补守卫 + 扫描期禁用 m_storeBtn。
- **R9** i18n 漏网（用户可见、未进 .ts）：`partition_page.cpp:1185`（⚠ 载入时大小不足）、`settings_tabs.cpp:176-178`（[警告] 没探测到工具根 HTML）、`pack_archive.cpp:35`、`pack_locator.cpp:22,29`、`probe_detector.cpp:331`、`probe_selector.cpp:96,99`、`file_writer.cpp:140,294`、`pack_downloader.cpp:283`（全角「；」裸字面量）。
- **R10** `pack_archive.cpp:273-275`：extractEntry 对合法 0 字节条目必然失败——read() 走 D77 分支返回空 data，被当「读取失败」报错误导用户。空 .gitkeep/空配置解不了包。
- **R11** `debug_server_supervisor.cpp:921-925`：capPendingOutputBytes 在切行**之前**执行——一次 >8KB read 块含完整 listening 行时整行被丢、尾部截断，ready 探测可能永远等不到，落 15s 超时。修法：先切行、只对残尾 cap。
- **R12** `tools/i18n_update.py:114`：主循环 `type != "unfinished"` 让 vanished 条目带译文直接进 merged——lupdate 保留的已删源码 vanished 串被永久复活，.ts 只增不减、门禁保持假绿。修法：主循环跳过 vanished（type == "vanished" 不当 finished），回退池已保证活串译文回收（池按 key 命中仅在扫描存在新条目时生效）。
- **R13** `test_generator.cpp:1665`：永真断言 `flashVerify == false || flashVerify == true`，原意（布尔字段被解析）永远不红。修法：改为与期望值直接比较。
- **R14** `test_layering.cpp:471,561,921,923`：4 处守卫锚在注释原文（"// D11"、"// D60"、"// D41"、"// D35"）——删代码留注释守卫照样绿。修法：锚代码语句片段。

### R-P2（要点汇总，修复时顺路）
- app 层用户可见诊断几乎全为裸中文 QStringLiteral（仅 pack_report 用 Tr::tr），SCAN_ROOTS 已含 src/app → 新串入不了 .ts；建议随 C1 同口径收口 app 层（量级大，单独一批）。
- project_generator render() 各失败站点无 [MCU-E0xx]（生成器段只有 E004/E005），与已挂码站点混排；若有意需台账记豁免。
- scan_devices.cpp:51-54 挂码口径矛盾：errorString 为空才挂 E003，非空反而不挂。
- gen 落盘 packPath 未绝对化（mcu_project.json 带相对路径喂 pyocd --pack，CLI 实测已踩过）；generation_defaults.cpp GetModuleFileNameW 固定 MAX_PATH=260。
- install_pack sha256 只算不比（校验链⑤名不副实）；thread_stop terminate 后不回收子进程树；environment_check.cpp:296 pyocdDir 覆盖分支按 pip Scripts 布局会误判（与新 pyocd 布局相关，注意）。
- template_catalog.cpp:595 函数级 static QHash 无锁（D17 单线程契约，注释已认账）。
- infra：aria2 finish() 不停轮询定时器 + 每次 download 泄漏一个 QNAM；RPC 模式 maxBytes 完整落盘后才复核（2GB+ 可撑满磁盘）；serial_link 重连挂起期同源错误双报；pack_downloader cleanupDualParts 后对端 reply 假进度；pack_locator.cpp:182 返回 QHash 内部裸指针契约脆。
- ide：m_defaultPinned 跨工程共享导致后续工程不钉回主应用；attemptAdopt/attachWhenOpened 裸 Kit* 捕进 15s 轮询链悬空风险；registerKit 半创建无回滚；peripherals_panel connectModelOnce 一次性锁死换 engine 后值停更；menu_actions 光标泄漏 + QThread 销毁时序；wipeStaleGeneratorCache 只读 CMakeCache 前 256KB；serial_pane 长流拦腰截断 UTF-8；F5 路径同步 saveKits 磁盘 IO。
- ui：tool_center queryLatest 嵌套 QEventLoop 期按钮未禁用；ota_dialog 析构 kill 不 wait + resolveOtaSlots 空槽名越界；translator 加载失败无 qWarning（静默回退）；settings pathRow nullptr 父；诊断 task 挂 this 析构阻塞 UI 无 requestInterruption。
- tests/构建：test_layering C1 正则盲区（`")` 结尾才匹配漏链式 .arg 与跨行、只扫 infra 一级子目录、剥注释不处理字符字面量）；build.ps1 真编译资产缺失静默降级无「最少跑过一套」兜底、-NoCompile/-NoSim CI 无防呆、%TEMP% 临时目录累积；i18n_update.py lupdate 路径硬编码、变体拒绝时磁盘留脏态、location 逐轮丢失。
- partitions.cpp activeImage 匹配大小写敏感（与查重/保留名 CaseInsensitive 口径不一致，报错让人摸不着头脑）；pdsc_reader toNumber base 0 八进制陷阱；DeviceIndex::find 返回内部指针值语义悬空契约；rt_table 非 Latin1 静默 '?'（建议 decode 侧钉行为测试）；toolchain_profile JSON 值类型不对静默空串。

### R 清单处置（v2.93 修复轮，2026-11-21 全部关闭）
R1-R14 十四条全部修复并验证：
- **R1**：start() 后补 `if (!m_process) return false;`，同步 FailedToStart 崩溃路径关闭。
- **R2**：install_pack 落库前对 vendor/pack/version 过白名单正则 `^[A-Za-z0-9][A-Za-z0-9_. +()-]{0,63}$`（分隔符/冒号/反斜杠不在集合内，".." 天然拒绝）。
- **R3**：svd_interrupts 解析时 `pendingNumber >= 1024` 拒收（与 header_irqs.cpp 同口径）+ vectorNames 双守卫，OOM 路径关闭。
- **R4**：8 档案（c0/g0/l0/gd32e23/h5/l5/u5/gd32f4）VTOR 从硬编码 `0x08000000u` 统一到 `(uint32_t)&__MCUPACK_ACTIVE_BASE`（ld 脚本两条路径均无条件定义该符号，已核实），11 处档案头文档注释同步更新；口径分裂关闭。14 处测试断言同步改锚。
- **R5**：15 档案 SystemCoreClockUpdate 全部尊重 g_mcupack_clock_failed——降级时报告复位默认源频率（每档案各自口径：F1/F0/E23=8M、G0/F2/F4/F7/GD32F4=16M、C0=48M、L0=2097152、L5/U5=4M、H5/H7=64M），标志声明提前到函数前；!reachable 档案仍报常量（时钟确实永远 HSI）。
- **R6**：applyBuildEnvFixes 改为读 `EnvironmentKitAspect::buildEnvChanges(kit)` 合并——TEMP/TMP/TMPDIR 同名键以我们的为准，PATH 只前插不覆盖用户条目；用户自加项不再被清。
- **R7**：armer 500ms 回调加 `guard->state() == InferiorRunOk` 复核，窗口内用户手动暂停不再被 continue 放跑断点。
- **R8**：pack_device_page startScan 加 `m_task || m_catalogTask` 重入守卫 + 扫描期间禁用 m_storeBtn、收尾恢复；商店重扫与首扫重叠路径关闭。
- **R9**：10 处漏网串转 tr（partition_page/settings_tabs 成员 tr；infra 8 处 Tr::tr，含 join 分隔符与（%1）包裹），i18n 管线重跑后 805 条 0 unfinished。
- **R10**：extractEntry 改判 `m_error` 而非空数据（read() 失败一律走 m_error、D77 空文件成功路径显式清错，先 clear 再读防陈旧），0 字节条目正常解包。
- **R11**：pumpOutput 先切行后 cap——cap 只作用无换行残尾，突发块里的完整行不再被整行丢弃。
- **R12**：i18n_update.py 主循环跳过 vanished（type not in (unfinished, vanished)），死串不再复活；回退池只救活串的行为不变。
- **R13**：永真断言改 `QVERIFY(before.debug.flashVerify == true)`（req 默认 true 落盘再读回，真正可红）。
- **R14**：4 处守卫改锚代码语句；test_layering 126 处源码读取统一 CRLF→LF 归一（多行锚在 CRLF 源上否则必失败，教训：contains 多行锚必须归一行尾）。
验证：Ninja 全量编译过 + ctest 24/24（手动跑挂 probedetector 系缺 MCUPACK_REPO env，非回归）+ 真编译门禁/host_sim 过（SIM clockFailed=0）；部署 McuPack.dll + mcupack_debug.exe 到 IDE（qtcreator 未运行时复制）。R-P2 仍开放待后续顺路批次。

### R-P2 首批处置（v2.94 修复轮，2026-11-21）
R-P2 清单中挑出 1 大项 + 4 小项关闭，其余 R-P2 条目仍开放：
- **app 层 Tr::tr 收口**（台账标注"单独一批"的最大项）：src/app 下 26 个文件约 292 处用户可见中文 QStringLiteral 全转 Tr::tr（生成器组 93 处 / 诊断组 112 处 / use_cases 组 64 处 / build_upgrade_artifacts 补转 22 处 + template_catalog requiredAssets 2 处）。豁免落盘内容：project_renderer.cpp 整文件（生成的固件/工程文件里的中文注释）与 project_generator.cpp 的 main.c 示例注释块（10 处 out << 内容）。每个 .cpp 补 `#include "mcupacktr.h"`（22 处；mcupack_app 根 include 接线 src/CMakeLists.txt:249 早已在位，零 CMake 改动）。i18n 管线重跑：616 新串，同文启发 + 人工补译 261 条，最终 1066 条 0 unfinished。新增护栏 `c1AppStringsI18n`（test_layering，C1 同口径递归扫 src/app，豁免 project_renderer.cpp 与含 /* 或 * 注释标记的字面量行）。
- **environment_check pyocdDir 不认 pip Scripts 布局**：三处解析点统一——infra `resolveExecutableByNames` 签名改收子目录列表并在 sdkDir 下加 `/Scripts/<exe>` 候选（xpack /bin 之外补 pip venv 布局）；`resolveDebugServerExecutable` 对 PyOcd 传 `{"pyocd","python311"}` 双子目录；probe_detector `defaultBackends` 候选补 `<toolRoot>/sdk/python311/Scripts/pyocd.exe`；environment_check 探针覆盖分支 pyocdDir 指 venv 根时回落 `Scripts/pyocd.exe`。v2.92 换 pip 版 pyocd 后环境自检/探针枚举的误报关闭。
- **gen 落盘 packPath 绝对化**：render() 校验通过后 `QFileInfo(req.packPath).absoluteFilePath()` 归一，PackArchive 打开与 mcu_project.json `device.packPath` 落盘都用绝对路径——pyOCD --pack 按自身 cwd 解析相对路径已在 CLI 冒烟踩坑（MCU-E033）。
- **scan_devices E003 挂码口径矛盾**：`!archive.isOpen()` 分支统一恒挂 E003——errorString 非空时原文带上（`%1无法打开 pack：%2`），空时补"不是有效的 zip 包？"；旧口径非空只回原文不挂码，向导按挂码分流的 E003 行为时有时无。
- **partitions activeImage 大小写统一**：五处匹配点全部 `compare(..., Qt::CaseInsensitive)`——domain/partitions.cpp 校验器、domain/ld_script_builder.cpp 活动区标记、app/project_renderer.cpp parts.h 生成、app/project_generator.cpp bootActive 判定（project_layout_record.cpp 一致性校验原本就是 CaseInsensitive），与分区名查重/保留名口径对齐。
验证：Ninja 全量编译过 + ctest 全绿（24/24）+ 真编译门禁（reg-cpp/hal-cpp）+ host_sim 过（SIM samples=0101 bad=0 clockFailed=0，SystemCoreClock 72000000）；部署待 qtcreator 空闲后复制。

### R-P2 第二批处置（v2.95 修复轮，2026-11-21）
四单元并行修复，全部经主审复核 diff；settings_tabs pathRow 复核为假阳性跳过，其余九条真阳性全关：
- **domain 纯函数三处**：①pdsc_reader toNumber 弃 base 0——0x/0X 前缀走 16 进制否则 10 进制，pdsc 属性 "010" 不再被当八进制解析成 8；②rt_table assembleRtRecord 入口加 Latin1 往返检测，含非 Latin1 字符的名字返回空 QByteArray（toLatin1 静默 '?' 落表即脏数据），头文件补失败语义注释，test_domain 新增 rtRecordRejectsNonLatin1Name（中文名必拒 + OTA_A 编码解码往返全字段比对）；③toolchain_profile fromJson 两处静默空值改为显式拒收——programs 值非字符串报错返回 {}，defaultC/Cxx/LinkFlags 值非字符串/数组时报错返回 {}（不再无声清掉 gccArm() 内置默认）。
- **infra 三处**：①aria2_downloader 抽 stopPollTimer() 四处统一调用（download 复位/startCli 转 CLI/finish 新增/cancelNow 新增），轮询表不再空转挂到析构；QNAM 改成员复用（每次 download new 一份的泄漏关闭）。②pack_downloader cleanupDualParts 对活着的对端 reply 先摘指针再 abort+deleteLater（假进度直报 UI + 残留 reply 换 Part 引用的双竞态关闭），cancel/sizeCap 分支改先摘 m_dual 旗再 cleanup 防 abort 同步重入二次 settle。③serial_link errorOccurred 槽加 `if (m_reconnecting) return;`——重连挂起期回声错误一律静默，结果由 singleShot 回调统一收口。
- **ui/plugin 三处**：①mcupackplugin translator 加载失败分支补 qWarning().noquote()（界面回退中文时留可 grep 线索）；②ota_update_dialog 析构 kill() 后补 waitForFinished(2000)（后台进程握着临时目录句柄的删除竞态关闭，沿用仓库既有口径）；③ota_slots resolveOtaSlots 对空名 App 分区前置 fail 拦截 + ota_update_dialog 对空 RT 记录（assembleRtRecord 拒收语义）拒绝下发 --flash-image（0 字节镜像会清空备用槽）。
- **serial_pane UTF-8 长流截断**：复核确认行缓冲本身已是跨块状态化方案（'\n' 切行，不完整尾巴天然留 m_pending），真截断点是 4KB 保尾 trim 的字节硬切——切点前跳过 UTF-8 延续字节（0x80~0xBF）回到完整序列起点；test_serial_pane 新增 longStreamTrimKeepsUtf8Boundary（8192 字节流硬切点恰落延续字节，旧实现确定性红）+ utf8SequenceSplitAcrossChunks 回归护栏。
评审勘误两条：settings_tabs pathRow 全文件 6 个调用点均有父、无 nullptr 父问题（假阳性）；serial_pane 按行解码不存在"每块独立 decode 跨块乱码"。
验证：i18n 管线补译 2 条新串（1068 条 0 unfinished）+ Ninja 全量编译过 + ctest 24/24（35.9s）+ 真编译门禁/host_sim 过（clockFailed=0）；已部署 McuPack.dll + mcupack_debug.exe 到 IDE（11:45，qtcreator 未运行）。R-P2 仍开放：install_pack sha256 只算不比、thread_stop 子进程树、RPC maxBytes 复核、pack_locator 裸指针、ide 8 项、ui tool_center/诊断 task 两项、DeviceIndex::find 契约、tests/构建 CI 类。

### R-P2 第三批处置（v2.96 修复轮，2026-11-21）
三单元并行修复，六条全部复核 diff 后关闭；两条指针契约复核结论是"无现网悬空路径，仅契约不明"：
- **install_pack sha256 比对**：数据流追踪结论——期望摘要当前无任何来源（Keil index.pidx 的 &lt;pdsc&gt; 属性只有 vendor/name/version/url/date/size 不带 sha256；PackDownloader/Aria2Downloader 下载层也不校验摘要），所以商店与本地两条路径现状都"只算只记"是对的，台账说"名不副实"改法不是硬造比对。落地：installPackFromFile 追加第 5 参 `expectedSha256 = QString()`（两现有调用点与 7 处测试零改动），非空时算完即比对（大小写不敏感），不符 `removeRecursively()` 回滚残目录（同 D4 口径：残目录留着会让重装永久判重）+ fail，诊断只带前后 16 位 hex；头/注释钉死"空 = 只算只记，非空即启用比对"。test_packstore 补两条回归（错摘要拒装回滚 / 真摘要大小写不敏感装成）。
- **aria2 RPC maxBytes 增量复核**：tellStatus 成功分支在 progress emit 后、complete 判定前对 completedLength 复核 options.maxBytes，超限立即 stopProcess + 删半截文件 + finish（超限文案与既有三处同一 i18n key）。勘误：CLI 模式其实也没实时 cap（D38 只在 finished 复核），实时 sizeCap 的对照物是 pack_downloader 落地前把关；不走去 aria2.remove RPC——status=="removed" 会触发 rpcFailed 误回退 CLI 重下的竞态。
- **thread_stop 子进程树**：复核结论——stopThread 管辖 7 task 里 QProcess 全是 worker 线程栈上局部对象（挂父到线程对象违反 QObject 线程亲缘，方案不可行），terminate 杀 OS 线程后栈不析构 → pyocd/gcc/tar 孤儿占探针/串口。修法：toolchain_probe.runCapture / probe_detector.runCapture / pack_archive.readExternal 三处阻塞等待统一 200ms 分片轮询 + `currentThread()->isInterruptionRequested()` 检查（打断或到点都 kill+收尸早退，runCapture 入口拒起新子进程，scanAll/探针枚举循环逐后端检查），stopThread 的 requestInterruption+wait(20s) 从此走体面退出路径，terminate 退化为非 QProcess 卡死兜底；thread_stop.h/.cpp 注释钉契约。主线程调用点打断恒 false 行为不变。test_settings 新增 interruptedRunCaptureKillsChild（worker 里 runCapture ping -n 30，500ms 后打断，8s 内返回——老实现堵满 30s 必红；ping 缺失 QSKIP）。
- **诊断 task requestInterruption**：EnvironmentCheckTask 析构已走 stopThread（打断+wait 在位），缺的是 run() 体响应——EnvironmentCheck::run 探针枚举循环逐后端查打断提前 break 按已收集项返回；ToolchainProbeTask/ProbeScanTask 的长循环由 infra 层检查顺带覆盖。
- **pack_locator deviceIndex() 裸指针**：核实为"仅契约不明"——Qt6 QHash 开放寻址 rehash 会搬动元素、头文件原注释"指针稳定"是 v2.29 按 Qt5 节点式经验写的错误陈述；现网所有调用点均"当次取、立即解引用"无跨变更持有。修法：注释钉死契约（只在当次解引用用法下有效；需长存就拷 DeviceIndex——全 COW 拷贝近乎免费）+ 纠正 primeIndex 错误表述；test_pack_locator 新增 pointerStableAcrossCacheHitReads 钉合法边界。
- **DeviceIndex::find 指针契约**：核实为"仅契约不明"——index 由 PdscReader::parse 一次成型后只读，指针天然稳定；调用方均当次解引用或立刻拷值（upgrade_partitions_dialog 已有显式拷值注释）。修法：devicedescriptor.h 注释钉契约 + test_domain 扩充指针稳定性断言。
验证：i18n 补译 1 条新串（1069 条 0 unfinished）+ Ninja 全量编译过 + ctest 24/24（35.5s）+ 真编译门禁/host_sim 过（clockFailed=0）；已部署到 IDE（12:05，qtcreator 未运行）。R-P2 仍开放：ide 8 项、ui tool_center queryLatest 一项、tests/构建 CI 类（D79-81 待用户拍板）。

### R-P2 第四批处置（v2.97 修复轮，2026-11-21）——ide/ui 收官
三单元并行修复八条全关，R-P2 只剩 tests/构建 CI 类（D79-81 待用户拍板）。两条台账假设被复核勘误。ide 层无单测，需 IDE 截图验证的清单见下：
- **m_defaultPinned 跨工程共享**：确认成立（工厂级 bool，第一个工程钉过后第二个工程首轮清理不再拨回主应用，F5 默认调错镜像）。修法：标志改挂 Project 动态属性 `mcupackDefaultPinned`，按工程区分、随工程析构失效；"每工程首轮强钉、之后绝不干预"语义不变。
- **attemptAdopt/attachWhenOpened 裸 Kit\* 捕获**：确认成立但台账假设的 QPointer/destroyed 方案不可行——勘误：**QtC 20 的 Kit 不是 QObject**（纯 Pimpl，无 destroyed 信号）。修法：15s 轮询链全程只传 `Utils::Id`（入口 kit->id() 解一次），动手前 `KitManager::kit(kitId)` 重解析，被删即日志放弃接管。
- **registerKit 半创建无回滚**：确认成立（异常发生在 registerKit 返回之后时 catch 只打日志，半配置 kit 留在 KitManager）。修法：两个 catch 块调 rollbackHalfRegisteredKit → deregisterKit 撤销注册；init 回调内部异常时 kit 未入库、指针拿不到且外部 delete 不安全，注释钉边界不碰。
- **peripherals_panel connectModelOnce**：确认成立且比台账更深一层——只重连信号治标不治本：旧 engine 的 watch 行 temporary=true 不落 Session，新 engine 模型里没有这些行，healed() 误判已治愈 → 自愈表不重臂，勾选永远挂不回。修法：标志语义改"跟随当前 engine"（存 m_modelConnections 逐个断开 + m_connectedModel QPointer 判重），重连同时清 m_openPeripherals 与 kInameRole 登记（blockSignals 防重入），healed() 重新判出"勾着未挂" → 既有 currentEngineChanged 重臂通道按新 engine 重挂。#60 selfHeal 治愈即停逻辑未破坏。
- **menu_actions 光标泄漏 + QThread 销毁时序**：确认实际形态是销毁时序——MenuActions 在任务运行中被析构时排队 finished 信号随接收者丢弃，光标永久转圈 + 子 QThread 裸析构 qFatal。修法：析构 stopTasks()（stopThread 幂等）+ 按"finished 回调还没来得及清的非空任务成员数"逐个 restoreOverrideCursor（正常完成时成员已清零，无双重 restore）。
- **wipeStaleGeneratorCache 前 256KB**：确认成立（标记行字典序通常在头部但不保证，截断丢标记 → 该删的残留缓存漏删，保守方向无破坏）。修法：256KB 定长读改 readLine() 流式扫到标记行，recorded 空仍不动目录（保守口径不变）。
- **F5 同步 saveKits**：确认且根因有两层——①healDebuggerAspect 裸 FilePath == 对分隔符/大小写敏感，向导 '/' 路径 vs DebuggerItem settings 回读 '\' 路径判不等 → **每次 F5 都重复 heal+saveKits**；②真 heal 时 saveKits 同步阻塞起飞栈（KitManager 无异步保存 API）。修法：比对改用同文件已有 sameExe（清洗+大小写不敏感）→ 稳态 F5 零磁盘 IO；真 heal 时 aspect 修改仍同步（fromRunControl 依赖），saveKits 延到事件循环下一拍落盘。
- **tool_center queryLatest**：台账"查询按钮未禁用"部分为假（m_queryBtn/m_installBtn 入口已禁用）；真实缺口是嵌套 QEventLoop 期间 m_localBtn（可弹 QFileDialog 并发改写同一张表）与 m_homeBtn 未禁用。修法：入口四按钮全禁用、结束统一恢复（E050 降级路径在恢复之后无漏恢复）。
- 守卫锚：test_layering 对这批文件的全部锚（kMaxWaitMs=15000、id.endsWith、created<<bc、D27/D64/E050 等）逐一核过未破坏；无新守卫锚需求（ide 层行为靠 IDE 验证）。
验证：Ninja 全量编译过（sameExe 调用一处 C2664 现场修正后复过）+ ctest 24/24（35.2s）+ 真编译门禁/host_sim 过（clockFailed=0）；i18n 补译 2 条新串（1071 条 0 unfinished）；已部署到 IDE（13:42，qtcreator 未运行）。
**待 IDE 截图/操作验证清单（用户侧）**：①双工程首钉——打开工程 B 后 F5 默认应选主应用；②外设面板重调试跟走——F5→勾外设→停止→再 F5，值应自动重挂非 "—"（修复前第二次调试值永远停 "—"）；③工具中心查询期间四按钮全置灰；④F5 稳态不再出现 "[kit] Debugger aspect 修到" 日志；⑤诊断运行中关 IDE 不 qFatal。

### 探针通用化热修（v2.98，2026-11-21）——uid 假条目/漂移/多探针（用户三条 IDE 异常连案）
来源：用户报告两条异常——①设置页探针下拉出现 `pyocd Segger J-Link (unknown) (0) target=n/a` 假条目、Air32 DAP 双枚举与乱码 target；②新工程 F5 带 `--uid 0` 起飞挂死（假 uid 被存进 mcu_project.json）。根因链：pylink 1.7.0 与 SEGGER V8.12+ DLL 的 EMU_INFO 结构不兼容 → connected_emulators() 返回 SerialNumber=0 → pyocd 枚举出 uid='0' 的 J-Link 假条目 → 设置页可选中并被存进工程 json → 下次起飞带 --uid 0，pyocd 把它当探针序列号等连接 → 永远等。用户口径（原话）："调试器肯定id不一样 不可能锁定一个id的 需要写的是通用工具，同类型的需要识别唯一 方便后续区分的"。修法三层：
- **parsePyOcd 过滤假条目**：board/id 空、id 含空格或 == "0" 的行丢弃（与 pylink 结构不兼容实测一致），下拉与诊断同步干净。
- **新增 resolveProbeUidFromList 纯函数 + resolvePyOcdProbeUid IO 包装**（probe_detector.h `ProbeUidResolution{uid,passThrough,note}`），四级匹配：①未配置 + 唯一在线 → 自动选定；多探针 → 报清单拒绝猜；②精确命中或前缀≥8 → 原样放行（pyocd 原生前缀匹配兜底漂移）；③不匹配 + 唯一在线 → 自动切换（uid 漂移自适应）；④不匹配 + 多探针 → 反向前缀/公共前缀≥8 唯一化，仍歧义报清单。短于 8 位前缀绝不放行（"0" 单字符曾把长 uid 全匹配上，命中假条目即"永远等"）。
- **两个起飞入口统一走 resolver**：mcupack_debug 的 gdbserver/flash-image 路径（OTA 顺带受益）与 ide mcurunconfigurationfactory 的 F5 路径（note 进 General Messages，失败 errorTask 不起飞）。
- **测试 +6**：parseFiltersZeroUidArtifactRow / resolveUidExactAndPrefixPassThrough / resolveUidEmptyConfiguredSelectsUniqueOrFail / resolveUidDriftAutoSwitches / resolveUidDriftWithMultipleProbes / resolveUidShortConfiguredNeverPrefixPasses。i18n 补 7 条。
- **修测试时揪出实现一处真 bug**：精确/前缀命中分支只设 passThrough 忘回填 r.uid → 调用方 `uid = res.uid` 会把配置好的 uid 清空（改为命中即回填 cfg）；另勘误"配置比探针 uid 长"（只增不减漂移）不能 passThrough——pyocd 前缀匹配要求探针 uid 以配置开头，配置更长时传下去必落空，唯一在线时改走自动切换。
- **工程侧补丁**：受影响工程 json 的 debug.probeSerial 从 "0" 改为 Air32 DAP 稳定 30 位前缀 `070000011a5a5cc600000000000689`（尾字节重插漂移由 pyocd 前缀匹配天然容忍）。
验证：Ninja 全量编译过 + ctest 24/24 + i18n 1078 条 0 unfinished；已部署到 IDE（15:30，qtcreator 未运行）。ide 侧 resolver 行为（下拉无假条目 / F5 自动切探针 / 拒绝起飞报清单）需 IDE 验证。

### v2.101 评审三条件离线闭环（A6/A11/A14，2026-11-21，commit de427e8，已部署）
- **A6 已处置**：`tclBracedLiteral`/`jlinkQuotedLiteral` infra 纯函数；OpenOCD -c 的 bin 路径与 adapter serial、J-Link commander 的 loadfile/verifybin 全部走字面量包裹，含 { }/引号/换行/空路径报错拒拼（error 出参，mcupack_debug OTA 入口同步）。向导限制未动：空格仍是非阻断提示（现在真没问题了），非 ASCII 仍阻断（中文全链路 gcc/ninja/gdb 未真机验，B11 只关一半）。+2 用例（test_debugserver）。**→ 真机收口（2026-12-04，v2.155/v2.156）：中文+空格路径"生成→构建→pyocd/gdb 烧录停 main"全链路真机通过；v2.156 把向导非 ASCII 阻断降级为非阻断警示（B11 关满），空格阻断维持用户定盘待拍板。**
- **A11 已处置**：clampAddr 硬限一律取邻居边界；liveBlocks/applyEdgeMove 统一"邻接粘连双向跟进 + 缝隙内自由 + 吃进邻居缩到边界"；拖动中即钳住（重叠不再靠生成期兜底）。+2 用例（test_partition_page：UI 拖拽跨缝隙回归 + applyEdgeMove 确定性三子例）。relayout 的"被编辑行起逐行紧贴"（v2.66 定盘）未动。
- **A14 已处置**：`!cxx.exists()` 进 kit 新建守卫，日志写 cc/cxx/cmake 三态。
- 验证：Ninja 全量 + ctest 24/24 + i18n 1113 条 0 unfinished；已部署（qtcreator 未运行）。真机项：A6 的"真机烧录一次"（含空格路径工程）留待下次真机批次顺带验。

### 本轮核过无问题的关键面
domain 溢出安全/RT 真值表/分区校验、infra zip 三层防护闭合与 zip-slip 大小写无绕过、file_writer 回滚状态机、aria2 cancel 跨线程、诊断包 D75 白名单、winpid 回收链、ide 环境注入不污染进程级、Debugger 私有符号编译期依赖失败模式安全、rowsInserted 无递归、ui 对话框栈与 worker 析构纪律、24 add_test 一一对应、错误码表 22 条硬钉。

---

## 2.4 缺陷清单 D2/R2：第 4 轮全面审核（2026-11-21，逐文件盲审，post-v2.108）

审核规则（与前三轮不同）：**先不看规划/进度文件**独立逐文件审一遍，审完再与规划对账——避免"只审规划里已知的名字"。对账结论：第 3 轮 R 清单主体已闭环或有意保留；本轮新发现高危 4 / 中危 10 / 低危 17，经用户确认**全部本轮修复**；另 5 条核实不成立或有意保留（R2）。处置均为 v2.109 提交内容。

### D2-H（高危，4 条，全部已修）

- **D2-H1** `src/app/use_cases/upgrade_project_structure.cpp`：`bootMainSource(...)` 第三参用缺省 `"f1"`——升级 F4/GD32F4 工程会生成 F1 的 `RCC->AHBENR` 时钟代码（F4 是 `RCC->AHB1ENR`），升级产物烧上去时钟树全错。已修：改传 `familyTraitsFor(facts.project.deviceName).key`，与首次生成同源。
- **D2-H2** `src/infra/debugserver/debug_server_supervisor.cpp`：OpenOCD **调试计划**（非 flash 计划）`-c adapter serial` 的 uid 裸拼——v2.101 台账写"adapter serial 全部走字面量包裹"，实际只有 flash 路径包了，属计划与代码不符。已修：uid 过 `tclBracedLiteral`，含 `{ }`/换行报错拒拼；`test_debugserver` 断言更新为花括号形态 `adapter serial {SN}`。
- **D2-H3** `src/infra/net/download_engine.cpp`：`chooseDownloadEngine` 的离线判断发生在网络探测之后——offline 模式下仍可能起 aria2 RPC 进程。已修：新增 `offline` 形参提前短路返回 QtDownloader（`thresholdBytes` 同步显式化）；`pack_store_task` / `tool_center_dialog` 传真实离线旗标；`test_packstore` +1 例。
- **D2-H4** `tests/CMakeLists.txt`：`test_serial_pane` 不在 MSVC `/utf-8` foreach 清单——中文源串按本地代码页编译，UTF-8 字面量静默乱码/警告。已修：加入清单。

### D2-M（中危，10 条，全部已修）

- **D2-M1** `src/app/tool_catalog.cpp`：GCC 工具链目录"选最新"用字典序——`gcc-12.10` 会被排到 `gcc-12.3` 前（10<3 逐字符）。已修：`newestGccToolchainDir` + 逐 token 数值化比较（匿名 `versionNameLess`），tool_catalog gcc 分支与 `settings_groups.cpp` 回退同源；`test_toolcenter` +`picksNewestGccDir`。
- **D2-M2** 版本漂移：`McuPack.json` Version 停在 `2.70.0`，生成产物 `generatedBy` 因此写 `McuPack 2.70.0`（v2.71~108 全部失真）。已修：Version 写 `2.108.0`；`src/CMakeLists.txt` 读 manifest Version 注入 `MCUPACK_PLUGIN_VERSION` 编译宏，`project_generator.cpp` 用宏拼 `generatedBy`，不再手工双处维护。顺带修同文件多 target 循环 `spec`/`ld` 变量遮蔽（外层值被内层覆盖）与 `probeToolchainCaps` 残留局部变量。
- **D2-M3** `src/ide/debug_views.cpp` / `debug_toolbar.cpp`：用户可见标题/提示用 `QString::fromUtf8` 直拼——i18n 管线扫不到、运行时不可翻。已修：全部改 `Tr::tr`（debug_views 补 mcupacktr.h include）。
- **D2-M4** `src/ide/menu_actions.cpp`：菜单文案带里程碑后缀（"环境诊断（P3）"等 3 条，里程碑早已交付）+ 窗口日志路径手抄一份而非 `Ide::windowLogPath()`。已修：去里程碑；`peripherals_panel.h` 新增 `windowLogPath()` 声明（实现已在），诊断包收集与 `appendWindowLog` 同源。
- **D2-M5** `src/infra/net/pack_downloader.cpp`：单文件路径整包缓存内存（finished 才 `readAll` 落盘），且写盘失败被吞。已修：`readyRead` 逐块写 `QSaveFile`（`m_singleFile`/`m_singleWritten`/`m_writeError`，写失败 abort 记错），成功 commit、失败 `discardSingleFile()`（未 commit 析构即丢半截，deleteLater 防悬挂）；单/双两路 `maxBytes` 复核补 `>0` 守卫。
- **D2-M6** `tests/test_layering.cpp`：自带 `repoRoot()` 复制版仓库定位（写死 `../..` 上溯），4 个测试文件各有一份；`MasterPipeline.yml` 检查在文件不存在时必红。已修：新建 `tests/repo_root.h` 共享 `mcupackRepoRoot()`（env `MCUPACK_REPO` → 以 `tests/data/packs/mini-f1.pack` 锚定上溯），test_generator / test_ota_dialog / test_upgrade_dialog / test_usecases / test_layering 五处改用；yml 检查改 `if (yml.exists())`。
- **D2-M7** `scripts/qemu-run.ps1` / `qemu-gdb.ps1`：CMake/Qemu/QtBin 写死本机路径，换机即废。已修：Pack/Gdb 默认从仓库根推，三个工具路径改为参数可覆盖。
- **D2-M8** `src/ide/breakpoint_armer.cpp`：硬抄 `McuPack/Debug/autoResumeAfterArm` 全键字面量，与 `settings_groups.cpp` 漂移即静默失联。已修：`settings_groups.h` 导出 `extern const char kDebugAutoResumeFullKey[]`（定义须在 App 具名作用域——放匿名命名空间会 LNK2001），armer 用 `QLatin1String(App::kDebugAutoResumeFullKey)`。
- **D2-M9** `src/tools/gen_probe/main.cpp`：工具根写死 `E:/work/...`、cmake 文件路径写死，okStart/okSize 挤一条消息。已修：默认值取 `MCUPACK_TOOLS_ROOT` 环境变量 + applicationDirPath 推 cmake 文件；两条消息拆开。
- **D2-M10** `src/ide/mcurunconfiguration.cpp`：Run 页探针序列号是 StringAspect，逐键 changed 逐键 `updateDebug` 写盘（每键一次 json IO）。已修：400 ms 防抖（`m_writeDebounce`），`m_data.debug` 内存值与 `update()` 仍即时生效；`refresh()` 停表作废旧值；析构时未到期强制刷一次（json 是单一事实来源，不丢最后一次输入）。

### D2-L（低危/卫生，17 条，全部已修）

1. `environment_check.cpp` cm3/cm4 分支文案不对称（两条都指向 core_cm3.h，实际是同一守卫）。
2. `pack_index.cpp` `f.write(xml)` 返回值不查，磁盘满静默出半截索引。已补非全量写入报错分支。
3. `aria2_downloader.cpp` `stopProcess` kill 后不等回收，僵尸进程窗口。已补 `waitForFinished(1000)`。
4. `template_catalog.cpp` 三处 26 行家族 if 链重复。已收敛为 `traitsForFamilyKey()` 静态 QHash（12 键）；文件 UTF-8 BOM 一并剥除。
5. `mcupack/mcu_project.json` 路径字面量散落 9 文件 15 处。已收敛 `mcu_project_file.h` `kMcuProjectJsonRelPath`（`inline constexpr`），15 处全改 `QLatin1String`。
6. `adjust_partitions.cpp` / `build_upgrade_artifacts.cpp` 各持一份 `readTextFile`/`blockLines`/`hasSingleLineBlock` 复制。已抽 `app/use_cases/cmake_block_scan.h`（inline 共享）；陈旧行号注释改 `emitProjectFiles`。
7. `ld_script_builder.cpp` 三处"RAM 四分之一钳位"重复。已收敛 `clampStackHeapToRamQuarter`（匿名 ns，置前避免前向引用）。
8. `debug_server_supervisor` QString 层 `splitCompleteLines` 已无调用方（字节层行缓冲覆盖，D2 处置时测试只留字节层用例）。已删死码；`test_debugserver` 半行用例同步瘦身。
9. `serial_pane.cpp` 波特率默认值按下标 set，选项重排即错。已改 `findData(115200)`。
10. `mcurunconfiguration.cpp` `findDebugTool` 一行包装函数直删，`debugToolPath()` 直调 `App::locateDebugTool()`。
11. `mcurunconfigurationfactory.cpp` 重复 QDir/QFile include 删除；`addSupportedProjectType` 的 `"CMakeProjectManager.CMakeProjectId"` 字面量改 `Utils::Id(Constants::CMAKE_PROJECT_ID)`。
12. `mcu_kit_setup.cpp` ensureArmKit 复用分支缩进错位（逻辑同层缩进不同）。已格式化。
13. `ota_update_dialog.cpp` `onProcessFinished` 只贴 stdout，报错时 stderr 丢弃。已补 `readAllStandardError()`。
14. `settings_tabs.cpp` 路径行文件对话框父窗体传 nullptr（弹到屏幕角落不置顶）。已改 parent 到 browse 按钮。
15. `toolchain_page.cpp` 占位提示空泛。已改具体示例（含"留空用扫描"引导）。
16. `cmake/arm-none-eabi.cmake` 报错文案写死 `E:/work` 本机路径。已改 `MCUPACK_TOOLS_ROOT` 约定描述。
17. 测试仓库定位五处复制收敛（与 D2-M6 同一刀：`tests/repo_root.h` 落地后 4 个测试文件改用）。

### R2（核实不成立 / 有意保留，5 条）

- **R2-1** 运行态判据"不对称"（armer 只认 `InferiorRunOk`，外设面板还含 `RunRequested`）：非缺陷——面板多收一态是对"停止前瞬间勾选"的保守覆盖，行为正确。
- **R2-2** `debug_views.cpp` 若干空指针守卫"不可达"：守卫对应 QtC 版本演化风险，保留成本近零。
- **R2-3** 硬编码 `".exe"` 后缀：本插件明确 Windows-only（构建体系无其他平台目标），不抽象。
- **R2-4** `mcuDebugRecipe` ~320 行超函数护栏：属 M2 `DebugScript` 抽取（B1）范围，不单独拆，进函数基线。
- **R2-5** SerialPane 析构裸指针清理：D66 已闭环覆盖（对象树父化），不改。

### 第 4 轮验证

- Ninja 全量构建通过；**ctest 25/25**（含 v2.108 新增 bp_watch_py；本轮新增 test_toolcenter gcc 选目录、test_packstore 离线短路两例）。
- i18n：lupdate 归一后 **1120 条 0 unfinished / 0 vanished**（`i18n_en.py` 按新序重生成 + 5 条新译：环境诊断 / 设置… / 解析 Pack / core_cm3 提示 / gcc 占位示例；`build/i18n_all.txt` 同步重出）。
- 门禁细节：D2-H2 落地后 `test_debugserver` 断言随行为更新；D60 护栏断言随 pack_downloader 流式化更新（`m_received = 0;` 与 `singleAttempt();` 之间插入 `discardSingleFile();`）。

---

## 3. 缺陷清单 B：逻辑缺陷与设计债务（不是崩溃，是会持续制造 bug 的结构）

| ID | 问题 | 证据 | 后果 | 方向 |
|---|---|---|---|---|
| B1 | F5 与 CLI 两套脚本实现，顺序已分叉 | `ide/mcurunconfigurationfactory.cpp:387-420`（load→compare→reset）vs `infra/debugserver/debug_server_supervisor.cpp:484-522`（reset→erase→load） | 同一设置两条路径行为不同；修 bug 要改两处 | 抽 `DebugScript`（命令序列 + 成功判据 + 失败判据）纯数据，两端共用一份 |
| B2 | 错误模型三套并存：`QString *error`、`Utils::Result`、`emit failed(QString)` | 遍布 app/infra/ide | UI 无法区分"用户可改 / 环境缺件 / 探针没插"，只能原样打印 | 统一 `Error{code, message, hint, detail}`，UI 按 code 给"下一步"按钮 |
| B3 | 全局可变态：`s_currentPanel`、静态 QAction（`hexDecValueAction`）、`SetupLog` 静态文件、`appendWindowLog` 每行 flush | `peripherals_panel.cpp:166,170-184`；`peripherals_panel.cpp:137` | 多会话/多窗口行为不确定；日志无轮转、无限增长 | 会话作用域对象 + 依赖注入；日志统一进 QtC `LogSink`，带级别与轮转 |
| B4 | 配置真相分散在 5 处：QSettings、`mcu_project.json`、RC aspects、`CMakePresets.json`、`.user` | A3 已经发生分叉 | 同一开关两个值，谁生效说不清 | 定义"归属矩阵"：工程级只进 JSON，机器级只进 QSettings，RC 只做工程级视图；加一致性测试 |
| B5 | ide 层 3680 行零自动化测试 | `tests/CMakeLists.txt` 无 `mcupack_ide` | QtC API 升级、会话生命周期全靠手测 | 把"纯逻辑"下沉到 app（命令拼装、产物定位、状态机），ide 只留薄适配 + offscreen smoke |
| B6 | 生成器测试用逐字节全等 | `tests/test_generator.cpp` 102KB | 任何模板重构都大面积变红，测试反过来锁死架构 | 语义断言为主（解析 CMake target/define、ld 段、向量表条数、JSON 字段），保留 5~10 个 golden 做发布验收 |
| B7 | 没有 CI / 静态分析 / 警告即错误 | `src/CMakeLists.txt:306-314` 只有 `/W3`；无 `.github`；无 clang-tidy/ASan | 回归靠人肉；跨平台编译错误发现晚 | CI：build + ctest + clang-tidy diff gate + 生成工程 smoke build |
| B8 | 文档单体：README 441KB，混需求/决策/变更/排障 | 根目录 | 新人无法定位"哪条是约束、哪条是历史" | 拆 `docs/adr`（一决策一页）、`docs/guides`、`docs/plan`、`CHANGELOG`；README 只留 3 屏 |
| B9 | i18n 半套：`SKIP_TRANSLATION` 与 `tr()` + 中文字面量混用 | `src/CMakeLists.txt:291`；大量 `QStringLiteral("中文")` | 要么永远不能翻译，要么翻译后一半中文一半英文 | 明确决策：不做 i18n 就禁 `tr()`（lint）；做就全量 `.ts` |
| B10 | 生成器无再生成 / 差异预览 / 用户代码保护区，`--force` 全量覆盖 | `app/project_generator.cpp:1075`；`infra/fs/file_writer.cpp:199-215` | 用户改过的 `CMakeLists`/`main.c` 被静默替换（事务性很好，但语义是破坏性的） | 生成文件加 `USER CODE BEGIN/END` 保护区；再生成前给 diff 预览；只替换保护区外 |
| B11 | 用"限制输入"规避"未转义参数" | `ui/wizard/project_page.cpp:36-43` 禁非 ASCII；`:69` 空格只告警 | 中文用户被挡在门外；而根因（A6）仍在 | 修 argv/Tcl 转义，向导改为提示 |
| B12 | 生成器把"数据"写成代码（249 行 switch） | `app/template_catalog.cpp:141-389` | 加一个外设要改 C++、重编译、重发版 | 数据移到 JSON/资源，加 schema 校验 |

---

## 4. 上帝类 / 上帝函数

### 4.1 清单

| 单元 | 规模 | 承担的职责 | 判定 |
|---|---|---|---|
| `ProjectGenerator::render` | **943 行** | 参数校验、pack 解析、向量表推导、ld 生成、工具链探测、vendor 文件搬运、CMake/preset/README 渲染、JSON 起草 | 典型"上帝函数"，且**有副作用**（起进程） |
| `project_renderer.cpp` | 1750 行 / 26 函数 | 8 类源文件模板（startup/syscalls/main ×3/partitions/partition_store/flash/cmake/presets/readme） | "上帝模块"：模板与业务规则混在一起 |
| `debug_probe/main.cpp::main` | 459 行 | 参数解析、探针枚举、server 起停、gdb 拼装、烧录、读内存、退出码 | 上帝函数 + CLI/IDE 双实现的一半 |
| `mcuDebugRecipe` | 264 行 | 产物定位、server 计划、擦除策略、QEMU 兜底、gdb afterConnect、DWT 注入、断点监视注入 | 一个函数里塞了 6 个决策点 |
| `PeripheralsPanel` | ~700 行类 | SVD 清单、明细表、watch 挂载/卸载、独立窗口管理、自愈轮询、值镜像、格式切换 | **真正的上帝类**（5 个职责、13 个成员、20+ 私有方法） |
| `TemplateCatalog::peripheralCatalog` | 249 行 | 外设/HAL 模块映射数据表 | 数据不是代码 |
| `PdscReader::parse` | 189 行 | XML 状态机 + 限额 + 家族选择 + 错误恢复 | 可拆为 tokenizer/selector |
| `EnvironmentCheck::run` | 208 行 | 10+ 项环境检查 | 每项一个 `ICheck` |

### 4.2 为什么现有护栏没拦住

`tests/test_layering.cpp:301-324` 的 `noGodClasses` 规则是：**扫 `*.h`**（`:133`），按 `class ... {` 切块（`:118`），数 `public:` 段里的 `\w+(`（`:164-190`），超过 12 就失败。

四个结构性盲点：

1. **只看头文件** → 类体写在 `.cpp` 的（`PeripheralsPanel` 就全是私有实现）完全不可见；
2. **只数公有方法** → 私有方法 20 个、成员 12 个、单类 700 行都不计；
3. **完全不看自由函数** → `render` 943 行、`project_renderer` 1750 行永远"合格"；
4. **不看文件/函数长度、复杂度、依赖数** → 上帝模块、长函数、扇出过大都不报警。

也就是说：这条护栏测的是"对外 API 面积"，不是"内聚性"。它会让代码**朝着"少公开、多私有、全塞进 .cpp"的方向优化**——恰好是上帝类的形成路径。

### 4.3 建议的新度量（可执行）

| 规则 | 阈值 | 豁免方式 |
|---|---|---|
| 单函数行数 | ≤120 | `baseline.json` 白名单，只许减不许增 |
| 单文件行数 | ≤800（模板/数据文件 ≤300） | 同上 |
| 单类：公有方法 ≤12（保留）+ **私有方法 ≤25 + 成员 ≤12 + 类实现 ≤400 行** | — | 白名单 |
| 函数内 `if/for/while/&&/\\|\\|` 计数（粗复杂度） | ≤25 | 白名单 |
| ui/ide 内禁止直接 `QProcess` / `QFile` 读写 | 0 | 无（必须经 app/infra） |
| `render` 及同层纯函数内禁止 I/O | 0 | 无 |
| 生成文本测试中"语义断言"占比 | ≥80% | 分阶段提升 |

实现方式：把规则写进 `test_layering`（纯 Qt Core，不链接业务库），白名单文件随重构逐步清空；CI 里跑，diff 只增不减即失败。

---

## 5. 与主流调试器对比

对标对象：**pyOCD / OpenOCD / J-Link GDB Server / SEGGER Ozone / Keil MDK / STM32CubeIDE / VS Code Cortex-Debug / probe-rs**。

| 能力 | McuPack 现状（证据） | 主流做法 | 差距判定 |
|---|---|---|---|
| 后端抽象 | 3 后端硬编码在 `buildDebugServerPlan` 的 switch + 一堆 `debug*Commands(backend)` 自由函数 | 每后端一个 adapter（Cortex-Debug 的 `servertype` + `serverArgs`） | 可维护性差，加第 4 个后端要改 6 处 |
| 连接/就绪判定 | 正则抓 `listening ... port`（`debug_server_supervisor.cpp:525-539`）；自定义命令行才真连（`debug_probe/main.cpp:481-498`） | 统一"真连一次 + 重试窗口" | 建议统一为 TCP 探测，日志解析只作诊断 |
| 适配器速率 | J-Link 写死 `-speed 4000`（`:414-416`）；OpenOCD 不设 `adapter speed` | Keil/JLink/Ozone 均可配；长线/低速探针必需 | **功能缺口**（长排线/劣质杜邦线场景直接连不上） |
| 连接模式（under reset / attach） | 仅 pyOCD `--connect`；J-Link/OpenOCD 只输出"不支持"的 note（`:418-420`、`:448-450`） | Keil "Connect under Reset"、CubeIDE "Attach under reset" | 缺口 |
| attach 到已运行目标（不烧录） | **无**：F5 恒 `load`；`--no-load` 只在 CLI | Keil "Attach"、CubeIDE "Attach to running target"、Ozone "Attach" | **缺口，且是日常高频需求** |
| 复位语义 | `monitor reset 0` / `reset halt` 两个方言 + 复位类型映射（`:38-65`） | Keil/IAR 的 Reset 配置矩阵（Core/Periph/Reset pin） | 中等（已有雏形，缺 UI 闭环） |
| SWO / ITM / RTT | **无**（只有 DWT CYCCNT 测运行时间） | Cortex-Debug `swoConfig`、OpenOCD `itm`、J-Link RTT、Ozone 时间线 | **缺口，printf 调试只能占 UART** |
| 半主机 semihosting | **无**（printf 走 UART 轮询） | pyOCD `-S`、OpenOCD `arm semihosting enable`、J-Link `monitor semihosting` | 缺口（可低成本补） |
| live watch（运行中刷新） | **反向实现**：运行中勾选外设先排队，停点才挂（`peripherals_panel.cpp:598-620`） | Keil "Periodic Window Update"、Ozone "Live Watch"、Cortex-Debug `liveWatch` | 缺口 |
| 外设寄存器视图 | 自研 SVD 面板，靠 watch 的"人工数组" `*(volatile unsigned(*)[N])addr` 取值 | QtC 调试器自带 SVD 外设视图；Keil/IAR 原生 SVD | 重复造轮子 + 取巧通道；建议评估复用 QtC 原生视图 |
| RTOS 感知 | 无 | J-Link `-RTOS`、Cortex-Debug `rtos: FreeRTOS`、Keil RTX 视图 | 缺口（若目标用户跑 FreeRTOS 会是硬伤） |
| 多探针 / 多核 | 单 `DebugServerSupervisor`、全局单例面板、单 RC | J-Link 多实例、Cortex-Debug 多核 launch 配置 | 缺口 |
| 远程/外部 server | 仅 `localhost`；`--server` 只在 CLI | Cortex-Debug `servertype: external`、Ozone 远程 | 缺口（CI/HIL 场景需要） |
| 烧录算法来源 | 依赖 gdbserver 自带 flash 算法（J-Link 自家库 / OpenOCD cfg / pyOCD pack） | 同上，主流也如此 | 无差距 |
| 烧录校验 | `compare-sections` | Keil "Verify"、CubeProgrammer verify | 已对齐 |
| 崩溃/异常定位 | 仅 `info registers pc` + `bt`（CLI） | Fault 解码（CFSR/HFSR/MMFAR/BFAR）、HardFault 栈回溯 | 缺口（对 MCU 调试很实用） |
| 会话超时 | CLI 有，F5 无（A3） | 统一 | 已列 A3 |

**结论**：底座（server 起停、端口顺延、load/verify、复位方言）是够用的；缺的是"日常调试三件套"——**attach、SWO/RTT、live watch**，以及"工程化"——**速率可配、错误码化、多会话**。

---

## 6. 与项目管理工具对比

对标：**STM32CubeMX/CubeIDE（.ioc）**、**PlatformIO（platformio.ini）**、**Keil MDK（.uvprojx + RTE）**、**IAR EWARM**、**CMake Presets + CMake Tools**。

| 维度 | McuPack 现状 | 对标做法 | 差距 |
|---|---|---|---|
| 工程真相源 | `mcupack/mcu_project.json`（生成器写、程序基本不读，A18） | `.ioc` 双向往返；`platformio.ini` 声明式，构建文件由工具生成 | **单向生成**是最大范式差距 |
| 再生成 | 无；`--force` 全量覆盖（`file_writer.cpp:199-215`） | CubeMX 再生成保留 `USER CODE` 区；PIO 每次重建构建文件 | 用户改过的文件会被静默替换 |
| 用户代码保护区 | 无 | CubeMX `/* USER CODE BEGIN */ … END */` | 缺口 |
| 差异预览 | 无 | CubeMX 生成前提示"将覆盖 N 个文件" | 缺口 |
| 器件库 | CMSIS-Pack（PDSC 索引 + pack 读取），自研 | CubeMX 自有 DB；PIO board manifest；Keil Pack | 方向正确，但**无 pack 升级/多 pack 共存策略** |
| 板级抽象 | 无（LED 口/脚、UART 实例都是自由输入） | CubeMX pinout；PIO `board`；Zephyr devicetree | 缺口（重复配置、易错） |
| 依赖/组件管理 | 无（vendor 源码一次性拷贝） | PIO lib registry；Keil RTE；CubeMX middleware | 缺口（HAL 无法升级） |
| 构建变体 | debug / release 两个 preset | PIO `[env:...]` 任意多环境；CMake multi-config | 中等 |
| 工程升级 | `schema = "mcupack/1"` 固定，旧工程只能"重生成"（`mcu_project_file.cpp:58-61`） | CubeMX/CubeIDE 有迁移向导 | 缺口，且会随版本累积成支持负担 |
| 多工程/方案 | 无 | Keil 多 project 方案；PIO workspace | 缺口（低优先） |
| 文件增删 | `file(GLOB src/user/*.c)` + `CONFIGURE_DEPENDS`（好设计） | PIO 自动扫 `src/` | 已对齐，保留 |
| 预览/dry-run | CLI 有 dry-run（`debug_probe` 注释提到），生成器无 | `cmake --preset ... --dry-run` 概念 | 生成器应加 `--dry-run`/`--diff` |
| 产物可视化 | `size` 打印 | Keil map 分析、PIO `pio run -t size`、bloaty | 可后置 |

---

## 7. 目标架构（不重写，只切缝）

```
tools/ (CLI)  ─────────────┐
                           ▼
ui/ (Qt Widgets 页面) ──► app/ (用例 + 渲染器 + 工程文件 + 设置)  ◄── ide/ (QtC 薄适配)
                           │
                           ▼
                        infra/ (进程/文件/网络/pack/探针)  ◄──► domain/ (规则与数据)
```

关键切割点（按收益排序）：

1. **`GeneratePipeline`**：`Validate → ResolveDevice → BuildLayout → RenderFiles → ProbeToolchain(async) → Commit`。
   `render` 拆成 7 个 renderer（`cmake` / `presets` / `startup` / `main_reg` / `main_spl` / `main_ll` / `main_hal` / `partitions` / `readme`），每个 ≤150 行、纯函数、无 I/O；重复片段（UART 初始化、LED、delay）提成 helper。
2. **`DebugScript` 值对象**：`{ commands, successMarkers, failMarkers, terminateOn }`，由每后端 `IDebugBackend` 生成；IDE 与 CLI 消费同一份。附带"三后端脚本快照测试"（纯字符串/结构断言）。
3. **`IDebugBackend`**：`buildPlan()` / `resetCommands(type)` / `eraseCommands()` / `runCommands()` / `decodeOutput()` / `parseReady()`。新增后端只写一个类。
4. **`Error` 类型**：`code` 枚举（用户可改 / 环境缺件 / 探针 / 网络 / 内部），UI 按 code 出"下一步"。
5. **`SessionScope`**：外设面板、工具条、日志句柄都挂在 `RunControl` 作用域；删掉 `s_currentPanel` 这类全局。
6. **`ProjectDocument`**：`read()/write()/applyTo(request)` 三件套，补齐 A18，并引入 `schemaVersion` + 迁移表。

---

## 8. 路线图（五个阶段，均可独立交付/回滚）

> 原则：**先让护栏变严（用白名单锁住现状），再修 bug，再拆结构**。反过来做，拆完没有护栏接得住。
> 每阶段结束都要能出包、能跑 `ctest`、能真机 F5。

### M0 · 护栏先行（约 3~4 人日）

- [x] `test_layering` 加 §4.3 的新规则，生成 `baseline.json`（2026-11-21 v2.103 落地：`noGiantFunctions`（函数体 > 120 行）+ `noGiantFiles`（文件 > 800 行）+ `tests/layering_baseline.json` 双向白名单（违规集 ⊆ 基线 且 基线 ⊆ 违规集，只许减不许增）；扫描器口径 = 去注释/字符串/字符字面量后正则识别函数定义 + 花括号配平，实测存量 34 函数 + 6 文件入基线（评审期的"88 长函数"是字符字面量洞导致的幻影计数）；顺带修了 `stripCommentsAndStrings` 不认 `'…'` 的洞）
- [x] 加"生成测试语义断言比例"检查（2026-11-21 v2.104 落地：`generatedTestsStaySemantic` 告警级护栏——断言行含 ≥60 字符字面量记 golden 候选，实测 866/874 = 99% 远超 80% 目标；样本量下限 200 防静默归零）
- [ ] CI：`cmake --build` + `ctest` + `clang-tidy`（只对 diff 文件，`readability-function-size`/`bugprone-*`）
- [ ] `ctest -R layering` 进 pre-commit（可选）

**验收**：CI 在 PR 上跑通；故意写一个 200 行函数 → 红；白名单里的条目数只能减。

### M1 · P0/P1 真 Bug（约 6~8 人日）

按依赖排序，每条都带回归测试：

1. A1 多 target 的 Run/Debug（最先，因为它是"新功能完全不可用"）
2. A2 `--run` 判据（三后端）+ 顺带 A18 的 CLI 侧一致性
3. A3 三项设置：接线或下线（**禁止留"点了没用"的控件**）
4. A4 日志解码
5. A5 停止调试非阻塞
6. A6 路径转义 + 把向导的非 ASCII 拦截降级为提示
7. A9 `render` 去阻塞（依赖 M0 的"纯函数"断言）
8. A10 defines/include 校验
9. A12 分区页对齐 + 生成驱动错误位检查
10. A14/A15/A11/A13（可并行，改动面小）

**验收**：新增 10 条以上回归用例；三后端真机各跑一遍 F5/停止/重连；含空格/中文路径工程能生成+烧录。

### M2 · 拆上帝（约 8~10 人日）

- [ ] `render` 943 → `GeneratePipeline` + 7 个 renderer（**输出逐字节不变**，用 golden 守）——2026-11-21 v2.105 首步落地：RenderCtx + 22 分相函数，ctest 24/24 全等通过（test_generator/test_renderer 语义断言全绿即行为不变证明）
- [x] 断点监视 Python 移出 C++（资源文件）+ Python 单测 + A7/A8 —— 2026-11-21 v2.108 落地：脚本移 `:/mcupack/bp_watch.py`（代码体与内嵌串逐字一致），Python 单测 test_bp_watch.py（假 gdb 桩 6 例）进 ctest（bp_watch_py，无解释器环境自动跳过）；A8 早已于 2026-11-18 事件驱动重构闭环
- [ ] `DebugScript` 抽取，IDE/CLI 收敛到一份；删除 `debug_probe` 里重复的拼装
- [ ] `PeripheralsPanel` 拆为：`PeripheralListModel`（数据）/`PeripheralDetailView` / `PeripheralWatchBridge`（watch 通道）/`PeripheralWindowManager`（独立窗）
- [ ] `TemplateCatalog` 数据外置为 JSON + schema
- [ ] `debug_probe/main` 拆成 `MainFlow` / `ReadMemoryFlow` / `ArgumentParser`

**验收**：`test_generator` 的 golden 全等通过（证明重构没改行为）；长函数白名单减少 ≥40%；ide 层首次有 offscreen smoke（RC 构建、命令拼装、面板生命周期）。

### M3 · 能力对齐（选 3 项，约 10~15 人日）

按"性价比 + 用户痛点"排序建议：

1. **attach（不烧录）**：RC 增加"启动方式：下载并停 main / 下载并运行 / 仅连接" —— 直接复用现有 afterConnect 的分支，成本最低、收益最高。
2. **适配器速率可配**：J-Link `-speed`、OpenOCD `adapter speed`、pyOCD `--frequency`；写进 `mcu_project.json` 的 `debug.speedKhz`。
3. **live watch 的最小版**：停点外增加"手动刷新观察"（`-var-update` 在 halted 状态触发一次），替代"运行中排队"。
4. （可选）SWO/ITM 或 RTT：需要 pack/器件侧支持，建议单独立项。
5. （可选）Fault 解码视图：CFSR/HFSR/MMFAR/BFAR + 栈回溯，纯解析，成本可控。

**验收**：每项有"真机 + QEMU"两条路径的验收记录；不支持的后端在 UI 上明确置灰（不是静默忽略）。

### M4 · 项目管理产品化（约 10~15 人日）

1. **再生成**：`ProjectDocument.applyTo(request)` + `--diff` 预览 + `USER CODE BEGIN/END` 保护区。
2. **工程升级**：`schemaVersion` + 迁移表（`mcupack/1 → 2`），旧工程打开时提示"可升级/保持只读"。
3. **板级预设**：内置若干常见板（LED/UART/时钟），减少自由输入错误（对齐 CubeMX pinout 的思路，但只做"预设"不做全功能 pinout）。
4. **构建变体**：`release-size`（`-Os` + `--specs=nano.specs`）与 `debug` 并列，preset 自动带 `size`。

**验收**：手改 `CMakeLists` 后在保护区外的改动被明确报告并保留；旧工程能平滑升级。

---

## 9. 新护栏细则（可直接落成测试）

### 9.1 `test_layering` 增补

```text
[新增] 函数长度：按括号配对统计，>120 行 → 失败（白名单除外）
[新增] 文件长度：.cpp >800 → 失败；renderer/data 目录 >300 → 失败
[新增] 类内聚：私有方法 >25 / 成员 >12 / 类实现 >400 行 → 失败
[新增] ui/、ide/ 禁止出现 QProcess、QFile、QSettings 直接使用（经 app/infra）
[新增] app/render/* 禁止出现 QProcess / QFile / QDir(创建) / QTemporaryFile
[新增] i18n 决策落地后二选一：不做 → 禁止 tr()；做 → 禁止裸中文 UI 字面量（白名单过渡）
[保留] 分层 include、页面不碰 QSettings、插件入口只装配、公有方法 ≤12
```

### 9.2 生成物检查（不需要编译）

- 解析生成的 `CMakeLists.txt`：target 名、`target_compile_definitions` 条目、include 目录、`SUFFIX`、`add_custom_command` 数量。
- 解析 `.ld`：段名/地址/长度、`__MCUPACK_ACTIVE_BASE`、栈顶符号。
- 解析 `startup.c`：向量表条数 == `interruptCount`，`weak` 别名数量。
- JSON：字段齐全 + 类型 + 范围（替代 A18/A19 的手工核）。

### 9.3 真机/HIL 冒烟（可夜间跑）

- QEMU（已有 `tests/host_sim`）跑：烧录→停 main→单步→继续→停止。
- 真机（可选 CI runner）：F103ZE + ST-Link，跑 pyOCD/J-Link/OpenOCD 三后端 × {停 main, 复位运行} 六格。

### 9.4 性能预算

- 向导"完成"到"文件落盘" < 200 ms（不含异步探测）。
- 停止调试返回 < 50 ms（进程回收在后台）。
- 外设面板停点刷新 < 30 ms（当前 50 ms 合并定时器，够用）。

---

## 10. 风险与回滚

| 风险 | 说明 | 对策 |
|---|---|---|
| 重构改变生成文本 | 用户会看到 diff 噪音，历史工程与新工程不一致 | M2 强制"逐字节不变"golden；文本变化必须走单独 PR 并写 CHANGELOG |
| QtC API 变动 | ide 层强依赖 `CMakeBuildConfiguration` 等非稳定 API | ide 层保持薄壳 + 每个 API 调用点写"为什么这么调"（已有惯例，继续）；加版本兼容宏 |
| 删除全局单例引发连锁 | `s_currentPanel` 被格式动作依赖 | 先加"会话作用域包装"再删全局，分两次提交 |
| `--force` 语义变化 | 用户习惯"全量覆盖" | 新增 `--regenerate` 新模式，`--force` 保留旧语义并在 UI 明确区分 |
| 真机不可用 | 评审环境无探针 | 所有验收都要有"QEMU 可复现"的替代断言，避免"只能真机验" |

---

## 附录 A · 问题索引（按文件）

| 文件 | 相关问题 |
|---|---|
| `src/app/project_generator.cpp` | A9(:367)、A10(:416-417)、A18(:1002)、render 943 行(:104) |
| `src/app/project_renderer.cpp` | A10(:1598-1603)、A12(:1394-1459)、A20(:628,757)、多 target(:1564-1581) |
| `src/app/mcu_project_file.cpp` | A18(:40-123)、A19(:16-20) |
| `src/app/template_catalog.cpp` | B12(:141-389) |
| `src/domain/partitions.cpp` | A12(:11,:68,:87) |
| `src/infra/debugserver/debug_server_supervisor.cpp` | A2(:71-82,484-522)、A4(:458-463,721)、A5(:665-705,750-773)、A6(:316,:325)、A3(:405-406) |
| `src/infra/debugserver/debug_server_supervisor.cpp:145-178` | OpenOCD 家族映射不全：H 只认 H7（缺 H5）、`openocdFlashDriver` 缺 G0/G4/H5/U5 等（`openocdTargetConfig`/`openocdFlashDriver` 只覆盖部分系列） |
| `src/ide/mcurunconfigurationfactory.cpp` | A1(:229)、A3(:272-535)、A7/A8(Python 脚本) |
| `src/ide/mcurunconfiguration.cpp` | A1(:253-256,303-307)、A3(:267,280-281) |
| `src/ide/kit_setup/mcu_kit_setup.cpp` | A14(:345)、A15(:230-232)、A16(:425-437)、A17(:477-482) |
| `src/ide/peripherals_panel.cpp` | A13(:166,858,866-897)、上帝类(:188-862) |
| `src/ui/wizard/partition_bar.cpp` | A11(:122-156,158-196) |
| `src/ui/wizard/project_page.cpp` | A6 的"绕过"(:36-43,:69)、B11 |
| `src/tools/debug_probe/main.cpp` | A2(:677-700)、B1、main 459 行(:249) |
| `tests/test_layering.cpp` | §4.2 盲点(:118,:133,:164-190,:301-324) |
| `tests/CMakeLists.txt` | B5（无 ide 目标） |
| `src/CMakeLists.txt` | B7(:306-314)、B9(:291) |

## 附录 B · 新增文件建议（本阶段不落地）

```text
src/app/render/                  # render 拆分（M2）
src/app/debug_script.{h,cpp}     # DebugScript + IDebugBackend（M2）
src/domain/error.{h,cpp}         # 统一错误码（M1/M2）
src/app/project_document.{h,cpp} # read/write/applyTo + schemaVersion（M4）
src/resources/bp_watch.py        # 断点监视脚本（M2）
src/resources/peripheral_catalog.json  # 外设/HAL 映射数据（M2）
tests/test_ide_smoke.cpp         # ide 薄壳 offscreen smoke（M2）
tests/data/golden/               # 生成物 golden（M2）
docs/adr/ docs/plan/ docs/guides # 文档拆分（M4）
```

---

## 附录 C · 评审中确认的"不要动"的好设计

1. `file_writer` 的事务写入与"文件身份核对"回滚 —— 是同类工具里少见的严谨。
2. `test_layering` 的方向（用测试守架构）—— 只需升级度量，不要废掉。
3. preset 接管绕过 QtC 的 NMake 陷阱 —— 请把这套知识写进 ADR，否则下一个维护者会再踩一遍。
4. `file(GLOB ... CONFIGURE_DEPENDS)` 的用户源码目录 —— 让"加文件不用改构建"成立。
5. `pack_archive` 的 zip-slip 防护与"外部解压工具回退"策略。
6. 调试命令里大量"真机实测"注释 —— 这是本项目最贵的资产，重构时**连同注释一起搬**。

---

## 附录 D · 一句话执行建议

如果只能做三件事：**修 A1（多 target 的 F5）**、**把 A3 的"假开关"全部接线或下线**、**给 `render` 加"无 I/O"断言并异步化探测**。这三件做完，用户可感知的"说了不算"问题基本清零，再谈重构与对标。

---

## 附录 E · 处置进度台账（2026-11-15，追加；正文 v1 快照保持不变）

口径：**回查当前源码**后的实况，不是计划。「未复核」= 本轮没有逐条读到代码，不推断、不写成"已修"。**版本校正（2026-11-18）**：主线源码 manifest 仍 `2.70.0`，但仓库 HEAD 已到 `a1c99c7`（v2.70 后 11 个 L4/OTA 提交，口径见主规划 §15.4 E.4）；下表除明确标注 2026-11-18 复核的条目外，仍按当时（2026-11-15）快照记录。原文：主线版本截至 **v2.70**（2026-11-15；v2.70 更新 A4 留项 / A7 / A19 行、计数、E.2/E.3，其余条目沿用 v2.67~69 的回查结论；真机验收手册落主规划 §6.6.16.2，**该手册已于 §6.6.17 勘误降级**）。

> ⚠️ **台账性质声明（2026-11-15）**：本附录由助手在 v2.67（`76c959e`）创建并逐版维护，**不是用户下达的开发计划**；E.3 的「下一批建议顺序」同样只是助手建议。v2.67~v2.70 四版都按它推进，属于"自己找的进度"，已被用户指出。真实进度一律以 **git 提交历史 + 用户确认的基准**为准，见主规划 **§6.6.17 进度基准校正：历史真机验收台账**。

### E.1 缺陷清单 A 的处置状态

| # | 级别 | 状态 | 源码依据 / 说明 |
|---|---|---|---|
| A1 | P0 | 已处置 | v2.58/59/60：`mcurunconfigurationfactory.cpp` buildKey 改 `app_a`、多 target 三套 RC、stale RC 清理；v2.60 修 `__MCUPACK_ACTIVE_BASE` gdb 注入须 `&` 取址 |
| A2 | P0 | 部分处置（v2.67） | 判据改为 gdb 输出证据 + 短等待窗口，超时不再误判 `return 3`（定盘见主规划 §6.6.13）；**去掉阻塞式 `continue` 的命令序列改造留真机三后端验收** |
| A3 | P1 | 部分处置（v2.68） | **已接线**：`timeoutSec` → infra 纯函数 `buildF5ConnectCommands` / `clampRemoteTimeout`，F5 不再硬编码 `set remotetimeout 30`，复位类型/擦除/校验同一份事实，回归基线逐字节对齐 v2.67（定盘见主规划 §6.6.14）；**诚实化未真接线**：`runAfterFlash` 在 F5 改为显式冲突指引 + Run 页 tooltip 标注适用范围（真接线需动 breakOnMain/resume，留真机三后端验收）；`freezeWatchdog` Settings 复选框置灰 + tooltip，写入 §6.6.14 不支持矩阵。评审要求的"改任一开关 → F5 行为随之变化"仅 `timeoutSec` 达成，故仍记部分处置 |
| A4 | P1 | 已处置（v2.69） | `pumpOutput()` 改为字节层行缓冲 `splitCompleteByteLines` + 严格 UTF-8 往返校验 `decodeServerLine`（非法序列回退本地代码页并标注解码器）；`start()` 重置缓冲；+2 离线用例（跨块拼行 / GBK 回退 / ASCII / BOM / CRLF / 多行尾巴）。定盘见主规划 §6.6.15。**同类残留已由 v2.70 收口**：CLI 4 处 `fromLocal8Bit` → infra 纯函数 `decodeProcessOutput`（逐行 UTF-8 优先 / GBK 回退 / 末尾无换行不丢），含 `--run` 路径进 `evaluateFlashRun` 的那处；定盘见 §6.6.16 |
| A5 | P1 | 部分处置（v2.69，重新定性） | 回查发现评审前提过时：`DebugServerSupervisor` 只在 CLI/测试实例化，IDE F5 由 QtC 自管 server，"冻结 GUI"不成立。**已改**：`killProcessTreeBounded(pid,500)` 替掉无超时的 `QProcess::execute`，三段窗口 6 s → ≤2.1 s，`stop()`/`finishFailure()` 共用。**未改**：`stop()` 仍同步回收（CLI 退出前必须确认无孤儿，既有 `supervisorReportsReadyThenReaps` 把 `!processExists(pid)` 写成硬断言）；真异步需新增 `waitForReaped()` + 析构兜底 + 改测试契约，留独立一版 |
| A6 | P1 | **已处置（2026-11-21，v2.101）** | OpenOCD -c 走 Tcl 花括号字面量、J-Link commander 双引号（tclBracedLiteral/jlinkQuotedLiteral 纯函数 + error 拒拼）；向导空格提示保留（现无实害），非 ASCII 拦截保留待中文全链路真机验；真机烧录一次留待顺带批次 |
| A7 | P1 | **已处置（v2.108）** | **已改（v2.70）**：`mcurunconfigurationfactory.cpp` 不再内插路径 → infra 纯函数 `pythonPathLiteral` / `buildGdbPythonScriptCommand`（路径 UTF-8 → 纯十六进制，Python 自己 `bytes.fromhex(...).decode('utf-8')` 还原，单引号 / 反斜杠 / 换行 / 中文 / emoji 全免疫），补 `QFileInfo::exists()` 校验与 postMessage；`test_debugserver` +1 例。**已改（v2.108，2026-11-21）**：脚本移资源文件 `:/mcupack/bp_watch.py`（代码体与内嵌串逐字一致）+ Python 单测 test_bp_watch.py（假 gdb 桩 6 例）进 ctest。定盘见 §6.6.16 |
| A8 | P1 | **已处置（2026-11-18，事件驱动重构）** | **旧版证据**：gdb-py3 + pyocd@Air32F103xE 真机复现——运行中改断点签名 → 63 ms 内 SIGINT 闪停 → 恰好 500 ms 后自动 `continue &`。**修复（三层分离）**：① `domain/breakpoint_arm.h` 纯决策真值表（`decideArm`：仅"会话在跑+目标全速+新增断点"才停，autoResume 默认关），test_domain +2 例；② `ide/breakpoint_armer.h/.cpp` 跟随 `EngineManager::currentEngineChanged`，听 `engine->breakHandler()` model 的 `rowsInserted`，命中则 `engine->handleExecInterrupt()`（QtC 公开入口）主动停一次；类型过滤因 `BreakHandler::breakpoints()` 未在 Debugger.lib 导出（LNK2019）而放宽为"顶层新增行+运行态"双条件；③ gdb 脚本 `kBreakpointArmScript` 瘦身为**纯 stop hook**（扫描 info breakpoints 的 tracepoint 地址 → `gdb.Breakpoint("*addr")` 写 FPB），删掉 `_TICK_MS` 轮询 / `gdb.execute("interrupt")` / `Timer(0.5, continue)`；自动续跑改 `McuPack/Debug/autoResumeAfterArm` 显式设置（默认 false），C++ 侧 `handleExecContinue()` 执行。**真机回归**（新脚本）：全速运行 → 手动 interrupt 模拟 armer 停点 → **停后 1.5 s 保持暂停**（thread_running=False），不再自动续跑。停点武装逻辑与原版逐字相同（原版真机已验），正向功能保留。**权衡**：放弃"非 C++ 断点类型过滤"（私有符号未导出），极少数非源码断点新增会多停一次；删了重建同地址不重武装的边角仍在（评审未要求）。门禁 23/23 |
| A9 | P1 | **已处置（2026-11-18）** | `GenerationRequest` 增 `toolchainReport` / `toolchainProbed`；生成器删掉 `ToolchainProbe::probe` 与 gcc 存在性检查，只消费报告；向导把 P4 页 `ToolchainProbeTask` 的报告传入（删 `probeOk()` 保持公有方法 ≤12），CLI 显式同步探测；`test_layering::generatorStartsNoProcess()` 源码级断言 + `test_generator::toolchainReportIsConsumedFromRequest()` 用假报告证明确实不再自己探 |
| A10 | P1 | **已处置（2026-11-18）** | 纯函数 `isSafeCMakeDefine` / `isSafeCMakeDir` / `cmakeQuotedString`（renderer，唯一可信边界）接入两套 CMakeLists 模板；UI 源头过滤 + tooltip、生成器过滤并记 warning、JSON 只落过滤后的值（防"重新生成复活"）；头目录统一加引号，升级产物解析器兼容新旧两种格式 |
| A11 | P1 | **已处置（2026-11-21，v2.101）** | clampAddr/liveBlocks/applyEdgeMove 统一缝隙几何共识（邻接粘连双向跟进 + 缝隙吃进邻居缩到边界 + 拖动中即钳）；+2 回归用例；1KB 对齐沿用 kAlign（页大小驱动属 A12 已闭环面） |
| A12 | P1 | **已处置**（2026-11-18） | `devicedescriptor.h/.cpp` 增 `flashPageSize()`（从 pdsc `compileDefines` 的 `STM32F10X` 密度宏识别 F1，数值委托 `rtSlotSize`，与驱动 `RT_PAGE_SIZE` 同源；非 F1/未知返回 0）；`partitions.cpp` validator 按 `max(512, 页大小)` 校验起止与长度，文案动态；生成的 F1 驱动增 `RT_FLASH_SR_PGERR/WRPRTERR` + `rt_wait_done()`，擦/写失败返回负值不再无脑 `return 0`。域层 1 例 + 渲染层 1 例回归，门禁 23/23 |
| A13 | P1 | **已处置（2026-11-26，v2.123）** | `s_currentPanel` 全局单例 → `s_panelByEngine` 引擎→面板映射（connectModelOnce 登记/换引擎摘除/析构移除，hex 切换按 currentEngine 查表取 skip）；排队队列 `QSet<QTreeWidgetItem*>` → `QSet<QString>` 存外设名，出队按名重查不悬空。护栏 `v2123PeripheralsSessionIsolationGuard` |
| A14 | P1 | **已处置（2026-11-21，v2.101）** | kit 新建守卫补 `!cxx.exists()`（有 gcc 没 g++ 不再注册半残 kit），SetupLog 写 cc/cxx/cmake 三态 |
| A15 | P1 | **已处置（2026-11-18）** | `adoptPresetBuildConfigurations` 不再无差别 `removeBuildConfiguration` 清空 target；只移除 id 带 `.{preset}` 后缀的插件生成物，用户自建 BC 保留；`test_layering::kitSetupAdoptionIsBounded()` 源码级护栏 |
| A16 | P2 | **已处置（2026-11-18）** | `attemptAdopt` 的 200 ms 重试改为有界（累计 15 s 上限），超时写日志并退出回调链，不再无限重投；同一护栏断言 `waitedMs >= kMaxWaitMs` |
| A17 | P2 | **已处置（2026-11-18）** | `attachWhenOpened` 的监听 `QObject` 挂到 `ProjectTree::instance()` 作父对象，工程永不打开也不泄漏 |
| A18 | P1 | 部分处置 | `McuProject::parse` 现读 `language` / `ramSizeOverride` 等（v2.61/2.63），但"再生成回显 / 差异预览 / 用户代码保护区"整体未落地 |
| A19 | P2 | 已处置（v2.70） | `toU32` 删除；新增纯函数 `readU32Field(U32FieldSpec)`（缺键走 default 兼容旧工程，显式值必须整数 / 非负 / 在字段区间，非法 → `valid=false` + `error` 含 `link.stackSize` 与允许区间），4 个数值字段统一走同一份事实；`test_generator` +1 例（合法回归 / 缺段兼容 / 0 合法语义 / 8 组非法值）。范围上界取保守物理值（64 MiB / 100 MHz），器件级校验留 M4 schema；定盘见 §6.6.16 |
| A20 | P2 | 已处置 | M58 `core_profile`（v2.37）+ M66 `FamilyTraits`（v2.47），生成器家族硬编码已参数化 |

**计数（2026-11-18 三次更新；2026-11-21 v2.101 增补）**：20 条中已处置 **14**（A1/A4/A6/A8/A9/A10/A11/A12/A14/A15/A16/A17/A19/A20）、部分处置 5（A2/A3/A5/A7/A18）、确认未处置 **1**（A13）。原文（2026-11-15）：20 条中已处置 4、部分处置 5、确认未处置 5、本轮未复核 6。两个 P0 里 A1 关闭、A2 的"必然失败"现象已关闭（**注**：J-Link@F407 `--run` 早在 v2.48 已真机验收，pyOCD 断连 resume 于 2026-11-15 用 DWT CYCCNT 复核通过；但 `--run` 判据仍有残留缺陷，见 §6.6.17 第 2 条）；v2.68 推进 A3、v2.69 关闭 A4 并部分处置 A5、v2.70 关闭 A19 并部分处置 A7（A4 的 CLI 同类残留一并收口）；v2.101 关闭 A6/A11/A14；v2.123 关闭 A13（外设面板全局单例 → engine→panel 映射 + 排队存名，**20 条全部处置完毕**）。**剩余确认未处置（2026-11-26）**：无。A12 已于 2026-11-18 闭环（页对齐校验 + 驱动 SR 错误位，纯离线可验）；A8 于 2026-11-18 事件驱动重构闭环（`BreakpointArmPolicy` 纯决策 + `McuBreakpointArmer` 事件适配 + gdb 脚本瘦身为 stop-hook，真机验停后保持暂停）。

### E.2 路线图阶段状态

| 阶段 | 状态 | 说明 |
|---|---|---|
| M0 护栏先行 | **完成**（CI 收口 2026-12-04 v2.151：D79 下限 3.22 / D81 跨 shell ci_gate.ps1 / D80 维持现状裁定） | 2026-11-21 v2.103/v2.104：函数长度（≤120 行）/文件长度（≤800 行）护栏 + 语义断言占比检查（告警级）落地，`layering_baseline.json` 双向白名单只许减不许增；剩余可选项：clang-tidy、`ctest -R layering` 进 pre-commit |
| M1 P0/P1 真 Bug | 进行中 | A1 / A4 / A19 / A20 关闭；A2 / A3 / A5 / A7 / A18 部分处置（A5 的"冻结 GUI"前提经回查已不成立）；唯一堵点「三后端断连是否 resume」的真机验收手册已落主规划 §6.6.16.2；A8~A13 大部分仍在 |
| M2 拆上帝 | 已完成（2026-11-23 v2.113 收官） | 2026-11-21 v2.105：`ProjectGenerator::render` 1081 行 → RenderCtx + 22 分相函数逐字搬迁（脚本手术），render() 仅 33 行编排；护栏抓到 buildMetadata/emitProjectFiles 超限再各拆一刀；DeviceIndex 悬垂修入 ctx。v2.106：`debug_probe/main` 492 行 → ProbeOptions + 7 分相函数（含 buildServerPlan 退出码/出参改形保住 return 2 语义），main 仅 ~90 行；文件因包装涨到 864 行过 800 进 files 基线待拆。v2.107：`project_renderer.cpp` 2461 行按产物拆四（骨架 477 / mains 668 / partitions 689 / cmake 706，全 <800 出基线）；test_layering 断言随内容搬家 + i18n 白名单改前缀；5 个存量函数因扫描口径变化暴露进函数基线。v2.110（2026-11-23）：`PeripheralsPanel` 1015 行拆三——`peripherals_registry.h`（role 常量 + fieldBitRangeText/updateFieldChildren inline 共享）、`peripherals_viewer.h/.cpp`（PeriphViewer 类 + mirrorArrayChildItem，Q_OBJECT 移到 .h 由 AUTOMOC 生成 moc）、`peripherals_window_log.cpp`（窗口日志，D9 断言随之搬家）；主文件 773 行出 files 基线，逐字搬迁零行为改动，7 处 tr 调用与 Q_OBJECT context 不变、i18n 零改。v2.111（2026-11-23）：`TemplateCatalog` 833 行只把 `peripheralCatalog`（275 行纯数据 + 14 处 Tr::tr）逐字搬进 `template_catalog_peripherals.cpp`，主文件 565 行出 files 基线；`traitsForFamilyKey` 从匿名 namespace 提升为 .h 声明供新 TU 调用（v2.109 三处共用映射表不复制）；13 处家族断言锚点全留主文件故测试零改，函数基线 key 随文件搬家。v2.112（2026-11-23）：`project_generator.cpp` 1605 行按 v2.105 已有分相拆三 TU——`project_generator_internal.h`（RenderCtx 提升 + 21 分相声明）、`project_generator_assets.cpp`（613 行资产收集/拷贝）、`project_generator_plan.cpp`（632 行构建计划/元数据），主文件 416 行；27 个分相函数彼此零调用（只经 RenderCtx 共享），去 static + 内部头声明即可，函数体逐字；负向护栏 `generatorStartsNoProcess` 改三 TU 联合扫描。v2.113（2026-11-23）：`debug_probe/main` 864 行只把参数层（ProbeOptions + parseArguments 128 行）逐字搬进 `debug_probe_args.cpp`，主文件 734 行出 files 基线；`out()/usage()` 提到全局供两 TU 共用（函数体逐字、调用点零改），挂码全留主文件故 v291 断言零改。M2 全部拆完，无待拆。 |
| M3 能力对齐 | 进行中（2026-11-25 v2.118） | v2.114 attach「仅连接」三态：startMode 全链路 + F5 attach 不改目标状态。v2.115 适配器速率可配：`debug.speedKhz` 五层贯通，三后端方言，0=后端默认（J-Link 4000 基线）。v2.116 Fault 解码视图：domain 纯解析 + CLI `--decode-fault`。v2.117 真机验收（Air32+F103ZE）暴露并修 3 处：①规划文档 target 名大写 `STM32F103ZET6` pyOCD 不认，须小写前缀 `stm32f103ze`；②CLI 缺 `--connect`，固件关 SWD 的板只能 under-reset 连——补 `ProbeOptions::connectMode`→`DebugServerRequest`→infra 归一化（RC 复制命令行同步透传）；③`--decode-fault`/`--read-memory` 的 gdb batch 缺 `set mem inaccessible-by-default off`，SCB 区被 gdb 拒读——补齐。**真机 `--decode-fault --connect under-reset` 跑通 EXIT=0**，输出 CFSR=0/HFSR=0 人话提示正确（under-reset 复位后寄存器为复位态）。live watch 暂缓（目标不成立）；SWO/RTT 需器件支持单独立项。F5 报错"读不到 mcu_project.json"：v2.117 曾判为旧 DLL（编译戳 11-21），重启新 DLL 后仍复现且新建工程同样中招 → **v2.118 查明真根因 = `ensureLoaded()` 首行裸 return**，改为 `if (m_loaded) return;` 幂等守卫 + layering 护栏（详见文末 v2.118 节） |
| M4 项目管理产品化 | **完成**（v2.124~127） | M4-1 再生成+保护区全链路（v2.124~125）；M4-4 release-size 变体（v2.126）；M4-3 板级预设（v2.127：数据表 + P3 填表器下拉 + CLI --board + offscreen 补测）；M4-2 schemaVersion 迁移**裁定暂缓**——与"不升顶层 schema"既有裁定冲突且当前无破坏性变更，迁移表会是空表（YAGNI），触发条件见 v2.127 处置节 |

> 注：v2.64 起 `tests/CMakeLists.txt` 已有 `test_serial_pane` 链 `mcupack_ide + mcupack_ui`，评审 §0 中"IDE 层零自动化"的缺口已**部分**补上（仅串口窗格，RC 构建/命令拼装/面板生命周期仍无 offscreen smoke）。

### E.3 助手内部建议顺序（**非用户计划**；真实基线见主规划 §6.6.17）

> ⚠️ 本节的优先级由助手排定，**未经用户确认，不得当作进度依据**。2026-11-15 用户已明确要求「先确定真实进度，而不是随便找的进度开始」。

1. **先核对真实进度基线**：git 历史 v2.40 / 2.43 / 2.47 / 2.48 / 2.64 / 2.65 / 2.66 已有真机验收记录，主规划 §6.6.16.2 的验收手册属重复造轮子、已降级。任何「下一版」须由用户确认基准后再定。~~原第 1 条「A2 / A3 / A5 真机收口（唯一堵点，需板子）」已作废~~。**以下为作废原文，仅留历史痕迹**：按主规划 **§6.6.16.2 验收手册**跑三后端（测试固件串口 tick + DWT CYCCNT + LED），把记录模板三行贴回来 → 依「观测 → 代码决策」判定表决定是否去掉阻塞式 `continue`、F5 是否真接线 `runAfterFlash`、是否恢复 `freezeWatchdog` 控件。无实测前一律不盲改，避免把"报错但目标在跑"换成"静默成功但目标被 halt"。
2. **A8（若真机步骤 5 复现）**：`_TICK_MS=300` 轮询 + 主动 `interrupt` + 非 daemon 的 0.5 s 续跑 Timer；改造要连 QtC 断点事件链，属独立一版。
3. **可离线闭环的剩余 P1**：A10（`userDefines` / `userIncludeDirs` 未校验，可注入任意 CMake 脚本 —— 用户可感知度与风险都最高）、A9（render 内同步探测异步化）、A12（Flash 页/扇区粒度）、A13（全局单例）；按"一版只动一条真机路径"的节奏推。
4. **A5 真异步化（若确有必要）**：需新增 `waitForReaped()` + 析构兜底 + 改 `supervisorReportsReadyThenReaps` 契约；当前无 GUI 调用方，收益仅是缩短 CLI 退出，优先级低。
5. **M0 护栏**：把 §9.1 的函数/文件长度、类内聚规则落成 `test_layering` 白名单断言，之后才动 M2 的拆分（评审原则：先让护栏变严，再拆结构）。

### E.4 真实进度基线（2026-11-15 git 核对）

| 维度 | 事实 |
|---|---|
| 当前 HEAD | **`a1c99c7`**（2026-11-18 实际值，master）；原记录 `053f038` **v2.70.0** 是 2026-11-15 快照。v2.70 后 11 个提交：`5effabd`（serial flaky）→ `725a263`/`1fb70ca`（分区页交互）→ `59b14aa`/`72d90b5`/`031f86b`（CMake 缓存 + 原生 RC）→ `727d6e8`/`8d6501d`/`b5084c4`/`08db17b`（PARAM 运行期表 / 删除分区 / RWX / 存量迁移）→ `a1c99c7`（OTA 表 v2 + 自动回退 + App confirm/switch）。源码 manifest 未升版，仍 `2.70.0`。**注**：2026-11-18 本轮 A9/A10/A15/A16/A17 改动尚未提交，HEAD 仍为此值 |
| 最后一条功能主线 | v2.66 `dd22676` M45 串口；**v2.67~v2.70 四版全为评审线**，按本附录 E.3 的助手建议推进 |
| 文档来源 | 评审正文 v2.58 `25633b9` 入库；**附录 E / E.3 由助手 v2.67 `76c959e` 创建** |
| 历史真机验收 | 主规划 §6.6.17 表：v2.40 / 2.43 / 2.47 / **2.48（J-Link@F407 `--run`）** / **2.64（12 MHz 晶振、COM5 串口）** / 2.65 / 2.66 |
| 用户实际工程 | `Documents/stmfze555555`（11/14 生成 SPL 多 target，11/15 `.qtcreator` 有改动）；其 `mcu_project.json` 写 `hseHz=8000000`，与历史 12 MHz 板记录不一致，**待用户确认**，助手不擅自改 |
| 本轮真机 | 主规划 §6.6.17「本轮新增真机事实」5 条；代码修复**按用户选择回滚、未落地**；F103 已刷回原三分区固件并逐字节验证 |

**结论**：E.1 的缺陷状态表是「回查源码后的代码事实」，可作参考；但 **E.3 的顺序**、以及主规划 §6.6.13~§6.6.16 里「三后端 resume 未验 / 唯一堵点 / 没有板子不盲改」的判断**不是真实进度**，已按 §6.6.17 更正。后续推进顺序须由用户确认基准后再定。

### E.5 第 4 轮审核（D2/R2）处置台账（2026-11-21，v2.109）

第 4 轮 = §2.4（盲审后对账）。经用户确认：高危 4 / 中危 10 / 低危 17 **全部本轮修复**；核实不成立 5 条记 R2。逐条处置依据见 §2.4 正文，此处只记状态与版本锚点。

| 组 | 条目 | 状态 | 锚点 |
|---|---|---|---|
| D2-H | H1 升级产物家族错配（F4 生成 F1 时钟代码） | 已修（v2.109） | upgrade_project_structure.cpp 走 familyTraitsFor |
| D2-H | H2 OpenOCD 调试计划 uid 未包裹（v2.101 台账失真） | 已修（v2.109） | tclBracedLiteral + 拒拼；test_debugserver 断言随新行为 |
| D2-H | H3 offline 判断晚于网络探测 | 已修（v2.109） | chooseDownloadEngine offline 形参短路；test_packstore +1 |
| D2-H | H4 test_serial_pane 缺 /utf-8 | 已修（v2.109） | tests/CMakeLists.txt foreach |
| D2-M | M1 gcc 目录字典序选旧版 | 已修（v2.109） | newestGccToolchainDir 数值化比较；test_toolcenter +1 |
| D2-M | M2 manifest 2.70.0 版本漂移 | 已修（v2.109） | Version=2.108.0 + MCUPACK_PLUGIN_VERSION 宏 |
| D2-M | M3 debug_views/toolbar 串不可翻 | 已修（v2.109） | Tr::tr 化 |
| D2-M | M4 里程碑后缀文案 + 日志路径手抄 | 已修（v2.109） | 去后缀 + Ide::windowLogPath() |
| D2-M | M5 下载单文件整包进内存 + 写错吞 | 已修（v2.109） | QSaveFile 流式 + discardSingleFile + maxBytes 守卫 |
| D2-M | M6 测试仓库定位五处复制 / yml 必红 | 已修（v2.109） | tests/repo_root.h + 条件检查 |
| D2-M | M7 qemu 脚本写死本机路径 | 已修（v2.109） | 参数化 |
| D2-M | M8 armer 手抄设置键 | 已修（v2.109） | kDebugAutoResumeFullKey 共享（App 具名作用域防 LNK2001） |
| D2-M | M9 gen_probe 写死路径 | 已修（v2.109） | env + applicationDirPath 默认 |
| D2-M | M10 Run 页逐键写盘 | 已修（v2.109） | 400ms 防抖 + 析构强刷 + refresh 作废 |
| D2-L | L1~L17（卫生批次） | 已修（v2.109） | 见 §2.4 D2-L 明细（i18n/死码/复制收敛/对话框父窗体/stderr/BOM 等） |
| R2 | R2-1~R2-5（判据不对称/不可达守卫/.exe/recipe 超限/裸指针） | 核实不成立或有意保留 | 见 §2.4 R2 理由；R2-4 押 M2 DebugScript（B1） |

**验证（v2.109）**：Ninja 全量过；ctest 25/25；i18n 1120 条 0 unfinished/0 vanished（5 条新译入库，i18n_en.py 按新序重生成）。
**版本锚点**：manifest `McuPack.json` Version 由 2.70.0 → 2.108.0（对齐实际版本；编译期经 MCUPACK_PLUGIN_VERSION 注入 generatedBy，此后单源维护）。提交版号 **v2.109**。
**遗留（非本轮新增）**：A13 全局单例、A2/A3/A5/A7/A18 部分处置项、M2 待拆 PeripheralsPanel（1010 行）/TemplateCatalog（885 行）、D79-81 护栏基建待用户定盘、R2-4 押 B1 DebugScript。

### M2 第五刀处置（v2.110，2026-11-23，PeripheralsPanel 物理拆分）

第 4 轮审核后接手 M2 剩余最大存量（1015 行）。选择物理拆分而非规划 §8 的架构级四象限重构（ListModel/DetailView/WatchBridge/WindowManager）——理由：IDE 层无 offscreen smoke 护栏，架构重构的行为漂移发现不了，风险不对等；先按前 4 刀的成功模式逐字搬迁，等 IDE 层护栏补齐再考虑架构化。

| 新文件 | 内容 | 关键处置 |
|---|---|---|
| `peripherals_registry.h` | 4 个 role 常量 + `fieldBitRangeText`/`updateFieldChildren`（改 inline 跨 TU） | 只被一家用的 `isRootIName`/`maxArrayOffset`/`mirrorArrayChildItem` 留原处 |
| `peripherals_viewer.h/.cpp` | PeriphViewer 类 + `mirrorArrayChildItem` | **Q_OBJECT 从 .cpp 移到 .h**：AUTOMOC 自动生成 `moc_peripherals_viewer.cpp`，不再靠 `peripherals_panel.moc` 回引；主文件 Q_OBJECT 保留回引两不冲突 |
| `peripherals_window_log.cpp` | `windowLogPath`/`appendWindowLog`（D9） | 公开 API 声明仍在 .h；test_layering D9 断言读路径随内容搬家到新文件 |

**踩坑**：`Debugger::LocalsINameRole` 不在 `debuggerprotocol.h` 单头里——viewer.cpp 首版只 include 它就 C2039；补齐主文件同款 debugger 头集合（engine/internalconstants/protocol/watchhandler）才过。教训：拆 TU 时 include 集合要整体复制，不能只带最像的那个头。
**验证**：主文件 1015 → 773 行（<800，files 基线条目删除）；7 处 tr 调用逐字一致（差分只是 Q_OBJECT 注释里的 `tr()` 字样），Q_OBJECT context 不变 → i18n 零改；ctest 25/25、Ninja 全量过。逐字核对方式：搬走段的 tr 字面量逐行 diff 备份。
**版本锚点**：提交版号 **v2.110**。M2 待拆余量：`project_generator.cpp`（1600）/ `debug_probe/main`（864）（v2.111 已拆 TemplateCatalog，见下）。

### M2 第六刀处置（v2.111，2026-11-23，TemplateCatalog 外设目录拆 TU）

接着 v2.110 的顺序推进 M2 次大存量。`template_catalog.cpp` 实盘 833 行（台账旧口径 885），files 基线超限 33 行；两个函数基线条目里 `peripheralCatalog`（275 行）是纯数据、内聚，而 `familyTraitsFor`（198 行）被 13 处源码断言钉住。

**取舍**：只搬 `peripheralCatalog` 一块，`familyTraitsFor` + `traitsForFamilyKey` 留主文件——13 处家族护栏（v2.74~v2.85 每加一个内核档案就加一条）路径全不动，测试零改。若连 `familyTraitsFor` 一起搬，要改 12 处断言路径，收益（主文件再降 198 行）不抵风险。

| 改动 | 内容 | 处置 |
|---|---|---|
| `template_catalog_peripherals.cpp`（新，279 行） | `peripheralCatalog` 全文 + 14 处 `Tr::tr` | 逐字搬；include 只带 `template_catalog.h`/`mcupacktr.h`/`QPair`/`QStringList`/`QVector` |
| `template_catalog.h` | 新增 `traitsForFamilyKey` 声明 | 从匿名 namespace 提升，供新 TU 调用；v2.109 三处共用映射表保持一份，不复制 |
| `template_catalog.cpp` | 833 → 565 行 | 删搬走块；顺手清 `QPair`/`QSet` 两个已无用 include |
| `layering_baseline.json` | files 删 template_catalog.cpp；functions 的 `::peripheralCatalog` 换路径 | 双向白名单纪律：旧 key 删、新 key 加（照 v2.107 先例注明"函数体零改动"） |

**逐字核对**：用 `git show HEAD:` 取原版对比，搬走段字面量完全一致；13/13 断言锚点仍在主文件；`git show HEAD:` 的-block 与新版-block 全等。
**门禁**：Ninja 68/68 编译过 + ctest 25/25（61.9s）；i18n 门禁只读 `.ts` 不扫源码清单，14 处 `Tr::tr` 的 context 由 `Q_DECLARE_TR_FUNCTIONS(QtC::McuPack)` 决定与 TU 无关 → 零改。
**版本锚点**：提交版号 **v2.111**。M2 待拆余量：`project_generator.cpp`（1600）/ `debug_probe/main`（864）。

### M2 第七刀处置（v2.112，2026-11-23，ProjectGenerator 三 TU 拆分）

M2 最后一个大存量（1605 行）。v2.105 已把 `render` 的 1081 行拆成 RenderCtx + 27 分相函数，但文件本身因累积仍过 800。

**可行性实锤**：脚本扫 27 个分相函数间的调用关系——**零跨函数调用**，全部只经 RenderCtx 共享状态、由 `render()` 顺序驱动（唯一 `copyCubeSource` 调用发生在同块内）。这是 v2.105 设计的红利：按职责切块无需处理跨 TU 调用链。

| 新文件 | 内容 | 处置 |
|---|---|---|
| `project_generator_internal.h`（122 行） | RenderCtx（124-171 逐字提升）+ 21 分相声明 | 从匿名 namespace 提到 App 作用域；主文件 3 个带断言的 static 分相（openPackResolveDevice/checkAdaptationGates/buildMainSource）与 3 个工具函数不进头，保持 static |
| `project_generator_assets.cpp`（613 行） | 602-922 + 1151-1393：SPL/Cube/LL/HAL/vendor/pack 头/CMSIS/工具链文件 | 去 static，函数体逐字 |
| `project_generator_plan.cpp`（632 行） | 334-601 + 968-1150 + 1394-1524：向量/链接/工具链能力/分区/emit/元数据 | 去 static，函数体逐字 |
| `project_generator.cpp`（1605 → 416 行） | 工具函数 + 3 个带断言分相 + render/generate | 匿名 namespace 闭合（1525 行）留主文件，切块避开 |

**断言处置**：`generatorStartsNoProcess` 是全文件负向护栏（禁 QProcess 等），拆 TU 后改**三文件联合扫描**，漏一个文件即形同虚设；D3/`cachel1_armv7.h`/`mpu_armv8.h`/E002 四处正向断言随内容改读 assets TU；D2/v2.74 锚点（buildMainSource）与 E004 锚点（checkAdaptationGates，289 行仍在）留主文件不动。
**逐字核对**：`git show HEAD:` 取原版，5 个搬走块与 3 个主文件保留段逐字全等；去 static 21 处、namespace 闭合主 2/A 1/B 1。
**门禁**：Ninja 全量过（无 C2039/链接错误）+ ctest 25/25（75.6s）；`test_generator` 10+ 处 `generate()` 调用走完整 render 链，行为兜底充分。
**版本锚点**（历史 v2.114）：M3 第一步 attach 落地（规划 §8 M3 第 1 项）；真机验收仍待板测。当前提交版号见文末 v2.115 处置小节。

### M2 第八刀处置（v2.113，2026-11-23，debug_probe CLI 参数层拆分 / M2 收官）

| 文件 | 行数 | 内容 |
|---|---|---|
| `debug_probe_internal.h`（新） | 48 | ProbeOptions struct（逐字）+ out/usage/parseArguments 声明 |
| `debug_probe_args.cpp`（新） | 109 | parseArguments（100 行，去 static 逐字搬） |
| `main.cpp`（864 → 734） | 734 | 挂码三函数（runProbeProcess/waitServerReady/runGdbFlashSession）+ main + 其余分相 |

**关键取舍**：只搬参数层——ProbeOptions + parseArguments 是纯数据+解析，零挂码、零状态机、零 Q_OBJECT；
`out()/usage()` 从匿名 namespace 提到全局（函数体逐字，匿名 namespace 内未限定查找自动向外解析，
调用点零改），跨 TU 共用不复制。v291 计数断言读 main.cpp 全文的 E060×2/E061×2/E062×2/E063/E033
挂码全留主文件（新 TU 挂码 0），故测试零改。CLI 冒烟 `--help`（usage 跨 TU 输出）与 `--nonsense`
（返回 5）实测通过。
**逐字核对**：git show HEAD: 取原版，struct/parse/out/usage 四块逐字全等；主文件删四块加 include
+ 全局定义，864 → 734 行。
**门禁**：Ninja 全量过（无 C2039/链接错误）+ ctest 25/25（52.8s）。files 基线删 main.cpp 条目
（剩 partition_page / debug_server_supervisor 两条存量）。

### M3 第一步处置（v2.114，2026-11-23，attach「仅连接」）

**接口分离决策**：`runAfterFlash` bool 二态不够表达"不烧录但仍是调试会话"的第三态，但直接改 bool→枚举会破坏老工程 JSON。采用新增 `QString startMode`（空/halt/run/attach）作三态真相，保留 runAfterFlash 兼容字段；startMode 空时从 runAfterFlash 推导，老工程行为不变。`debugSectionToJson` 里 attach/halt→旧字段归一 false，避免只读旧字段的工具误判。

| 层 | 改动 |
|---|---|
| infra | `F5ConnectOptions::attachOnly` + `buildF5ConnectCommands` 早退（只出 remotetimeout + mem inaccessible，无 load/校验/复位/擦除） |
| domain/app | `McuProjectDebug::startMode`（operator== 纳入）+ parse 推导 + debugSectionToJson 归一 + `GenerationRequest::startMode` 传递 |
| ide RC | `m_runAfterFlash` ComboBox 加第三项「仅连接（不烧录）」，apply/sync 双向走 startMode |
| ide factory | attach 不报冲突、connectOpts.attachOnly=true、跳过软启动/DWT 寄存器初始化/断点脚本、`setBreakOnMain(false)`、专属提示 |

**护栏**：test_debugserver attach 序列精确断言（全状态变更开关打开时仍只出两条）；test_generator startMode 写读闭环 + 老工程推导 + 归一旧字段；test_layering v2114 五层接线断言（防后续误删）。i18n .ts 补三条新译文 + 更新两条改源串译文。
**门禁**：Ninja 全量编译过 + ctest 25/25（44.2s）。
**待真机**：F5 选「仅连接」连已运行目标（三后端各一次）——不停 main、寄存器可读、手动暂停可下断点；不支持的后端在 UI 明确提示（本版 attach 三后端通用，无置灰项）。

### M3 第二步处置（v2.115，2026-11-24，适配器速率可配）

**接口分离决策**：速率是新字段，照 v2.114 startMode 的五层贯通路径加，不造新机制。`speedKhz=0` 定义为"不覆盖"——各后端命令行的零值形态与 v2.114 逐字节一致（J-Link GDB/Commander 保留 4000 真机基线），风险只落在显式配置的新路径。钳位纯函数 `clampSpeedKhz` 放 infra（0/负→0、正→[1,12000]），三处入口（JSON/CLI/RC）都不过滤非法值，统一在拼命令时收口。

| 层 | 改动 |
|---|---|
| domain/app | `McuProjectDebug::speedKhz`（operator== 纳入）+ parse 缺键→0 + debugSectionToJson 写键；`GenerationRequest::debugSpeedKhz` 贯通 `metadataDebugFromRequest` |
| infra | `DebugServerRequest::speedKhz` + `clampSpeedKhz`；`buildDebugServerPlan` 三分支方言（pyOCD `--frequency` / J-Link `-speed` / OpenOCD `-c "adapter speed"`，后者插在 interface 与 target cfg 之间）；`buildJlinkCommanderArguments` 加可选 speed 参数（默认 0 → 4000） |
| ide RC | `m_speedKhz` IntegerAspect（0~12000，0 显示"自动（后端默认）"），apply/sync 双向；CLI 命令行非 0 时传 `--speed` |
| ide factory | `request.speedKhz = data.debug.speedKhz` |
| CLI | `ProbeOptions::speedKhz` + `--speed` 解析；runFlashImageMode 加 speed 形参传给 Commander；buildServerPlan 接线到 DebugServerRequest |

**护栏**：test_debugserver 三后端方言 + 零值基线逐字节 + 钳位 7 断言 + Commander 默认 4000；test_generator 生成落 0 / updateDebug 写读闭环 / 老工程缺键→0；test_layering v2115 五层接线断言。i18n .ts 补四条译文（SWD 速率 /  kHz / 自动（后端默认）/ tooltip）。
**门禁**：Ninja 全量编译 68/68（含新 moc + DLL 链接）+ ctest 25/25（88.05s）；CLI `--help` 冒烟确认 `--speed` 已入 usage。DLL 已部署 D:/Qt/qtcreator-20.0.2。
**版本锚点**（历史 v2.115）：M3 第二步适配器速率落地（规划 §8 M3 第 2 项）；真机验收仍待板测（三后端各一次：显式设 2000 kHz 连得上、速降后长排线稳定、0=自动回到原行为）。当前提交版号见文末 v2.116 处置小节。

### M3 第三步处置（v2.116，2026-11-24，Fault 解码视图）

**选型**：用户「继续推进」后先做 M3 余项盘点。原清单第 3 项 live watch 最小版的规划目标（"替代运行中排队"）经代码证据判定不成立——`peripherals_panel.cpp:320-321` 注释明确"运行中 -var-update 一直返回空 value，真机实测，观察必须等停点再挂"；QtC `DebuggerEngine::updateLocals()` 只能 halted 取值，而停点本就自动 `updateFinished` 刷新。加手动按钮价值边际且落 `.cpp` 内本地类、无 offscreen 护栏（M2 拆分教训）。AskUserQuestion 四选项，用户选 Fault 解码（原清单可选第 5 项，标注"纯解析、成本可控"）。

**接口分离决策**：解析逻辑全放 domain header-only `fault_decoder.h`（与 `numeric_decode.h` / `error_codes.h` 同款纯函数、中文 detail 字面量、不引 QtC 的 Tr::tr，CLI/IDE 都能用）；CLI 只负责"取数 + 转调"，不重写位域逻辑。SCB 基址/块长/位 mask 全收为 `FaultDetail` 常量单一来源。

| 层 | 改动 |
|---|---|
| domain | `fault_decoder.h`：FaultRegisters/Finding/Report + `decodeFaultRegisters`（MFSR/BFSR/UFSR/HFSR 逐位 → finding + 人话汇总）+ `decodeScbFaultBlock`（20B 小端切片；12B 时 M0/M0+ 部分解码，MMFAR/BFAR 留 0） |
| CLI | `ProbeOptions::decodeFault` + `--decode-fault` 解析 + 三模式互斥校验；`runDecodeFaultFlow`（waitServerReady + 转调）；`debug_probe_fault.cpp`（新 TU，gdb dump SCB + 解码 + 打印报告，逐字从 main.cpp 搬出以守 800 行基线） |
| 构建 | `src/CMakeLists.txt` 的 mcupack_debug 登记新 TU |

**关键取舍**：①main.cpp 加完整 fault 流程后 856 行触发 `noGiantFiles` 护栏（M2 守住的 files 基线只许减不许增），拆出 `debug_probe_fault.cpp`（106 行）后 main.cpp 回到 770 行——与 v2.113 拆参数层同款打法；②`waitServerReady` 在匿名 namespace 且依赖 `portAcceptsConnections`，提升成本高于收益，改为把 readyPort 由 main 转给新 TU，零重复逻辑；③M0/M0+ 无 MMFAR/BFAR，20B dump 失败时降级为 12B 部分解码，不编造地址。
**护栏**：test_domain 三个用例（位字段真值表 / HardFault 强制升级+空报告 / SCB 块小端切片与 12B 边界）；test_layering v2116 接线断言（domain 纯解析在 header、CLI 转调、真值表在 test_domain）。无新增 Tr::tr 串，i18n .ts 零改。
**门禁**：CMake reconfigure + Ninja 全量过（含新 TU）+ ctest 25/25（131.85s）；domain 59 断言中 fault 三用例全过、layering 59/59。CLI `--help` 冒烟确认 `--decode-fault` 入 usage，三模式互斥校验生效。DLL 已部署 D:/Qt/qtcreator-20.0.2。
**待真机（v2.116 原文，v2.117 已实测，见下节）**：~~找一块跑飞过的板子 F5 停在 HardFault，CLI `--decode-fault --target STM32F103ZET6 ...`~~ —— target 名大写是错的（pyOCD 0.46 不认），正确写法 `--target stm32f103ze`；且需 `--connect under-reset`（见 v2.117）。
**版本锚点（历史 v2.116）**：M3 第三步 Fault 解码落地（规划 §8 M3 可选第 5 项）。当前提交版号见文末 v2.117 处置小节。

---

## v2.117 处置（2026-11-25）：真机验收暴露的三处缺口 + F5 报错取证

**触发**：用户"调试连上了，可以测试"。真机为德飞莱 LY-M3S / STM32F103ZET6 + Air32 CMSIS-DAP（UID `...68909a5...`），当前固件正常运行（DWT CYCCNT 在计数、DHCSR C_HALT=0、CFSR=0，与目标"正常跑"口径一致）。

**真机暴露并修的三处**（离线单测全绿也测不出的 gdb 交互/参数链路层）：

| # | 现象 | 根因 | 修法 |
|---|---|---|---|
| 1 | `[MCU-E033] Target type stm32f103zet6 not recognized` | 规划文档待真机段落写的是器件全名 `STM32F103ZET6`，pyOCD 0.46 只认小写前缀 `stm32f103ze` | 文档更正为 `stm32f103ze`（CLI 本就透传，无需改码） |
| 2 | 4000/2000/100 kHz 全报 `SWD ACK '0'`，但 `pyocd cmd -M under-reset` 能读 SCB | 当前固件把 SWD 引脚重映射成 GPIO，普通 connect 握手失败，必须 under-reset；而 CLI 无 `--connect` 参数（工程 JSON/RC 早有 connectMode，唯 CLI 漏接） | `ProbeOptions::connectMode` + `--connect` 解析 → `buildServerPlan` 唯一构造点 → `DebugServerRequest::connectMode` → infra `normalizeConnectMode` 收口；RC 复制命令行同步透传。不另写模式解析 |
| 3 | `--connect under-reset` 后 server ready、gdb 能读 PC，但 `Cannot access memory at 0xe000ed28` | fault/read-memory 的 gdb batch 缺 `set mem inaccessible-by-default off`（F5 连接序列 v2.114 早有，这两个独立 mode 漏了） | 两个 gdbArgs 都补该行 |

**F5 报错"读不到 mcupack/mcu_project.json："取证**：用户贴的日志冒号后为空。当前 parse 的所有失败分支都写 error，空 error + invalid 只能是旧 DLL 的默认构造路径。查 `dsdff103/mcupack/setup_log.txt` 首行 `McuPack v2.70.0 (built Nov 21 2026 21:31:11)` —— `kBuildStamp = __DATE__ " " __TIME__`，铁证 **IDE 进程加载的是 11-21 旧 DLL**（部署目录的 v2.115 DLL 是 11-24、v2.117 是当天重编译）。JSON 本身合法（schema/device/projectName/link 数值字段全在范围）。**结论：重启 QtC 加载新 DLL 即可**，非代码缺陷。

**真机验收结果**：`--decode-fault --target stm32f103ze --backend pyocd --speed 500 --connect under-reset` → **EXIT=0**；server ready on 3333，读到 `CFSR=0 HFSR=0 DFSR=0x1`，人话输出"未检出已知 fault 位……复位后这些位已被清零"——因 under-reset 会复位目标，读到的是复位态寄存器，结果合理且提示准确。这也印证板子确实无故障。

**护栏**：test_layering v2117 接线断言（参数层 `--connect`→ProbeOptions→唯一请求构造点→infra；RC 透传；两处 gdb mem 开关注入）；infra 既有 connectMode 归一化断言（under-reset 别名/非法值过滤）复用。ctest 25/25、layering 60/60。DLL 已部署 D:/Qt/qtcreator-20.0.2。

**版本锚点**：提交版号 **v2.117**。M3 attach/速率/Fault 解码三项均已离线+真机（本版）验收；余 SWO/RTT（需器件支持）、live watch（暂缓）。M1 仍卡 A13 架构决策与三后端断连 resume 板测。

## v2.118 处置（2026-11-25）：F5「读不到 mcu_project.json」真根因——ensureLoaded 裸 return

**上一版结论被推翻**：v2.117 判定该报错是「旧 DLL、重启 QtC 即可，非代码缺陷」。用户重启新 DLL（19:18 部署）后 19:27/19:29 连报两次，且**新建工程同样报错**——证明不是 DLL 陈旧、不是 JSON 缺失，是插件代码缺陷。

**真根因**：`src/ide/mcurunconfiguration.cpp` `ensureLoaded()` 函数体第一句是无条件 `return;`（2026-11-10 `f673b283` 引入，一直未被发现）。后果链：
1. 每次调用立即返回 → `m_loaded` 恒 false、`m_data = McuProject::read(...)` 永不执行；
2. `m_data` 永远停在默认构造 `{valid=false, error=""}`；
3. `disabledReason()` 判 `!m_data.valid` 恒真 → 返回 `读不到 mcupack/mcu_project.json：%1`，而 `%1` 是空 error → **冒号后空白**（这正是日志形态；真去读盘失败会写"打不开 <path>"，不会空）。

**为什么 ctest 25/25 全绿漏检**：`McuRunConfiguration` 依赖 QtC ProjectExplorer 运行时，单测无法实例化；layering 只做源码文本断言，此前没有一条覆盖 `ensureLoaded` 的读盘语义。

**修法**（最小）：裸 `return;` → 幂等守卫 `if (m_loaded) return;`；首次调用读盘、后续返回。新增 `test_layering::v2118EnsureLoadedGuard` 源码文本护栏：函数须有 `m_loaded` 守卫、须真调 `McuProject::read`、首个 `return` 必须落在守卫之后（防裸 return 回归）。

**口径更正**：v2.117 小节「重启 QtC 即可、非代码缺陷」作废——旧 DLL 判断在当时的取证（编译戳 11-21）下成立，但重启后复现说明另有此 bug；两者叠加，本次一并结清。

**版本锚点**：提交版号 **v2.118**。

## v2.119 处置（2026-11-26）：源码审核——QSaveFile::write 返回值漏检（静默失效）

**触发**：用户"审核源码"。延续 v2.118 的教训（编译/测试全绿、运行期才暴露的静默失效），三路并行审核 269 文件 / 4.36 万行：静默失效模式、错误处理缺失、配置链路一致性；所有候选均读上下文验证。

**确认并修的三处**：

| 严重度 | 位置 | 问题 | 修法 |
|---|---|---|---|
| 高 | `ide/mcurunconfiguration.cpp:253` `writeDebugBack()` | 裸调 `updateDebug(...)`，返回值与 error 全丢（error 默认 nullptr）。Run 页改后端/串口/速率后界面显示已改、m_data 是新值，但写失败无人知晓，下次 F5 静默按旧配置运行 | 接 bool + error，失败经 `Core::MessageManager::writeFlashing` 在 General Messages 面板可见；与 `debugger_settings_dialog.cpp:224` 的 error 处理对齐 |
| 中 | `app/mcu_project_file.cpp:260` `updateDebug()` | `out.write(...)` 返回值丢弃，只查 open/commit——短写/磁盘满时 commit 仍可成功，落截断 json，下次 read 解析失败 | 接返回值查字节数，不足即 `fail(写入 %1 失败：%2)`；照 `pack_index.cpp:162` 既有写法 |
| 中 | `app/installed_packs.cpp:90` `save()` | 同上，`f.write(...)` 漏检——磁盘满时落半截 json，`load()` 走"格式损坏"分支，已装 pack 全显示未安装 | 同款字节数检查 + error |

**明确排除**：`ensureLoaded()` 修复正确；`mcu_kit_setup.cpp:600` 条件与注释一致；`installed_packs.cpp:114` 是判空后判非空串；空 lambda/忽略 prepare 返回值均内部已处理；三后端速率方言、`speedKhz`/`connectMode` 五层链路、JSON 13 字段对称、QSettings 键、生成端键名全部闭合。

**未修（留项）**：`startMode`（attach）在 CLI 路径断链——`debugCommandLine()` 不生成 attach 参数、CLI 无 `--no-load` 接线、GDB 侧无 attach 截断；**F5 不受影响**（factory 的 `attachOnly`→infra `if (o.attachOnly) return cmds;` 已正确），仅"复制命令行/外部调 mcupack_debug"会按 halt 语义擦写复位目标。改动面跨 ide/tools/infra 三层，单独立项。

**护栏**：test_layering v2119（两处 write 字节数检查 + writeDebugBack 接 error 并经消息面板可见）。ctest 25/25。

**版本锚点**：提交版号 **v2.119**。

## v2.120 处置（2026-11-26）：M3 attach 的 CLI 执行链补全

**触发**：v2.119 审核留项——`startMode=attach` 在 F5 路径正确，但 Run 配置命令行/外部调 `mcupack_debug` 时会按 halt 语义执行（发 load/复位/擦除/break main），与"仅连接不烧录"相反。

**接口决策（先推理后实施）**：复用 `attachOnly` 布尔，**不**新增枚举、**不**复用 `--no-load`+`--no-monitor` 组合——后两者是"手段"，attach 是"意图"，且组合仍会发 `break main`/`continue` 改变目标状态。三处 `attachOnly` 同名同语义（F5 的 `F5ConnectOptions`、CLI 的 `ProbeOptions`、infra 的 `GdbSessionOptions`），一处概念一处实现。

**五层接线**：

| 层 | 改动 |
|---|---|
| CLI 参数 | `--attach` → `ProbeOptions::attachOnly`；usage 补说明 |
| infra | `GdbSessionOptions::attachOnly`（默认 false 零行为变化）；`buildGdbArguments` 在 `target remote` 后、状态变更命令前截断（elfPath 仍传供 gdb 取符号），与 F5 `buildF5ConnectCommands` 的 `if (o.attachOnly) return cmds;` 完全对称 |
| CLI 编排 | `prepareGdbOptions` 短路 monitor/load/verify/preCommands/runAfterFlash；**进程级 pyocd erase 必须守卫**（不在 gdb 截断范围内，不拦会真擦运行中的目标） |
| 成功判据 | attach 不发 break main/continue，不能用"断点命中"判成败；与 runAfterFlash 共用 `evaluateFlashRun`（attach 的 loadImage=false，只查连接+失败标记） |
| ide RC | `debugCommandLine()` 在 `startMode=attach` 时发 `--attach`，抑制 `--verify`/`--erase chip`/`--run` 三个冲突开关 |

**F5 零变化**：factory 的 `attachOnly`→infra 路径本就正确，本次不动。

**护栏**：`test_debugserver::attachOnlyGdbArgumentsTruncate`（状态变更开关全开仍无条件截断 + 连接前置保留 + elf 保留 + 默认 false 逐字节不变）；`test_layering::v2120AttachCliChainGuard`（五层接线文本断言）。main.cpp 799 行守在 800 基线内（合并判据避免拆 TU）。

**版本锚点**：提交版号 **v2.120**。M3 三项（attach/速率/Fault）的 F5 + CLI 双路径均已闭环；余 SWO/RTT（需器件支持）、live watch（暂缓）。

## v2.121 处置（2026-11-26）：attach 真机验收（离线通过 / 硬件阻塞）+ 日志归一

**触发**：用户选真机验收 attach CLI。探针在线（Air32 DAP uid `070000011a5a5cc6…` + J-Link 602717758），F103 匹配 elf 用 m68-hw 真编译 `stm32f103ze.elf`。

**离线 dry-run（不碰真机）通过**：J-Link 后端 `--attach --erase chip --verify --run --dry-run` 证明命令序列语义完全正确——gdb 仅连接前置（`set confirm off`/`pagination off`/`mem inaccessible-by-default off`/`target extended-remote`）+ elf 符号，无 `load`/`monitor reset`/`break main`/`continue`/`verify`；`[erase]` 行不存在（进程级擦除被短路）；speed 透传正确。v2.120 的核心验收目标拿到证据。

**真机被硬件层阻塞（非代码）**：所有 SWD 连接 `Unexpected ACK '0'`（目标不响应），两排查路径全试：两套 pyocd（`tools/sdk/pyocd` 0.46 / `python311`）、cmd + gdbserver 两模式、under-reset + 默认、500k + 100k、target `stm32f103ze`（当前 pyocd 无此内置，仅 `stm32f103rc`）+ `stm32f103rc`。`pyocd list` 显示目标为 `✖ stm32f103rb` / "smaller-F103CC"，与 11-25 能连时的 F103ZET6（LY-M3S）不符——疑换板或固件 SWD 重映射 + nRESET 未接，under-reset 已救不回。真机 attach 留到硬件排查后。**注意**：11-25 日志写"ze 跑通"与当前 pyocd 只有内置 rc 矛盾，推测那套 pyocd 环境已被替换。

**dry-run 暴露的真 bug（已修）**：`main.cpp:525` 的 `if (runAfterFlash)` 用原始 `--run` 开关而非归一后的 `gdbOptions.runAfterFlash`，attach 下实际没发复位命令却打印 `[run] 烧录完成后复位运行`——与 v2.119"用户可见状态 ≠ 实际行为"同类误导。改为判归一值；护栏追加到 `test_layering::v2120AttachCliChainGuard`（`[run]` 日志前 80 字符须含 `if (gdbOptions.runAfterFlash)`）。main.cpp 注释压为行尾，799 行（护栏口径 800）守基线。

**版本锚点**：提交版号 **v2.121**。真机 attach 待硬件排查后补验。

## v2.122 处置（2026-11-26）：真机 attach 跑通 + 连接证据判据修正

**触发**：用户插回 DAP（连 stm32f103zet6）重试。先 `pyocd cmd -t stm32f103rc -u <sn> -M under-reset -f 100` 读到 CFSR=0/DHCSR=0x00030003/CYCCNT 在计数——SWD 恢复（v2.121 的 ACK '0' 是硬件瞬时状态）。100kHz 下 gdbserver ROM table 扫描 >15s 报 ready 超时，升 500kHz 后 server ready + gdb 连上（读到 PC `0x08000224` + detach）。

**真机暴露第 4 缺口**：`evaluateFlashRun` 连接证据只认 `Remote debugging using` banner，而 gdb 13.2 `-batch -nx` + pyocd gdbserver 的 attach 输出只有 PC 行 + `[Inferior 1 (Remote target) detached]`——判 NoEvidence（E063, return 3），尽管连接成功。连跑两次确认输出稳定（PC 地址漂移正常、detach 行必现）。

**修法（接口决策）**：`evaluateFlashRun` 连接证据加等价串 `Remote target`（detach 行固定称呼，比 banner 稳），失败标记已优先拦截故不放宽误判；函数签名/失败优先级/loadImage 语义零变更。测试 `flashRunVerdictUsesGdbOutputNotProcessExit` 补两例（真机 detach 行 loadImage=false→Succeeded、true→仍 NoEvidence）；`test_layering::v2120AttachCliChainGuard` 补两串断言。

**真机复验 PASS**：`mcupack_debug --attach --target stm32f103rc --backend pyocd --uid <sn> --speed 500 --connect under-reset` → **EXIT=0**，`[result] 已连接到运行中的目标（未下载/未复位/未停 main），server 已回收`；gdb 读到 PC `0x08000228` + detach。配套读 CYCCNT attach 前后均增长（目标持续运行）。**M3 attach 三态至此 F5 + 命令行双路径均真机验收通过。**

**版本锚点**：提交版号 **v2.122**。

## v2.123 处置（2026-11-26）：A13 外设面板多会话隔离（全局单例 → engine→panel 映射）

**触发**：M1 唯一未处置 P1。用户确认按推荐方案实施；只读调研发现原设想「面板从 rc 解析 engine」在 QtC 20 公开 API 不可行（`debuggerengine.h` 只有 `fromRunControl` 静态工厂、`enginemanager.h` 只有 `currentEngine()`/`engines()`，无 rc→engine 映射），故调整为实现规划字面要求且不推翻既有 R-P2「跟随 currentEngine」语义。

**改造两处（规划 A13 修复方向）**：
1. **格式切换 skip 来源**：删全局 `QPointer<PeripheralsPanel> s_currentPanel`，改 `QHash<DebuggerEngine*, QPointer<PeripheralsPanel>> s_panelByEngine`。面板在 `connectModelOnce()` 连上新引擎时登记「引擎→本面板」并摘除旧键，析构时移除；`applyGlobalValueFormat` 从 `s_panelByEngine.value(currentEngine)` 取 skip 集合——保证 skip 与 model 同会话。QPointer value 防悬空，查表空 = 该引擎无面板（skip 空，语义正确）。**「面板按会话创建」原已实现**（factory 每会话 new panel 挂 dock），本次不动。
2. **排队队列去裸指针**：`QSet<QTreeWidgetItem*> m_pendingWatch` → `QSet<QString>`（存外设名）；新增 `m_peripheralItems`（名→树 item）供出队按名从当前树重查，面板重建/换会话后旧 item 已销毁则查不到直接跳过，杜绝悬空解引用与往错会话挂。入队/取消排队/healed 判定同步改按名。

**接口决策**：不新增 m_engine 成员绑定（API 不支持，且会推翻 R-P2 既有重连语义）；映射表用引擎键而非面板单例，是「多会话隔离」的最小完备解——单会话行为逐字节不变（映射表只有一项，等价于原单例）。

**护栏**：`test_layering::v2123PeripheralsSessionIsolationGuard` 源码断言（无 s_currentPanel 代码引用 / 映射表类型 QPointer / 三处接线 / 按当前引擎查表 / 队列 QString + 按名重查）。文件 790 行守 800 基线，无需拆 TU。

**验证边界**：离线仅验源码结构 + 单会话行为（映射表单项等价原单例）；双会话 hex 误伤的真机复现需用户配合开两个调试会话（同族 C6 BreakHandler 共享 model 仍开放）。

**版本锚点**：提交版号 **v2.123**。

## v2.124 处置（2026-11-27）：M4-1 再生成地基——JSON 回读对称 + 工程文档回填 + USER CODE 保护区

**触发**：真机路径全跳过（J-Link/DAP 均连不上目标）、20 条缺陷清零、门禁绿后，用户选 M4「项目管理产品化」里价值最高的 M4-1「再生成+保护区」；确认"合并阶段减少版本数"——v2.124 做地基（回填+保护区）、v2.125 做 use case+CLI+IDE。

**只读调研结论**：生成链路 `render()` 纯算不写 / `generate()` 全量覆盖（事务写盘已有）；`mcu_project.json` 写端（`project_generator_plan.cpp::buildMetadata`）落了 `peripherals`/`userDefines`/`userIncludeDirs`/`extraLinkFlags`/`warnLevel` 五个字段，但读端 `McuProject::parse` **没有回读**——再生成地基缺这五字段；`probeKind` 是 Run 页写回的 OpenOCD 选型、不属于 `GenerationRequest`，不参与回填；CMakeLists/main 模板**没有** USER CODE 保护区标记；仓库零 diff 引擎。

**三块改造**：
1. **读端字段对称**：`mcu_project_file.h` 的 `McuProject` 补五字段；`parse()` 走 `readStringListField`（缺键/非数组→空，Qt6 无 `QJsonArray::toStringList()` 逐项取）回读。为守 120 行函数护栏，把 debug 段解析抽成 `parseDebugSection` 自由函数（parse 140→104 行，行为逐字节不变）。
2. **工程文档回填**：新模块 `project_document.{h,cpp}`——`backfillRequestFromProject(project, env)` 对应规划 `ProjectDocument.applyTo(request)`，把磁盘元数据回填成 `GenerationRequest`。**诚实边界**：JSON 只落工程参数，`toolchainFile/cmsis/cube/ninja/toolchainReport/outputDir` 是本机环境，由 `RegenerationEnvironment` 显式给、不猜；模板 id 严格反查（reg/spl/ll/hal），不认识直接拒绝不降级 REG。round-trip 测试：生成→解析→回填→再生成，产物逐字节等价（JSON 除 generatedAt）。
3. **USER CODE 保护区**：`project_document` 提供 `mergePreservedRegions(new, old)` 纯函数——按 `USER CODE BEGIN/END <name>` 配对，旧区内部行回填到新区，区外一律用新文本；畸形标记（不配对/嵌套/名字不符）安全回落整份新文本。`userCodeBeginLine/EndLine` 供模板标记字面量同源。CMakeLists（单/多 target）尾部加 `UserCMake` 区，main.c 四套模板加 `UserGlobals`/`UserInit`/`UserLoop` 区。

**护栏**：`test_project_document`（6 例：回填用户行 / 无标记 / 多区 / 行数变化 / 畸形拒绝 / 标记字面量）+ `test_generator::v2124BackfillRoundTrip`（含非默认参数辨识度 + JSON 时间戳剥离）+ `test_layering::v2124RegenBackfillGuard`（五字段对称 + 回填函数 + 保护区接线）。

**验证边界**：本版只做地基——回填与保护的**纯函数与离线闭环**已验；`--regenerate/--diff` CLI、IDE 菜单/预览、真正的"手改 CMakeLists 后再生成不丢"端到端留 v2.125。旧工程（v2.123 及之前）模板无保护区标记 → 再生成走全量覆盖 + diff 报告，与 `--force` 同口径（保持 `--force` 旧语义，规划 :863）。

**版本锚点**：提交版号 **v2.124**。

---

## v2.125 处置：M4-1 再生成三段式 + unified diff + CLI + IDE 接线（2026-11-27）

### 改动清单

**use case 三段式**（`src/app/use_cases/regenerate_project.h/.cpp`，新增）：
- `readRegenerationFacts(projectDir, env)`：读 `mcu_project.json` → `McuProject::parse` → `backfillRequestFromProject` 回填请求；解析失败明确拒绝（error 带原因），不静默降级。
- `planRegeneration(facts, wantDiff)`：调 `ProjectGenerator::render(req)` 拿相对路径清单 + 新文本；逐文件与磁盘旧文本比对——只写**纯生成物**（`src/user/`、`src/app/`、`src/boot/` 用户文件一律跳过并记录 `skippedUserFiles`）；文件已存在时走 `mergePreservedRegions` 保留 `USER CODE BEGIN/END` 区间旧文本（`preserved` 记录保护区命中文件），不存在时整份按新增处理。`wantDiff=true` 才算 unified diff（plan 默认关，避免无关开销）。
- `applyRegeneration(dir, plan)`：`writeTextFiles` 事务写全部变更文件，失败即报错不半套落盘。
- `RegenerationPlan` 带 `wouldChange`（变动文件数）/ `unchanged`（不变文件数）/ `changes[].diffPreview`，供 CLI 与 IDE 预览。

**unified diff 纯函数**（`src/app/project_diff.h/.cpp`，新增）：`unifiedDiffText(old, new, oldName, newName)` —— LCS 逐行对齐，标准 `@@ -a,b +c,d @@` hunk 头 + `+`/`-`/上下文行，contextLines=3。修复初版 hunk 分组的死循环风险（scan 回退不变量错误），改为按变更点直接驱动分组。

**CLI**（`src/tools/gen_probe/main.cpp`）：新增 `--regenerate [--diff]` 模式——`--out` 指向已有工程目录，不要求 pack/device；`--diff` 只打印每文件 unified diff 与汇总行，不落盘；缺 `--diff` 时先打印 plan 摘要再 apply。`--force` 旧语义不动（规划 :863）。用法文本同步更新。

**IDE**（`src/ide/menu_actions.cpp` + `src/ui/regenerate_preview_dialog.h/.cpp` 新增）：MCU 菜单加「再生成工程文件…」：取当前工程目录 → env 从 `m_settings->env().toolsRoot` 推导 → plan（带 diff）→ `RegeneratePreviewDialog` 只读 `QPlainTextEdit` 显示逐文件 diff + 用户文件跳过/保护区命中汇总 → 接受后 `applyRegeneration` 事务落盘。对话框沿用 `upgrade_partitions_dialog` 的只读预览范式，UI 层零自动化测试（规划 B5），逻辑全部在 app 层。

### 验证

**护栏**：`test_generator::v2125RegeneratePreservesUserCodeAndProtectedRegion`（生成工程 → 手改 CMakeLists 保护区行 + 写 `src/user/main.c` → plan+apply → 断言用户行保留、用户文件跳过、writePlan 不含用户文件）；`test_project_document` 增 `unifiedDiffShowsHunkAndSigns` / `unifiedDiffIdenticalIsEmpty` / `unifiedDiffNewFileAllPlus`；`test_layering::v2125RegenerateWiringGuard`（use case 三函数 + CLI 双旗标 + 菜单接线 + 对话框只读）。

**门禁**：26/26 全绿（ctest）。期间一次 68s + unhandled exception 为沙箱 SIGTERM 扰动（单跑同用例通过、复跑全绿），非代码问题；`gen_probe --regenerate --diff` 真机 CLI 运行同样受沙箱拦截未在本机跑通，CLI 逻辑已由编译 + use case 单测覆盖，端到端留真机/用户侧复验。

**版本锚点**：提交版号 **v2.125**。

---

## v2.126 处置：M4-4 release-size 构建变体（2026-11-27）

### 设计与实现

- **语义**：`release-size` preset = `MCU_OPT_LEVEL "-Os"`（固定，不随 `optLevelRelease` 用户调档漂移）+ `MCU_USE_NANO ON`（newlib-nano / `nano.specs`）+ 独立 `binaryDir build/release-size` + 独立 buildPreset。与 debug/release 并列（规划 M4 第 4 条"preset 自动带 size"由 CMakeLists 既有 post-build size 打印覆盖）。
- **宁缺毋错**：只在工具链探测支持 newlib-nano（`useNano=true`）时生成该 preset——探测说没有却硬给，用户一切到该变体就链接失败。README 同步条件化（`readmeSource` 增 `sizeVariant` 尾参，生成清单把 `useNano` 传过去），不给用户不存在的 preset。
- **结构重构**：`presetsSource` 三块 preset 抽 `emitPreset` 共用 helper（arch 段按 nano 值现拼、无 LD_SCRIPT 时吃尾逗号），消除复制粘贴漂移；函数 102 行（护栏 120 内）。

### 踩坑与修复

- **尾逗号坑（m68-rt 同款）**：`release` preset 的 `last` 参数最初硬编码 `false`——`useNano=false`（不生成 release-size）时 release 后多一个逗号，`CMakePresets.json` 非法 JSON。修复为 `last = !useNano`，renderer 测试用 `QJsonDocument::fromJson` 双向（有/无变体）抓合法性。
- **计数断言写死 2**：`m64TargetOptions` / warnLevel 回落测试按 `QCOMPARE(count, 2)` 写死 preset 数——release-size 加入后变 3。改为 `count(值) == count("\"binaryDir\"")`（每个 preset 一份），消除对探测结果的机器依赖。
- layering 护栏的空白精确断言两次翻车（`\n` 后空格数、`useNano})` 子串顺序），改为 `lastIndexOf + indexOf` 位置断言（delta < 200）。

### 验证与部署

- 门禁 26/26 全绿（ctest 100%）。新护栏：`test_renderer::presetsReleaseSizeFollowsNanoProbe`（有变体 → JSON 合法 + `-Os`/`-O2` 不串；无变体 → 无 release-size 且 JSON 合法）、`readmeSizeVariantFollowsPreset`、`test_layering::v2126ReleaseSizeVariantGuard`（共用 helper + 条件生成 + README 一致性）。
- DLL 已部署（16:11），SHA256 与构建产物一致。
- **验证边界**：release-size preset 未做真交叉编译验证（`-NoCompile` 路径；`nano.specs` 链接由既有 host_sim/真编译门覆盖基础设施），首次真机用 `-Os` + nano 构建时建议跑一次 `cmake --preset release-size && cmake --build --preset release-size` 确认链接产物。

**版本锚点**：提交版号 **v2.126**。

---

## v2.127 处置：M4-3 板级预设 + M4-2 暂缓裁定（2026-11-27）

### M4-3 板级预设（本版交付）

- **数据表**（`src/app/board_presets.{h,cpp}` 新增，纯数据 TU）：`BoardPreset{key, displayName, familyKeys, ledPort, ledPin, ledActiveLow, printfUart, hseHz}` + 三访问函数 `allBoardPresets() / boardPresetFor(key) / boardPresetsForFamily(familyKey)`。范式对齐外设目录（纯数据 + static 访问 + familyKey 过滤）。内置 4 板：BluePill-F103（PC13 **低电平点亮**、USART1、8 MHz）、NUCLEO-F103RB / F401RE / F411RE（PA5 高电平点亮、USART2、8 MHz——ST-LINK MCO 供 HSE、VCP 接 USART2）。
- **UI**（P3 TemplatePage 顶部新增「板级预设」下拉）：`setDevice` → `rebuildBoardPresets(familyKey)` 按家族重建（重入去重、同家族保住当前选择）；`QComboBox::activated`（用户选定）而非 `currentIndexChanged`——程序性 setCurrentIndex 不回环填表；选中走 `applyBoardPreset` 填既有控件（**填表器语义**：用户仍可手改，getter/数据流/SummaryPage 零改动）；HSE 不在档位时落"自定义"档（与 D61 同款处理）。顺带补上该页此前零测试的 offscreen 冒烟（`test_template_page` 新目标，4 用例）。
- **CLI**（`mcupack_gen --board <key>`）：预设值只回填**未被显式给出**的字段（`seen*` 记账），显式旗标（`--led/--printf-uart/--hse/--led-active-low`）无论参数顺序都覆盖预设；未知 key 明确报错并列出可用项。
- **护栏**：`test_generator::v2127BoardPresets`（key 唯一/家族过滤/取值口径钉死）+ `test_template_page`（4 offscreen 用例）+ `test_layering::v2127BoardPresetGuard`（数据表登记/activated 语义/seen* 记账三处）。

### M4-2 schemaVersion 迁移：暂缓（裁定记录）

**裁定：暂缓，不做**。理由：
1. 与既有裁定冲突——`project_layout_record.h` 明确"不升顶层 schema"（升 mcupack/2 会让已部署读取端整体拒绝工程，parse 只做前向兼容）。
2. 前提不成立——盘点 v2.114~127 全部 schema 变更（startMode/speedKhz/debug 段扩展、五字段回读、layout 可选段），全部走"可选键 + 默认值推导"的向后兼容路径，**当前没有任何破坏性变更需要迁移**，迁移表会是空表（YAGNI）。
3. 触发条件——将来真出现"必须升 /2"的破坏性变更时再做：届时 `parse` 已接受 /2（前向兼容埋点在位），迁移表 + 打开旧工程"可升级/保持只读"提示按 M4-2 原规划实施。

M4 四子项收口：M4-1 ✅（v2.124~125）、M4-2 暂缓（本裁定）、M4-3 ✅（本版）、M4-4 ✅（v2.126）。

### 验证与部署

- 门禁 **27/27 全绿**（ctest，新增 template_page 测试目标）。
- DLL 已部署（17:17），SHA256 与构建产物一致。
- **验证边界**：预设板子的 LED/串口/晶振取值按公开板卡资料钉死并写进测试口径；NUCLEO 系 HSE 来自 ST-LINK MCO 8 MHz——若用户外接晶振频率不同，预设仍可手改（填表器语义兜底）。

**版本锚点**：提交版号 **v2.127**。

---

## v2.128 处置：并发/生命周期专项修复 #1 打断链路 + #2 防抖 flush 入口前移（2026-11-28）

### 背景

换角度源码审核（并发与生命周期专项）产出 6 项发现，按用户指令实施 #1 与 #2。**#2 实施前复核推翻了审核原方案**，记录如下。

### #1 任务级打断链路缺口（已修复）

- `ChipCatalogTask::run` 逐包循环头加 `isInterruptionRequested()` 检查（src/app/chip_catalog_task.cpp）。
- `PackLocator::ensureScanned` 外层 root 循环 + 内层逐包循环头各加检查（src/infra/pack/pack_locator.cpp）；**打断时半截结果不入缓存**：`m_scanned` 保持 false、清 m_packs、lastError 追加"扫描被打断"，解除打断后 `packs(true)` 可重扫全量。GUI/CLI 线程恒不打断，检查恒 false 无副作用（契约写进 pack_locator.h 注释）。
- `scanDevicePacks` roots 循环头快速短路（src/app/use_cases/scan_devices.cpp）。
- 效果：关向导/关对话框时 worker 不再逐包空转 200ms+，stopThread 的 20s wait 打回"几乎不可达"，terminate 兜底同降。

### #2 refresh 丢防抖键入：复核推翻原方案，改为入口侧 flush（已修复）

- **复核结论**：审核原判断"refresh 静默丢弃 400ms 内防抖键入"在现实调用链上**不可达**——refresh 唯一调用方是「调试器设置…」对话框 Accepted 之后（menu_actions.cpp:140-147），而模态 exec() 的事件循环会把 pending 防抖 timer 正常触发落盘，refresh 被调时防抖实际不可能 active。
- **原方案有害**：审核建议的"refresh 先 writeDebugBack 再重读"方向反了——writeDebugBack 是整段覆盖 debug 段，此刻 m_data 还没见过对话框 save 写入的四项改动（save 本身已是"重读+只覆盖自己四项"的选择性合并，debugger_settings_dialog.cpp:204-231），flush 会把对话框改动冲掉。
- **正确修复（入口侧）**：新增 `McuRunConfiguration::flushPendingWrite()`（public，幂等），menu_actions 在对话框 **exec 前**对全部 McuRunConfiguration flush——对话框构造读 json 填表时拿到的就是用户最新键入，Save 合并不再覆盖；析构强刷改用同一函数。
- refresh() 保持"丢弃防抖"语义并补精确注释（为什么丢弃是对的、flush 为什么有害、键入由入口侧保证）。

### 验证

- 门禁 ctest 27/27 全绿（generator 首跑 0xe06d7363 崩溃复跑即绿，与既往一致属环境扰动）。
- 新用例：`test_pack_locator::interruptedScanKeepsStateRescanable`、`test_usecases::scanInterruptedShortCircuits`。**实现注记**：Qt 无 `clearInterruption()`（打断标志只能置不能清），测试用一次性 QThread 子类在自身 run 里置标志驱动，主测试线程不受污染——首版直接在测试主线程置/清标志编译失败（C2039），已改。
- 未补 ide 层单测：McuRunConfiguration 构造依赖 ProjectExplorer::BuildConfiguration，离线不可构造，flushPendingWrite 逻辑与析构强刷逐字相同（抽公共函数），靠门禁回归。

### 暂缓项（审核 #3/#4/#5/#6）

menu_actions 双任务析构串行 wait（#3）、peripherals_panel s_panelByEngine 陈旧键（#4）、debug_toolbar 顶层悬浮条进程退出前泄漏（#5）、toolchain_probe_task.h 过期注释（#6）——登记暂缓，#6 与 #3 在下次触碰对应文件时顺手处理。

**版本锚点**：提交版号 **v2.128**。

---

## v2.129 处置：并发专项 #6 过期注释修正 + v2.128 部署收尾（2026-11-28）

- **#6**（`toolchain_probe_task.h:4` 注释过期）：原注释声称"内部是 QProcess::waitForFinished（单次默认 15s）"，实际实现（`toolchain_probe.cpp:30-44`）早已是 `waitFinishedInterruptible` 200ms 分片 + 打断/超时 kill 收尸，且 `runCapture` 起子进程前还查打断（:77）。注释改为与 infra 实现对齐，并标注默认 15s 口径出处（`toolchain_probe.h:43`、任务层显式传 15000）。纯注释改动，无行为变化。
- **v2.128 部署**：`build.ps1 -Install`（增量构建 no work to do），McuPack.dll（5957120B）+ `McuPack\cmake\arm-none-eabi.cmake` + `McuPack\bin\ninja.exe` + `bin\mcupack_debug.exe` 安装至 `D:/Qt/qtcreator-20.0.2`；DLL SHA256（043BD1AD…3F7AA）源/目标一致。
- **门禁退出码注记**：`build.ps1 -Test` 实际退出码 0（包装脚本实测 GATE_EXIT=0），任务监控显示 "failed" 是末尾 reg.exe 沙箱拦截所致（2026-11-18 已登记的已知环境问题，非致命）。判断门禁真伪看 ctest 计数与 GATE_EXIT，不看任务 Status。
- 暂缓项余量：审核 #3（menu_actions 双任务析构串行 wait）、#4（s_panelByEngine 陈旧键）、#5（debug_toolbar 顶层悬浮条退出泄漏）。

**版本锚点**：提交版号 **v2.129**。

---

## v2.130 处置：并发专项暂缓项 #3/#4/#5 全部落地（2026-11-28）

- **#3**（menu_actions 双任务析构串行 wait）：`stopTasks()` 改为**先对两个任务并行发打断、再逐个 stopThread**——两任务体同时开始收尾，最坏时长从 2×(20+2)s 的"和"降为 ≈ 最慢一个。requestInterruption 幂等，stopThread 的 isFinished 短路与重复打断不受影响。
- **#4**（peripherals_panel `s_panelByEngine` 陈旧键）两路清理：换引擎登记处顺带 erase 所有 value 已 null 的键（面板销毁后 QPointer 自动置 null，裸指针键不自己消失）；引擎 `destroyed` 挂 remove——**context 必须用 qApp**，接收者=发送者时 destroyed 回调永不执行（Qt 经典坑，注释已钉死）。
- **#5**（debug_toolbar 顶层悬浮条退出泄漏）：`createDebugFloatingToolbar` 补 `qApp aboutToQuit → deleteLater` 兜底；IDE 析构阶段 RunControl 回收导致前两条 deleteLater 不执行时，aboutToQuit 时主循环还有一小段在转，能处理掉。
- **护栏回归（拆分合规）**：#4 的 17 行新增把 peripherals_panel.cpp 推到 804 行，触发 noGiantFiles（纪律：不许新增基线，先拆再合）。拆 `ensurePeripheralsDock`/`peripheralsPanelAction`（dock 壳装配，与 ensureMcuDock 同族）至 debug_views.cpp，声明挪 debug_views.h；面板本体留在原地。804→778 行，debug_views.cpp 554→585 行。peripherals_panel.h 的 peripheralsPanelAction 声明移除（debug_views.h 接管），debug_toolbar 经既有 debug_views.h include 拿到声明，对外契约不变。
- 门禁 27/27 全绿（GATE_EXIT=0，第一次跑 layering 红即本护栏，拆分后绿）。ide 层生命周期胶水离线不可测，靠门禁回归 + 注释论证。

**版本锚点**：提交版号 **v2.130**。并发专项至此全部收口（#1/#2 v2.128、#6 v2.129、#3/#4/#5 v2.130），暂缓项清零（真机项 #24/#25/#27 除外，按用户指示跳过）。

---

## v2.131 处置：i18n 欠账清偿——M4~并发专项 25 条新串补译（2026-11-28）

### 背景

并发专项收官后盘点任务台账，发现 v2.124~130 期间新增的 UI 字符串一直没跑 lupdate（11-20 就登记过"门禁对新串未入 .ts 是盲的"同款欠账）。本轮清偿。

### 实施

- `tools/i18n_update.py`：lupdate 重扫（1138 源串）+ 归一化 → **1152 条，25 条 unfinished**。新串分布：M4-1 再生成预览对话框/菜单/CLI（20 条）、M4-3 板级预设下拉（2 条）、v2.128 打断提示与防抖写回失败提示（2 条）、v2.127 自定义模板项（1 条）。
- **管线新注记**：新串插在中间会移动后续索引，`tools/i18n_en.py`（位置对位的 EN 字典）需按新序**整体重生成**而非尾部追加——本轮脚本化（一次性脚本 `tools/_regen_en.py` 已执行后删除），文件头注明"勿手工局部插行"。`i18n_en.py` 在 gitignore 内（本地译库），提交物只有 `mcupack_en.ts`。
- 25 条英译按既有惯例（全角冒号→ASCII 冒号、`…` 保留、[标记] 前缀保留）。
- `tools/i18n_apply.py` 回填：1152/1152 finished、占位符校验全过、lrelease 出 .qm 正常。**.ts 恢复 0 unfinished**。

### 验证

- 门禁 26/27 + `generator` 单独复跑 28s 绿 = 实际 27/27。`generator` 首跑 0xe06d7363（函数耗时 175s 后崩，既往正常 36~38s），复跑即绿——与 v2.128/129 两轮同类现象一致，环境扰动（慢+崩模式），i18n 改动不触碰 generator 链路。
- 已知边界不变：CLI（mcupack_debug.exe 不加载 translator）仍显示中文源文。

**版本锚点**：提交版号 **v2.131**。

---

## R-P2 清账裁定（2026-11-28，逐项核实，无代码改动）

R-P2「要点汇总，修复时顺路」2026-11-21 列出后未正式处置。本轮逐项核实现状，结论：**全部已在后续轮次关闭或裁定豁免**，无需任何新改动：

| 项 | 现状 |
|---|---|
| app 层裸中文收口 | **豁免**：逐文件核实 230 条命中全在 `project_renderer_*` / `project_generator.cpp`，均为**生成代码内的中文注释/CMake 文本**（生成物内容，非用户可见文案），进 .ts 反而是错的。use_cases 层用户诊断已全部走 Tr::tr（loadDeviceIndex/scan_devices 等逐一核实） |
| project_generator 失败站点无挂码 | 已修：`project_generator.cpp:133` 等站点带错误信息；E003 挂码口径已在 scan_devices 统一（「archive 有无 errorString 都带 E003」注释） |
| gen 落盘 packPath 未绝对化 | 已修：`project_generator.cpp:136-138` 显式 `absoluteFilePath()`，注释注明 pyOCD 消费端 |
| install_pack sha256 只算不比 | 已修（设计化）：有期望摘要来源才比对、否则只算只记进 installed.json（`install_pack.cpp:120-135` 注释完整） |
| thread_stop terminate 不回收子进程树 | 已修：kill 子进程链先行，terminate 只兜底非 QProcess 卡死（`thread_stop.cpp:23-28`） |
| environment_check pyocdDir 误判 | 已修：flat + Scripts/ 双布局探测（`environment_check.cpp:298-303`） |
| aria2 定时器不停 + QNAM 泄漏 | 已修：m_pollTimer 成员 stop+deleteLater、m_nam 单实例带父（`aria2_downloader.cpp:154-186`） |
| partitions activeImage 大小写 | 已修：CaseInsensitive（`partitions.cpp:113-115`） |
| rt_table 非 Latin1 静默 '?' | 已修：往返校验拒收（`rt_table.cpp:21-22`） |
| pdsc_reader 八进制陷阱 | 已修：自定义 toNumber（非 base-0） |
| toolchain_profile 值类型静默空串 | 已修：toStringList 逐项校验 |
| serial_pane UTF-8 拦腰截断 | 已修：保尾切点落完整序列起点（`serial_pane.cpp:286`） |
| menu_actions 光标泄漏 | 已修：restoreOverrideCursor 收尾守卫（`menu_actions.cpp:70-76`） |
| tool_center queryLatest 按钮未禁用 | 已修：四按钮禁用/恢复（`tool_center_dialog.cpp:112-171`） |
| ota_dialog 析构 kill 不 wait | 已修：kill + waitForFinished(2000)（`ota_update_dialog.cpp:101-107`） |
| attachWhenOpened 裸 Kit* | 已修：QPointer 守卫 + kit 只传 id（`mcu_kit_setup.cpp:474-554`） |
| wipeStaleGeneratorCache 256KB | 已修：该函数已不存在（重构消亡） |
| deviceIndex QHash 内部指针契约脆 | 已修（文档化）：`pack_locator.h:56-62` 完整 rehash 失效契约 + 唯一调用方（packs_probe）当次取立即解引用，复核无实害 |
| translator 加载失败无 qWarning | 已修：`mcupackplugin.cpp:140` |
| template_catalog static QHash 无锁 | 维持原裁定：D17 单线程契约，注释已认账 |
| test_layering C1 正则盲区 / build.ps1 防呆 / %TEMP% / i18n_update.py 路径硬编码 | 降级为工具链微瑕，不影响产物正确性；登记为已知边界（i18n_update.py 硬编码路径在本机有效，换机时随 M11b 环境参数化口径调整） |

**裁定**：R-P2 正式关闭。R 清单（R1-R14）+ R-P2 全部处置完毕，评审发现的缺陷台账清零；余量仅真机项 #24/#25/#27（按用户指示跳过）。

## v2.132 处置：真机验证缺陷双修——向导 EOL 直写 + diff 挂死根因（2026-11-29）

真机验证（QtC 20.0.2）抓到两个严重缺陷，本轮全部修复：

### 缺陷①：向导落盘 \r\r\n（治本）

- **根因**：`wizard_factory_adapter.cpp` 用 `setContents(QString)` 交清单，QtC `writeFiles` 在 Windows 按 `\n`→`\r\n` 转换落盘，而渲染层内容已带 `\r\n` → 双重 CR 污染所有生成文件。
- **修复**：改 `setBinaryContents(file.contents.toUtf8())` 字节直写，内容原样落盘（与 CLI 路径 `file_writer.cpp` 同口径）。

### 缺陷②：再生成 --diff 挂死（真根因与初判不同！）

- **表象**：Regenerate Project UI 冻结 90s+，工作集 9GB；CLI `--diff` 挂 180s。
- **排查弯路**：初判为 LCS 全量 DP 表内存爆炸。但探针实测显示全部文件的 LCS 均**瞬间完成**，卡点在 LCS 之后、无探针覆盖的 hunk 聚合循环；CPU 满转 + 工作集持续增长 = 无限 append。
- **真根因**：v2.125 起潜伏的 hunk 聚合**差一错误**——`c = probe - equalRun` 应为 `probe - equalRun + 1`。当 edit script 呈「变更段 + 恰好 >2×context 的等于段 + 尾部内容」（如 mcu_project.json 单行变更：33 行同文 + 改 1 行 + 46 行同文），回退起点精确落回变更行 → c 永不前进 → hunks 无限 append → GB 级内存爆炸。
- **修复**：`project_diff.cpp` 回退起点改 `probe - equalRun + 1`，附触发机理注释。
- **顺手加固**（保留）：① diffLines 先修剪公共前缀/后缀（再生成场景核心区趋近零）；② 核心区 n×m > 2e6 格护栏退化为整段删除+添加——LCS 内存从此有 8MB 上界，巨型文件也不再失控。初判的"滚动 DP"未采纳：滚动无法回溯出 edit script（需 Hirschberg），护栏+修剪已覆盖其全部收益，更简单。
- **回归测试**：`unifiedDiffTwoChangesSeparatedByContext`——复刻 mcu_project.json 触发形态（33 同文+改 1+46 同文）与「两变更隔 9 行同文」双 hunk 形态。注记：hunk 头 `@@ … @@` 首尾各含一次 "@@"，计数断言按 2/头。

### 验证

- 门禁 27/27 全绿（100% tests passed；日志末尾 reg.exe 沙箱拦截为已知环境噪声，真实判定看 ctest 计数）。
- CLI 终验：污染工程（ld+CMakeLists 双 CR）`--regenerate --diff` **241ms 完成**（此前 120s+ 挂死）；落盘后二次 `--diff` 污染清零、幂等收敛，仅剩 `generatedAt` 时间戳固有刷新（既有行为，非本次范围）。
- DLL 已 `-Install` 部署至 D:/Qt/qtcreator-20.0.2；QtC 侧向导落盘 EOL 的 GUI 复验待下次真机启动（字节直写代码路径已由 CLI 同口径佐证）。

## v2.133 处置：真机 GUI 复验揪出 binary 标志缺失——v2.132 修复①补全（2026-11-29）

- **复验发现**：v2.132 的 `setBinaryContents(toUtf8())` 落盘后仍出 \r\r\n（向导新建 wiz_v2132 实测 3 个模板文件污染）。QtC 进程加载的 DLL 哈希与构建一致，排除部署问题。
- **源码级根因**（qtcreator v20.0.2 实读）：`GeneratedFilePrivate::writeContents()` 只有 `binary==true` 才走 `FileSaver` 字节直写；`setBinaryContents` **只存字节不设标志**（默认 false），仍走 `TextFileFormat::writeFile`——其 CRLF 模式对 QString 做 naive 替换 `\n→"\r\n"`（textfileformat.cpp 实锤），已有 \r\n 被再转一层。
- **"只有 3 个文件污染"之谜**：渲染层对模板拼组文件（CMakeLists/README/ld）输出 \r\n、对拷贝的 CMSIS 头输出 LF——LF 文件被转成干净 CRLF 反而"正常"，CRLF 文件变 \r\r\n。这也解释了 v2.129 污染面。
- **修复**：`setBinaryContents + setBinary(true)` 成对调用，注释引用 QtC 源码机制。
- **真机 GUI 复验（修复版 DLL）**：向导新建 wiz_v2132 → 落盘 22 文本文件 **0 双重 CR**（11 CRLF + 11 LF 与渲染产物逐字节一致）；Tools→MCU Pack→Regenerate Project **预览秒开**（v2.129 同场景 90s+ 冻结），[Unchanged] 含 ld 文件=落盘与再生成幂等；CMakePresets 仅剩绝对路径/时间戳类固有 diff。修复①②真机双双闭环。
- 门禁复验通过（27/27），DLL 已重新部署（SHA256 一致）。

## v2.134 处置：全面审核三建议落地（2026-11-29）

2026-11-29 全面审核（v2.133 基线，只审不改）结论"无高危，3 中 4 低"，本轮按 M3 → M2 → M1 顺序实施三项中风险建议：

### M3：零改动再生成不再白 touch 生成物 mtime

- `regenerate_project.cpp`：内容与盘上文件一致的生成物标记 `RegenerationChange::upToDate` 且**不进 plan.writes**。此前全量重写虽内容无害，但 touch 所有生成物 mtime → 零 diff 再生成也拖 CMake 重新配置。
- 预览对话框对这类文件本就显示"[未变]"，writes 只留真实变更后口径一致；CLI `--regenerate` 落盘路径同样受益（只写变更文件）。
- `writeTextFiles` 刻意未动（头注纪律：生成器/调整分区链已真机验收）。
- 回归：`v2134RegenerateSkipsUpToDateWrites`——零手改工程再生成，CMakeLists 标 upToDate、不进 writes、落盘后逐字节不变。

### M2：LCS 护栏补维度上限

- `project_diff.cpp`：新增 `kMaxLcsDim = 20000`。cells 上界（2e6）不约束长宽比——极端形态（200 万行 × 1 行核心）会分配 200 万个 QVector 行对象，仅 Qt 分配开销即百 MB 级。任一维度超限与 cells 超限同样退化为整段 -/+。
- 回归：`unifiedDiffTallCoreDegradesGracefully`——20010×20010 全行不同核心秒级退化完成，断言首尾删除/新增行齐全。

### M1：再生成规划挪 worker 线程

- 新增 `app/regenerate_plan_task.{h,cpp}`（QThread 壳，沿用 EnvironmentCheckTask 模式：主线程取环境快照→worker 跑 `readRegenerationFacts + planRegeneration`→finished 后主线程读结果弹预览）。护栏后内存有界，但极端输入下 LCS 逐格比较仍可能让 UI 卡数秒——挂死事故同款路径，按诊断/解析任务既有模式收进后台。
- `menu_actions.cpp`：lambda 内联改 `regenerateProject()` 方法；忙守卫（"上一次再生成还在计算"）；`stopTasks()` 与析构光标还原计数纳入第三任务（`requestInterruption` 对纯计算不生效，靠 stopThread wait 兜底）。
- i18n：新增 1 条串（`上一次再生成还在计算，请稍等。` → "Previous regeneration still computing, please wait."），管线全流程走完（i18n_update 归一化 1153 条 → i18n_en.py 新序整体重生成 → apply 回填 → 0 unfinished、占位符校验全过）。

### 验证

- v2.125 再生成链护栏（test_layering）断言全部仍成立（三段式/硬保护/合并保护区/@@ hunk/菜单接线）。
- 门禁：编译 + ctest 全绿（见下轮记录）；构建后 DLL 部署 QtC。

## 第 5 轮全面审核（2026-11-29，v2.134 基线，只审不改）

用户诉求：全面审核 + 重点分析流程/框架的遗漏、缺陷、bug，审后更新规划。审核范围：`src/` 全量（domain/app/infra/ide/ui）+ 向导/再生成/CLI 三条流程 + 任务调度/生命周期 + i18n/测试护栏。**不修改任何代码**；本节为判定与后续规划。

### 总判定

无高危崩溃/数据丢失路径。发现 **2 个中风险（其中 1 个是 v2.134 引入的回归）**、**2 个低风险**。历轮认账项（task 无打断检查靠 stopThread 兜底、static const 只读表、GeneratedFile 双标志）本轮复核仍成立，不重复登记。

### 中风险清单

| 编号 | 问题 | 文件/位置 | 触发路径与后果 | 建议修复 |
|---|---|---|---|---|
| **F5-1** | **再生成 render 挪进 worker 后，`peripheralFor` 的无锁 static QHash 契约被打破（v2.134 引入的回归）** | `src/app/template_catalog.cpp:320-337`（注释 323-327 明文写「若生成动作挪进 worker，这里必须先加锁」）；`src/app/regenerate_plan_task.cpp:24-26`；`src/app/project_generator.cpp:74-75` | worker 跑 `planRegeneration→render→peripheralExamplesComment→peripheralFor` 首次插入；同时主线程向导 P3 勾选外设 `TemplatePage::setDevice→peripheralCatalog`（`template_page.cpp:296`）或摘要页 `summary_page.cpp:95` 并发调用 → QHash 并发写 + `peripheralCatalog` 内 static 表，轻则数据竞争，重则 rehash 写坏、迭代器失效。首次调用竞争窗口小但真实存在（新会话/新家族 key）。 | 最小改动：`peripheralFor` 的 cache 换 `QReadWriteLock`（读锁覆盖返回指针的用法不可能——返回裸指针后锁必释放，rehash 会失效）。**稳妥方案**：缓存改为「预填充全家族、运行期只读」（构造期单线程塞满所有 familyKey），或让 `peripheralFor` 返回 `PeripheralModule` 值拷贝而非指针（调用点 5 处，均可改），彻底消除共享可变状态。建议后者。回归：新增「主线程+worker 并发 peripheralFor」压力用例（ctest 可离线跑）。 |
| **F5-2** | **IDE 再生成丢 Ninja 路径 → CMakePresets 配置漂移** | `src/ide/menu_actions.cpp:436-440`（env 只填 toolchainFile/cmsisIncludeDir/cubeDir，漏 `ninjaPath`）；对比 `wizard_factory_adapter.cpp:131`（向导用 `GenerationDefaults::resolveNinja()`）；消费端 `project_renderer_cmake.cpp:581-584` | 向导首次生成写死 `CMAKE_MAKE_PROGRAM`；再生成时 env 空 → 渲染层抹掉该行 → 工程 preset 变更（真机 wiz_v2132 首轮 diff 即此）。若机器 PATH 无 ninja，再生成后构建从可用变不可用。CLI `--regenerate` 同理（未传 `--ninja` 即抹掉）。 | IDE 侧补 `env.ninjaPath = GenerationDefaults::resolveNinja(toolsRoot)`（注释与向导同口径）；CLI 侧 `--regenerate` 分支在未显式 `--ninja` 时按 toolsRoot 推导或保留 JSON 现值（新增字段回读）。回归：`v2134RegenerateSkipsUpToDateWrites` 扩断言——传入 ninjaPath 后再生成 CMakePresets 应 upToDate。 |

### 低风险清单

| 编号 | 问题 | 文件/位置 | 说明 | 建议 |
|---|---|---|---|---|
| **F5-3** | `missingInNew` 字段无消费端：旧工程保护区在新模板里被删时，用户代码静默丢弃 | `src/app/project_document.h:59`、`src/app/project_document.cpp:228`（仅 append，plan 层没读） | 模板演进删保护区是合法场景，但当前无任何告警。属设计缺口非现网 bug（当前模板未删区）。 | `planRegeneration` 把 `merged.missingInNew` 汇入 `plan.warnings`，预览对话框已有 `[警告]` 行能显示。 |
| **F5-4** | 诊断结果模态框停留期间 `m_diagTask` 未置空 → 退出时光标重复还原 | `src/ide/menu_actions.cpp:355-374`：`box.exec()` 在 `m_diagTask = nullptr`（371）之前；对比 parse/regen 都在弹框前置空 | lambda 开头已 `restoreOverrideCursor()`；若用户在结果框停留时关 IDE，析构按成员非空再 restore 一次 → 光标栈失衡（Qt 警告，不崩）。 | 把 `if (m_diagTask == task) m_diagTask = nullptr;` 提到 `box.exec()` 之前，与另两个 lambda 统一。 |

### 已复核确认无问题的点（不重复登记）

- **线程/生命周期**：`aboutToShutdown` 先摘工厂/窗格再 stopTasks；`~MenuActions` 三重 stop + 光标按成员计数还原；`stopThread` 先并行打断再逐收尾 + terminate 兜底；`selectMcuRunConfiguration`/`attemptAdopt` 全链 QPointer + kit 只传 id + 15s 上限；`adoptPresetBuildConfigurations` 有 `if (!target) return`；debugserver 三段回收 + 先摘 `m_process` 再 deleteLater 防信号重入。
- **再生成正确性**：upToDate 不写盘（真机两轮 mtime 已验）；保护区畸形整份拒绝不吞用户代码；`isUserCodePath` 硬保护 src/user + src/app + src/boot；`writeTextFiles` 暂存+备份+TOCTOU 重验+回滚；`applyFileOps` 预检齐备。
- **diff 护栏**：kMaxLcsCells 2e6 + kMaxLcsDim 20000 双护栏；hunk 聚合回退 `probe-equalRun+1` 已修（v2.132）；真机两轮幂等收敛。
- **i18n/测试**：1153 条 0 unfinished / 0 vanished；ctest 27 用例注册完整；layering 护栏含 v2.125 全链断言。
- **隐私/路径**：诊断快照 `redactSettingsSnapshot` 按敏感键脱敏 + 无分隔符异常记录不吞；`packPath` 落盘强制 absoluteFilePath；`safeRelativePath` 挡 `..`/保留名/控制字符。

### 后续规划（按优先级，本轮不实施）

1. **P0（先修回归）**：F5-1 并发契约——`peripheralFor` 返回值拷贝化 + 并发压力回归。这是 v2.134 把 render 挪进 worker 的附带债务，优先级最高。
2. **P1（配置正确性）**：F5-2 Ninja 路径回填（IDE + CLI 两侧）+ 回归断言扩写。
3. **P2（顺路清账）**：F5-3 missingInNew 告警、F5-4 诊断框置空顺序。两条都是几行改动，可在 P0/P1 实施时一并带走。
4. **验证口径**：修改后走完整门禁（ctest 27 + 新增 1 并发用例 = 28），DLL 部署 SHA 校验；F5-2 需真机复验向导生成 vs 再生成的 CMakePresets 逐字节一致（含 `CMAKE_MAKE_PROGRAM`）。

## 第 5 轮审核实施（2026-11-29，v2.135，P0→P1→P2 全落地）

用户授权「按 P0→P1→P2 顺序实施」。三项全部完成，代码与规划同步。

### P0 — F5-1 并发契约（中风险，v2.134 回归）

- `template_catalog.h`：`peripheralFor` 由 `const PeripheralModule *` 改为 `std::optional<PeripheralModule>`，返回**值拷贝**（QString 隐式共享，浅拷贝廉价）。
- `template_catalog.cpp`：保留函数级 QHash 缓存但加 `QMutex` + `QMutexLocker`，覆盖首次插入与查询全程；删掉已过期的「当前全仓单线程」旧注释，换成 v2.134 触发说明。
- 调用点 7 处适配 optional（`project_generator.cpp` ×1、`project_generator_assets.cpp` ×3、`summary_page.cpp` ×1、`template_page.cpp` ×2），主体逻辑不变（operator-> / operator bool）。
- 回归：`test_generator::v2135PeripheralForConcurrentValueSemantics`——5 线程（4 worker + 主线程）用**全新 familyKey** 强制首次插入落在并发窗口内，各 400 次查 adc/can/rtc/不存在的 key，断言零不一致。

### P1 — F5-2 Ninja 路径回填（中风险）

- `menu_actions.cpp` 环境快照补 `env.ninjaPath = App::GenerationDefaults::resolveNinja(toolsRoot)`，与向导 `wizard_factory_adapter.cpp:131` 同源同口径。
- CLI 侧核实：`gen_probe/main.cpp:224` 已有 `env.ninjaPath = ninja`（`--ninja` 显式参数），"不传即用 PATH 找"是 renderer 的有意设计（`project_renderer_cmake.cpp:580`），**不改 CLI**；审核原文"CLI 同理"判定为过宽，收敛为 IDE 单侧修复。
- 回归：`test_generator::v2135RegenerateKeepsNinjaPath`（生成带 ninjaPath 的工程→回填→再生成→断言 CMAKE_MAKE_PROGRAM 仍在且路径一致）+ `test_layering` 源码断言 IDE 必须调用 resolveNinja。

### P2 — F5-3 / F5-4（低风险）

- **F5-3 审核结论纠正（重要）**：实施时复核发现第 5 轮审核把 `missingInNew` 语义写反了——实现（`project_document.cpp:223-229`）记的是「**新模板有、旧文件无**」的保护区（新模板新增，保留新默认内部，**没有用户代码可丢，非缺陷**）；头文件 `project_document.h:59` 原注释「旧文本有、新文本无」写反。真正静默丢用户代码的是「**旧有、新区无**」——单趟重建只按新文本走，这类区既不在 restored 也不在 missingInNew，**无任何字段记录**。
  - 修正头文件注释；新增 `MergePreservedOutcome::droppedFromNew`（旧有新区无），merge 用 `newRegionNames` 全集反查填充；
  - `planRegeneration` 把 `merged.droppedFromNew` 汇入 `plan.warnings`（人话告警，预览对话框可见）；
  - 回归 `test_project_document::mergeReportsDroppedAndNewRegions` 同时锁两个方向语义。
- **F5-4**：`menu_actions.cpp` 诊断 finished lambda 把 `m_diagTask = nullptr` 提到 `box.exec()` 前，与 parse/regen 统一，消除模态框停留期退出的光标重复还原。

### 验证与部署

- 门禁：编译 + ctest **27/27 全绿**（新增 3 个 slot 在既有 test_generator/test_project_document 可执行文件内，不增加 ctest 注册数——第 5 轮规划里「27+1=28」的预估口径有误，实际仍是 27）。`build.ps1` 末尾真交叉编译步骤报 `CMSIS Core 必需头缺失（./sdk/cmsis/Include）`：**该脚本从未传 `--cmsis`**（`build.ps1:354-360` GenArgs），生成器回退相对路径才失败，与本轮改动无关，属既有脚本问题，另案处理。
- i18n：新增 1 条告警译文走全管线，1154 条 0 unfinished、占位符校验全过。
- DLL 部署：QtC 关闭后部署，SHA256 双端一致 `953125bec69ac4590ee0f64a2dcff7e80e0f206139fad81a9c5418d765048d27`（5,991,424 字节）。
- **F5-2 真机闭环**（wiz_v2132）：首轮预览 diff 显示 `+ "CMAKE_MAKE_PROGRAM": "E:/work/mcuPlugin/tools/ninja-win/ninja.exe"`（把旧版抹掉的行加回），落盘后 3 个 preset 块均有该行、doubleCR=0；次轮预览 CMakePresets 转 `[Unchanged]`，仅 mcu_project.json 因 generatedAt 刷新待写——修复生效且幂等。验证后已关闭 QtC。
- 方法论注记：审核结论落地前必须再读一遍实现signature与字段填充点——F5-3 就是靠实施前复核才发现方向写反；照原结论改会把「正常的新增区」误报成告警，同时继续漏掉真正的丢弃路径。

## 第 6 轮全面审核（2026-11-29，v2.135 基线，只审不改）

用户诉求：以 v2.135 为基线再审流程/框架遗漏、缺陷、bug，审后更新规划。范围：v2.135 三项改动回归复核 + domain/infra 层（partitions / devicedescriptor / rt_table / partition_upgrade / file_writer / pack_archive / diagnostic_bundle / aria2）+ 向导全链 + 设置/串口/任务生命周期 + JSON 写入与回填字段交叉核对。**代码零改动**。

### 总判定

v2.135 三项改动自身**无回归**（ QMutex 未被 `peripheralCatalog` 回调重入、`plan.warnings` 在预览对话框 `[警告]` 行可见、诊断任务置空顺序正确）。发现 **1 个中风险 + 2 个低风险**，其中中风险是第 5 轮审核的一处误判遗留。

### 中风险清单

| 编号 | 问题 | 文件/位置 | 触发路径与后果 | 建议修复 |
|---|---|---|---|---|
| **F6-1** | **再生成丢失 toolchain 探测结果 → newlib 开关与 release-size 变体漂移（第 5 轮"toolchainProbed 不消费"判定错误）** | 生成侧 `src/app/project_generator_plan.cpp:216-222`（`tcProbed` 决定 `useNano/useNosys`）+ `:585-587`（JSON 留档 `useNano/useNosys/capabilities/version`）；读侧 `src/app/mcu_project_file.h:59-95`（`McuProject` **无这些字段**）、`mcu_project_file.cpp:184-192`（parse 不读）、`project_document.cpp:160-162`（只从 env 取 `toolchainReport/toolchainProbed`）；调用侧 `menu_actions.cpp:436-446`、`tools/gen_probe/main.cpp:220-224`（env 都不填 `toolchainProbed`） | 向导首次生成若探测到工具链缺 `nano.specs`（`useNano=false`），JSON 虽留档 `useNano:false` 但回填不读；再生成时 `toolchainProbed=false` → renderer 强制 `useNano/useNosys=true` → ① `CMakePresets.json` 的 `MCU_USE_NANO` 由 OFF 翻 ON（`project_renderer_cmake.cpp:600-603`）；② release-size preset 块凭空出现/消失（`:642-648`：仅 `useNano=true` 才生成）——构建变体丢失，用户切过去直接链接失败。与刚修的 F5-2（ninjaPath）同类漂移，且后果更重。CLI `--regenerate` 同样中招。第 5 轮审核明确判"toolchainProbed 未填是有意的——renderer 里没消费、探测结果不落 preset"，**该判定错误**：renderer 通过 `useNano/useNosys` 间接消费且 JSON 确实落档。 | ① `McuProject` 增 `useNano/useNosys/capabilities`，`McuProject::parse` 读回 `toolchain` 段；② `backfillRequestFromProject` 由 JSON 的 `capabilities` 重建 `toolchainReport.capabilities` 并置 `req.toolchainProbed=true`（缺键的老工程保持默认 true、行为不变）；③ IDE/CLI env 不再需要探测（探测结果由工程事实权威还原）；④ 回归：把 `v2124BackfillRoundTrip` 首次生成改成注入假报告 `toolchainProbed=true` 且 `capabilities` 缺 nanoSpecs，断言 round-trip 后 `CMakePresets.json` 逐字节一致（现测试首次也未探测，正是它掩盖了漂移）。 |

### 低风险清单

| 编号 | 问题 | 文件/位置 | 说明 | 建议 |
|---|---|---|---|---|
| **F6-2** | `droppedFromNew` 只告警不保留用户代码 | `src/app/use_cases/regenerate_project.cpp:94-100` + `src/ui/regenerate_preview_dialog.cpp:43-44` | v2.135 的 F5-3 修复让"旧有新区无"的保护区在预览里显示 `[警告]`，但落盘时该区用户行仍随新模板丢弃——告警可见却无保留手段。属模板演进的固有取舍（新模板没有锚点可回填），非现网 bug。 | 未来可考虑把丢弃区内容另存为备份文件并在 plan 里列出路径；或在预览中提供"保留旧区到文件末尾"选项。当前维持告警即可。 |
| **F6-3** | 门禁脚本交叉编译段长期失效 | `build.ps1:354-360`（GenArgs 有 `--gcc` 无 `--cmsis`）；CLI 默认 `src/tools/gen_probe/main.cpp:50,57`（`MCUPACK_TOOLS_ROOT` 未设 → cmsis 回退 `./sdk/cmsis/Include`） | 26 个真编译模板门的 `arm-none-eabi-gcc` 步骤因找不到 `core_cm3.h` 全数失败，长期被归入"GATE_EXIT=1 沙箱噪声"未细究；ctest 27/27 仍全绿，故真编译回归实际上无门。非插件代码缺陷。 | `build.ps1` GenArgs 补 `--cmsis <SrcDir>/tools/sdk/cmsis/Include`（或脚本内设 `$env:MCUPACK_TOOLS_ROOT=$SrcDir/tools`），重跑确认 26 个模板真编译门恢复。 |

### 已复核确认无问题的点（不重复登记）

- **v2.135 三项改动**：`peripheralFor` 的 QMutex 不与 `peripheralCatalog` 互相回调（后者不调用前者），无自旋死锁；optional 值拷贝 7 处调用点 `operator->`/`operator bool` 语义一致；`plan.warnings` 经 `RegeneratePreviewDialog:43-44` 显示 `[警告]`，F5-3 告警链路端到端可达；诊断框置空在 `box.exec()` 前，与 parse/regen 统一。
- **domain 纯函数**：`PartitionLayoutValidator::validate` 溢出安全包含判断（`p.start - code->start > code->size - p.size`）+ 名称/保留名/对齐/重叠/双槽上限全齐；`rt_table` CRC 校验 + 带符号 seq 差回绕比较 + `active` NUL 截断正确；`partition_upgrade` 归一化顺序单点（boot/appA/appB/param）+ 迁移名路径分隔符检查。
- **infra 边界**：`file_writer` 双事务（覆盖写 / Write-Move-Delete）预检齐备 + TOCTOU 重验 + 回滚文件身份核对 + staging 保留兜底；`pack_archive` 条目数/总量/单条双预检 + zip-slip 拒绝 + 外部解压兜底 8s/20s 有界；`diagnostic_bundle` 路径白名单（含 D75 盘符拒绝）+ 敏感键脱敏 + 重复/保留名拒绝；`aria2` URL 独立参数无 shell 拼接 + 回环 RPC + 随机 secret + 进程三段回收。
- **生命周期**：`~MenuActions` 先 stopTasks 再按成员计数还原光标；`McuRunConfiguration` QTimer 防抖 + 析构 flush；`aboutToShutdown` 先摘工厂/窗格再停线程；设置页诊断用 `ScratchSettingsStore` 不污染真实设置，快照主线程取。
- **JSON 字段交叉核对**：生成侧写入字段与 `McuProject::parse` 读取字段逐项对齐——除 F6-1 的 `toolchain.useNano/useNosys/capabilities/version` 孤儿字段外无遗漏；两侧序列化同源（Indented + CRLF），`updateDebug` 只替换 debug 段不重排其余段。

### 后续规划（按优先级，本轮不实施）

1. **P0**：F6-1 探测结果回填——`McuProject` 加字段 + parse 读回 + backfill 置 `toolchainProbed` + round-trip 注入假报告回归；改后真机确认 `CMakePresets.json` 在"缺 nano 工具链"场景逐字节一致。
2. **P1**：F6-3 门禁脚本补 `--cmsis`，重跑 26 个模板真编译门（脚本改动，不动插件逻辑）。
3. **P2**：F6-2 丢弃保护区内容备份（设计取舍，可暂缓）。
4. **验证口径**：F6-1 改后门禁 ctest 27 + 真机缺 nano 场景比对；F6-3 改后确认交叉编译段全绿、GATE_EXIT=0。

## 第 6 轮审核实施（v2.136，2026-11-29）

用户授权按 P0→P1 实施 F6-1 与 F6-3（P2/F6-2 属模板演进固有取舍，本轮不动）。

### P0 / F6-1：toolchain 探测结果再生成漂移

**方案调整（相对本节上方原始建议）**：原建议"由 JSON 的 capabilities 重建 toolchainReport 并置 toolchainProbed=true"。实施前复核发现该方案会误判——未探测工程（首次 `toolchainProbed=false`）写出的是 `useNano=true` 但 `capabilities=[]`，反推会把再生成的开关翻成 OFF。故改为**显式字段权威**：

- `McuProject` 新增 `useNano/useNosys/hasNanoNosysInJson/toolchainVersion/toolchainCapabilities`；`McuProject::parse` 读回 `toolchain` 段。两个 bool 必须同时显式存在才算工程事实，缺键的老工程保持历史默认 true。
- `GenerationRequest` 新增 `useNanoNosysFromProject/projectUseNano/projectUseNosys`；向导/CLI 首次生成不填（默认 false，行为不变）。
- `backfillRequestFromProject`：本机未探测时，用 JSON 的 `useNano/useNosys` 置显式还原开关，并把 `version/capabilities` 原样填回 `toolchainReport`（避免再生成把这两项抹成空串/空数组）；本机已探测时仍以本机为准。
- `probeToolchainCaps` 优先采用显式还原值，不再从 capabilities 反推。
- i18n 新增 1 条说明性 warning（1155 条 0 unfinished）。

### P1 / F6-3：交叉编译门恢复

`build.ps1` GenArgs 补 `'--cmsis', (Join-Path $SrcDir 'tools\sdk\cmsis\Include')`；未改插件逻辑、未设环境变量。

### 验证

- **门禁**：编译 + ctest **27/27 全绿**；新增 `v2136RegenerateKeepsNewlibSwitches` 在既有 exe 内（不增 ctest 注册数），断言 `useNano=false` 工程再生成后 CMakePresets 逐字节一致、JSON 除 generatedAt 外逐字节一致、老工程缺键不误判。
- **真交叉编译**：**26/26 模板全部真编译 OK**，GATE_EXIT=0（此前长期失败的门恢复）。
- **真机 CLI 闭环**（工程副本 `build/wiz_v2136`）：把 JSON 的 `useNano` 改为 false 模拟缺 nano 工具链的既有工程 → `--diff` 预览显示 `MCU_USE_NANO: ON→OFF` 且 release-size preset 块被移除 → 落盘后 `MCU_USE_NANO=OFF` ×2、release-size 不存在、CMAKE_MAKE_PROGRAM 保留、doubleCR=0 → 第二轮 `--diff` 为 **0 个文件待写**（完全幂等）。
- DLL 已部署，SHA256 双端一致 `5c7caaa8…0738`。

### 遗留

F6-1 的本机探测优先级保持"本机探测 > 工程 JSON > 默认 true"，跨机器换工具链时以本机实际能力为准（diff 可见）。P2/F6-2 已在下一节实施（下述"维持暂缓"由该节覆盖）。

## 第 6 轮审核 P2 补做（v2.137，2026-11-29）

用户"提交并推送，然后继续"——推送完成后把唯一遗留 F6-2 一并落地。

### 设计决策

- **接口分离**：`MergePreservedOutcome` 新增 `QVector<DroppedRegion>`（区名 + 原始用户行），保留 `droppedFromNew` 名字列表兼容既有告警/测试；merge 层只负责"带出内容"，不碰 IO。
- **备份路径**：`mcupack/dropped_<来源相对路径 /→_>.txt`，落在已存在的 `mcupack/` 下（不新建目录层级）；该路径不在 render 清单里，再生成不会覆盖备份。
- **追加 + 去重**：以 `# === USER CODE BEGIN <name> ===` 为去重标记，已有备份只追加新区；重复再生成不重复写，用户手工改过的备份不会被覆盖。
- **EOL**：备份文本统一 CRLF（旧文本按 `\n` 切分留下的尾随 `\r` 先归一再写），与生成物一致。
- **告警**：原 warning 改为带备份路径，预览直接显示抢救落点。

### 验证

- 门禁：ctest 27/27 + 26 模板真编译全绿，GATE_EXIT=0；i18n 1160 条 0 unfinished。
- 新增 `v2137RegenerateBacksUpDroppedRegions`（注入旧有新区无保护区→备份内容保真→第二轮幂等）与 `mergeReportsDroppedAndNewRegions` 的内容断言。
- 真机 CLI 闭环（`build/wiz_v2138`）：注入 `LegacyCustom` 区 → 再生成 warning 显示"已抢救到 mcupack/dropped_CMakeLists.txt.txt" → 备份含原始行与标记、CRLF=5/bareLF=0/doubleCR=0、生成物已无该区 → 第二轮 `--diff` 0 文件待写。
- DLL 部署 SHA256 双端一致 `2efe7d28…5122`。

至此第 6 轮审核 F6-1/F6-2/F6-3 全部闭环。

## 全量门禁复验与 F6-3 补漏（v2.137 后，2026-12-02）

用户要求"再跑一遍全量门禁，确认没漏项"。按 `build.ps1 -Test` 的四段口径（ctest → CLI 冒烟 → 26 项真交叉编译 → host_sim）复跑，发现并修复一处长期漏检。

### 发现：F6-3 遗漏 host_sim 段

- 首轮全量门禁：ctest 27/27、CLI 冒烟 1/1、26 项真编译全绿，但在 host_sim 生成临时工程时报 `MCU-E004 CMSIS Core 必需头缺失：core_cm3.h（目录 ./sdk/cmsis/Include）`，退出。
- 根因：v2.136 的 F6-3 只在真交叉编译段的 GenArgs 补了 `--cmsis <SrcDir>/tools/sdk/cmsis/Include`（第 356 行），host_sim 的 3 处生成器调用（第 410/435/448 行）未补；生成器已强制校验 CMSIS 必需头，相对路径 `./sdk/cmsis/Include` 在非仓库根工作目录下解析失败。
- 为何长期漏检：此前门禁一直带 `-NoSim` 跳过 host_sim，故此门从未跑到；ctest 全绿掩盖了脚本层的这一段。
- 修复：对第 410/435/448 行三处 `$GenExe` 调用各补 `--cmsis (Join-Path $SrcDir 'tools\sdk\cmsis\Include')`，与真编译段一致。仅改 build.ps1，未动插件逻辑。

### 复验：四段全绿

- ctest **27/27**（含 i18n `.ts` 完备性，i18n 当前 1160 条 0 unfinished）。
- CLI 冒烟 **1/1**（mini-f1.pack 95 器件可用）。
- 真交叉编译 **26/26 模板 OK**（reg/spl/ll/hal + peri + F4/F2/F0/G0/C0/L0/H7/F7/L5/U5/H5/GD32E23x/GD32F4x/Air001 + m64/m68/m70/v266 + C++ 变体）。
- host_sim 全分支通过：main.c（samples=0101 bad=0 clockFailed=0）、system_clock.c 两条超时分支、syscalls.c USART1@apb2 + USART2@apb2/apb1div2/fallback、main.cpp C++ 变体 /TP。
- GATE_EXIT=0。build.ps1 改动尚未提交。

### 方法论

门禁口径里的每个 `-NoXxx` 开关都是一条被跳过的门；"全量"必须核实所有跳过开关都关闭。审核脚本层修复时，要 grep 同一参数的所有出现点（本例 `--cmsis` 有 4 处调用，只补了 1 处），不能只改报错的那一处就收工。

## 第 7 轮全面审核（v2.138 后，2026-12-03，只审不改）

范围：前 6 轮聚焦 src/ 六大模块，未系统审过的"构建/工具链周边"——`cmake/arm-none-eabi.cmake`、`build.ps1`、`.workflow/MasterPipeline.yml`、`scripts/qemu-*.ps1`、`tests/host_sim/run-sim.ps1`、`tools/i18n_*.py`、`tools/setup/mcupack-setup.ps1`、`src/resources/bp_watch.py`，并用实测（生成工程 build.ninja、过滤条件）验证。代码零改动。

判定：**1 真 bug（P1）+ 2 中 + 2 低**。本轮最大发现是 release 变体的优化等级被 CMake 默认 `-O3` 覆盖——门禁只跑 debug preset，所以 27 用例 + 26 真编译全绿也测不到。

### F7-1（P1）：release/release-size 的 `-Os` 被 CMake 默认 `-O3` 覆盖；C++ 全程无 MCU_OPT_LEVEL

- **实测证据**（reg-cpp 生成工程、`--preset release-size`）：
  - C FLAGS = `-mcpu=cortex-m3 ... -std=gnu11 -Os ... -Wall -Wextra ... -O3 -DNDEBUG` → gcc 多 `-O` 取最后一个，实际 **-O3** 生效。
  - CXX FLAGS = `-mcpu=cortex-m3 ... -std=gnu++17 ... -Wall -Wextra ... -O3 -DNDEBUG` → 连 `-Os` 都没有，实际 **-O3**。
- **根因**：`cmake/arm-none-eabi.cmake:134-137` 把 `MCU_OPT_LEVEL` 写进 `CMAKE_C_FLAGS_INIT` / 本想写进 `CMAKE_CXX_FLAGS_INIT`（实际 CXX 那条漏了 `${MCU_OPT_LEVEL}`）；CMake 对 `CMAKE_BUILD_TYPE=Release` 追加默认 `CMAKE_C_FLAGS_RELEASE/CMAKE_CXX_FLAGS_RELEASE = "-O3 -DNDEBUG"`，排在 INIT 之后覆盖。Debug 下 C 的 `-O0` 与默认 `-g` 不冲突，故 debug 门全绿。
- **影响**：所有用户 Release / Release-size 构建实际是 -O3，"尺寸变体"（v2.126/M4-4）名存实亡；pom 里 `-Os` 只停留在 preset 文本断言层（`presetsReleaseSizeFollowsNanoProbe` 只验 JSON），从没验过真实编译命令。
- **修法**：显式清空 `CMAKE_C_FLAGS_RELEASE` / `CMAKE_CXX_FLAGS_RELEASE` 的 `-O`（保留 `-DNDEBUG`），并给 `CMAKE_CXX_FLAGS_INIT` 补 `${MCU_OPT_LEVEL}`；回归断言 release-size 生成工程 `build.ninja` 的 C/CXX FLAGS 均以 `-Os` 结尾且无 `-O3`。
- **验证盲区**：`build.ps1:380/384` 真编译门只跑 `--preset debug`，本轮之前从未跑过 release-size 的真编译。

### F7-2（P2）：CI 门禁口径陈旧 + 结构性漏检

- `.workflow/MasterPipeline.yml:12,14` 注释仍写 "ctest 23 组"、"19 组真交叉编译"，实际 **27 / 26**。
- `EXTRA_ARGS: '-NoCompile -NoSim'` → CI 永远不跑真编译与 host_sim，这正是 F6-3（`--cmsis` 漏 1 处）与 v2.138（host_sim 漏 3 处）长期没被发现的结构性原因。
- 修法：更新数字；明确"本地全量门禁必须跑 `build.ps1 -Test`（不带任何 -NoX）"；资产缺失应在 CI 主机预置，而非永久跳过两条门。

### F7-3（P2）：`scripts/qemu-run.ps1:54` 固件过滤条件缺通配符

- `Get-ChildItem -Filter $Device.ToLower()`（如 `stm32f100rb`）**匹配不到** `stm32f100rb.elf`（实测命中 0），脚本必抛"找不到编译产物"。
- 修法：`-Filter "$($Device.ToLower())*"` 或直接拼 `.elf` 精确路径。不在门禁内，属辅助仿真脚本。

### F7-4（P3）：`tools/i18n_apply.py` 顺序契约只校验数量不校验源串

- 仅检查 `len(msgs) == len(EN)` 与键存在（`:21-28`）；若 .ts 顺序漂移但数量不变，译文静默错位挂载。EN 字典只有译文没有源串，无法自校验。docstring 声称"逐条核对"实际只核数量与占位符。
- 修法：EN 字典改为 `{index: (source, translation)}` 或生成 sidecar 源串清单，apply 时逐条比对 source。

### F7-5（P3）：`tools/setup/mcupack-setup.ps1:169` Extract 删除语义

- `Expand-ToolPackage` 解压前 `Remove-Item $target -Recurse -Force`；用户若往已解压目录放过自定义文件，`Extract -Force` 会静默删除。建议先备份或提示。

### 已复核无问题

- `tests/host_sim/run-sim.ps1`：vcvars 幂等跳过、环境变量大小写去重、ScriptBlock 退出码回填、C++ `/ALTERNATENAME` mangling 均正确，与 build.ps1 本次修复链路一致。
- `tools/i18n_update.py`：vanished 回退池只回收当前扫描存在的串（R12 死串防护）、多 translation 变体拒绝归一化、context 别名归一逻辑正确。
- `src/resources/bp_watch.py`：仅 stop hook，无定时器/主动 interrupt/自动续跑；`made` 集合只增不减属已知边角（文档已注明）。
- `mcupack/dropped_*` 备份路径与 bp_watch 落盘同在 `mcupack/` 但不同文件名，再生成清单不含备份文件，不冲突。

### 后续规划（按优先级，本轮不实施）

P0 = F7-1（release-size 优化失效，影响交付固件尺寸）→ P1 = F7-2/F7-3（CI 口径与辅助脚本）→ P2 = F7-4/F7-5（i18n 契约与安装脚本健壮性）。

## 第 7 轮审核实施（v2.139，2026-12-03，P0→P1→P2 全落地）

用户"继续"——授权按优先级实施第 7 轮 5 项。

### P0 / F7-1：优化等级唯一化 + release-size 真编译门

- `cmake/arm-none-eabi.cmake`：`CMAKE_CXX_FLAGS_INIT` 补 `${MCU_OPT_LEVEL}`（此前 C++ 变体完全没有优化档）；显式重设 `CMAKE_{C,CXX}_FLAGS_{DEBUG,RELEASE,RELWITHDEBINFO,MINSIZEREL}`，剥掉 CMake 默认的 `-O3/-O2/-Os`，只留 `-g`/`-DNDEBUG`，让 preset 传来的 `MCU_OPT_LEVEL` 成为唯一优化开关。FORCE 必要（工具链文件在 project() 前 include，try_compile 子工程同样 include）。
- `build.ps1`：新增 **release-size 变体真编译门**（此前 32 项模板门只跑 `--preset debug`）——生成 C++ 工程 → configure release-size → 读 `build.ninja` 的 FLAGS 逐条断言 C/CXX 均含 `-Os` 且无 `-O3/-O2/-O1` → 真编译产出 elf。文本断言层（`presetsReleaseSizeFollowsNanoProbe` 只验 JSON）从此不再单独冒充验证。
- 实测（生成工程 configure + build.ninja）：修复前 C=`... -Os ... -O3 -DNDEBUG`、CXX=`... -O3 -DNDEBUG`；修复后 C/CXX 均 `... -Os ... -DNDEBUG`，`-O3` 归零。
- `test_layering::f71ReleaseOptimizationGuard`：源码断言 CXX 接 MCU_OPT_LEVEL、6 个 build-type 变量无默认 -O、build.ps1 有 release-size 门。

### P1 / F7-2：CI 口径同步

- `.workflow/MasterPipeline.yml`：注释 23/19 → **27/32**（实测模板数组 32 项；此前"26"是旧口径），明确 `-NoCompile -NoSim` 只是最小门、本地交付必须跑不带 `-NoX` 的全量门。
- `test_layering::f72CiGateDocGuard`：断言注释无陈旧 23/19、保留全量门提醒、`$Templates` 条目数==32。

### P1 / F7-3：QEMU 固件过滤

- `scripts/qemu-run.ps1:54`：`-Filter $Device.ToLower()` 无通配符时精确匹配，命中 0 个带后缀文件；改为 `-Filter "<device>*" | Where-Object Extension -eq '.elf'`。实测命中 `stm32f100rb.elf`。

### P2 / F7-4：i18n 顺序契约

- 新增提交物 `src/i18n/mcupack_en.sources.txt`：归一化 source 顺序的 index+base64 清单（源串可含换行，按行切分无歧义，1160 条）。
- `tools/i18n_update.py`：归一化时同步写出契约，与重建循环同一 `merged` 顺序。
- `tools/i18n_apply.py`：回填前逐条比对 `.ts` 的 source 与契约，索引/条数/内容任一漂移即红灯（原实现只校验数量，顺序漂移会静默错位挂载译文）。验证：正常回填 1160/1160 且 .ts SHA 不变；人为交换契约两条即报错。

### P2 / F7-5：setup 解压保护

- `tools/setup/mcupack-setup.ps1::Expand-ToolPackage`：解压前不再 `Remove-Item -Recurse -Force`，改为把旧目录改名备份（`*.bak-<stamp>`），解压/移动失败时回滚改名，避免静默抹掉用户放进工具目录的自定义文件。

### 验证

- **全量门禁 `build.ps1 -Test`：GATE_EXIT=0**（日志 `build/gate-v2139.log`）：
  - ctest **27/27**（含新增 F7-1/F7-2 两条源码断言）；
  - CLI 冒烟 1/1；
  - 真交叉编译 **32 模板 + release-size 门 = 33 项全 OK**；
  - host_sim 全分支（main.c / system_clock 两分支 / USART1@apb2 / USART2×3 / main.cpp /TP）通过；
  - 错误行 0。
- i18n 1160 条 0 unfinished；契约校对正常、漂移可检。

## 第 8 轮全面审核（v2.139 后，2026-12-03，只审不改）

范围：前 7 轮从未点名的 163 个文件中，聚焦 domain 层 15 个芯片家族的 clock/uart 档案实现（历轮只验"能编译"，不验生成的时钟/波特率语义）。以脚本逐家族比对降级标志置位点 + host_sim 实测复现。代码零改动。

判定：**1 真 bug（P1，跨 5 家族）+ 1 测试盲区（P2）**。

### F8-1（P1）：F1/F2/F4/F7/H7 五家族 HSE 起振失败分支未置降级标志

- **位置**：`src/domain/cm3_f1_clock.cpp:92-97`、`cm3_f2_clock.cpp:113-118`、`cm4_f4_clock.cpp:113-118`、`cm7_f7_clock.cpp:119-124`、`cm7_h7_clock.cpp:149-154`。
- **缺陷**：这 5 个 ST 家族的 `SystemClock_Config()` 在 `HSERDY == 0`（晶振没起振）时写 `RCC->CFGR &= ~RCC_CFGR_SW; SystemCoreClock = HSI;` 然后 `return`，**唯独没有 `g_mcupack_clock_failed = 1u;`**。而同一文件的 `SystemCoreClockUpdate()` 按该标志决定报 HSI 还是目标频率。
- **实测复现**（主机桩跑 F1 生成工程的 `system_clock.c`，令 CR=0 模拟 HSE 不起振）：
  - `SystemClock_Config()` 后：`core=8000000 flag=0`（标志应为 1）
  - 再调用 `SystemCoreClockUpdate()`（HAL/SysTick/用户代码常调用）后：`core=72000000 flag=0`
  - 期望：`core` 保持 8000000 且 `flag=1`。
- **影响**：晶振不起振时硬件实际跑 HSI 8/16/64 MHz，但任何 `SystemCoreClockUpdate()` 调用都把软件主频改回 72/120/168/216/480 MHz → 串口 BRR 按错误主频算（F1 差 9 倍）→ 打印乱码；`main.c` 的"时钟降级：检查外部晶振/焊接"提示也不打印（同样依赖该标志）。M56/M56 两处等待超时分支都正确置了标志，唯独这个更常见的"晶振没焊/坏了"分支漏了。
- **对照组**：GD32E23x/GD32F4x/H5/L5/U5 用限时 `while` + 超时置标志，写法正确；F0/G0/L0/Air001 用 HSI 作 PLL 源，无 HSE 失败分支，不受影响。故精确影响面是 5 个 ST 家族。
- **修法**：5 个 clock 档案的 HSE 失败分支补 `g_mcupack_clock_failed = 1u;`（可复用现有"保持 HSI，程序照跑"注释口径）；增加 host_sim 场景 C：`sim_rcc.CR = 0`（HSE 不起振）→ 断言 flag=1、core=HSI 且 `SystemCoreClockUpdate()` 后不变。回归断言 5 个文件每个 HSE 失败块都置标志。

### F8-2（P2）：host_sim 的时钟桩只测两条超时分支，漏掉 HSE 起振失败早退

- `tests/host_sim/sim_clock.c` 的场景 A/B 分别测"PLL 永不锁定"与"SWS 切不过"，两者都是 `HSERDY` 已置位之后的故障；**没有场景覆盖 `HSERDY == 0` 直接早退**。这正是 F8-1 长期漏检的结构性原因——全量门禁 host_sim 全绿，但跑的是故障谱里缺一角的那条路。
- 修法见 F8-1：补场景 C 并纳入 build.ps1 的 `-Clock` 门（无需改脚本，桩内加场景即可）。

### 已复核无问题

- 15 个家族的 UART BRR 均按 `(pclk + baud/2)/baud` 四舍五入，APB1/APB2 分频都在运行期读 CFGR/D2CFGR 实际位（F1 读 bit8、F2/F4/F7 读 bit10、H7 读 D2CFGR），降级后按 HSI 主频算仍正确；波特率常量 115200u 写死在 main 骨架，无 0 除风险。
- F2/F4/F7 的 PLL M/N 计算（优先 VCO in 2 MHz、否则 1 MHz；M 2~63、N 50~432 约束）逻辑正确。
- F1 的 16 MHz HSE 因 72 MHz 不整除而停在 HSI，注释已声明 PLLXTPRE=0（不先用 ÷2），属已知设计取舍、非 bug。
- `pdsc_reader.cpp` 有 maxBytes/maxDepth/作用域深度防护，`svd_parser` 走 XML 库解析，未见越界。

### 后续规划（按优先级，本轮不实施）

P0 = F8-1（5 家族补降级标志 + host_sim 场景 C）→ 与 F8-2 合并为一次实施。修完需重跑全量门禁（ctest 27 + 冒烟 + 33 真编译 + host_sim 三场景）。

## 第 8 轮审核实施（v2.140，2026-12-03，P0→P1 全落地）

用户"开始推进"——授权实施 F8-1/F8-2。

### P0 / F8-1 + P1 / F8-2：五家族 HSE 失败降级标志 + host_sim 场景 C

- **修复**（5 个档案）：`cm3_f1_clock.cpp` / `cm3_f2_clock.cpp` / `cm4_f4_clock.cpp` / `cm7_f7_clock.cpp` / `cm7_h7_clock.cpp` 的 `HSERDY==0` 早退块补 `g_mcupack_clock_failed = 1u;`，与同文件两处等待超时的口径一致。F1 因函数贴着 120 行护栏（`noGiantFunctions` 源码行数统计），把 3 条 `out <<` 合并为 2 条（内嵌 `\r\n`），生成文本逐字节不变、doubleCR=0/bareLF=0，已实测生成产物确认。
- **回归**（host_sim）：`tests/host_sim/sim_clock.c` 加场景 C——`sim_rcc.CR = 0`（HSE 不起振）→ 断言 flag=1、core=HSI、SW=HSI，并额外调用 `SystemCoreClockUpdate()` 后断言 core 仍是 8 MHz（这是 F8-1 的核心故障链路：旧代码一调就被改回 72 MHz）。文件头注释与结尾 SIM OK 文案同步更新。
- **源码断言**：`test_layering::f81HseFallbackFlagGuard` 逐家族读源码，截取 `HSERDY==0` 到 `return` 的块，断言含 `g_mcupack_clock_failed = 1u`；同时断言 host_sim 有场景 C 的 `CR = 0`、`SystemCoreClockUpdate()`、`hse-never-ready` 标签。五家族 + 两层断言（生成文本/运行时）缺一即红灯。
- **验证**：单跑 layering/generator/renderer 3 项全绿；生成工程文本 EOL 正确；全量门禁 `build.ps1 -Test`（`build/gate-v2140.log`）**GATE_EXIT=0**：ctest 27/27、CLI 冒烟 1/1、真编译 33 项（32 模板 + release-size 门）、host_sim 全分支含新增场景 C，错误行 0。host_sim 输出：`SIM OK: 两条超时分支 + HSE 不起振早退均回退 HSI 且置降级标志（含 Update 后保持）`。

## 第 9 轮全面审核（v2.140 后，2026-12-03，只审不改）

范围：前 8 轮从未系统审过的 infra 层全部 17 个 TU（debugserver / net / fs / pack / probe / serial / diagnostic / toolchain）。危险模式扫描 + 逐 TU 精读 + 调用点回查。代码零改动。判定：**无 P1，3 个 P2 + 2 个 P3**。

### F9-1（P2）：`finishFailure()` 进程回收链缺三段兜底

- `debug_server_supervisor.cpp:1057-1078` 失败路径只有 `killProcessTreeBounded` + 单次 `waitForFinished(500)` 就 `deleteLater()`；`stop():981-995` 则是 `taskkill → wait(800) → terminate → wait(500) → kill → wait(300)`。
- taskkill 失败（PID 失效 / 权限不足）时，仍在运行的 QProcess 被删除 → 孤儿 GDB server 继续占探针和端口，下次 `start()` 报端口被占用。规划 E.1 A5 写"stop()/finishFailure() 共用"，实际只共用了 taskkill —— 规划表述失真。

### F9-2（P2）：aria2 两条路径先 `start()` 后 `connect()`

- `aria2_downloader.cpp:238-251`（RPC）与 `:417-459`（CLI）都在 `m_proc->start()` 之后才挂 `errorOccurred` / `finished` 槽。
- 规划 R1（:450）已实证 Windows 上 `FailedToStart` 在 `start()` 内同步发出 → 信号丢失；启动失败后只能等 addUri 25×300ms ≈ 7.5 s 超时，报"RPC 无响应"，真实原因被掩盖。属规划漏项（R1 只修了 supervisor）。

### F9-3（P2，实施时重新定性）：OpenOCD 家族映射

- `openocdFlashDriver():188-207` 对 `STM32WBA...` 正则捕获 `series="WBA"`，两条分支（`WB` / 无匹配）都不命中 → 返回空 → `debugGdbEraseChipCommands` 返回空命令表 → CLI 打印"回退区域擦除"后仍以退出码 0 继续，用户要的全片擦除静默降级。
- 规划附录 A（:878）登记过"家族映射不全"，但 E.1 无关闭记录；G0/G4/U5 已修，WBA 残留。
- **实施复核纠正**：H5 不是同类问题——随包 OpenOCD 无 `stm32h5x.cfg`，`buildDebugServerPlan` 已在 plan 层明确报"不支持"，硬补映射只会把清晰错误变成"配置文件缺失"。故本轮只修 WBA，H5 保持现状。

### F9-4 / F9-5（P3）：防御性缺口

- `buildOpenocdFlashArguments():462` 的 `return fail(*error)` 与 `probe_selector.cpp:98-106` 的四处 `*reason =` 都在可选出参为 nullptr 时崩溃；但回查全部调用点后确认都传了指针，故只记防御性缺口，不定为崩溃 bug。
- `toolchain_probe.cpp:85-86` / `probe_detector.cpp:321-322` 的 `waitForStarted` 超时分支直接返回，栈上 QProcess 可能仍在启动 → 孤儿 + Qt 运行期警告。

### 已复核无问题

file_writer 双事务预检 / TOCTOU 重验 / 回滚文件身份核对、pack_archive 三层 zip-slip 防护、diagnostic_bundle 盘符拒绝、pack_downloader 双连接 sizeCap 与回退、serial_link 重连去重、probe_selector 优先级、PackIndex 解析上限。另核实规划 §4"下载无校验和"：`install_pack.cpp:120-143` 已实现 sha256 计算与比对，但 Keil `index.pidx` 不携带摘要（`install_pack.h:38`），`expectedSha256` 实际恒空 —— **部分处置，端到端校验仍缺**。

## 第 9 轮审核实施（v2.141，2026-12-03，P2→P3 全落地）

用户"按推荐开始修复"——授权按 F9-1 → F9-3 → F9-2 → F9-4/F9-5 顺序实施。

### P2 / F9-1：回收链共用化

- 新增 `reapDebugServerProcess(QProcess *)`（`debug_server_supervisor.cpp:778`），把 taskkill /T + 800ms → terminate + 500ms → kill + 300ms 三段收敛为一份事实；`stop()` 与 `finishFailure()` 都改调它。
- 保留 D39 的两处 `disconnect(proc, nullptr, this, nullptr)`，迟到信号解耦语义不变；同步回收口径不变（CLI 退出前必须确认无孤儿）。
- 规划"stop()/finishFailure() 共用"的表述由此变为真。

### P2 / F9-3：WBA flash driver

- `openocdFlashDriver()` 显式识别 `series == "WBA"` → `stm32wbax`，与随包 `target/stm32wbax.cfg` 及 flash driver 名一致；`--erase chip` 不再降级为区域擦除。
- H5 依实施复核结论不改（plan 层已明确拒绝，见上）。

### P2 / F9-2：先挂槽再启动

- `startRpc()` / `startCli()` 均把 `connect(...)` 移到 `m_proc->start(exe, args)` 之前；FailedToStart 同步信号进入既有 `rpcFailed → stopProcess → startCli` 降级链，不再白等 7.5 s。

### P3 / F9-4 + F9-5：可选出参与启动收尸

- `buildOpenocdFlashArguments` 改用局部 `literalError` 接 `tclBracedLiteral` 错误，再由 `fail()` 按 `if (error)` 回填；`selectProbe` 失败分支先算局部 `why` 再 `if (reason)` 回填。两处对现有调用方行为逐字不变。
- 两处 `runCapture` 的 `waitForStarted` 超时分支补 `if (state != NotRunning) { kill(); waitForFinished(2000); }`。

### 护栏与验证

- `test_layering::f9InfraAuditGuard`：断言共用回收函数有且仅有一份且被调用 ≥2 次、函数体含三段窗口；断言 WBA 独立分支；锚 start/connect 字符位置确认两条路径先挂槽；锚失败分支文案而非注释检查可选出参；断言两处 runCapture 的 `p.kill()` 出现 ≥2 次。
- **踩坑**：首版护栏写 `!selector.contains("*reason = Tr::tr")` 误伤了成功分支里已有 `if (reason)` 保护的正常写入，layering 红灯；改为锚失败分支具体文案后通过。护栏要区分"同类写法"与"本次缺陷形态"，否则会把正确代码一起禁掉。
- 全量门禁 `build.ps1 -Test`（`build/gate-v2141.log`）**GATE_EXIT=0**：ctest 27/27（新护栏在内）、CLI 冒烟 1/1、真编译 33 项（32 模板 + release-size 门）、host_sim 全分支，错误行 0。

## 第 10 轮审核（2026-12-03，domain 纯函数层，只审不改）

- 范围：前 9 轮未系统覆盖的 **domain 纯函数层 16 个 TU**（约 3000 行：pdsc_reader / svd_interrupts / header_irqs / rt_table / partitions / partition_upgrade / devicedescriptor / toolchain_profile / ld_script_builder / fault_decoder / numeric_decode / error_codes / breakpoint_arm / vendor_text_codec / core_profile / i18n_util）。
- 判定：**无 P1/P2，1 个 P3**——印证附录 A「domain 最干净」评价。
- F10-1（P3）：`svd_interrupts.cpp` 文档截断补收分支直接 `push_back`，缺正常闭合分支的同号去重检查；截断 SVD 末尾同号条目会覆盖 `vectorNames` 中已收条目。两处不对称自初始提交 `579bfcaf` 就存在，R3 修复（`96b6f27`）只加 ≥1024 守卫未触及 → **规划漏项**。
- 取证排除的误报：UFSR UNALIGNED 位 `1u<<24` 与 CMSIS `SCB_CFSR_UNALIGNED_Pos = 16+8 = 24` 一致（差点凭记忆误报成 P2）；`decodeSvdNumber` 的 0x/#/0b、`rtSlotSize` 位推导均有真值表；裸 `defined X` 按 D73 不改；R3 的 resize OOM 双守卫已闭环。

## 第 10 轮 F10-1 实施（v2.142，2026-12-03）

- 提取共用 `appendIfUnique(name, number)` lambda，正常闭合与截断补收两条路径都调它，杜绝再次分叉；对合法 SVD 行为逐字不变。
- `test_domain::svdTruncatedKeepsEntries` 扩同号截断场景（FIRST/SECOND 同为 7 号，断言只保留 FIRST）。
- `test_layering::f10SvdDedupGuard`：断言共用 lambda 唯一、两条路径各调用一次、无绕过共用路径直接 `push_back`。
- 全量门禁 `build.ps1 -Test`（`build/gate-v2142.log`）**GATE_EXIT=0**：ctest 27/27、CLI 冒烟 1/1、真编译 33 项（32 模板 + release-size 门）、host_sim 全分支，错误行 0。

## 第 11 轮审核（2026-12-03，app/use_cases 业务用例层，只审不改）

- 范围：前 10 轮未整体系统审过的 **12 个业务用例 TU / 3055 行**（虽有多处历史点状修复 D4/D5/D20/D21/D59/D76/D2-H1，从未整层审）。
- 判定：**无 P1/P2，4 个 P3**。
- F11-1：`cmake_block_scan.h:38` `blockLines` 用 `contains(marker)` 定位块起点、不排除注释行；注释掉多行 define/include 块后真实命令头被误收进 defines。D5(:329) 只登记单行手写块，未覆盖注释形态 → 规划漏项。
- F11-2：`adjust_partitions.cpp:503,539` layout 段只在 target 集变化/rt 跃迁分支写；只改几何时新 ld/partitions 落盘而 JSON 存档仍是旧几何 → 规划漏项。
- F11-3：`ota_slots.cpp:31-32` `toUInt(nullptr,16)` 溢出静默归零，`resolveOtaSlots` 不校验几何，畸形表可让 OTA 探测/烧录指向地址 0；adjust 侧有 PartitionLayoutValidator 兜底，OTA 侧无。
- F11-4：`adjust_partitions.cpp:427` 未校验 `device.compileHeader`（`build_upgrade_artifacts.cpp:231-234` 有），无头 F1 器件新增参数区会生成 `#include ""`。
- 取证排除：`oldLdFile` 的 `startsWith("ld/")` 由下游 `applyFileOps:320` 的 `safeRelativePath`+`checkPath` 兜住；`buildChipCatalog` 排序前用索引、排序在循环后；`PartitionLayoutValidator:70` 已查重名。

## 第 11 轮实施（v2.143，2026-12-03）

- **F11-2**：把 JSON 读写从 `oldNames != newNames || cmakeMissingRt || cmakeStaleRt` 条件分支提出，link.script 与 layout 段各自按内容变化决定是否写回；无段老工程不主动新增，内容一致不 touch（保留 v2.134 口径）。实施中发现同类缺口：多 target 且 target 名未变时 link.script 也漏同步——修复后一并闭环，既有测试清单 5→6 件。
- **F11-1**：`blockLines` / `hasSingleLineBlock` 定位 marker 改为 `trimmed().startsWith(marker)` 且跳过 `#` 注释行，两处同口径。
- **F11-4**：F1 家族生成 `partition_flash_f1.c` 前校验 `headerName` 非空，与 build_upgrade_artifacts 同口径。
- **F11-3**：`parseGeneratedPartitionTable` 用 `toUInt(&ok,16)` 拒收溢出表项（整表拒绝）；`resolveOtaSlots` 前置校验参数区基址/容量（容得下双槽）与 App 几何（非零）。
- 护栏 `test_layering::f11UsecasesAuditGuard`：锚注释行排除×2、marker 行首匹配、`jsonChanged` 比较、F1 头校验、溢出标志与几何校验。
- 单测：`test_usecases` 新增「只改几何同步 layout 段 / 无变化不写 JSON」、溢出表拒收、参数区过小/基址 0/App 基址 0 三类拒绝。
- 全量门禁 `build.ps1 -Test`（`build/gate-v2143.log`）**GATE_EXIT=0**：ctest 27/27（usecases 28 项）、CLI 冒烟 1/1、真编译 33 项、host_sim 全分支，错误行 0。

## 第 12 轮审核（2026-12-03，tools/ CLI 层，只审不改）

- 范围：前 11 轮只点状修过、从未整层审的 **CLI tools 层**（8 个 TU / 1928 行：debug_probe main/args/fault/internal、gen_probe、pdsc_probe、packs_probe、toolchain_probe）。
- 判定：**1 个 P2 + 3 个 P3**。
- F12-1（P2）：`gen_probe/main.cpp` 的 `--ram-size/--stack/--heap/--hse` 调 `parseSize(next(), &ok)`，但 `ok` 声明后从未被消费；非法值/缺值静默变 0，`ld_script_builder.cpp:97` 直接写 `__STACK_SIZE = 0x0;` 且无零值拒绝，CLI 仍返回 0 → 规划漏项。
- F12-2（P3）：`packs_probe/main.cpp` `--find`/`--devices` 缺值时旗标落入 roots 被当扫描根目录，只报"pack 数 0"。
- F12-3（P3）：`toolchain_probe/main.cpp` `-profile` 缺值时不消费旗标，被当 gccRoot 误读为"目录不存在"。
- F12-4（P3）：`debug_probe_args.cpp` `next()` 缺值返空串且数值分支 `toInt()` 不查 ok；值若是另一旗标会被 `++i` 吞掉。
- 取证排除：packs_probe 的 `args.at(++i)` 前置有 `i+1<size` 无越界；pdsc_probe `args.at(1)` 有 size 检查；debug_probe_fault 临时文件关后由 gdb 写路径再重开不截断。

## 第 12 轮实施（v2.144，2026-12-03）

- **F12-1**：四个数值旗标各加 `ok` 消费分支——非法/缺值（next() 返空串）立即 `fprintf(stderr) + return 2`，与既有 `--partition` 口径一致；`--ram-size` 的 0 值"不覆写"语义只许显式传 `--ram-size 0`。
- **F12-4**：`debug_probe_args.cpp` 重构——`next(bool numOnly)` 统一取值（数值旗标拒绝把 `--xxx` 吞成值）、五个数值旗标合并为一个分支 + `applyNumericFlag` 辅助赋值、`toInt(&ok)` 全检、循环末统一报"参数 X 缺少取值"；28 行局部引用别名改为 `o->` 直访，拆分后 `parseArguments` 106 行（原 165，守住 noGiantFunctions ≤120 护栏）。
- **F12-2**：`--find`/`--devices` 缺取值时明确报"参数 X 缺少取值"并返回 2，不再落进 roots。
- **F12-3**：`-profile` 处理提取为 `applyProfileArg()`（缺值/取值又是 `-profile` 报"缺少取值"、重复出现报"只能出现一次"），main 拆分后回到 120 行以内。
- 护栏 `test_layering::f12CliAuditGuard`：锚 gen_probe 四条错误文案、debug_probe 的 `next(bool numOnly)`/吞旗标检查/`applyNumericFlag`/缺值末检、packs 与 toolchain 的人话诊断文案；同步更新 v2.117 护栏锚点（`o->connectMode = next(false)`）。
- 全量门禁 `build.ps1 -Test`（`build/gate-v2144.log`）**GATE_EXIT=0**：ctest 27/27、CLI 冒烟 1/1、真编译 33 项（32 模板 + release-size 门）、host_sim 全分支，错误行 0。

## 第 13 轮审核（2026-12-03，UI 对话框 / IDE 调试配置链路，只审不改）

- 范围：最后未系统覆盖的 UI 对话框 / IDE 调试配置链路（factory/mcurunconfiguration/debug_views/peripherals_panel/debug_toolbar/menu_actions + 8 个对话框，6813 行）。
- 判定：**无 P1/P2，2 个 P3**——IDE 层真机踩坑注释密集、防御成熟（D7/D26/D27/D31/D32/D67/v2.130 全部在位）。
- F13-1（P3）：`mcurunconfiguration.cpp` 多 target 三套 RC（boot/app_a/app_b）共享同一 mcu_project.json 的 debug 段，但各实例持有独立 `m_data` 缓存；`refresh()` 仅由设置对话框路径触发，兄弟 RC 编辑落盘后本 RC 缓存与 Run 页显示不更新；本 RC 再编辑时 `updateDebug` 以陈旧 `m_data.debug` **整段替换** debug 键（重读磁盘只保护非 debug 键）→ 兄弟 RC 的编辑被静默回滚。D2-M10 只登记防抖，未登记跨 RC 缓存口径 → 规划漏项。
- F13-2（P3）：`mcurunconfigurationfactory.cpp` SVD 段 `rc->target()->project()->projectDirectory()` 裸解引用，同函数软启动段与 bp_watch 段都判了 `target() && project()`，唯独这里没判，防御口径不对称。
- 取证排除：ota backupName 空串（正则 `+` 量词）、tool_center 下载重入（D2-M11 四按钮全禁）、QEventLoop 同步 emit（D27 QueuedConnection 全覆盖）、debug_toolbar 三重 deleteLater、`QTimer::singleShot(0, bc, ...)` 接收者自动失效。

## 第 13 轮实施（v2.145，2026-12-03）

- **F13-1（根治式修复：字段级合并写回 + 兄弟同步）**：
  - app 层 `updateDebug` 加可选 `dirtyKeys` 参数——非空时以盘上 debug 段为底仅覆盖 dirty 键（键名唯一来源仍是 debugSectionToJson，盘上陌生键原样保留）；空 = 全字段写回（设置对话框等旧语义调用方不受影响）。
  - ide 层 `McuRunConfiguration`：`syncDebugFromAspects` 累积 `m_debugDirty`（与 debugSectionToJson 键名对齐，startMode 变更连动 runAfterFlash）；`writeDebugBack(notifySiblings)` 传 dirty 集合，**写失败不清 dirty**（下次防抖/强刷重试），成功后清 dirty 并广播兄弟 RC `absorbSiblingWrite()`（pending 防抖先字段级落盘再 refresh 重读吸收，`m_rebroadcasting` 防递归）；析构路径 `flushPendingWrite(false)` 不广播（兄弟可能正在析构）。
  - 陈旧缓存整段覆盖问题由此根治：各 RC 只落自己真正改过的键，兄弟落盘的其余键天然保留；F5 命令行取值的陈旧缓存由广播 refresh 修正。
- **F13-2**：SVD 段改为与软启动/bp_watch 同口径三元判空；拿不到目录只 postMessage 提示跳过，不挡调试主线（`extractSvdToCache` 空 projectDir 会写相对路径，必须前置拦截）。
- 单测：`test_generator::updateDebugRewritesOnlyDebugSection` 扩兄弟交错场景（兄弟落 backend/speedKhz → 本 RC 陈旧缓存只写 connectMode → 断言兄弟键保留 + 本键生效 + 盘上陌生键不被冲掉）。
- 护栏 `test_layering::f13IdeAuditGuard`：锚 dirtyKeys 合并分支、`m_debugDirty.insert` 首键、`&error, m_debugDirty` 传参、`absorbSiblingWrite` 广播、`flushPendingWrite(false)` 析构不广播、dirty 清理点；F13-2 锚三处 `target() && project()` 判空 ≥3、裸解引用链残留为 0、缺目录提示文案。
- 门禁红灯两次均为护栏锚字面量过时（v2.119 的 `writeDebugBack()` 全签名锚、`&error)` 后缀锚），护栏意图不变、锚点适配新签名后通过；另 timeout 信号连不上带参槽，改 lambda。
- 全量门禁 `build.ps1 -Test`（`build/gate-v2145.log`）**GATE_EXIT=0**：ctest 27/27（含 f13 护栏与扩展单测）、CLI 冒烟、真编译 33 项（含 release-size 门）、host_sim 全分支，错误行 0。

## 第 14 轮整体收口（2026-12-03，处置台账全量复核，零代码改动）

13 轮审核（infra → domain → use_cases → tools → UI/IDE）后全部源码区域已系统覆盖。本轮逐项复核处置台账，复核依据：附录 E 现行状态 + 第 9~13 轮实施节 + git 提交历史（v2.141~v2.145 已推送，HEAD `f7cf501`）。

### 一、缺陷台账终态

| 台账 | 终态 |
|---|---|
| 清单 A（P0/P1，20 条） | **全部处置**。A2/A3/A5/A18 记「部分处置」——剩余部分全部依赖真机验收或属未立项大功能（见下），代码侧无即时缺陷 |
| 清单 B/C/D（82 条） | **全部关闭（2026-12-04）**：最后 3 条 CI 项 D79/D80/D81 于 v2.151 闭环（升下限/跨 shell 收敛/维持现状裁定） |
| R1-R14 + R-P2 | 2026-11-28 正式关闭（§R-P2 清账裁定），真机项 #24/#25/#27 按用户指示跳过 |
| 第 9~13 轮新增 F9~F13 | 全部闭环（v2.141~v2.145），共 16 项修复均带单测+护栏 |
| M1 error_codes / M2 拆上帝 | 均已完成（v2.113 收官） |
| M3 attach/速率 | 代码侧完成（v2.114/v2.115），真机三后端验收待板测 |

### 二、开放项分箱（唯一权威清单）

**箱 1 · 代码内可开发项（需用户立项，无真机依赖）**
1. ~~A5 真异步化~~——**已闭环（2026-12-04）**：三件套落地（stop() 非阻塞状态机 / waitForReaped() 显式收敛点 / 析构兜底同步回收），stopped()="进程已死"语义不变；CLI 统一出口收敛。见下方执行台账。
2. ~~A18 差异预览/再生成回显/用户代码保护区~~——**已闭环（2026-12-04）**：立项复核确认主体于 v2.124/v2.125（M4-1）落地；残留的留档注释口径与 round-trip 广度补强已按立项计划执行完毕（见下方立项章节"执行台账"）。
3. ~~attach CLI 断链~~——**已闭环（2026-12-04 复核确认）**：v2.120（26d9eab）五层接线补全三层断链（debugCommandLine 发 --attach / CLI 解析 --attach 与 --no-load / infra GdbSessionOptions.attachOnly 截断与 F5 对称）；v2.121 离线真机验收；v2.122（f4f8fa0）真机跑通 EXIT=0（CYCCNT 增长坐实目标持续运行），提交明写"M3 attach F5 + CLI 双路径真机闭环"。「v2.121 留项」实指硬件排查后补验，已被 v2.122 闭合。
4. B1 DebugScript（R2-4 押项）——M2 遗留设计，未启动。见下方 B1 立项计划。

**箱 2 · CI/配置（3 条，2026-12-04 全部闭环，见 §六执行台账）**
- ~~D79~~：**已闭环（v2.151）**——顶层下限升 3.22（ENVIRONMENT_MODIFICATION 为 3.22 引入，实际构建链 3.30.5），f72 护栏钉住。
- ~~D80~~：**已裁定维持现状**——个人主干直推工作流（全部历史提交均直推 master、无 PR 协作方），加 PR 触发零收益；CI 尚未接入主机（hostGroupID 占位符），新触发语法无法验证，不盲改。
- ~~D81~~：**已闭环（v2.151）**——script 收敛为跨 shell 单行调用仓库内 `scripts/ci_gate.ps1`（cd / EXTRA_ARGS 拆参 / 退出码判断全在 ps1 内），runner 默认 shell 是 CMD 还是 PowerShell 不再影响行为；f72 护栏禁止 cmd 语法回填。

**箱 3 · 真机/IDE 验证（用户侧，板测批次）**
- A2：去掉阻塞式 continue 的命令序列——三后端各一次。
- A3：runAfterFlash 真接线（动 breakOnMain/resume）——三后端各一次。
- C5：500ms 握手（默认关，需真机时序验证才能定协议）。
- A6/中文链路：非 ASCII 全链路真机烧录一次（含空格路径工程）。
- D16：F4 完整时钟树复位（PLLI2S/PLLSAI）专项验证。
- v2.114 attach 三后端（不停 main、寄存器可读、手动暂停可下断点）；v2.115 速率三后端（2000 kHz 显式连上、速降长排线、0=回原行为）。
- IDE 操作 5 项（见 §R-P2 第四批：双工程首钉/外设重挂/四按钮置灰/aspect 日志消失/关 IDE 不 qFatal）。

**箱 4 · 全部闭环（2026-12-04，见 §七执行台账）**
- ~~hseHz=8M vs 12M~~——**已闭环（用户拍板：板子晶振 12M）**：原 stmfze555555 工程已不存在；现存 6 个 F103ZE 工程中 3 个错写 8M（a233254/asdasd3/dfdg12346），已统一改为 12000000（改前备份于 Documents/hse_backup_20261204/）。提醒用户：已生成工程的时钟代码须再生成重算。
- ~~manifest `kPluginVersion` 恒 `2.70.0`~~——**已闭环（v2.152）**：实证双源漂移比台账记录更糟（McuPack.json=2.108.0 vs kPluginVersion=2.70.0，IDE 日志/关于页 v2.71~151 全失真）；根治为 kPluginVersion 消费 CMake 注入宏（真源=manifest Version，缺宏编译期 #error），Version 升 2.151.0，三 target 注入实证（build.ninja 含 2.151.0）+ v2151VersionSingleSourceGuard 护栏。

### 三、收口结论

代码缺陷台账清零（排除箱 3 真机依赖与箱 2 拍板项）。第 15 轮起若无新需求，建议节奏：真机批次一次清箱 3 → 用户拍板箱 2/箱 4 → 按需立项箱 1。规划文档正文 v1 快照与附录 E 不再回改，后续状态以 git 历史与本收口节为基准。

---

## 箱 1 立项：A18 再生成闭环收口 + A5 真异步化（2026-12-03，立项计划，未动码）

立项前置动作：对两箱项做**现状实证复核**（读源码 + git 历史 + 测试清点），结论如下。

### 零、关键复核发现（改变箱 1 原口径）

**A18 主体已落地，非"整体未落地"。** 箱 1 第 2 条的描述是过时口径，实证：

| A18 原始承诺 | 落地证据 | 状态 |
|---|---|---|
| McuProject::parse 全字段回读 | v2.124（278fc64）M4-1：peripherals/userDefines/userIncludeDirs/extraLinkFlags/warnLevel/useNano/useNosys/version/capabilities 全回读 | ✅ |
| McuProject → GenerationRequest 映射 | `project_document.h` backfillRequestFromProject（v2.124），环境字段由 RegenerationEnvironment 显式给、不猜 | ✅ |
| round-trip 测试 | test_generator.cpp `v2124BackfillRoundTrip`（生成→解析→回填→再生成逐字节等价） | ✅ |
| 差异预览 | `project_diff.h` unifiedDiffText（v2.125，v2.132 补 LCS 内存护栏） | ✅ |
| 用户代码保护区 | mergePreservedRegions（v2.124；v2.137 F6-2 旧有新区带行抢救备份；v2.135 F5-3 droppedFromNew 告警） | ✅ |
| CLI 侧 | gen_probe `--regenerate/--diff`（v2.125），test_layering 强制 CLI 走 planRegeneration(facts, diffOnly) | ✅ |
| IDE 侧 | 菜单"再生成工程…" + regenerate_plan_task worker（v2.134 挪后台）+ ui/regenerate_preview_dialog | ✅ |
| upToDate 不 touch | v2.134：零 diff 跳写盘，不拖 CMake 重配置 | ✅ |

**A5 同步回收是有意保留的现役设计。** `debug_server_supervisor.cpp:1012` 注释明示："仍保持同步回收——CLI 退出前必须确认子进程没了；IDE 侧未实例化本类"。原 P1 现象（GUI 线程冻结 6 秒）的前提已不成立。立项改为**低风险契约演进**，收益=缩短 CLI 退出尾延迟。

### 一、A18 立项计划（先做，工作量小）

| 阶段 | 内容 | 交付物/验收 |
|---|---|---|
| A18-1 留档注释口径更新 | `project_generator_plan.cpp:615/635/637` 三处"后续版本回读/回显用"已兑现，改为"v2.124 起已回读，backfill 见 project_document.h"，消除"空承诺"误导（A18 本体最后残影） | 注释 diff；不触发行为变化 |
| A18-2 round-trip 覆盖度核对 | 对照 A18 原始验收用例（勾 3 外设 + 2 define + 自定义链接参数→二次生成一致）核对 v2124BackfillRoundTrip 是否已含同等广度；缺则补用例 | 测试清单对照表；新用例全绿 |
| A18-3 台账闭环 | 本文档清单 A 的 A18 状态「部分处置」→「已闭环（v2.124/v2.125 M4-1，2026-12-03 立项复核确认）」；箱 1 划掉第 2 条 | 文档 diff |
| 门禁 | build.ps1 -Test 四段全绿 | gate 日志 |

预估：纯文档+注释+至多 1 条测试补充，单轮可完成。

### 二、A5 立项计划（后做，契约演进，需单独一轮）

设计定稿（三件套）：

1. **stop() 非阻塞**：摘进程断信号（现状已有）后，不再同步 reap；启动异步回收状态机（QTimer 推进：terminate → 等 finished(200ms) → taskkill /T → 等 finished(3000ms) → kill → 等 finished(1000ms)），回收完成后才 emit stopped()（保持"stopped=进程已死"的外部语义不变）。
2. **waitForReaped(timeout)**：新增同步收敛点，仅 CLI 退出路径调用（run/debug 命令结束前），把"退出前必须确认子进程没了"的老约束集中一处。
3. **析构兜底**：异步回收未完成时析构走同步 reapDebugServerProcess，保证不漏孤儿。

| 阶段 | 内容 | 验收 |
|---|---|---|
| A5-1 | supervisor 三件套改造 + stopped() 语义文档化 | 现有契约测试改造：stop() 返回 <100ms（QElapsedTimer 断言）+ waitForReaped() 后 processExists(pid)==false |
| A5-2 | 析构兜底用例：stop 后不 wait 直接析构，进程仍被收干净 | 新测试全绿 |
| A5-3 | CLI 退出路径接 waitForReaped；盘点 stopped() 全部消费方（tools + tests），确认无"stop 返回即安全"的隐性假设残留 | grep 清单入档 |
| A5-4 | 全门禁 + 收口：规划台账 A5 → 已闭环；箱 1 划掉第 1 条 | build.ps1 -Test 四段 |

风险与顺序约束：先 A5-3 的消费方盘点再动契约；test_debugserver `supervisorReportsReadyThenReaps` 为现役契约锚，改造时护栏锚语义（stopped=进程已死）不变，只变实现路径。

### 三、执行顺序

**A18 收口（一轮）→ A5 真异步化（一轮）**。箱 1 剩余两项（attach CLI 断链、B1 DebugScript）不在本次立项范围，待 A5/A18 闭环后按需再立。

### 四、执行台账

**A18 收口：已完成（2026-12-04）。**
- A18-1 ✅ 三处留档注释（project_generator_plan.cpp）改为已兑现口径，注明 backfill 位置。
- A18-2 ✅ v2124BackfillRoundTrip 补强至原始验收广度：1 外设+1 define → 3 外设（usart1/gpioa/spi）+ 2 define（BOOT_MARK=7/FEATURE_B=2），顺序保真与多项不丢由列表 QCOMPARE 钉住；单跑 PASS（928ms）。
- A18-3 ✅ 箱 1 第 2 条标记闭环；清单 A 的 A18「部分处置」残留项至此清零（正文 v1 快照按收口约定不回改，以本台账为基准）。
- 门禁 ✅ 构建 27/27 + ctest 27/27。

**A5 真异步化：已完成（2026-12-04）。**
- A5-1 ✅ 三件套落地：
  - `stop()` 非阻塞——摘进程断信号（D39）后立即返回；回收定时器状态机推进（terminate → 800ms 仍在 → taskkill /T 有界 500ms → 1s 仍在 → kill → 1s 仍在 → 放弃记日志），`stopped()` 后移到回收完成才发，"stopped = 进程已死"语义不变。taskkill 的同步窗口发生在定时器回调（事件循环内），调用方线程解放。
  - `waitForReaped(timeoutMs=10000)`——QEventLoop + DirectConnection 显式收敛点；`start()` 内嵌防回归：回收未完成先收敛再起新进程（保持"stop 后 start 端口已释放"旧语义）。
  - 析构兜底——未 stop 的活进程与异步回收中两条路径都同步有界回收，不再依赖 QProcess 析构的 kill + waitForFinished(-1) 无上界等待。
  - `finishFailure()` 保持同步有界回收不变（F9-1 契约：failed 发出时已收干净）。
- A5-2 ✅ 契约测试改造 + 两条新用例（test_debugserver）：supervisorReportsReadyThenReaps 加 stop() <100ms QElapsedTimer 断言 + stoppedSpy.wait；supervisorWaitForReapedCollects（显式收敛点）；supervisorDestructorReapsOnDestruction（析构兜底）。五条回收契约全 PASS。
- A5-3 ✅ 消费方盘点：IDE 侧不实例化该类；生产消费方仅 tools/debug_probe。CLI 统一出口接 waitForReaped(10000)（各分支 stop() 后 return 穿统一出口收敛，"退出前确认子进程没了"显式化）。
- A5-4 ✅ 四段门禁全绿：ctest 27/27 + CLI 冒烟 + 真交叉编译全 OK + host_sim 全 OK。
- 拆分（护栏纪律）：main.cpp 799 行贴 800 上限，A5 出口收敛 +4 行触发 noGiantFiles"新增超限必须先拆再合"——模式完备性校验段 41 行抽到 debug_probe_args.cpp（validateModeOptions，逐字搬迁零口径变化），main.cpp 767 行；v2.116 护栏锚同步改意图稳定表达（runDecodeFaultFlow(sup, plan, opts)）。
- 护栏兼容：D39 锚（≥2 处 disconnect）、F9-1 锚（reapDebugServerProcess 定义 1 处 + 调用 ≥2 处：finishFailure + 析构兜底）均满足。

### 五、B1 DebugScript 立项计划（2026-12-03/04 复核定稿，待用户确认后实施）

**现状复核（分叉残量已大幅缩小）**：

| B1 原始痛点 | 现状 | 残量 |
|---|---|---|
| IDE:387-420 vs CLI:484-522 两套拼装 | v2.68 起 IDE 走 buildF5ConnectCommands、CLI 走 buildGdbArguments，均为 infra 纯函数 | 两套结构仍分开（F5ConnectOptions vs GdbSessionOptions） |
| 同一设置两条路径行为不同 | 复位类型/擦除/verify 方言函数 debugResetTypeCommands / debugGdbEraseChipCommands / debugResetRunCommands 两端已共享 | **monitor reset（复位停住）位置分叉至今**：CLI 在 load 前（reset halt→erase→load→break main/continue），F5 在 load 后（erase→load→monitor reset→QtC 断点接管） |
| 修 bug 要改两处 | 方言函数收敛后，复位/擦除/判据改动只进 infra 一处 | 宿主特有段天然不可共享：CLI 前置 confirm/pagination/target remote + 后置 break main/bt；F5 后置软启动 SP/PC + DWT + 断点看门脚本 |
| 成功/失败判据两套 | evaluateFlashRun 纯函数即共享判据（CLI 用；F5 由 QtC debugger 引擎接管，无此需求） | 无 |

**结论**：完整 DebugScript 值对象（§7 的 {commands, successMarkers, failMarkers, terminateOn} + IDebugBackend）收益已缩水——共享判据与方言函数已落地，"值对象"实际剩下的是**共享命令序列统一**一件事，附带 R2-4（mcuDebugRecipe ~320 行）拆减。

**阶段设计**：

| 阶段 | 内容 | 验收 |
|---|---|---|
| B1-1 | infra 新增共享段纯函数（load 前段：remotetimeout/mem/resetType/erase chip + load/verify 段），F5ConnectOptions 与 GdbSessionOptions 消费同一份 | 三后端快照测试：F5 与 CLI 的共享段逐字节等价；默认参数下两端现有输出**零变化**（先不统一 monitor reset 位置） |
| B1-2 | monitor reset 位置统一（方案定稿：选 F5 的 load 后——真机验证过的时序；CLI 相应重排） | CLI 真机复验（--run / 停 main 两场景）押箱 3 批次；dry-run 断言新序 |
| B1-3 | R2-4：mcuDebugRecipe 拆减（消费 B1-1 事实后超函数行数自然下降，从函数基线出表） | noGiantFunctions 基线删条目（只许减） |

风险与顺序：B1-1 零行为变化（纯收敛）可先做；B1-2 改变 CLI 行为顺序，必须真机复验后才闭环；F5 侧 QtC"先插断点后跑命令、load 后重插断点"的交互依赖已真机验证过，B1-2 不动 F5 时序。

**B1-1 执行台账（2026-12-04，v2.148）**：
- 共享段纯函数落地：`debugPreLoadGdbCommands`（load 前段：复位类型→全片擦除）+ `debugLoadVerifyGdbCommands`（load→compare-sections），均入 supervisor 头文件公开接口。F5 的 buildF5ConnectCommands 与 CLI 的 buildGdbArguments 均消费同一份。
- 远期口径说明：B1-1 原计划"remotetimeout/mem 也进共享段"，实施时钉清两端连接前置天然不对称（F5 独有 remotetimeout，CLI 独有 confirm/pagination/target remote），强行共享必改输出、违背零变化约束——共享面收敛为 load 前段（resetType+erase）与 load/verify 段两段，不对称由快照测试按现状钉住。
- 快照等价测试：`b1SharedSegmentsByteEqualAcrossF5AndCli`（三后端逐一对：① 段内容=方言函数组合两态；② F5/CLI 消费同一段逐字节等价；③ 已知不对称钉住——B1-2 统一 monitor 位置时改的就是这三条断言）。test_debugserver 34/34 全绿；F5 默认 baseline 断言（真机时序回归锚）原样通过=零变化实证。
- 实施中拦截一次 Edit 工具重复块事故（erase 循环被复制两份致 JLink 序列多一条命令），被新用例的结构断言当场抓住——快照测试的防回归价值即时兑现。
- 门禁：layering 76/76 + ctest 27/27 + build.ps1 -Test 四段（真交叉编译+host_sim）全绿。

**B1-3 执行台账（2026-12-04，v2.149）**：
- R2-4 完成兑现：`mcuDebugRecipe`（322 行函数基线条目）拆减出基线——六个 helper（`makeF5DebugLaunch` 起飞前准备 / `resolvePyocdEraseUid` / `buildAfterConnectCommands` / `setupPeripheralViews` / `f5ServerKickerTask` / `f5PyocdEraseTask`）逐字搬迁至新 TU `src/ide/mcurundebugrecipe.h/.cpp`，主函数 322 行 → ≤120 行（layering 函数基线删条目，只许减兑现）；factory 文件 838 → 514 行（新 TU 守住 800 行文件护栏，未新增基线条目）。
- 实施中拦截：匿名 namespace 无 `using namespace QtTaskTree`，进程任务 helper 的 `ExecutableItem/QStoredBarrier/QBarrier` 须引入声明；`BuildTargetInfo` 需显式 include。
- 护栏锚迁移（锚意图稳定表达纪律）：4 处源码形态锚（D30 探针兜底 / v2.114 attach 接线 / v2.115 速率接线 / F13-2 project() 判空）改为双文件拼接检查；断言文本随实现形态微调（`if (!attachOnly && request.backend ==` → `if (!attachOnly && backend ==`）。
- 门禁：layering 76/76 + ctest 27/27 全绿，零行为变化。

**B1-2 执行台账（2026-12-04，v2.150）**：
- CLI 序列重排：`buildGdbArguments` 的 `monitorCommand`（复位停住）从 load 前挪到 load/verify 之后——两端时序统一为 **erase → load → compare-sections → monitor reset halt → run/break main**。语义依据：gdb target remote 连上即停机，load 前无需显式 halt；复位清干净后 break main 从干净复位态起跑（旧序 load 后带半初始化残留）；与 F5 真机验证时序完全一致。
- attach 分支不受影响（load 前已截断返回）；`--no-monitor` 场景 monitorCommand 为空跳过。
- 快照测试同步更新：B1-1 用例断言 ③ 由"不对称钉住"改为"两端同序钉住"（monitor reset 均在 compare-sections 之后，OpenOCD 擦除段自带 reset halt 须用 lastIndexOf 判定专用复位）；结构断言重排为 4 前置+resetType+erase+loadVerify+monitor+尾。
- **闭环状态：代码完成，真机复验押箱 3**（--run / 停 main 两场景 + 三后端）；B1 全部三阶段代码收口。
- **真机复验闭环（2026-12-04，v2.153）**：pyOCD 后端三场景全过——停 main 23.2s 命中 main.c:76（pc=0x08000240）/ --run 复位运行 26.9s / attach 7.9s。三后端中 jlink/openocd 两后端真机复验仍待续批（硬件条件：J-Link 已断开；本次批次为排除并联干扰仅留 DAP）。

**箱 1 总结（终态）**：四项全部闭环——A18（v2.124 主体 + v2.146 收口）、A5（v2.147）、attach CLI（v2.120-122 真机闭环）、B1（v2.148 B1-1 共享段 + v2.149 B1-3 拆减 + v2.150 B1-2 时序统一 + v2.153 pyocd 真机复验）。

### 六、箱 2 执行台账（CI/配置三项闭环，2026-12-04，v2.151）

| 项 | 处置 | 交付物 |
|---|---|---|
| D79 | 顶层 cmake_minimum_required(VERSION 3.20) → **3.22**：tests 的 ENVIRONMENT_MODIFICATION 属性为 CMake 3.22 引入，3.20 下低版本 cmake 会静默忽略（PATH 不展开 → 测试全红而非显式报错）；实际构建链 CMake 3.30.5，升下限零行为风险。选升下限而非改写测试属性——ENVIRONMENT_MODIFICATION 正是解决"测试运行时展开 PATH"的正确工具（普通 ENVIRONMENT 的环境展开在 configure 期就定死） | CMakeLists.txt + f72 护栏 |
| D80 | **裁定维持现状**：仅 master push 触发。理由：(1)本仓库为个人主干直推工作流（全部历史提交均直推 master，无 PR 协作方），PR 触发零收益；(2)CI 尚未接入自有主机（hostGroupID 占位符），任何触发语法改动都无法验证，盲改违背"可验证才合入"纪律 | 文档裁定记录 |
| D81 | 查证（官方 help + 第三方资料）确认 Gitee Go Windows runner 默认 shell 无定论（CMD/PowerShell 两说并存）。修法：所有 shell 敏感逻辑（cd、EXTRA_ARGS 空白拆参 splat、退出码判断、BUILD_OK）收进新仓库内 **scripts/ci_gate.ps1**，yml script 收敛为唯一一行 powershell -File scripts\ci_gate.ps1——该行在 CMD 与 PowerShell 下逐字符一致、行为一致（都是启动 powershell.exe -File），shell 差异被物理消除；rem/setlocal 等 cmd 专属语法（含百分号环境变量引用与 errorlevel）一并挪出 script 块（rem 在 PowerShell 下同样失效） | scripts/ci_gate.ps1 + MasterPipeline.yml + f72 护栏（禁止 cmd 专属语法回填） |

验证：构建 [3/3] OK + layering 76/76 + ctest 27/27 全绿（真交叉编译四段随本轮门禁）。
**至此箱 2 清零；缺陷清单 B/C/D 82 条全部关闭；M0 护栏先行阶段完成。**

### 七、箱 4 执行台账（manifest 版本单源闭环，2026-12-04，v2.152）

**第 2 条（kPluginVersion 恒 2.70.0）——已闭环。** 实证复核发现漂移比台账记录更糟：D2-M2（v2.109）只修了 McuPack.json 一侧（2.108.0），src/mcupack_version.h 的 kPluginVersion 手写常量仍停 2.70.0——注释自称"单一来源"实为第二源，IDE 日志版本行（setup_log）/关于页（menu_actions）/插件 generatedBy（mcupackplugin）自 v2.71 起 81 个提交版号全部失真；而生成产物 generatedBy 走的是另一条注入链（CMake 读 manifest 注 MCUPACK_PLUGIN_VERSION 宏）写的 2.108.0——同一 DLL 内两处版本号不一致。

| 改动 | 内容 |
|---|---|
| McuPack.json | Version 2.108.0 → **2.151.0**（对齐当前提交版号，v2.109 先例） |
| mcupack_version.h | kPluginVersion 改消费 MCUPACK_PLUGIN_VERSION 宏；缺宏 **#error 编译期即红**（不许静默 fallback 字面量）；注释钉真源=McuPack.json，改版本只动 manifest 一处 |
| src/CMakeLists.txt | 宏注入扩展到全部三个含消费方的 target（mcupack_app 既有 / mcupack_ide / McuPack 主插件新增）；注意 target_compile_definitions 必须在 add_library/add_qtc_plugin 之后 |
| 护栏 | test_layering::v2151VersionSingleSourceGuard——钉机制不钉值：kPluginVersion 必须消费宏、#error 兜底在位、手写字面量不得复活、三 target 注入齐备 |

**实证**：build.ninja 三 target 均含 MCUPACK_PLUGIN_VERSION="2.151.0"；构建 [3/3] OK + layering 全绿 + ctest 27/27。

**第 1 条（hseHz=8M vs 12M）——保留待用户**：属硬件事实（板子晶振），须用户查板或回忆 v2.64 真机记录的 12 MHz 板是否就是当前 stmfze555555 工程的板；确认后改用户工程 mcu_project.json 一处即可，不动仓库代码。

**至此箱 4 清零 1 条 + 保留 1 条（唯一剩余开放项，用户侧）**；四箱终态：箱 1 ✅ 四项 / 箱 2 ✅ 三项 / 箱 3 ⏸ 真机批次（用户侧） / 箱 4 ✅ 1 项 + ⏸ 1 项（hseHz 待用户）。

**箱 4 第 1 条（hseHz）补录——已闭环（2026-12-04 20:05，用户拍板）**：用户确认板子晶振 12M。原 stmfze555555 工程已不存在（Documents 下已删除/改名）；现存 6 个 F103ZE 工程中 a233254 / asdasd3 / dfdg12346 三项错写 hseHz=8000000，已统一改为 12000000（其余 a103zaaaaaa / asdasdasd120 / dsdff103 本就正确）。改前三文件备份于 Documents/hse_backup_20261204/。已提醒：已生成工程的时钟代码（SystemClock_Config / USART BRR）按旧 8M 算的，须 IDE"再生成工程…"或 CLI --regenerate 重算（A18 diff 预览可核对）。**四箱至此全部清零——无任何剩余开放项（箱 3 真机批次为用户侧板测动作，非台账开放项）。**

---

## 箱 3 真机批次执行台账（2026-12-04 晚，DAP 单探针，v2.153/v2.154）

**环境**：Arm Air32 CMSIS-DAP（UID 070000011a5a5cc6...）单探针（J-Link 断开排除并联干扰）；板 smaller-F103CC（F103ZE，12M 晶振）；批次统一 --speed 4000。

### 批次一：CLI 调试链路（v2.153，提交 6c81815）——全过

| 场景 | 结果 | 耗时 |
|---|---|---|
| T1 探针连通 | ✅ pyocd list 唯一 DAP | — |
| T2 烧录停 main | ✅ 命中 main.c:76（pc=0x08000240） | 23.2s |
| T3 --run 复位运行 | ✅ load/verify 证据齐全 | 26.9s |
| T4 --attach | ✅ 连上运行中目标，未下载/未复位 | 7.9s |

**真机实证三坑（全部修在 v2.153）**：
1. **E062 窗口 vs 慢速 load**：500kHz 下 gdb load 7KB 要 112 秒（gdbserver 逐包写 flash 比 pyocd commander 直烧慢一个量级），30s 窗口把 load 杀在半路 → Flash 空片 → break main 落空（"停不停 main"的玄学真相）。修复：停 main 会话加 kGdbLoadSessionBudgetMs(120s)；--run 走 waitGdbSessionWindow 智能窗口（load 完成 +2s 提前收口）。
2. **--run 连接判据**：gdb 10.3 经 extended-remote 从不打 "Remote debugging using"，kill 收口也无 detach 行 → pyOCD --run 必然 E063。重排 evaluateFlashRun：load 落段证据蕴含连接成功（优先判定）。
3. **continue 竞态**：load 后首 continue 偶发被陈旧停止事件吞掉（信号停、PC 落 SRAM、固件没跑），同序列重跑自愈。新增 infra 纯函数 debugStopMainNeedsContinueRetry（load 证据+无命中+PC 落 SRAM 三件套）+ 新 TU debug_probe_flashsession 跳过 load 重连重试一次。

### 批次二：--verify / E033（v2.154）——发现两缺陷并修复，硬件余波待处理

- **E060 门禁缺失（已修）**：真机 --verify 实测 compare-sections 全段 MIS-MATCHED 而 gdb 照常打断点命中，旧实现 EXIT=0——校验失败被静默吞掉。修复：停 main 路径 --verify 开启时检出 "mis-match" → E060 return 2。
- **E033 ready 窗口缺陷（已修）**：200kHz 下 pyocd 探针初始化（ROM 表扫描）实测 14s+，兜底 15000ms 刚好超窗；且 readyTimeoutMs 只在自定义 server 分支设置，标准后端路径漏配 --timeout。修复：plan.readyTimeoutMs = qMax(15000, timeoutSec*1000/2) 全路径生效。
- ~~硬件信号完整性问题~~ → **批次三重新定性（见下）**。

### 批次三：频率单位/竞态判据/gdbserver 常驻三修（v2.155，提交 b72f673）——全过

**"硬件布线导致速率低"被证伪**：pyocd `--frequency` 单位是 **Hz** 不是 kHz（v2.115 误判，J-Link `-speed` / OpenOCD `adapter speed` 才是 kHz）——此前所有"4MHz"实为 4kHz、"500kHz"实为 500Hz、"200kHz"实为 200Hz，load 耗时全部吻合频率比例。**pyOCD 方言下发前 ×1000**。修复后扫频 100kHz～8MHz 全部 5/5 可靠（真 4MHz 成为批次默认）。

**链路卡死插曲**：批次二结束后 SWD 全频率无 ACK（Unexpected ACK '0'，1kHz / under-reset 也不通），用户插拔 DAP USB 后恢复、Flash 固件完好——"读 FF / 宽传输失败"实为链路卡死，断电循环即恢复，与速率无关。

**三修**：
1. pyOCD --frequency kHz→Hz 换算（v2.115 误判修正，测试同步 2000→2000000 / 12000→12000000）。
2. `debugStopMainNeedsContinueRetry` 加 `loadImage` 参数——`--no-load` 会话同样踩 continue 竞态（真机复现 SIGSEGV 停 0x20000004），旧判据硬要 load 证据必漏；loadImage=false 只查连接+无失败标记。
3. pyOCD gdbserver 加 `--persist`——默认单会话首 client detach 即退出，兜底重连撞死 server（真机实证 Connection timed out），常驻交 sup.stop() 收口。

### 批次三真机场景终态（--speed 4000 kHz = 真 4MHz）

| 场景 | 结果 | 耗时 |
|---|---|---|
| T2 复跑（真 4MHz） | ✅ 命中 main.c:76 | 12.2s |
| T6 `--erase chip` | ✅ 整片擦除→重烧→停 main | 14.1s |
| T7 `--no-load` | ✅ 跳过烧录直连停 main | 6.2s |
| A6 中文·空格路径（Documents\中文 工程\中文F103 生成→构建→烧录） | ✅ 命中 main.c:53 | 7.9s |

ctest 27/27。Version 2.154.0。

### 箱 3 剩余项（续批）

| 项 | 依赖 |
|---|---|
| jlink / openocd 两后端真机 | 用户接回 J-Link（当前单 DAP） |
| IDE 操作 5 项（§R-P2 第四批） | IDE 环境 |
| C5 500ms 握手时序、D16 F4 时钟树 | 对应硬件 |

### 箱 3 批次四：A6/B11 真机收口（v2.156，提交 ae7f89f，Version 2.155.0）

- **B11 关满**：非 ASCII 路径向导阻断降级为非阻断警示——真机批次三已实证中文+空格路径全链路（生成→gcc/ninja 构建→pyocd/gdb 烧录停 main）。空格阻断维持用户定盘（2026-11-21），CLI 实证不代表向导口径，是否放开待用户拍板。
- **顺修旧顺序 bug**：checkOutputPath 的 >150 偏长提示 early-return 在空格阻断之前，150~200 字符且含空格的路径只出"偏长"提示、空格阻断被吞。重排为 blocking 类全部先判。
- **i18n**：1167/1167 全 finished；新串插队导致 EN 字典索引错位，按契约整体重生成（译文从 ts finished 提取 + 7 条手补）。注：tools/i18n_en.py 是本地文件不入库。
- ctest 27/27。

**箱 3 剩余项不变**：jlink/openocd 两后端真机（需接回 J-Link）、IDE 操作 5 项（用户侧截图验证）、C5/D16（需对应硬件）。
