# Qt Creator 单片机（CMSIS-Pack）插件开发规划

> ⚠️ **状态权威（2026-12-18 起）**：本文件是**历史快照 + 设计决策依据**（正文停在 v2.70 时代），**当前状态 / 版本 / 测试数字一律以仓库根目录 `McuPack规划书_2026-12-18基线.md` 为准**（基线 v2.197.0，双 IDE 20/21）。下方所有"版本校正 / 进度"表述均为当时的历史记录，不代表现状。

> **版本校正（2026-11-18）**：源码 `src/McuPack.json` 的 manifest 版本仍为 `2.70.0`；但 v2.70（`053f038`）之后仓库已追加 **11 个提交**（`5effabd` ~ `a1c99c7`），内容为 L4 IDE 实测缺陷修复（分区增删移 / 升级预览 / CMake 缓存自愈 / 原生 RC 清理 / RWX 静音 / 存量迁移）与 OTA 运行侧 v2（表 48B + attempts、自动回退、App confirm/switch）。提交口径出现 **v2.72**，但**未做正式版本号提升**，故下文「v2.70」是最后一次正式版本记录，不是当前代码基线。实际代码基线以 §15.4 E.4 为准。**OTA v2 真机三项已于 2026-11-18 通过**（DAP@Air32F103xE/ZET6 兼容板；切镜像 / 3 次失败自动回退 / App confirm+switch_to，均以 PC 落点 + 表读回判定），详见 README 当前状态行与 `.workbuddy/memory/2026-11-18.md`。
> 版本：v2.70（**评审 A7/A19 处置 + 真机验收手册**——定盘见 §6.6.16；①A7：`mcurunconfigurationfactory.cpp` 的 `python exec(open(r'%1', …))` 内插路径，遇单引号（O'Brien）/ 反斜杠 / 换行会断句且 watcher 静默失效 → infra 新增 `pythonPathLiteral` / `buildGdbPythonScriptCommand`，把路径编成纯 ASCII 十六进制由 Python 自己还原，F5 注入改调纯函数并补 `QFileInfo::exists()` 校验 + 明确提示；`test_debugserver` +1 例（6 组恶意路径 / 逐字节还原 / 单行约束 / 防内插回归）。②A19：`toU32` 把 `-1` / `"abc"` / `1.5` / 超 quint32 静默变 0，`stackSize=0` 进 ld → 运行期 HardFault → 新增 `readU32Field(U32FieldSpec)`：缺键走 default 兼容旧工程，显式值必须整数且落在字段区间，非法当场报 `link.stackSize` 人话；`test_generator` +1 例（合法回归 / 缺段兼容 / 0 合法语义 / 8 组非法值）。③A4 同类残留：CLI 4 处 `fromLocal8Bit(readAllStandardOutput())` 改为 `decodeProcessOutput()`（逐行 UTF-8 优先、非法行回退本地代码页，末尾无换行不丢），含 `--run` 路径要进 `evaluateFlashRun` 的那处；`test_debugserver` +1 例。④**真机验收手册**：A2/A3/A5 剩余项全部卡在"三后端 gdbserver 断连时是否真 resume"这一个事实上，无板子不盲改 → §6.6.16.2 给出测试固件、5 步操作、观测→代码决策判定表与三后端记录模板；⑤处置台账见《源码评审与重构规划 v1》附录 E）→ > 版本：v2.69（**评审 A4/A5 处置：调试服务器日志解码 + 回收链有界化**——定盘见 §6.6.15；①A4：`infra/debugserver` 新增 `splitCompleteByteLines`（字节层按 `\n` 攒完整行，防 `QProcess` 分块把 UTF-8 汉字劈成两半）与 `decodeServerLine`（严格 UTF-8 往返校验，非法序列回退本地代码页、只在首次提示用了哪个解码器），`pumpOutput` 不再 `fromLocal8Bit` 硬解 `PYTHONIOENCODING=utf-8` 的输出，中文路径 / pyOCD 中文错误行不再乱码；`test_debugserver` +2 例（跨块拼行 / GBK 回退 / ASCII / BOM / CRLF / 多行尾巴）；②A5 **重新定性**：回查确认 `DebugServerSupervisor` 只在 CLI 与测试里实例化，IDE 的 F5 由 QtC 自管 server，评审所说"停止冻结 GUI"的前提在当前代码里不成立，但 `QProcess::execute(taskkill)` 无超时 + 三段 `waitForFinished` 累计 6 s 确实拖慢 CLI 退出 → 改成有界回收（taskkill 500 ms + 800/500/300 ms，总 ≤2.1 s），**保留同步回收契约**防孤儿进程，台账如实记部分处置；③处置台账见《源码评审与重构规划 v1》附录 E）→ > 版本：v2.68（**评审 A3 处置：F5 调试设置不再说谎**——定盘见 §6.6.14；①`timeoutSec` 真接线：F5 连接命令序列抽成 infra 纯函数 `buildF5ConnectCommands` + `clampRemoteTimeout`（0/负数回落 30、合法值钳 [1,600]），替掉硬编码 `set remotetimeout 30`，复位类型/擦除/校验一并收进同一份事实；`test_debugserver` +1 例含**逐字节回归基线**（默认输出与 v2.67 完全一致，改超时只动第一行），真机验证过的 load / 复位时序不因重构悄悄变；②`runAfterFlash` 不再静默忽略：F5 遇到「复位运行（纯烧录）」给显式冲突指引，Run 页 tooltip 写明只对 CLI / 菜单烧录生效，**真接线依赖未真机验收的 breakOnMain / resume 语义，留项**；③`freezeWatchdog` 三后端均未接线 → Settings 复选框置灰 + tooltip 说明，值仍读写保留兼容；④不支持矩阵与边界分析见 §6.6.14，处置台账见《源码评审与重构规划 v1》附录 E）→ > 版本：v2.67（**评审 A2 处置：`mcupack_debug --run` 复位运行不再必然超时**——定盘见 §6.6.13；①`infra/debugserver` 新增纯函数 `evaluateFlashRun`（成败只看 gdb 输出证据：`Remote debugging using` + `Loading section`/`Transfer rate` + 无失败行；`MIS-MATCH`/连接断开/`Error writing` 一票否决，证据不足报人话绝不静默成功）与 `flashRunGdbWaitMs`（3~8 s 攒输出窗口，默认 30 s 不再白等）；②CLI 判据从「gdb 进程正常退出」改为「load/verify 输出证据」，复位运行时超时属预期不再 `return 3`，kill 后补读 stdout 防丢最后一批；③**三后端方言命令序列本版不动**（`monitor reset 0 + continue` 等原样），去掉阻塞式 `continue` 要真机验 `monitor go`/`detach` 的 resume 语义，留下一版；④`test_debugserver` +1 例（成功 / --no-load / MIS-MATCH / 连接断开 / 空输出 / 源码 warning 不误伤 / 等待窗口边界）；进度台账见《源码评审与重构规划 v1》附录 E）→ > 版本：v2.66（**M45 补全：串口时间戳 + 拔出探测补强**——定盘见 §6.6.12；①工具行「时间戳」复选框（默认关，`serial/showTimestamp` 记忆回填）：文本模式每行行首 `HH:mm:ss.zzz `（戳值=flush 时刻，30ms 攒批内同戳接受）、HEX 每批首行一戳，只在显示时加不进缓冲、不重排历史；②修 v2.65 真机验收发现的「拔 CH340 窗格毫无反应」：Windows 对 USB CDC 静默移除不发 ResourceError（无挂起读写就没有失败事件），QSerialPortLink 连接中启 1s QTimer 轮询端口名单，消失=`errorOccurred(「串口设备已消失（已拔出）」)`+close；ResourceError 迟到回声防重复护栏；test_serial_pane 9→10 例）→ > 版本：v2.65（**M45 后半：串口诊断与健壮性**——定盘见 §6.6.11；QSerialPort 错误逐码映射中文 `serialErrorText`（未知码带原话兜底）+ 读/写 IO 错同参数自动重连一次（ISerialLink 新增 `noticeOccurred` 信号，成功「已自动重连」人话提示、失败走拔出收口）；「MCU 串口」窗格 30ms 批量上屏（QTimer 单发 debounce，bytesReceived 只攒 m_pending 不画，参考 smalleryuan/serial-port 同参）；工具行加文本/HEX 显示模式（HEX 两位大写空格分隔、不走行缓冲，切换落档 `serial/lastDisplayMode` 重建回填、不重放历史）；窗格内灰色状态行 `[已连接 COM5 @115200]`/`[已断开]`/`[连接失败：…]`/`[串口错误] …`；test_serial_pane 4→9 例。实测坑：测试断言中文必须 `QStringLiteral`——`QLatin1String("中文")` 在 /utf-8 下按 Latin-1 逐字节映射，与运行时 UTF-16 永不相等）→ > 版本：v2.64（**M45 串口 printf 终端（首版）**——定盘见 §6.6.10；输出窗格新增「MCU 串口」（Core::IOutputPane，与编译输出并列，工具行内置窗格顶部）；串口底层 QSerialPort（ReadOnly 8N1），QtC bin 缺 Qt6SerialPort.dll → 仓库备件 + setup.ps1 自动部署；infra/serial 的 ISerialLink 抽象 + FakeLink 注入，CI 无真 COM 也能断言；行缓冲攒到 '\n' 才上屏（UTF-8 跨 readyRead 拼行、剥 CR、无换行 4KB 保尾）、回显环形 20000 块；端口/波特率记忆 SettingsStore（serial/ 分组）；test_serial_pane 四例，IDE 库测试链 mcupack_ide+mcupack_ui 且 QtC bin/plugins 运行期追加 PATH 尾部（QtC 自带 Qt 6.11.2 不能压过编译用 6.11.3）；门禁 ctest 17 组 + 真编译 18 组 + host_sim 全绿）→ > 版本：v2.63（**M49 C++ 工程变体（全模板覆盖）**——定盘见 §6.4.6；向导/设置加「语言」下拉（默认 C，`gen/language` 持久化）+ mcu_project.json 落 `language`；`--cpp` 时仅 main 换 `.cpp`（单 target `src/user/main.cpp`，多 target boot/app 同步），project() 开 `C CXX`、用户区 glob 加收 `*.cpp`（.c 并存混编），startup/system_clock/syscalls 等生成物保持 .c；四套 main 模板 + boot 样板 + host_sim 桩头的跨文件符号声明区统一包 `#ifdef __cplusplus extern "C"`——`SystemCoreClock`/`SystemClock_Config`/`g_mcupack_clock_failed`/`mcupack_uart_baud` 全在 .c 侧定义，不包就 undefined reference；工具链文件 CXX flags 补 charset 对齐（-fno-exceptions -fno-rtti -fno-use-cxa-atexit 与 gnu++17 原已就位，`__libc_init_array` 与 ld `.init_array` KEEP 自 v2.31 起就位）；host_sim 对 main.cpp 用 /TP 编 + /ALTERNATENAME 把 mangle 的 mcupack_app_main 指回 C 名（sim_main.c 按 C 名调用）；门禁 ctest 16 组 + 真编译 19 组（新增 reg-cpp 36.8 KB / hal-cpp 96.9 KB）+ host_sim 含 C++ 变体全绿）→ > 版本：v2.62（**M48 调试期外设冻结：SystemInit 末尾无条件注入 DBGMCU 冻结位**——定盘与实现见 §6.4.5 M48 定盘段；修「断点一停核心 IWDG/WWDG 照跑几毫秒就复位，被误判调试器坏了」：F1 四位全在 `DBGMCU->CR`（IWDG/WWDG/STOP/STANDBY），F4 看门狗两位在 `DBGMCU->APB1FZ`、低功耗两位在 CR；位只在调试器在位时生效，正常运行零影响，故不做运行配置开关；host_sim 新增 dbg-freeze 场景断言四位，test_core_profile 四处断言（F1 reachable/fallback、F4 reachable/fallback），门禁 16 组 ctest + 17 组真编译全绿）→ > 版本：v2.58（**M70-④ OTA 第二期：boot+app 单工程多 target 一次成链**——定盘与实现见 §6.4 里程碑表 M70-④ 行及定盘段；触发=布局含 BOOT+恰两 App；src/boot/ 与 src/app/ 两套源码目录，顶层 CMakeLists 三目标 boot.elf / app_a.elf / app_b.elf（同一份 app 源码各链一次，链接脚本按分区表生成），objcopy 出三 bin；多 target 模式「启动镜像」下拉禁用；OTA 对话框预填备用槽 bin；真编译门新增 m70-multi-f1 组合；真机一次生成复走六场景）→ > 版本：v2.57（**M68-① 尾款：分区条拖动实时容量 + 启动镜像口径落界面（v2.56 真机验收反馈）**。① `PartitionBar::liveBlocks()`：拖动中按 m_dragAddr 实时推算被拖块与邻接块的 start/size（邻接粘连联动，与 applyEdgeMove/clampAddr 同一几何共识），paint 改用活尺寸视图——容量跟手显示，不再等松手回写表格；② 拖动中绘制跟手容量牌（被拖块 + 粘连邻居实时 KB，深底白字压条顶），窄块标签被省略时也读得到数字；③ 「启动镜像」下拉 tooltip 写清口径：BOOT=本工程是引导（跳转样板+运行期表查询）、App（如 OTA_A）=本工程是应用（代码落该槽，OTA「更新备用槽」烧的就是这份 bin）、单镜像怎么选都一样——真机验收时「boot 引导启动 app 怎么选」「选了多分区 OTA 说没备用槽」两个疑问的答案进了界面。测试：test_partition_page 新增 liveSizesVisibleDuringDrag（真按下拖动断言 liveBlocks 活尺寸 + 松手回写表格契约不变 + tooltip 文案），像素→地址量化按同一几何共识复算期望值）→ > 版本：v2.56（**M70-③ OTA 第一期：经调试探针的 A/B 槽更新（§6.4.5 尾定盘兑现，不改 boot 代码）**。① **domain 纯函数** `domain/rt_table`：`rtCrc32`（反射 poly 0xEDB88320 逐位，与生成器 partition_store.c 的 rt_crc32 同源同值）、`assembleRtRecord(seq, active)` 拼 40 字节记录（magic "MPTR"/version/seq/active[24]/crc 小端，CRC 覆盖前 36 字节）、`decodeRtRecord`（magic+version+CRC 三关，坏槽返回空）、`chooseRtSlots`（seq 带符号差取最新；写槽=最新槽^1，全无效写槽 0、seq=1——防断电不变量与 v2.50 逐字对齐）、`rtSlotSize(deviceName)`（F1 HD/XL/CL 页 2KB：子家族 05/07=CL、尺寸位 C/D/E=HD、G=XL；其余 1KB，与生成器 #if 同条件）。② **探针烧镜像方言进 debugserver 层**：`buildPyocdFlashArguments`（pyocd flash --target… **-a**，实测冻结版 pyocd 无 --address 选项、地址走 -a 或 bin@0xADDR）、`buildOpenocdFlashArguments`（单进程 -f interface/-f target + init/reset halt/flash write_image erase/verify_image/shutdown）、`buildJlinkFlashCommands`+`buildJlinkCommanderArguments`（JLink.exe commander -CommandFile：loadfile/verifybin/exit）+ `resolveJlinkCommanderExecutable`（JLink.exe/JLinkExe，与 GDB server 同口径：显式目录→sdk/jlink→SEGGER 安装根→PATH）。③ **mcupack_debug 扩 OTA 两模式**：`--flash-image <bin> --address <addr>`（不起 gdb，探针进程直写指定地址并 verify；bin 一律按槽基址落位，不信任 bin 内地址）；`--read-memory <addr> --length <n> --out <file>`（复用 supervisor 起 server + gdb batch `dump binary memory`——读运行期表用，三后端统一走 gdb 读，不各自造读方言）。④ **编排** `app/use_cases/ota_slots`：`parseGeneratedPartitionTable` 解析生成物 src/partitions.c（我们生成的固定格式，正则吃 `{ MAGIC, "名", KIND_*, 0x..u, 0x..u }`）、`resolveOtaSlots` 判槽——活动=表记录 active 名（不命中/无表/全无效回落第一个 App，与 boot 跳转样板同语义）、备用=另一个 App、写槽与 seq 由 chooseRtSlots 给；单 App 报「该工程未启用双分区，无备用槽可更新」、无参数区报人话。⑤ **UI**：工具菜单「OTA：更新备用槽…」三步一屏（工程目录预填当前工程 + 选 bin → 检测槽（读参数区 2×槽距，展示活动/备用/表状态）→ 开始更新（烧备用槽 + 拼 40 字节记录临时文件烧进最旧槽）→ 完成「复位后生效，旧槽仍在，异常可回切」）；回滚不另做 UI=互换再执行一次。⑥ 测试：test_domain +5 例（CRC 向量/记录布局与字节序/三关解码/槽选择含回绕/槽距密度位）；test_usecases +2 例（partitions.c 解析/判槽分支）；test_debugserver +3 例（三后端烧镜像参数）。真编译门复用 m68-rt-f1；真机验收（DAP@F103ZET6 切槽/回切/坏镜像回落）留用户配合时执行。）→ 版本：v2.55（**M70-② 过期缓存提示（§6.8.7 远期兑现）+ M70-③ OTA 第一期定盘（v2.56 实现）**。② `PackIndexCache::ageMs()`（缓存 mtime 距今毫秒，不存在=-1、未来=0）+ 纯函数 `formatCacheAge`（<1h 按分钟、<24h 按小时、其余按天，最小 1 分钟）进 infra/pack/pack_index；PackStoreDialog 两处状态栏带出——离线+过期「缓存索引更新于 X 前」、在线重下失败「当前显示的是更新于 X 前的缓存索引」（在线重下成功无需提示；不阻塞、不改变既有自动刷新语义）；test_packstore +2 例（formatCacheAge 九段边界 / ageMs 拨老 25h>24h 且 isFresh=false——QFile::setFileTime 写句柄坑复用）。③ OTA 第一期定盘见 §6.4.5 尾：经调试探针的 A/B 槽更新（烧非活动槽 + 探针写 param 表切 active + 旧槽回滚），boot 内下载器/串口/CAN 留 M70-④。）→ 版本：v2.54（**M70-① 已装 pack 更新提示（§6.8.7 远期兑现，§6.8.3 更新规则不变：仅提示 + 链接，绝不自动装）**。① **对账用例** `app/use_cases/check_pack_updates.{h,cpp}`：`isNewerVersion(candidate, installed)` 纯函数按 `.` 分段**数值**比较（2.10 > 2.9；缺段补 0 即 "2.4"=="2.4.0"；任一段非数字一律 false——宁可漏报不误报）；`checkPackUpdates(packsRoot)` 只对账两份**本地事实**（`InstalledPacks::load` 的 installed.json × `PackIndexCache::load` 的缓存 index.pidx），**全程不碰网络**——离线可查，无缓存/解析失败报人话「先打开 Pack 商店刷新一次」；同一 vendor/pack 取**已装最高版本**对账（版本目录并存），索引更新之 → `PackUpdate{vendor,pack,installedVersion,latestVersion,url,date}`，同 pack 多条索引取更高者；没装过任何 pack = 零更新非错误（installedCount 区分「没装过」与「都最新」）。② **提示 UI** `ui/pack_updates_dialog.{h,cpp}`：清单「vendor.pack：已装 x → 最新 y（日期）」+「打开 Pack 商店…」——`PackStoreDialog` 构造加 `initialFilter` 参数把过滤框预设成首个更新项的 pack 名，商店打开即见目标行（装成功 packsChanged → 提示框 accept 收尾）；菜单「工具 → MCU Pack → 检查 Pack 更新…」（menu_actions 装配，三态：有更新弹清单 / 全最新报「已装 N 个 pack」/ 没装过引导去商店）。③ **resolvePacksRoot 提公共**（原 PackStoreDialog 私有）：**收 `SettingsStore` 而非 EnvironmentOptions**——packRoots()/toolsRoot() 的推导值只有访问器给，`read()` 不推导（v2.33 教训复用），喂 read() 会丢掉未显式配置的默认根；商店与更新检查共用一份 pack 根口径。④ 测试：test_packstore +3 例（`isNewerVersionComparesNumerically` 数值/缺段/非数字段；`checkUpdatesFlagsOutdatedPacks` 过期恰好一条全字段+已最新不提示+索引没有的不提示+并存旧版取最高；`checkUpdatesNeedsLocalFacts` 无缓存报人话/装过没缓存同报/有缓存没装过零更新）。⑤ 实测坑：门禁连续 OOM 的真凶是 **TabletInputService（触摸键盘/手写服务）泄漏 8 GB 提交内存** + 内核侧另漏 ~30 GB（用户进程合计才 16 GB、系统提交 45.5 GB）——提交内存耗尽时 PowerShell 一启动就 `System.OutOfMemoryException`、cl.exe C1060、vcvars 里 vswhere「不是内部或外部命令」（环境块传递坏掉）三症同源；提权 `Stop-Service` + 杀 svchost 后 0.05→7.86 GB，门禁恢复。）→ 版本：v2.53（**M69-② 尾款收口：统一引擎选择器 + mdwpack 无器件包人话提示（§6.8.7）**。① **统一引擎选择器** `infra/net/download_engine.{h,cpp}`：`chooseDownloadEngine(official, mirrorPrefix, expectedSize, aria2Path, toolsRoot, threshold)` 纯函数收口 v2.52 散在两处的判定（expectedSize ≥ 50MB 且 `resolveAria2Executable` 非空 → Aria2 并附解析出的在位路径；否则 QtDownloader——其内部自带 ≥8MB 双连接升级，入口不重复判定；expectedSize < 0 未知大小一律 Qt；threshold 可覆盖默认 50MB），`candidateUrls` 加速前缀候选改写一并返回——调用方不再各自直调；PackStoreTask 在线下载与工具链下载中心 `downloadFile` 共用同一入口。② **mdwpack 类无 `<device>` 包**（驱动/中间件包，商店里存在）：`PdscReader::parse` 不再把「0 器件」当解析错误（无 `<devices>` 段的 pdsc 是合法包），安装照常落库但 `InstallPackOutcome.warning` =「该包不含器件描述（驱动/中间件包），已安装但不会出现在器件向导的器件列表里」——`PackStoreTask` 新增 `warning()` 透传、商店完成提示带出（**不静默**）；本地 pack 扫描（PackLocator 状态列）/ 向导选包（scan_devices）/ 生成器 0 器件拦截同口径报人话。③ **测试与门**：test_packstore +2 例（`chooseEngineBySizeAndAria2`：小包→Qt / 大包+显式在位路径→Aria2 / 显式路径不存在→Qt（短路不落 PATH）/ 未知大小→Qt / 阈值可覆盖 / 前缀改写随 urls；`installDevicelessPackWarns`：装成功+warning+登记齐全），ctest **16 组 16/16**、真编译门 **15 组全绿**。④ 实测坑：机器内存紧张时 MSVC `cl.exe` C1060（堆空间不足）与 `cc1.exe out of memory` 同源——是资源压力非代码回归，重试+降并行即可；build.ps1 真编译步骤限 `--parallel 2`（hal-peri-f4 连续两轮 OOM，编译门要确定性）；`resolveAria2Executable` **显式路径短路**——非空且不在位即返回空，不落 toolsRoot/PATH 探测（测试断言据此设计）。）→ 版本：v2.52（**M69-② 下载加速与健壮性 + 工具链下载中心（§6.8.7 分期第二期）**。① **镜像降级链 + 加速前缀**：`PackDownloader::downloadUrls` 多候选逐源尝试（单源失败换下一源，404 等内容类错误不重试直接换源——实测修正枚举边界：Qt 6.11 内容类错误枚举从 `ContentAccessDenied` 起且**无 Error 后缀**，404 曾被误判可重试白吃 3 次），全部失败错误串按源拼原因（`[host] 原因` 用「；」相连）；`candidateUrls` 纯函数只对 github.com / objects.githubusercontent.com 套加速前缀（前缀本身必须 https、回环 http 留给夹具），设置页「GitHub 加速前缀」输入框——`NetworkOptions.mirror` 从枚举占位改存前缀，老值（auto/official/github-mirror/manual）read() 归零不会误当 URL。② **代理表单**：`NetworkOptions` 补 proxyHost/proxyPort，manual 时显示 host/port 两行（QFormLayout::setRowVisible），映射 QNetworkProxy（none→NoProxy、manual+host/port→HttpProxy、其余走系统默认），修掉 v2.51「manual 落 system」欠账。③ **双连接 Range 续传**：单连接首块到达时判定 Accept-Ranges 且 ≥8MB → 拆前后两半并行（分片流式落 dest.part0/1 QSaveFile；进度按两片之和、大小上限按全文件在 readyRead 把关）；**分片长度不符 / 任一半失败 / 合并失败 → 整体退回单连接重走**（不计最终失败、重给满额重试、不二次升级）；实测修正**分片进度双重计数**（downloadProgress 与 readyRead 会对同一批字节各记一次 → 只信 readyRead 实读字节）。④ **aria2 引擎** `infra/net/aria2_downloader`：RPC 优先（随机回环端口+随机 secret、`aria2.addUri` 一次提交官方+镜像 URL 数组多源同文件、tellStatus 500ms 轮询、完成/出错即杀进程）→ CLI 退化（-x/-s/-c、摘要行 `X.XMiB/Y.YMiB(z%)` 纯函数解析）→ 回退 QtDownloader（调用方只看到「下载失败」）；≥50MB 且 aria2c 可解析（显式路径 → `<toolsRoot>/sdk/aria2/aria2c.exe` → PATH）才启用；URL 一律 QProcess 参数数组、不开 --rpc-allow-origin-all、不监听 0.0.0.0；aria2 tellStatus 的长度字段是**字符串 JSON**（`.toString().toLongLong()`）。⑤ **工具链下载中心** `app/tool_catalog` + `ui/tool_center_dialog`（工具 → MCU Pack → 「工具链下载中心…」）：七工具清单、J-Link linkOnly 仅官网（许可页禁止机器人直下）、GitHub Releases API 查最新（限流 message 报人话、缺 Windows x64 资产报错并清 version）、本地版本探测复用 ToolchainProbe::runCapture / 既有 resolver（gcc 走 -dumpfullversion、extractVersion 抓 x.y.z）、下载走 ①④ 同一套引擎、PackArchive 解压进 tools/sdk（zip-slip 拒绝有判红用例）、离线整页降级「手动安装」不报错不阻塞。⑥ **测试**：test_packstore +4 例（前缀改写 / 降级链换源且 requests==3 / 双连接合并+分片不残留 / 服务器造假回退——夹具扩 404 路径与 206 分片支持）；新 **test_toolcenter 9 例**（aria2 真进程用例在 aria2c.exe 缺席时 QSKIP——插件默认不捆绑 GPL 组件）；ctest **16 组**。⑦ 留 v2.53+：PackStoreTask 的单/双连接判定并入统一引擎选择器、mdwpack 类无器件包的安装提示。**M69-① Pack 在线下载与落库（§6.8 第一期，M69 分期定盘见 §6.8.7）**。① **索引**：`infra/pack/pack_index`——QXmlStreamReader 解析 Keil `index.pidx` 的 `<releases>` 段（vendor/pack/version/url/date；**pidx 不含包大小**，size=-1 时校验链跳过大小比对；缺关键字段条目跳过），缓存 `<packsRoot>/store/index.pidx`，24h 新鲜度按 mtime（Windows 上 QFile::setFileTime 要**写句柄**才拨得动），QSaveFile 原子覆盖。② **下载器**：`infra/net/pack_downloader`——QNetworkAccessManager 单连接（Range 续传留 M69-②），**https-only 强制**（唯一豁免回环 http，给单测夹具留缝），offline 直接拒绝报人话，2GB 上限在 readyRead 前把关（sizeCapHit 主动 abort 不进重试），setTransferTimeout + 网络/代理类错误重试 3 次（404 等内容类不重试），QSaveFile 落盘、进度信号透传。③ **校验链**（F.2 顺序）：大小==索引声明 → PackArchive 可开 → findPdsc → PdscReader::parse（顺带拿 vendor/pack/version 三个落库事实；**pdsc 的 packName 带厂商前缀**，落库目录 `packs/Keil/Keil.STM32F1xx_DFP/2.4.0/`）→ sha256；任一失败拒绝入库且下载缓存即删。④ **落库**：版本目录并存不覆盖（已存在报「该版本已安装」）；`store/installed.json` 读改写 upsert（vendor/pack/version/sha256/installedAt/url）。⑤ **商店最小 UI** `ui/pack_store_dialog`：刷新/关键字过滤/树 vendor→pack→version（大小·日期·状态=已装·可更新·最新）/进度条/「手动 URL…」「从本地文件安装…」兜底（离线用户从第一天可用）；打开即用缓存（离线也展示过期缓存），安装根=第一个存在的 packRoot，否则 toolsRoot()/packs 创建。⑥ **向导接入**：P2 加「在线下载…」，装完 packsChanged() 触发重扫。⑦ **实测坑（QThread + 事件循环）**：QThread 对象本身活在主线程——run() 里 QEventLoop 等 PackDownloader::finished 必须 **QueuedConnection + 线程内 ctx 对象**：直接连接时同步 emit 的 quit() 先于 exec() 而失效（卡死 30s 才被看门狗放行）；用 this 收则 queued 信号投进主线程队列、worker 的循环永远等不到。⑧ **测试**：新 test_packstore 10 例（QTcpServer 同进程本地 HTTP 夹具 + QZipWriter 造坏包；测试里等在线任务**不能 task.wait() 阻塞主线程**——夹具服务器靠主线程事件循环收发），ctest **15 组全绿**、真编译门 **15 组全绿**、host_sim 全过。⑨ **M69-②（v2.52）**：加速前缀/镜像降级链（§6.8.2 全量）、aria2 RPC 引擎、工具链下载中心（§6.8.4）、双连接续传。）→ 版本：v2.50（**M68-③ 运行期分区表：CRC + 双槽冗余防断电，全部真机验收**。① **设计定盘**：运行期表只存「启动哪个 App」一个指针（`mcupack_rt_record_t{magic "MPTR"/version/seq/active[24]/crc32}`，CRC-32 反射 0xEDB88320 无表逐位实现，覆盖前 36 字节），**分区几何仍是编译期事实**（`.partition_table`）——改几何必须同时重烧 boot/app，把几何放进参数区只会引入第三份会漂移的事实；存储在参数区**双槽**（slot_i = param base + i×SLOT_SIZE，SLOT_SIZE = F1 HD/XL/CL 页 2KB、其余 1KB——槽间距=擦除单元，每槽独占一页，擦一槽不伤邻槽）。② **防断电不变量**：读 = 双槽过 magic+version+CRC 三关、seq 取最大（`int32_t` 带符号差比较防回绕），全无效返回 -1 → boot 回落第一个 App；写 = **永远只写「最旧」槽**（best^1，全无效写槽 0），erase→program→读回比对，最新有效槽永不动——写一半断电只伤旧槽，boot 下次复位仍读得到旧表。③ **Flash 钩子分层**：`mcupack_partition_flash_erase/program` 弱符号默认返回 -1（无驱动的家族 load 纯读可用、save 不可用）；F1 家族额外生成 `src/partition_flash_f1.c` 强符号覆盖（KEYR 解锁/PER+STRT 页擦/PG 半字编程/LOCK，位掩码自带——CMSIS 器件头不含外设位定义；F4 走弱钩子仅 store）。有 Param 分区才生成 `partitions.h` RT 段 + `src/partition_store.c`；boot 跳转样板改 `#ifdef MCUPACK_RT_BASE` 时 rt_load 取活动名 → **按名找 App 优先、不命中/无表回落第一个 App**。④ **测试与门**：test_generator 新 slot `runtimePartitionTableStoreF1Flash`（F1 双件收录/F4 只 store+SLOT_SIZE 1024/无 Param 全无且样板有 ifdef 兜底三段）；真编译门加 **m68-rt-f1**（BOOT 16K+OTA_A/B 各 240K+PARAM 16K active=BOOT，26.9KB）共 **15 组全绿**，ctest **14 组全绿**。⑤ **真机验收 DAP@STM32F103ZET6 六场景**（烧 boot+OTA_A+OTA_B 三镜像，参数区全 0xFF；`monitor read32 0xE000ED08` 读 VTOR 为证据——gdb 内存读被 pyocd 映射挡住，改走 pyocd monitor read32）：①无表兜底→OTA_A（VTOR=0x08004000）②烤 slot0（seq=1 active=OTA_B）→改表切镜像到 OTA_B（VTOR=0x08040000）③烤 slot1（seq=2 OTA_A）→双槽 seq 仲裁 OTA_A 赢 ④坏 CRC 覆写槽 0（seq=3）→丢弃回落槽 1（OTA_A）——**断电重试防变砖成立** ⑤**真写路径**：boot main 里临时注入 `mcupack_rt_save("OTA_B")`（仓库代码不动；save 平时不被引用会被 --gc-sections 收掉，属正确行为）→ 板上 F1 驱动真擦槽 0→半字编程→读回→同一次启动 rt_load 读回新表 → 直跳 OTA_B（VTOR=0x08040000）⑥`--no-load` 纯复位复验再次命中 OTA_B main。⑥ 实测方言：冻结版 pyocd gdbserver 无 `--connect-mode` 参数（默认即 halt on connect）、需显式 `monitor reset halt` 才复位（连接本身只停不复位）；pyocd 探针表 GBK 崩溃须全程带 `--uid`。）→ 版本：v2.49（**M68-①② 分区可视化与 Boot/App 分区工程落地，全部真机验收**。① **M68-① 拖动分区条**：新增 `ui/wizard/partition_bar` 自绘控件——Flash 代码区画成一条（磁盘分区工具隐喻），分区块三色区分 boot/app/param、空隙灰色，拖边界 1KB 对齐（表格大小列是 KB 旋钮——512B 边界经 KB 取整会漂移半个分格，实测抓出后定 1024）、邻接块粘连联动、点击块选中表格行；`applyEdgeMove` 公开为回写契约（`PartitionBar::edgeMoved` 落点），表格仍是唯一事实、条只是可视化编辑器、合法性仍由 PartitionLayoutValidator 把关；test_partition_page 新增拖动用例——真拖（QTest 鼠标）只断不变量（边界动了/粘连保持/PARAM 不波及/页面放行；像素→地址 ±1px 量化使逐字节断言不可靠）+ 回写契约精确断言（`applyEdgeMove` 直接给边界地址）。② **M68-② 分区表与 boot 跳转**：`src/partitions.h` 升级（`MCUPACK_PARTITION_MAGIC` "MPTB"/VERSION/kind 宏 + `mcupack_partition_t{name[24],kind,start,size}` + `mcupack_partition_table_t` + extern 表符号，boot/app 共享同一份事实）；新生成 `src/partitions.c`（`__attribute__((used, section(".partition_table")))` 常量定义，进 extraSources 显式列表 + `src/` 进头目录）；ld 恒出 `.partition_table` 输出段（KEEP 防「没被引用」被优化掉）；**activeImage=Boot 时 main.c 换 boot 跳转样板**：关中断→分区表找第一个 App→校验初始 SP（非 0/8 字节对齐）与 Reset 向量（Thumb 位/落在本分区内）→`SCB->VTOR=app->start`→`__set_MSP`→跳转，校验不过/无 App 分区 `boot_fail` WFI 死循环；CRC 与双 App active 切换随 M68-③ 运行期分区表。③ **测试与门**：test_generator 扩展分区断言（partitions.c 落段/CMakeLists 收录/APP 激活时 main 非跳转样板）+ 新 slot `bootActiveProjectReplacesMainWithJump`（跳转样板五要素/partitions.h 表类型/ld ACTIVE=BOOT）；test_domain 补 `.partition_table` 落段断言；真编译门加 **m68-boot-f1**（BOOT 16K+APP 480K+PARAM 16K active=BOOT，boot.elf 22.7KB）共 **14 组全绿**，ctest **14 组全绿**（partition_page 8→9 slot）。④ **真机验收**：DAP@STM32F103ZET6 **boot→app 接力**——boot 工程全片擦除→load（.text 0x08000000 + .partition_table 0x08000340=132B）→4/4 matched→break main 命中 boot main:19 `__disable_irq`；app 工程 `--erase sector`（只擦 app 所在扇区保 boot）→load（.text 0x08004000）→5/5 matched→halt 点 0x08000136（boot 区）→continue **经 boot 跳转命中 app main:44**；`--no-load` 纯复位链路复验再次命中（板上 boot+app 双镜像齐全，复位→boot→VTOR=0x08004000→换栈→app）。J-Link@STM32F407VE：F4 boot 工程（BOOT 32K/APP 476K/PARAM 4K）Flash erase O.K.→load→4/4 matched→break main 命中。⑤ 排期兑现：§6.4.5 定盘的 M68-①② 一个版本量收官，M68-③（运行期分区表：magic+version+CRC+双表冗余防断电）留 v2.50。）→ 版本：v2.48（**Keil 配置缺口收口：M64 六项 + M63 烧录第二期，全部真机验收**。① **M64-①~⑥（§6.4.3 六项全落地）**：`GenerationRequest` 加 `userDefines/userIncludeDirs/warnLevel(默认 all=历史行为)/ramSizeOverride(只允许缩，放大忽略+warning)/useRam2/extraLinkFlags`——宏与 pdsc define 合并去重进 `target_compile_definitions`、头目录相对拼根/绝对原样透传、警告等级进 preset `MCU_WARN_LEVEL`（none/normal/all/werror 四档，工具链文件删掉写死的 -Wall -Wextra 改映射）、附加链接参数进 preset `MCU_EXTRA_LINK_FLAGS`（空格串原样追加）且非空时 main.c 尾注给 `.noinit` 用法示例（**ld 恒出 `.noinit (NOLOAD)` 段**，不依赖用户配置）；向导 P4 加「用户宏（空格分隔）/头目录（分号分隔）/警告等级下拉」、P3 分区页加「RAM 覆写 (KB)」（占位符按 pack 容量显示、非法数字拦下不放行）与「启用第二 RAM 块」勾选（`setDevice` 按 pack 有无 IRAM2 开禁，无则禁用+取消勾选）；**RAM2 落地**：ld 勾选后出 `RAM2 (rwx)` 区 + `.data2 : AT (__etext2)` / `.bss2` 段 + **拷贝/清零表追加 data2/bss2 表项**（startup.c 的表驱动搬运循环零改动自动覆盖）、`.stack2` 只给注释样板（CCM 不宜放栈——DMA 不可达，注释写明）；gen CLI 加 `--define/--include-dir/--warn-level/--ram-size/--ram2/--link-flag`。② **M63-①②（§6.6.9）**：`McuProjectDebug/DebugOptions/GenerationRequest` 加 `runAfterFlash/resetType`（json debug 段读写 + operator== 纳入假变更抑制）；方言——复位运行 J-Link `monitor reset 0`+`continue`（monitor reset 只认数字延时）/OpenOCD `monitor reset run`/pyOCD `monitor reset`+`continue`，复位类型 `debugResetTypeCommands`（hw→J-Link `RSetType 2`、OpenOCD `reset_config srst_only`；sysresetreq/core→`RSetType 0`/`reset_config sysresetreq`；vectreset→OpenOCD only；pyOCD 无等价返回空→Run 页置灰）；`mcupack_debug` 加 `--run`（成功判据改「正常退出=已复位运行」，不再看 Breakpoint 1）与 `--reset-type`；**Run 页加「下载后（停 main/复位运行）」「复位类型」两个下拉**，pyOCD 时复位类型自动置灰；F5 调试链同样注入复位类型命令（F5 永远停 main，不受 runAfterFlash 影响）。③ **测试与门**：新单测 3 组——`ldScriptRamOverrideAndRam2`（缩小生效/放大忽略/IRAM2 勾选落区落段落表项/.noinit 恒出/无 IRAM2 器件勾选被无视）、`resetTypeAndRunAfterFlashDialects`（三后端方言+preCommands 在 monitor reset 之前+runAfterFlash 无 break main）、`m64TargetOptions`（宏/头目录/werror×2 preset/noinit 尾注/覆写与 RAM2 双 warning/json 落档 warnLevel+debug.runAfterFlash+link.ramSizeOverride=0/非法 warnLevel 回落 all）；真编译门加 **m64-f1**（werror+APP_BUILD=1 宏+头目录+`-Wl,--cref`）与 **m64-f4**（RAM 覆写 0x20000+RAM2+MCUPACK_GATE 宏）共 **13 组全绿**，ctest **14 组全绿**（新增 3 slot）。④ **真机验收**：J-Link@STM32F407VE——HAL 工程（m64-f4 门禁产物）`--erase chip --verify --run`：Flash erase O.K.→load→compare-sections 5/5 matched→`monitor reset 0` 复位运行→server 回收 exit 0（Keil "Reset and Run" 口径）；`--reset-type hw`（RSetType 2）server 接受无报错；DAP@STM32F103ZET6 回归：全片擦除→load→4/4 matched→break main 命中。⑤ 裁定记录：Off-chip ROM/RAM、RAM for Algorithm、多算法勾选 UI 不做（§6.4.3/§6.6.9 原裁定维持）；**M68 分区可视化（§6.4.5）已定盘留后续版本**——拖动分区条 UI→boot 跳转样板+分区表→运行期分区表→OTA 远期。）→ 版本：v2.47（**F4 全模板落地（M67 第一站）+ M66 家族化实战**。① **M66 FamilyTraits 家族特征**：`familyTraitsFor(器件名)` 表驱动 f1/f4（hal 前缀/分发头/system 头/Cube 仓库名/SPL 支持/AF 矩阵标志），模板工厂、外设目录、`resolveCubeDirs`（仓库名+标记文件按家族）、`missingAssets`（报错文案按家族）、`cubeDeviceDefine`（F4 整线 define：STM32F407VE→`STM32F407xx`，密度位不参与分派；F1 仍按密度）全线参数化——加家族 = 特征表加一行。② **SPL 对 F4 拒绝生成报人话**：`makeSpl(f4)` `implemented=false`+文案「F4 没有标准外设库（ST 只给 F1 发布了 StdPeriph_Driver），请用 LL/HAL」，生成器在器件确定后按家族重新 find 并挡下（原 find 在读 pack 前默认 F1，F4 SPL 会漏过）。③ **外设目录 F4 版**：SPL 字段整族置空（misc 随行也给空表而非空串表——UI/断言看 isEmpty）、bkp 消失（F4 无此块）、fsmc 走 `ll_fsmc.c`（hal_fmc.c 不存在）、i2c 带 `hal_i2c_ex.c`（时钟源配置）、rtc 带 `hal_pwr_ex.c`（备份域访问）、cec 的 HAL 在（hal_cec.c 实盘核实）；LL/HAL 可用性矩阵与 F1 完全一致。④ **CubeF4 资产入库**：克隆 stm32f4xx-hal-driver + cmsis-device-f4 拆分仓库至 `tools/sdk/cube`；实盘核对——分频表（AHBPrescTable/APBPrescTable）F1/F4 值完全一致共用、`stm32f4xx_hal_conf_template.h` 在、LL 全集齐。⑤ **LL main F4 分支**：GPIO 时钟走 `LL_AHB1_GRP1`（F1 在 APB2）、TX/RX 都挂 `LL_GPIO_SetAFPin_0_7(..., LL_GPIO_AF_7)`（F4 AF 矩阵，RX 漏配真机 UART 收不到）、`LL_USART_SetBaudRate` 四参（F4 支持 8/16 倍过采样，F1 器件头无 OVER8 只有三参）。⑥ **HAL main F4 分支**：`gpio.Alternate = GPIO_AF7_USARTx`、RX 改 `GPIO_MODE_AF_PP`+AF（F4 的 RX 走 AF 矩阵，INPUT 模式接不到 USART）。⑦ `halMspSource`/`halPrescTablesSource` 的 include 头名按家族（msp 主头、presc 分发头）；conf/msp 文件名、conf 模板名、基础集源名、器件头三件套、main.c 尾注导航全部家族参数化。⑧ **测试与门**：test_generator 新增 `generateF407Ve`（家族特征/目录分支/define 推导/端到端生成 HAL+LL 工程文本断言——AHB1/AF7/四参波特率/器件头三件套，缺 pack 或 Cube 资产 QSKIP）与 `splRejectedOnF4`；`tests/data/cmsis/Include` 补 `core_cm4*`（CMSIS Core 头家族中立，从 CubeF1 整包拷）；build.ps1 真编译门新增 **reg-f4/ll-f4/hal-f4/hal-peri-f4** 四组（共 11 组），elf 名/合成 system 头名按组合参数化。⑨ `TemplatePage` 外设勾选区按器件家族重建（`setDevice` 换家族时清重建、旧勾选尽量保住）。ctest 14 组全绿 + 真编译门 11 组全绿；**J-Link@STM32F407VE 真机验收**（HAL 工程，S/N 602717758）全片擦除→load→verify→break main 命中。）→ 版本：v2.46（**右键免 cmake + 外设库勾选导入 + Run 页随时换调试器 + VTOR 写死修复，全部真机验收**。① **A 右键加文件免 cmake**：`cmakeListsSource` 增 `file(GLOB MCU_USER_SOURCES CONFIGURE_DEPENDS src/user/*.c)` 并追加进 `add_executable`，`main.c` 挪 `src/user/main.c` 归位——用户右键往 `src/user/` 加 `.c` 即自动进编译，生成物/vendor 仍显式列表（Ninja CONFIGURE_DEPENDS 重新 glob）。② **B 外设库勾选导入（F1 先行）**：`TemplateCatalog::peripheralCatalog()` 20 项目录（15 常用 + 补收 flash/dbgmcu/cec/sdio 实现 SPL 全集收口，SPL/LL/HAL 三套候选集按实盘资产——SPL 全集 24 对=基础 3+misc 随行+勾选、LL 无 can/iwdg/wwdg/bkp 的 .c、HAL 的 dma/cortex/flash/uart 在基础集；随行规则 SPL 中断模块带 misc、HAL rtc→pwr、adc/dac/tim 带 _ex）；`TemplatePage` 勾选区（reg 整组隐藏，state 显示「导入外设 n/m」）、`GenerationRequest.selectedPeripherals` 贯通 → 生成器按勾选拷资产 + `splConfSource`/`halConfSource` 补头补宏 + `mcu_project.json` `peripherals` 段 + main.c 尾注只导航不生成假代码；CLI `mcupack_gen --peripherals`。build.ps1 真编译门新增 spl-peri/ll-peri/hal-peri 三组全过（58.4/47.5/96.3 KB）。③ **C Run 页随时换调试器**：`McuRunConfiguration` 注册 5 个 aspect（后端/探针序列号/连接模式/擦除/校验），apply 即经 `McuProject::updateDebug` 原子写回 `mcu_project.json` debug 段（`debugSectionToJson` 单一字段来源、QSaveFile、只替换 debug 段其余不动），F5/Ctrl+R 读内存值即时生效；新增 `updateDebugRewritesOnlyDebugSection` 写回闭环用例。④ **M65 VTOR 写死修复**：链接脚本增 `__MCUPACK_ACTIVE_BASE` 锚点（单镜像=ROM 基址、分区=活动镜像基址），`SystemInit` 改 `SCB->VTOR = &__MCUPACK_ACTIVE_BASE`（原来写死 FLASH_BASE，分区 APP 中断全飞）；host_sim 增 VTOR 锚点断言。⑤ **真机验收**：DAP@STM32F103ZET6——勾选 ADC/CAN/SPI 生成 SPL 工程 6976 B，全片擦除→load→compare-sections 4/4 matched→命中 `src/user/main.c:70`；分区工程（Boot+App+Param，active=app）APP 镜像 lma 0x08004000，断点 main 处读 `0xE000ED08` = **0x08004000**（修复前为 0x08000000）。ctest **14 组全绿**（新增 generator 外设勾选生成/updateDebug、renderer README LED 文案）。Keil 配置缺口收口 M63/M64（§6.6.9/§6.4.3）留后续。）→ 版本：v2.45（**烧录擦除选项 + 闪烁修复，全部真机验收**。① 闪烁根因与修复：生成器 main 循环硬编码 `delay(200000u)`，72 MHz 下半周期 ≈20 ms（25 Hz）肉眼不可见——改为 `delay(SystemCoreClock / 32u)`（≈250 ms 半周期，-O0 volatile 循环一圈约 8 周期），时钟降级时自动放慢；host_sim `SIM_DELAY_LOOP` 同步 2250000 圈。真机验证：gdb 在主循环断点三次采样 GPIOE ODR（0x4001180C）= `0x20→0x00→0x20`，PE5 每 ≈250 ms 翻转。② 全芯片擦除（Keil Utilities→Flash Download "Erase Full Chip" 对标）三后端贯通：`DebugOptions/McuProjectDebug/GenerationRequest` 加 `eraseMode`（sector/chip，向导 P5 下拉 + 设置页子页3 双向、mcu_project.json debug 段、summary 摘要行）；执行层三方言——pyOCD 独立预擦除进程 `pyocd erase --chip`（gdbserver 无 erase monitor 命令，已核源码）、J-Link `monitor flash erase`、OpenOCD `monitor reset halt`+`monitor <driver> mass_erase 0`（驱动名 stm32f{N}x/g/l/h7/wb）；`--verify`（load 后 compare-sections）CLI+F5 双链路。③ 真机实证的方言修正：J-Link GDB Server V8.12g **没有 `monitor erase`**（server 回 "Target does not support this command"，monitor help 列出的是 `flash erase`）——已修并写进测试；OpenOCD 的 mass_erase 需先停机故前置 reset halt。④ 冻结版 pyOCD GBK 崩溃根治性绕开：无 uid 的 pyocd 子命令打探针表后在 GBK 控制台打尾部 ✖ 时 UnicodeEncodeError 崩（PYTHONIOENCODING/PYTHONUTF8 均无效，PyInstaller 冻结版环境开关不生效）——带完整 `--uid` 的命令不打印探针表从根上绕开；`mcupack_debug` 加 `--uid` 参数 + 无 uid 时 ProbeDetector 自动扫描兜底（真机自动选定 Air32 CMSIS-DAP uid），uid 同时进 gdbserver 参数；F5 链路向导 probeSerial 缺失时同样兜底扫描、扫不到回退区域擦除并提示。⑤ 真机验收：DAP@STM32F103ZET6 全片擦除（Chip erase complete）→ load → compare-sections 4/4 matched → break main 命中；J-Link@STM32F407VE 全片擦除（Flash erase: O.K.）→ load → 5/5 matched → break main 命中。ctest **14 组全绿**（新增 debugserver 方言/gdb 参数顺序 2 组、renderer delay 断言、generator eraseMode 读写）。Keil 其余下载选项（RAM for Algorithm、复位类型细分等）留后续版本。）→ 版本：v2.44（**P0-4 模板扩展：SPL/LL/HAL 三套模板落地，四套真编译全绿**。§9 P0-4 验收口径兑现——同一 STM32F103ZET6 工程 reg/spl/ll/hal 四套 `cmake --build` 全过（reg 36.1 KB / spl 58.2 KB / ll 47.3 KB / hal 96.1 KB）。① `TemplateCatalog`：`resolveCubeDirs` 解析 CubeF1 两种落地形态（整包 `Drivers/STM32F1xx_HAL_Driver` 与拆分仓库 `stm32f1xx-hal-driver`+`cmsis-device-f1`——整包 zip 的 HAL/器件头是空子模块，实测踩过）、`cubeDeviceDefine` 按密度位分派器件宏（ZET6→`STM32F103xE`）、四模板 `implemented=true` + 精确资产校验（SPL 查 pack 内 `Device/StdPeriph_Driver`、LL/HAL 查真实源文件）；`GenerationRequest.cubeDir` 贯通向导（`EnvironmentSettings::cubeDir()` 推导 `tools/sdk/cube`）与 CLI（`gen_probe --cube`）。② 生成器渲染：SPL 从 Keil pack 拷 rcc/gpio/usart 三对 .c/.h + 合成 `stm32f10x_conf.h`；LL/HAL 拷 Inc 全头+`Inc/Legacy/`（hal_def.h 要 legacy 头）+器件头三件套进 `include/vendor/`；LL 四源（ll_rcc/gpio/usart/utils，`USE_FULL_LL_DRIVER` 集）+HAL 七源（hal/rcc/gpio/uart/dma/cortex/flash，hal_uart 21 处 `HAL_DMA_` 引用必须带 hal_dma）；`hal_conf.h` 按模板正则裁模块开关（保留 ENABLED/RCC/GPIO/UART/DMA/CORTEX/FLASH 七个）；`mcu_presc_tables.c` 双模板共用——ll_rcc.c 与 hal_rcc.c 都引用 `AHBPrescTable/APBPrescTable`（原版在 Cube system_stm32f1xx.c 里，与自产 system_clock.c 重名，只摘两张表）。③ main 源三式：SPL 结构体式（`RCC_APB2PeriphClockCmd`/`GPIO_Init`/`USART_Init`）、LL 内联式（`LL_APB2_GRP1_EnableClock`/`LL_USART_SetBaudRate` 3 参——F1 器件头无 `USART_CR1_OVER8`，4 参 SetOverSampling 整个被编译掉，实测踩过）、HAL 句柄式（`SystemClock_Config()` 先于 `HAL_Init()`、自备 `SysTick_Handler{HAL_IncTick();}`）；常量翻译两套口径（SPL `RCC_APB2Periph_<名>`、LL `LL_APB2_GRP1_PERIPH_<名>`，CMSIS 位名 chop `EN` 后缀）按 `kUartPlans` 的 clockReg 推导。④ defines 三模板各归各：SPL 加 `USE_STDPERIPH_DRIVER`（pack 的 stm32f10x.h 不自动拉 conf 头）、LL 加 `STM32F103xE+USE_FULL_LL_DRIVER`（不能带 USE_HAL_DRIVER，否则 Cube 器件头拉 hal.h）、HAL 加 `STM32F103xE+USE_HAL_DRIVER`。⑤ 测试：renderer +4 用例（三式 main 的 API 断言、halConf 裁剪）、generator 端到端 `generateSplLlHalProjects`（真 pack+cube 生成三套工程，缺资产 QSKIP）、`unimplementedTemplateRejected` 改资产门槛语义；build.ps1 真编译门改四模板循环（reg 用夹具、spl/ll/hal 用 RealPack+CubeDir，缺哪份资产跳哪套，资产齐的机器四套都必须编过）。ctest **14 组全绿**（新增 renderer 4 例 + generator 端到端）。）→ 版本：v2.43（**Kit 接管收尾：活动 RC 钉到自研 Run 配置，接管后回编辑模式**。QtC 会在同一 BC 下自动建一条通用 CMakeRunConfiguration，F5 默认选中它就落在 McuPack 调试 recipe 之外（实测弹 "no GDB binary available"、ABI 落 unknown）——接管完成后把活动 RC 钉到 `McuPack.RunConfig`（RC 是解析产物可能晚于接管出现，25×200ms 短轮询兜底）；`attachWhenOpened` 加 `activateEdit` 参数，向导新工程接管完成后切回编辑模式，不停在 Projects 配置页。改 BC 仍沿 v2.39 铁律：一律经事件循环轮询等解析结束。）→ 版本：v2.42（**调试链路增强：probeKind/OpenOCD 选型 + SVD 外设寄存器视图**。① `debugserver`：器件家族→OpenOCD target cfg（STM32 全家族，L0/L1 无 x 后缀）、probeKind→interface cfg、可执行定位补 xpack 的 `<tool>/bin/` 布局；② 调试参数贯通：`mcu_project.json` 读 `probeKind`、`mcupack_debug` 加 `--probe-kind`；③ `app/svd_parser`（SVD 只读解析，derivedFrom 整表继承+换基址，与 QtC Peripherals 同口径）+ `app/svd_cache`（pack 内 SVD 抽到 `<工程>/mcupack` 缓存，pack 不可用回退旧缓存）；④ `ide/peripherals_panel` 浮动外设面板（展开外设挂观察、hex/dec 切换）+ `ide/debug_views` 自制调试视图 + `ide/debug_toolbar` 浮动工具条；⑤ 调试启动时抽 SVD→喂 QtC 内置 Peripheral Registers（`setPeripheralDescriptionFile`）+ 开浮动面板；pyOCD 注入 DWT 运行时长观察（J-Link/OpenOCD 在 RSP 层直接写比较器，无需注入）。本版期间 IDE 曾崩两次（Qt6Widgets 0xc0000005，11-12 晚），2026-11-13 真机复验通过：STM32F407VG 上 F5 全链跑通，浮动外设面板展开 GPIOA（0x40020000）实时寄存器值（MODER/OSPEEDR/IDR/ODR=64/AFRH=1904）、GPIOE ODR 挂观察表，断点停 led_toggle，全程无崩溃——11-12 的崩溃未再复现。）→ 版本：v2.41（**CM4/F4 内核档案落地，生成链路去 F1 默认假设**。`domain/cm4_f4_{profile,clock,uart,pins}` 第二个内核档案注册进 `CoreProfileCatalog`——M58「加内核只加档案」兑现；生成器内核开关改取档案的 `-mcpu`（F4 pack 不写 Pname，沿请求默认会把 cortex-m4 生成成 cortex-m3 的 preset）；F4 新式头布局（`Drivers/CMSIS/Device/<厂商>/<系列>/Include`，只拷主头+define 推出的器件头）、分发头无 IRQn_Type 时顺 define 再读器件头；`chip_catalog` 同名器件选包口径修正——版本高≠能生成，纯 Flash 算法包（F4xx_DFP 3.1.0 无 header）不得顶掉带设备头的描述；向导搜索先限当前系列、空则回落全局，事实卡内核按系列档案显示。test_core_profile 11→19 例。→ 版本：v2.40（**P0-3 F5 真调试真机验收通过**。F5 走 `McuPack.DebugWorker`：官方 When/Do 模式——起 gdbserver（就绪屏障=listening 行解析+超时兜底）>> debuggerRecipe(AttachToRemoteServer)，server 崩溃即中止会话；复位命令按后端方言解析（J-Link `monitor reset` 只认数字延时，"halt" 被拒→复位静默丢失，真机定位）；kit 调试器自愈优先 gdb-py3（QtC 硬性要求 Python）；gdbserver 统一 `PYTHONIOENCODING=utf-8`（pyOCD GBK 控制台崩溃规避）；J-Link 后端真机打通（探针扫描修三处+server 定位扫 SEGGER 目录+端口探测下限 10s）。）→ 版本：v2.39（**芯片系列目录重构 + M62 自动 Kit 收尾**。ChipCatalog 把包翻译成「ST · STM32F1 系列」（模板核过滤、跨包同名器件去重、异步加载不卡 UI）；M62 收尾：手动接管 BC 显式补 CMake MakeStep（修「构建零反应」）、打开工程自愈、接管挪出信号调用栈（修闪退）；`SetupLog` 落 `<项目>/mcupack/setup_log.txt`；`mcu_project.json` 落 packPath，Run 配置传 `--pack`；注册 `McuRunWorkerFactory` 修 Ctrl+R 静默无动作，真机验证烧录→命中 main→server 回收。）→ 版本：v2.38（**调试工具位置解析收成一个口径：修「pyOCD 误报未找到」并解锁真机烧录**。IDE 实测揪出：设置页填了工具根 `tools`、pyOCD 目录留空，环境诊断仍报「🔴 pyOCD 未找到」，可同一份诊断的探针项却真枚举到 1 个 pyocd 探针——自相矛盾。根因是 pyocd 的位置解析散在四处各查各的：诊断 `optionalTool` 只查「设置目录 + PATH」、向导 P5 红字只查设置目录、探针 `defaultBackends` 查「env → toolRoot/sdk/pyocd → PATH」、`mcupack_debug` 只查「gdb 同目录 + PATH」；只有探针找得到 `tools/sdk/pyocd/pyocd.exe`，于是诊断说谎、B2 真被挡。① 新增 `Infra::resolveDebugServerExecutable(backend, explicitDir, toolRoot)`（显式目录 → `<toolRoot>/sdk/<tool>` → PATH，找不到返回空），三个后端共用；② 诊断三个后端改走它（`backendTool`，`optionalTool` 只剩 aria2）、向导 P5 `refreshBackendHint` 改走它（红字文案改成「设置目录 / 工具根 sdk / PATH 都没有」）、`mcupack_debug` 没给 `--server` 时改走它（gdb 同目录作显式目录、上溯三级得 toolRoot）；③ 回归 `test_debugserver::resolverFindsToolRootSdkAndPrefersExplicitDir`：临时 toolRoot/sdk/pyocd 放一空文件即命中、显式目录优先、显式目录里没有则回落 sdk、bare 目录不许凭空捏路径。ctest **14 组 227 例全绿**（debugserver 16→17），`McuPack.dll` 1822.5 KB 已装机。）→ 版本：v2.37（**M58 ICoreProfile 抽取：生成器不再是 F1 专用，加内核只加档案**。把散在生成器里的 F1 事实（时钟树 `RCC->APB2ENR` 位名、GPIO CRL/CRH 选择、printf 串口方案 `kUartPlans`、`stm32f10x.h`/`core_cm3.h`、72 MHz 上限、cortex-m3 preset）全部搬进内核/系列档案。① `domain/core_profile`：`ICoreProfile` 接口（`coreHeader()`/`processor()`/`systemHeaderName()`/`systemHeaderSource()`/`systemClockSource()`/`maxClockHz()`/`gpioPortRange()`/`gpioInitLines()`/`uartPlans()`/`uartCode()`/`evaluate()`）+ `CoreProfileCatalog` 注册表（`forDevice()` 是唯一选档案入口，F1 命中 cm3-f1、F4 暂无档案返回 nullptr）；② `domain/cm3_f1_profile` + `cm3_f1_clock.cpp`/`cm3_f1_uart.cpp`/`cm3_f1_pins.h`：CM3F1 实现，M56 的两处限时回退、问题 7 的 USART2 按 PPRE1 分频算 BRR 原样保留；③ 渲染器/preset 改成「问档案要」：`ProjectRenderer::mainSource/syscallsSource/presetsSource` 收 `ICoreProfile`，生成器编排不再认识 F1 寄存器；④ **零改动换内核的可执行证明**：`test_core_profile` 喂一份假 F4 档案（`FakeF4Profile`，每方法返回 FAKE 片段），断言渲染产出的是 `FAKE_BRR=42`/`LED_PORT->FAKE`/168 MHz/cortex-m4/fpv4-sp-d16/hard，且 F1 的 `RCC->APB2ENR`/`CRL`/72 MHz 一个都不出现——加 F4 只需在 `all()` 注册一行、生成器不动。新增 `test_core_profile` 9 slot（11 例），ctest **13→14 组**全绿，真交叉编译 36 KB、host_sim 全过（GPIOE_CRL=0x00200000、baud=115200、两条时钟降级分支、USART1·2 BRR 三模式）。）→ 版本：v2.36（**GUI 自驱动实测揪出并修掉向导两个真缺陷：生成去副作用 + 完成后自动打开工程**。① **IDE 实测**（临时 settings 的真 IDE 里驱动 7 页向导全流程：P1~P6 + 分区预设 Boot+App+Param 地址推导 + P5 真 DAP 探针扫描选中 + 生成落盘），**磁盘产物核验**：分区 ld MEMORY 区（BOOT 0x08000000/16K → APP 0x08004000/480K → PARAM 0x0807C000/16K 恰 512K，.text 落 APP）、`mcu_project.json` 带真探针 serial 与 `connectMode=auto`、`partitions.h` 宏与 ld 一一对应。实测揪出：**缺陷 A** 每次生成都弹「覆盖现有文件」——适配器 `generateFiles` 调 `createProject` 先写盘，而 Qt Creator 的 `promptOverwrite` 只看"盘上有没有这个文件"（`ForceOverwrite` 属性它根本不看），副作用抢在检查前落盘，连写进全新空目录都弹；**缺陷 B** 完成后工程不自动打开——Qt Creator 20 基类 `postGenerateOpenEditors` 只开文本编辑器、全源码无任何 `OpenProjectAttribute` 消费者，真正打开工程的逻辑在 `ProjectExplorer::CustomProjectWizard::postGenerateOpen`（内置工程向导都重写 postGenerateFiles 走它）。② **修复 A**：`ProjectGenerator` 拆出 `render`（纯内存清单：相对路径+内容，不写盘、不拦非空目录——覆盖与否不是渲染的决定），`generate` 保留 CLI 语义（拦非空 + 落盘）；新增 `use_cases/render_project`（复用规则函数 `App::projectEntryFile`，从 create_project 抽出共用）；适配器改走 `renderProject`，清单经 `GeneratedFile::setContents` 交给基类 `writeFiles` 自己写，并**摘掉 `CustomGeneratorAttribute`**（带它 writeFiles 会跳过写盘——custom 向导约定"已自己写好盘"）与 `ForceOverwrite`（write 语义本就不看它，覆盖许可来自对话框逐文件勾选）。③ **修复 B**：适配器 `postGenerateFiles` 改调 `CustomProjectWizard::postGenerateOpen(files)`（ide 层本就链 `QtCreator::ProjectExplorer`，json 依赖已具备，无需改依赖）。④ **测试**：usecases 增 renderProject 3 例——渲染后输出目录必须仍为空、非空目录放行且原文件原样保留且清单不含别人的文件、失败路径不写盘；ctest **13 组全绿**（usecases 11→14 例）。）→ 版本：v2.35（**分区布局全链 + M47 探针选择与连接模式 + M50 向导路径检查；全部真机验证**。① **分区功能**（用户需求「多分区 boot+app+参数，允许多 boot 多 app 多参数区」）：`Domain::PartitionLayout` + `PartitionLayoutValidator`（重叠/越界/对齐/必须含代码区起点，27 例）；`ProjectRenderer` 按分区发 `MCUPACK_REGION_*_BASE/SIZE` 宏与 `__BOOT_BASE` 等链接符号、`.ld` 各区 `> 分区名`（renderer 14 例）；`GenerateRequest.partitions` → `src/partitions.h` + `mcu_project.json` partitions 段（generator 55 例含 3 例分区）。② **向导 PartitionPage**（模板页与工具链页之间）：三预设（单镜像 / Boot+App+Param / OTA 双区）、地址表增删改、启动镜像下拉、无效布局标红不放行（8 例 offscreen）；SummaryPage 增分区段与 `src/partitions.h` 提示。③ **真机**：生成的 APP（链接 0x08004000）+ boot 桩（0x08000000 放 SP/Reset_Handler）经 DAPLink/pyOCD 烧进 STM32F103ZET6 —— 复位后 SP=0x20010000、PC=0x08004238，运行后 PC 停主循环，`SystemCoreClock=72,000,000` 精确、时钟降级标志=0。④ **M35 修正**：本机 pyOCD 0.46.1 在 GBK 控制台遇未知目标 UnicodeEncodeError 崩掉、但探针行已打全 —— 解析器改为「崩在尾部仍按已收到的行识别探针 + toolNote 说明」，真 DAP（Arm Air32 CMSIS-DAP）实列 1 个探针（probedetector 19 例）。⑤ **M47/D30**：`infra/probe/probe_selector` 纯函数（board 名分 J-Link/CMSIS-DAP/ST-Link/Unknown；记忆序列号优先 → preference 优先级 → Unknown 最后；选不上必给原因，6 例）；DebugPage 加「探测探针」（新 `ProbeScanTask` 异步，不卡 UI）按优先级+记忆序列号自动预选并写回 `debug/lastProbeSerial`；连接模式下拉（auto/under-reset/pre-reset）进 debug 段；`buildDebugServerPlan` 改收 `DebugServerRequest`，pyocd 补 `--uid/--connect`、jlink 补 `-select USB=`（连接模式无等价参数只进 notes），端口顺延重拼不丢 uid（debugserver 16 例）；真机冒烟：`pyocd commander --target stm32f103rc --uid <真uid> --connect under-reset` 被接受且 `reg pc=0x08004192` 落在 APP 区。⑥ **M50**：向导第 1 页路径检查——非 ASCII / 结尾空格或点 / >200 字符**拦下**并给建议目录（C:\mcupack-projects），空格与 150~200 字符黄色**提醒**不拦（project_page 8 例 offscreen）。⑦ ctest **12→13 组**全绿（303 例，Qt Test 口径），真交叉编译 36 KB elf、host_sim 全过。）→ 版本：v2.34（**§5.4 规则 5 落地：插件入口收回成「只组装」，并把规则做成断言**。① 入口 `mcupackplugin.cpp` **271 → 140 行**：四个菜单动作（含两个 worker 线程的编排、`QMessageBox` 图标分支、`QFileDialog`）整体搬进新的 `ide/menu_actions`（`MenuActions`），入口只剩 `new SettingsStore` → 注册向导工厂 → `mActions->registerActions()` → 注册 Run 配置工厂；`aboutToShutdown()` 与析构只做 `stopTasks()` + 摘工厂。② 结果文案拼接搬进 `app/pack_report`（`packParseSummary(const PackParseResult &) -> QStringList`，纯函数）：成功是 4 行统计 + 空行 + 器件摘要，**失败只给一行错误**——不再留「器件数：0」的空壳让人以为解析成功但没器件。这 5 行以前只能「点菜单看弹窗」验，现在 `test_usecases` 逐字断言（含行数 = 6）。③ **规则本身变成断言** `test_layering::pluginEntryStaysAssemblyOnly()`：扫入口源码（去注释与字符串），不许出现 `QMessageBox` / `QFileDialog` / `EnvironmentCheckTask` / `PackParseTask` / `setOverrideCursor` / `new QThread`。反向验证是实测的：往入口注入一行 `QMessageBox::warning(...)` 连同它的 include，立刻红并打印两处命中（`src/mcupackplugin.cpp:18`、`:132`），恢复后 10 例全绿。④ 编译期踩到两个真坑：`MenuActions::register()` —— **`register` 是 C++ 关键字**，moc 生成代码直接 C2059，改名 `registerActions()`；`ide/menu_actions.cpp` include `mcupacktr.h` 报 C1083（`ide` 的 include 目录里没有 `src/` 根），给 `app` 与 `ide` 各加一条 **PRIVATE** 目录（不传播给 `ui`，避免把 IDE 能力漏给控件层）。⑤ 单测 **117→120 例**（usecases 11→13、layering 9→10），ctest 11/11，`McuPack.dll` **1401 KB** 已装机，真交叉编译 36 KB，构建期零 C 级警告。）→ 版本：v2.33（**§5.4 规则 1 落地：`SettingsStore` 76→10 个公有方法，并把「≤12 个公有方法」做成可执行断言**。① 拆法不是「把 76 个方法平均分到 5 个类」（那样每类仍有 15 个，只是把上帝类切成 5 个小上帝类），而是**一组设置一个值对象**：`EnvironmentOptions` / `GenerateOptions` / `DebugOptions` / `NetworkOptions` / `LogOptions` （`app/settings_options.h`，纯头、无 QObject），五个分组类各只有 `read()` + `write(options)` 两个入口，`SettingsStore` 只剩后端 + 键前缀 + 快照 + 信号。② **显式值与有效值分成两套 API**：`read()` 只返回「用户显式填的」（键缺失 = 默认值，不推导），`EnvironmentSettings` 另留 `toolsRoot()`/`packRoots()`/`gccDir()`/`cmsisIncludeDir()` 四个**有效值**访问器供业务代码用 —— 这是 v2.32 抓出的「什么都没改、点 OK 就把推导值固化成显式值」的根治，而不是顺手重构。③ `ISettingsBackend` 增 `remove()` 纯虚、`SettingsStore::rawPut` 加「空值一律落成键不存在」：否则把界面 load 一遍再 save 一遍就凭空多出三十几个空键。④ **测试当场抓出一次语义回退**：整组 `write()` 后一次保存 emit 了 **11 次** `changed()`（`putSkipsUnchangedValue` / `putEmitsWhenValueChanges` 数到 11 vs 1，向导页会被刷新十几遍）—— 新增 `SettingsBatch` RAII（`m_batchDepth`/`m_batchDirty`，析构时合并发一次），五个 `write()` 各加一行。⑤ **新防线 `test_layering::noGodClasses()`**：扫 `src/**/*.h`、去注释与字符串、按 `public:` 段统计公有方法（构造/析构与参数默认值不算），>12 即红，白名单故意留空；反向验证是真的：给 `LogOptions` 注入 13 个假方法立刻红（`src/app/settings_options.h LogOptions 13 个`），恢复后绿。全库 >12 公有方法的类从「`SettingsStore` 76 + `PackArchive` 13」降到 **0**。单测 **115→117 例 / 11 组**（layering 8→9、settings 15→16），ctest **11/11**，`McuPack.dll` **1397.5 KB** 已装机，真交叉编译 36 KB，构建期零 C 级警告。）→ 版本：v2.32（**UI/IDE 分层 + 设置页按子页拆分；测试第一次证明「拆分没改坏」**。① `ide/` 两个适配器落地：`WizardFactoryAdapter`（原 `ui/wizard/mcupack_wizard_factory` 整体搬走 —— `Core::BaseFileWizardFactory` 是 IDE 类型）与 `OptionsPageAdapter`（`McuPackOptionsPage : Core::IOptionsPage` 留在 `ide/`，内部 `OptionsPageWidgetAdapter` 只做 apply/cancel/isDirty 转发）。搬完 `ui/` 剩 5 个纯 Qt Widgets 页面，**一个 IDE 头都不 include**；`mcupack_ui` 的 `target_link_libraries` 去掉 `QtCreator::Core`，把 §5.1 第 6 条从「纪律」变成**链接期检查** —— 谁在 ui 里 include coreplugin 头就链接失败。② 设置页除了去 IDE 依赖，还拆掉了上帝类：`McuPackSettingsWidget` 一个类 585 行、35 个控件、`pushToStore()` 一口气写 30 行，现在按子页拆成 5 个 `SettingsTab` 子类（`PathsTab` / `GenerateTab` / `DebugTab` / `NetworkTab` / `LogTab`，各自 build + load + save），主类只剩组装、诊断、脏检查（172 行）。③ `QTemporaryDir + QSettings` 从 ui 层抽走：新增 `app/settings_scratch`（`InMemorySettingsBackend` + `ScratchSettingsStore` RAII），设置页的「待生效值」改走它，不再绕开 `SettingsStore` 另建一份临时 INI。④ **两条可执行防线**：`test_layering`（6 slot，扫源码断言 domain/infra/app 不许 include `QtWidgets/`，ui 不许 include `coreplugin/`、`projectexplorer/`、`extensionsystem/`，且 ui 页面里不出现 `QSettings`；另有 `sideLayersExist()` 防「目录被清空所以零违规」的假绿）—— 有效性实测：往 `ui/wizard/project_page.cpp` 注入一行 `#include <coreplugin/icore.h>`，`uiStaysOffIde` 立刻红（1 处违规），恢复后绿；`test_settings_ui`（5 slot，**offscreen 平台真建控件树**，真 setValue / 真 apply，再读 `SettingsStore` 断言五个子页的字段落地）。⑤ 后者当场抓出三个真 bug —— 这页以前只能「点开看看」，所以一直没人看见：**一打开设置页就报「有未保存改动」**（脏检查基线取的是 `SettingsStore::snapshot()`，而那是**存储里现有键**的指纹，load→save 会凭空多出 30 多个「值为默认」的键）；**load→save 会把推导值固化成显式值**（`toolsRoot()` / `packRoots()` / `gccDir()` / `cmsisIncludeDir()` 都是「空则推导」，页面显示推导值、点 OK 写回去，等于用户什么都没做就改了自己的配置）；**「探测」按钮对真实布局什么都不填**（它只在 `<toolsRoot>/gcc-*` 下找 gcc，而真实布局是 `<toolsRoot>/sdk/gcc-12.3`，`SettingsStore::gccDir()` 的推导规则才是对的）。三条都不是这版引入的，是**拆分之后才第一次被真跑**。单测 **98→115 例、10→11 组**（新增 `settings_ui` 7、`layering` 8），ctest **11/11**，`McuPack.dll` 1385.5 KB 已装机，真交叉编译 36 KB、host_sim 两模式 OK、构建期零 C 级警告。）→ v2.31（**生成器拆分：编排 / 渲染 / 写盘**。`project_generator.cpp` 1001 行里，真正属于编排的只有 ~280 行，其余 ~680 行是「某个文件长什么样」的纯渲染，另有 ~20 行写盘（还顺手往 `GenerationResult::files` 塞路径，把「写」和「记账」绑死）。这一版按**能独立断言的最小单位**切：渲染进 `app/project_renderer`（输入输出全是值）、写盘进 `infra/fs/file_writer`（§5.1 规定文件 IO 只能在 infra）、生成器只剩编排。直接收益是新增 `test_renderer` 6 条断言——preset 里 `MCU_USE_NANO` 到底 ON 还是 OFF、`CMakeLists.txt` 有没有 target 属性给 `.elf`、main.c 在 `ledPort` 为空时有没有凭空生成点灯代码，这些以前只能生成整个工程再 grep，现在 2 ms 断言完。同时收掉三条 C 级警告（`device_resolver.cpp:65` C4018 是我自己加的错 cast、`mcurunconfiguration{,factory}.cpp:36` C4996 的 `toString` 改 `toFSPathString`）。拆分是纯移动：`test_generator` 9 例端到端断言（含 JSON 字段级比对）全绿，证明行为没变。单测 **90→98 例、9 组**，ctest **9/9**。）→ v2.30（**§5.2 用例层落地：三个真用例 + 调用方改造**。判据是三条同时成立：编排确实重复或散在别处、抽出来有调用方真去调、抽出来能被单测直接断言——缺一条就不做，免得又变成「建了目录没人用」的打勾。② `app/use_cases/create_project`：把「哪个文件算工程」的判断从向导工厂的回调搬进用例（返回 `CreatedProject::projectFile`），CLI 将来打开工程不用再抄一遍；`app/use_cases/scan_devices`：`scanDevicePacks(roots)` + `loadDeviceIndex(packPath)`，把原先在 `PackLocator` 懒加载与 `PackParseTask::run()` 里各写一遍的「开 zip→找 pdsc→parse」收成一套，两个线程类退化成壳；`app/use_cases/run_selfcheck`：结论措辞和分级只在用例里定（`headline`/`plainText`），菜单入口与设置页不再各拼一句「可以生成工程/先修掉错误项」。③ `install_pack` 不做（功能本身未开工，建空用例比不做更坏）、`launch_debug` 暂不抽（已有唯一实现）。新增 `test_usecases` 9 slot，编排第一次能在单测里跑。单测 **79→90 例、8 组**，ctest **8/8**，真交叉编译 36 KB、`McuPack.dll` 1350.5 KB 已装机。）→ v2.29（**产物路径不再猜 + 两处 UI 同步阻塞下掉**。① `.elf` 后缀原来是**死代码**（工具链文件里设 `CMAKE_EXECUTABLE_SUFFIX`，`project()` 之后被 CMake 清掉），而 Run 配置硬拼 `buildDir/projectName` 之所以能用，纯粹因为后缀恰好没生效——两处"碰巧对"。这一版把后缀改到 `set_target_properties(... SUFFIX ".elf")`，并让 Run 配置改问 `BuildTargetInfo::targetFilePath`；退化时 `.elf`/无后缀都试。真证据不是看日志：ninja 的链接行变成 `build stm32f103ze.elf:`，CMake FileAPI 的 `target-stm32f103ze-Debug-*.json` 里 `artifacts: ["stm32f103ze.elf"]`（IDE 的 BuildTargetInfo 就是读它），QEMU 冒烟用这个 36892 B 的 elf 仍命中断点 `main.c:42`。② 设置页「诊断」和向导「器件解析」这两处同步跑 QProcess / 解 zip 的地方，改为 `EnvironmentCheckTask` / `PackParseTask` 在 worker 线程跑，主线程只取设置快照、只查表。产物定位抽成 `app/executable_locator`（9 例，脱机可验）。单测 **70→79 例、7 组**。）→ v2.28（**M35 探针枚举落地 + 清掉最后两处旧口径**。这一版做两件事：① **M35 `ProbeDetector`**——`pyocd list` / SEGGER `ShowEmuList` 的输出由**纯函数**解析（`parseProbeListing`），工具没装、明确报 0 个、输出认不出**三种状态分开报**，不再都塌成「空列表」（塌了就等于把「解析崩了」显示成「没插探针」）；真接进了环境诊断：新增 `probes` 项，本机实测「警告 pyocd: 没有可用探针（工具明确报告 0 个）上电并接好 SWD 后再试」；6 例纯函数 + 2 例真跑（本机 pyOCD、诊断报告），单测 **58→70 例**。② **附录 B 铁律 2 原来只是承诺**——`-gdwarf-4` 在仓库里根本不存在（`gccMajor >= 11` 分支也早被 D27 作废），这一版真的写进 `cmake/arm-none-eabi.cmake`，并用 `arm-none-eabi-readelf --debug-dump=info` 验到 `Version: 4`，真编 elf 36 KB。③ 顺手清掉 §13 Q3 的「复用 Keil 工具链解析」旧路线。）→ v2.27（**P0-3 第二片 b 返修：端口回写、合成 system 头、行缓冲、自定义就绪**。外部审计 10 条，我独立复现后确认 **7 条属实**，这一版修了其中最会咬人的 4 条：① 🔴 **端口顺延后没回写 gdb 命令**——`mcupack_debug` 拿用户填的 `3491` 拼 `target extended-remote`，而 supervisor 已经顺延到 `3492`，等于把 `monitor reset halt`/`load` **发给另一个进程**；现在 gdb 参数统一由 `buildGdbArguments()` 生成、端口一律取 `ready` 带出来的那个，并加两条用例盯住（`gdbArgumentsUseThePortServerActuallyListens` 断言 3492 在命令里、3491 不在）。② 🔴 **夹具生成的工程编不过**：`stm32f10x.h:487` 无条件 `#include "system_stm32f10x.h"`，而夹具 `Device/Include` 只有器件头，生成器只拷不补且零警告——真 pack 里恰好有这张头，所以本机「端到端已验」成立、**新 clone 用夹具就是假的**；现在生成器在拷完后检查并**按 `src/system_clock.c` 的实现合成一份只含声明**的头（不引 ST 原版，避免重复定义），缺则 warning；实测夹具工程从此能编过（35.9 KB elf）。③ 🟡 **自定义 server 的 warmup 假报就绪**：`QThread::msleep` 完无条件 `readyPort = plan.gdbPort`，server 中途崩掉的 `failed` 是排队信号、msleep 不处理；改成**真去连一次**（`QTcpSocket` 探测，窗口 ≥3 s），连不上走失败分支（实测 800 ms 窗口时 QEMU 还没起、诚实报「连不上」，3 s 后 `ready on 3333`）。④ 🟡 **readiness 缺行缓冲**：每块 `readAllStandardOutput()` 直接 `split('\n')`，`listening on port 3333` 被切成两段时两半都匹配不上（「明明在 listen 却等满超时」）；`splitCompleteLines(QString&)` 跨调用留尾巴并限长，端口解析抽成 `parseListeningPort()` 并校验 1..65535。**同时补了防线**：`build.ps1 -Test` 新增**真交叉编译**段（夹具生成→cmake→arm-none-eabi-gcc→必须有 elf），`-NoCompile` 可跳；单测 **54→58 例 0 skip**。**没修的**：`.elf` 后缀死代码（`arm-none-eabi.cmake:93` 被 CMake 清掉，产物实为无后缀，`mcurunconfiguration` 硬拼路径「碰巧对」——要改成问 `BuildTargetInfo`，留下一轮）、看门狗冻结接线、两处同步阻塞。**计数口径**从此定死用 `Totals`（含 init/cleanup），v2.26 里写的「52」是错的，真值 54。）→ v2.26（**P0-3 第二片 b：`runnable()` 接 debug CLI**。新增 `mcupack_debug`（起 server → gdb attach → `break main` → 回收，实跑 QEMU 两次得 `Breakpoint 1, main () at main.c:42`）；`McuRunConfiguration` 用 `setCommandLineGetter` + `setRunnableModifier` 把参数从 `mcu_project.json` 与构建目录推出来，`-Install` 顺带把 exe 拷进 IDE `bin`（零手工）；`McuProject::parse()` 把「缺 `projectName`」判为无效并在理由里写明是 v2.22 前的旧工程。**口径限定**：只接 `RunMode`（Ctrl+R），F5 需 `RunWorkerFactory`+`Debugger`，留 P3。）→ v2.25（**P0-3 第二片 a：DebugServerSupervisor**。新增 `infra/debugserver/debug_server_supervisor`：命令行按后端拼（pyOCD `gdbserver --target … --pack … -p`、J-Link `-device/-if SWD/-speed/-port`；**OpenOCD 缺 cfg 映射就先报 error，不拼一条只会失败的假命令**）；端口被占自动顺延（`pickFreeTcpPort`）；`start()` 只同步等进程起来 3 s、listen 由输出驱动 + 定时器兜超时（不卡 GUI）；`stop()` 在 Windows 走 `taskkill /F /T` 杀整棵树（M40b：GDB server 常是壳，杀壳子会留下真占探针的子进程）。**9 条新用例真起假 server 进程**（`cmd /c echo listening…& ping`）验 ready 与回收、再用静默进程验超时与失败回收；单测 43→**52 例**（4→5 个用例组，ctest 5/5）。）→ v2.24（**P0-3 第一片：Run 配置工厂**。新建 `src/ide/`：① `mcurunconfiguration` —— `McuRunConfiguration` 懒读 `mcupack/mcu_project.json`（经 `app/mcu_project_file`，不自己手抄字段名），`disabledReason` 只在“读不到工程文件 / 没有构建产物 elf”两条上拦，gcc 与探针缺失不拦（否则没装工具链的人会被锁死在 Run 页，却拿不到能动手的信息）；② `mcurunconfigurationfactory` —— `registerRunConfiguration` + `addSupportedProjectType`（取 CMake 的 `CMakeProjectManager.CMakeProject`），`availableCreators` 用**文件判据**：目录里有可读的 `mcupack/mcu_project.json` 才造配置，`buildKey = projectName` 对齐 CMake target。插件 `initialize()` 注册、`aboutToShutdown()` **先摘除工厂再停线程**。`McuPack.json` 依赖加 ProjectExplorer、`Url` 改 Gitee。编译链路已通（ctest 4/4、`SIM OK`），**但“IDE 里真的出现这条 Run 配置”尚未实机点过**——`RunConfigurationFactory::canHandle` 的过滤语义 IDE 只发布头文件、无源码可核，已按“设了 project type 就一定命中”的保守写法处理，实机待验（M62）。）→ v2.23（**P0-3 读取端预置**：新增 `app/mcu_project_file`，把 `mcu_project.json` 读回 `McuProject` 结构（device/template/toolchain/link/runtime/debug 六段全解，缺 `debug` 段的老工程用默认值不报错），并加一条**写→读闭环**用例：真生成一份工程再读回来逐字段比对（字段名改一边漏另一边会立刻红）。`mcu_project.json` 补 `projectName`（RunConfiguration 要显示工程名）。单测 42→**43 例**（generator 8→9）。这样 P0-3 的 `McuRunConfiguration` 有现成的取数入口，不用自己解析 JSON、也不用去猜 `QSettings`。v2.22（**P0-2 第 4 步落地：向导 P4~P6 + 调试参数预填**。① 新增 `ui/wizard/toolchain_page`（P4：gcc 目录 + 后台探测红黄绿 + debug/release 优化 + C 标准）、`debug_page`（P5：后端/探针/端口/超时/冻结看门狗/烧录校验）、`summary_page`（P6：进入页面时现读前五页，给冲突提示与落盘清单，**不给编造的 Flash/RAM 预测**）；② 新增 `app/toolchain_probe_task`（M61 同一条纪律：`ToolchainProbe` 内部是 `QProcess::waitForFinished`，一次探测十来个程序，不能在 GUI 线程跑）；③ **P5 的 6 个字段终于有落点**：`mcu_project.json` 新增 `debug{backend,probeSerial,portBase,freezeWatchdog,flashVerify,timeoutSec}` 与 `runtime{printfUart,led{port,pin,activeLow}}`，此前这些字段只在 `SettingsStore` 与 `GenerationRequest` 里空转；`GenerationRequest` 补 `debugTimeoutSec`；④ 工厂接 6 页，`generateFiles()` 的 gcc/优化/C 标准/调试参数一律从**页面**读（设置页退化为默认值来源）。端到端实测：生成 17 文件 → `cmake --preset debug` + `--build` 5/5 → FLASH 5636 B / RAM 436 B。v2.21（**M61 退出路径收尾**：外部审计指出"插件销毁时 delete 仍在 run() 的 QThread → Qt qFatal → IDE abort"，核对后**成立**（v2.20 的三任务析构 `wait(10s)` 只是缩小窗口：`ToolchainProbe` 单次默认 15 s，诊断要跑多次探测，10 s 等不到）。修法：① 新增 `app/thread_stop.{h,cpp}`：`stopThread(thread, waitMs=20000)` = `requestInterruption()` + `wait()`，超时再 `terminate()` + `wait(2000)`（最后手段，对象随即销毁）；② 重写 `McuPackPlugin::aboutToShutdown()` 先停线程再让插件池销毁插件，析构里再兜一道；③ `m_diagTask`/`m_parseTask` 改 `QPointer`，解析动作补“上一次还在进行”防重入（此前只诊断有守卫，可叠 N 个线程 + N 个外部 tar/unzip）；④ 补测：`PackParseTask`（夹具 95 器件）、`PackScanTask`（扫夹具目录）、`stopThread` 真跑一个不响应中断的线程再 delete（若机制失效，测试进程直接 abort）。单测 39→**42 例**（domain 11 / generator 8 / settings 13 / pack_locator 10）。v2.20（**P0-2 第 3 步落地：新建工程向导 P1~P3**。① 新增 `src/ui/wizard/` 四个单元：`project_page`（P1 工程名/目录/覆盖）、`pack_device_page`（P2 pack 下拉 + 器件搜索 + 事实卡，扫描走 `PackScanTask`）、`template_page`（P3 模板/HSE/栈堆/printf 串口/LED 引脚，未实现模板置灰并写原因）、`mcupack_wizard_factory`（`Core::BaseFileWizardFactory` 子类，`generateFiles()` 只拼 `GenerationRequest` 再调 `ProjectGenerator`）。② 新增 `app/GenerationDefaults`（`repositoryRoot()`/`toolchainFile()`），把"仓库根 → 工具链文件"从 UI 里抽到 app 层（D29 过渡实现：环境变量 → 可执行文件上溯 → 放弃）。③ 向导注册进 `IWizardFactory`（creator 用 `QPointer` 防卸载后悬空），工具菜单加「新建 MCU Pack 工程…」直达；`GeneratedFile` 标 `CustomGeneratorAttribute|ForceOverwrite`（写盘只由生成器做），`CMakeLists.txt` 带 `OpenProjectAttribute`。④ 三个 `QThread` 任务补析构等住（`requestInterruption()` + `wait(10s)`），避免向导关掉时 `QThread destroyed while running`。⑤ 单测 38→**39 例**：新增 `generationDefaultsFindToolchain`（找不到 `cmake/arm-none-eabi.cmake` 直接红）。⑥ 端到端：向导等价参数 → `cmake --preset debug` **4.9 s 一次通过** → `--build --preset debug` 5 步全绿 → `stm32f103ze.bin` 5732 B（FLASH 5636 B / RAM 436 B）。**未验**：桌面控制在本轮不可用，IDE 内手点一遍向导仍待人工确认；P2 事实卡的"SVD 中断数"留 P4；`cmake/arm-none-eabi.cmake` 随插件资源分发留 P4）。v2.19（**M40 + M61 落地**：① M40 三道上限全部落：`PackArchive::Limits{maxEntries=20000, maxEntryBytes=512 MB, maxTotalBytes=4 GB}`（打开即判条目数与中央目录声明的解压总量；`read()` 读前按声明 size 预检、读后按实际长度复核并累计）；`PdscReader::Limits{maxBytes=64 MB, maxDepth=32, maxElements=5 000 000}`（超限立即中止并报行号）。M40 拆 **M40a**（解析上限 ✅）/ **M40b**（残留进程与临时文件回收 🔴，随 P0-3）。② M61 线程化：新增 `EnvironmentCheckTask` / `PackScanTask` / `PackParseTask` 三个 `QThread`，诊断、单包解析、根目录扫描全部离开 GUI 线程；`EnvironmentCheck` 拆出纯数据 `EnvironmentRequest` 快照（QSettings 只在主线程读）。③ 单测 26→**38 例**（domain 11 / generator 7 / settings 10 / pack_locator 10）。v2.18（**审计收口**：① M56 第二处超时补 `SW=HSI` 回写（先写 SW=PLL 再超时只置标志，会让硬件稍后锁定时实际 72 MHz 而软件按 8 MHz 算）；`host_sim` 新增 `-Clock` 桩真跑两条失败分支，回滚旧实现立即判红。② M11 拆 **M11a**（本地 `build.ps1 -Test` ✅）/ **M11b**（Gitee Go CI 🔴 未做，仓库确无任何 CI 配置），M21/M22/§11 的 CI 措辞同步。③ 补 `LICENSE`（GPLv3 全文）、`THIRD-PARTY.md`、`LICENSES/Apache-2.0.txt`、`tests/data/ST-SLA0044.txt`；改正 `tests/data/README.md` 里“不随产品分发”的错误说法（公开 Gitee 推送即分发）。④ 新增 **M61**（诊断与 pack 扫描不得占 UI 线程），并在 M40 记下核查结论（两个解析器现在零上限）。v2.17（**批次 B 收尾**：⑩ `EnvironmentCheck` 改走 `Infra::ToolchainProbe`（不再自己跑 `--version`），生成器按 `ToolchainProfile` + 探测结果把 `MCU_CPU/MCU_FPU/MCU_FLOAT_ABI/MCU_THUMB/MCU_USE_NANO/MCU_USE_NOSYS` 写进 preset，并落进 `mcu_project.json` 的 toolchain 段；⑨ 模块归位：`PackArchive`/`PackLocator` 搬进 `src/infra/pack/`、命名空间 `App→Infra`，`PdscReader::readFile()` 删除（domain 层零 `QFile/QDir`）。v2.16（**批次 B 第一段落**：④ PLL 两处死等改成限时 + 回退 HSI 并置 `g_mcupack_clock_failed`（main 里打印降级提示）；⑤ 落 `tests/data/`（`mini-f1.pack` 105 KB + `core_cm3.h`），7 处 QSKIP 全部消除，`build.ps1` 新增 `-Test` 跑 ctest。v2.15（**施工前口径校准**：① 清除 48 处“复用 BareMetal”旧口径并重写 §1.3 非目标，§3.4 改为“不可复用”证据表；② 重算 MVP 工期 11 周→**12 周**，删除“复用省 1.5~2 周”作废脚注；③ §9 P0 正式拆 P0-1~P0-4，调试验收整体移入 P0-3 且只要求 ZET6 上板；④ 新增 M56（PLL 死等）/ M57（SimulatorProfile 实验）/ M58（ICoreProfile 抽取）/ M59（模块归位）/ M60（诊断复用 ToolchainProbe），M11 升红；⑤ §5.6.2 加“生成器当前 F1 专用”前置声明并改写成本表；⑥ VCT6 验收口径改为“只验生成与编译”。v2.14：P0-2 第 1~2 步落地（`SettingsStore` / `PackLocator` / `EnvironmentCheck` / 设置页五子页 / `mcupack_packs`；补 9 个生成字段；`QZipReader` extra-field 兜底，详见 §6.13.6.1）。v2.13：§6.12.8 官方文档对账 + 外部资料定级 + 自建 F103 机型成本评估。v2.12：§6.12.6 板级实测 + §6.13 字段级规格）
> 日期：2026-11-18（版本口径校正；最后正式版本记录日期为 2026-11-15）
> 基线：Qt Creator 20.0.2（实装于 `D:\Qt\qtcreator-20.0.2`）
> 状态：**源码开发已启动**（P-1 环境 ✅、P0-1 解析 ✅、M1 REG 竖线 ✅、M24 presets ✅、P0-2 第 1~4 步 ✅、P0-3 读取端 ✅、P0-3 第一片（Run 配置工厂）✅、P0-3 第二片 a/b（DebugServerSupervisor + Ctrl+R 真停 main）✅、v2.27 返修 4 条 ✅、M35 `ProbeDetector` ✅、v2.29 产物路径与两处同步阻塞 ✅、**v2.30 §5.2 用例层 ✅、v2.31 生成器拆分（1001→编排 339 / 渲染 719 / 写盘 44）✅、v2.32 UI/IDE 分层 + 设置页五子页拆分（ui 越界 6→0 处、115 例 11 组 11/11）✅、v2.33 §5.4 规则 1 落地（`SettingsStore` 76→10、117 例 11 组 11/11、`noGodClasses` 断言上线）✅、v2.34 §5.4 规则 5 落地（入口 271→140 行、`pluginEntryStaysAssemblyOnly` 断言上线、120 例 11 组 11/11）✅、v2.35+v2.36 分区全链 / M47/M50 / 向导生成去副作用与自动打开 ✅、**v2.37 M58 ICoreProfile 抽取（生成器去 F1 专用、假 F4 档案证明零改动换内核、14 组 227 例 14/14）✅、v2.38 调试工具位置解析统一（修 pyOCD 误报未找到、解锁 B2）✅、v2.39 芯片系列目录 + M62 自动 Kit 收尾 ✅、**v2.40 P0-3 F5 真调试（Debugger 插件 + gdbserver，真机验收通过）✅、v2.41 CM4/F4 内核档案落地（生成链路去 F1 默认假设、chip_catalog 选包口径修复）✅、v2.42 调试链路增强（probeKind/OpenOCD cfg 选型 + SVD 外设寄存器视图与浮动面板）✅、v2.43 Kit 接管收尾（活动 RC 钉到 McuPack.RunConfig）✅、**v2.44 P0-4 模板扩展（SPL/LL/HAL 三套模板落地、四套真编译 reg 36.1 KB / spl 58.2 KB / ll 47.3 KB / hal 96.1 KB 全过）✅、**v2.45 烧录擦除选项 + 闪烁修复（eraseMode 三后端贯通、J-Link flash erase 方言真机修正、pyOCD --uid 绕 GBK 崩溃、DAP@F103ZET6 与 J-Link@F407VE 真机验收通过）✅、v2.46 右键免 cmake / 外设库勾选导入 / Run 页随时换调试器 / M65 VTOR 写死修复（DAP@F103ZET6 勾选 ADC/CAN/SPI 真机验收通过、分区工程真机读 VTOR=0x08004000）✅、**v2.47 F4 全模板落地（M67 第一站 + M66 家族化实战：FamilyTraits 表驱动、SPL@F4 拒绝、外设目录/资产路径/LL·HAL main F4 分支、真编译门 11 组、J-Link@F407VE 真机验收）✅、v2.48 Keil 配置缺口收口（M64 六项 + M63 烧录第二期，真机验收）✅、**v2.49 M68-①② 分区可视化与 boot 跳转（拖动分区条 + 分区表常量段 + DAP boot→app 接力真机验收）✅、**v2.50 M68-③ 运行期分区表（CRC + 双槽冗余防断电 + F1 Flash 驱动，DAP@F103ZET6 六场景真机验收：兜底/切镜像/seq 仲裁/坏槽回落/真写路径）✅、**v2.51 M69-① Pack 在线下载与落库（pidx 解析+缓存 / Qt 原生下载器 https-only / F.2 校验链 / 版本并存落库+installed.json / 商店最小 UI+向导 P2 入口；新 test_packstore 10 例，QTcpServer 本地 HTTP 夹具）✅、**v2.52 M69-② 下载加速与健壮性 + 工具链下载中心（镜像降级链+加速前缀 / 代理表单 host+port / 双连接 Range 续传+分片合并 / aria2 RPC→CLI→Qt 三级回退（≥50MB 才启用）/ 七工具下载中心（GitHub Releases 查询+zip 解压+zip-slip 防护+离线手动模式）；新 test_toolcenter 9 例（aria2 真进程用例缺席即 QSKIP）、test_packstore +4 例；实测坑：QLatin1String 包不住全角分号、Qt 6.11 内容类错误枚举无 Error 后缀、QNetworkReply 分片进度双重计数）✅、**v2.53 M69-② 尾款收口（统一引擎选择器 `chooseDownloadEngine` 收口两处引擎判定+候选改写、PackStoreTask 与下载中心共用；mdwpack 无器件包：parse 0 器件不再报错、装成功带 warning 透传商店——扫描/向导/生成器同口径人话；test_packstore +2 例；build.ps1 真编译限 -j2 防 cc1 OOM）✅、**v2.54 M70-① 已装 pack 更新提示（check_pack_updates 本地对账不碰网络、isNewerVersion 分段数值比较、pack_updates_dialog 仅提示+打开商店过滤预设、菜单三态入口、resolvePacksRoot 提公共收 SettingsStore；test_packstore +3 例；实测坑：门禁 OOM 真凶=TabletInputService 泄漏 8GB 提交内存+内核漏 30GB，提权停服务后恢复）✅、**v2.55 M70-② 过期缓存提示 + M70-③ OTA 第一期定盘（PackIndexCache::ageMs + formatCacheAge、离线/下载失败两处状态栏带出缓存年龄；OTA 定盘见 §6.4.5 尾：探针 A/B 槽更新留 v2.56；test_packstore +2 例）✅**；单测基线 **16 组 16/16**；下一站 **M70-③ OTA 第一期（§6.4.5 尾定盘，v2.56：探针烧备用槽 + 写运行期表切 active + 回滚验收）**；多核心家族路线图 §6.4.4 + 资产清单 `资产下载清单.md` 已定盘（M67 逐家族推进，F4 已落地））

> **v2.46 计划（2026-11-13 定稿，用户确认范围：全部一起；下一站由 §6.8 Pack 下载顺延）**——起因：用户四连问「SPL/LL/HAL 外设怎么导入选 ADC/CAN？编译 LED 没见库函数？能否右键加文件免 cmake？建完工程能否随时换调试器？」。核查结论：① 外设导入**未实现**——v2.44 是固定裁剪集（SPL 仅 rcc/gpio/usart、LL 仅 rcc/gpio/usart/utils、HAL 仅 rcc/gpio/uart/dma/cortex/flash），ADC/CAN/SPI/TIM 等要手动拷；库全量源码已在仓库（`tools/sdk/Device/StdPeriph_Driver`、`stm32f1xx-hal-driver`），做成勾选是数据活。② LED 无库函数是设计使然——reg 模板 main.c 直写寄存器，无需任何库；SPL 模板才走 `GPIO_Init`（对应 .c 已在编译清单）。③ CMakeLists 是显式文件列表（`add_executable` 列死 src/main.c 等四件 + extraSources），加新 .c 必须手改 cmake；QtC 右键 Add New 会改 CMakeLists 但与「生成物请勿手改」注释冲突。④ 换调试器**未实现**——backend/probeSerial 只在向导时写进 `mcu_project.json`（`mcurunconfigurationfactory.cpp:305-311`），建完工程无 UI 可改。**四项工作包**：
> - **A. 右键加文件免 cmake**：`project_renderer::cmakeListsSource` 增 `file(GLOB MCU_USER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/user/*.c)`，`add_executable` 追加 `${MCU_USER_SOURCES}`；`main.c`（用户唯一可随意改的文件）挪进 `src/user/main.c` 归位一处，生成物/vendor 仍显式列表。用户右键往 `src/user/` 加文件即自动进编译，CONFIGURE_DEPENDS 触发 Ninja 重新 glob。老工程不受影响（重新生成才换布局）。测试：renderer 断言 GLOB 行与 `${MCU_USER_SOURCES}` 出现。
> - **B. 外设库勾选导入（F1 家族先行）**：`template_catalog` 每模板加外设目录数据 `{key, 显示名, assets(.c/.h), 额外 include 目录, 依赖外设, HAL 模块宏}`；候选集 SPL：usart/adc/can/spi/i2c/tim/dma/exti/rtc/flash/wwdg/iwdg（`Device/StdPeriph_Driver/src/stm32f10x_xxx.c`）；LL：ll_adc/ll_spi/ll_i2c/ll_tim/ll_dma/ll_exti/ll_cortex/ll_system/ll_bus（USE_FULL_LL_DRIVER 面）；HAL：hal_adc(+ex)/hal_can(+ex)/hal_spi(+ex)/hal_tim(+ex 及依赖)/hal_i2c(+ex)/hal_exti/hal_rtc(+ex)。`TemplatePage` 模板下方加「外设库」勾选区（RCC/GPIO 默认勾死不可去，reg 模板整区置灰）；`GenerationRequest.selectedPeripherals` 贯通 → `project_generator` 拷贝资产；HAL 按勾选给 `stm32f1xx_hal_conf.h` 补开 `HAL_XXX_MODULE_ENABLED`（扩展现有 `project_generator.cpp:435-440` conf 裁剪面），SPL 往合成 `stm32f10x_conf.h` 补 `#include`，CMake extraSources/extraIncludeDirs 由目录自动出。main.c 只对默认集生成业务片段，新增外设附最小初始化示例注释。风险：HAL 的 ex/跨模块依赖链与头尾齐全性——以「真编译门」为准（build.ps1 四模板循环扩展勾选组合）。测试：目录资产存在性（夹具/真 pack 双轨）、conf 宏、CMake 清单端到端。
> - **C. Run 页随时换调试器**：`McuRunConfiguration` 重写 `createRunConfigurationWidget()`——下拉：后端（pyOCD/J-Link/OpenOCD）、探针（「刷新」= ProbeDetector 扫描列表）、连接模式、烧录擦除（sector/chip）、烧录校验；apply 时同步 `m_data.debug.*` 并写回 `<工程>/mcupack/mcu_project.json`（走 `app/mcu_project_file`，不手抄字段名），F5/Ctrl+R 立即用内存值。测试：json 写回读回、widget↔data 往返（逻辑函数级 + offscreen 控件级）。
> - **D. 说明性文案**：summary 页/README 补一句「reg 模板 LED 为寄存器直写，无库函数是设计使然」。
> - **顺序**：A → C（改动小、解用户痛点）→ B（数据活最大、依赖真编译门）→ 真机回归（DAP@F103ZET6 勾 ADC/CAN/SPI 重新生成 + 编译 + F5）→ 文档/2.46.0/提交。
> - **不在本期**：Pack 在线下载（§6.8）、F1 以外家族的外设目录（目录结构已按「加家族只加数据」设计）。烧录选项缺口已对标收口进 **M63**（§6.6.9：下载后运行、复位类型细分；RAM for Algorithm 与多算法 UI 裁定不做——gdbserver 架构下无注入点）；Target/C/C++/Linker 配置缺口收口进 **M64**（§6.4.3：用户宏/include、警告等级、RAM 覆写、第二 RAM 块、链接杂项）；**M65 VTOR 写死缺陷（§6.4.3）是正确性问题，建议 v2.46 内或紧随修复**。

---

## 0. 本次修订摘要（v1.0 → v2.0）

> **v2.7（2026-11-09）**：完备性复审已做，结论见 §15.4。三处硬事实修正（BareMetal 零导出、Debugger 公开入口可用、Qt6Test 就位）；新增 M29~M35 与 D20/D21；**D12 / D20 / D21 已于 2026-11-09 定案**：
> 调试走**自研 RunConfiguration**（不碰 BareMetal）；默认后端 **pyOCD**（J-Link 走自家 GDB Server，OpenOCD 兜底）；单测 **Qt Test + ctest**。

> **v2.8（2026-11-09）**：编译/链接全链路按实物核对完成（GCC 12.3.1 包 **41 个 exe**、`nano/nosys/rdimon` specs 齐全；pyOCD 为 `pyocd.exe` + `_internal` 免 Python；OpenOCD 带完整 `scripts/`；CMake 3.30.5 / Ninja 1.12.1 实测），写入**附录 I**。
> 新增 **M42 链接期要件 / M43 产物规范 / M44 工具链抽象**；**D25（newlib-nano + nosys）/ D26（12.3.1 + `-std=gnu11`）/ D27（能力位驱动、零版本分支）已于 2026-11-09 定案**；新增 **§6.12 工具链抽象**，确立"15.2 及以后版本只加一份 JSON、不改代码"。
> **v2.9（2026-11-09）**：第三轮"真机上会咬人吗"审计完成（**§15.6**），新增 **M46 产物定位与可移植性 / M47 探针选择与连接模式 / M48 调试期看门狗冻结 / M49 C++ 变体 / M50 编码与路径约束 / M51 第三方警告隔离 / M52 明确不做清单**；新增 **D29 路径策略 / D30 多探针选择 / D31 看门狗冻结**。此外 **§6.6.8 已确认调试为 Qt Creator 原生对接**（`debuggerRecipe` + `AttachToRemoteServer`），外设 SVD 与串口两处 IDE 无内置（M45）。
> 另：**部署工具已落地并实测**（`tools/setup/mcupack-setup.ps1` + `.cmd`，§15.8 / M53 / D32）：探测 IDE 与工具链、备份后安装 dll、hash 校验、回滚、卸载，换机器一条命令。


v1.0 是在“不知道本机装了什么”的前提下写的通用规划。本次逐一核对了 `E:\work\mcuPlugin`、`D:\Qt`、本机工具链与 Qt Creator 20.0.2 的实际安装内容，主要修正如下：

| # | 项目 | v1.0（推测写法） | v2.0（实测校准） |
|---|---|---|---|
| 1 | 目标 IDE 版本 | 14 LTS / 15 / 16 待定（Q1） | **锁定 20.0.2**：本机已装，且带开发头文件与 CMake 导出文件 |
| 2 | 插件构建方式 | “依赖 Qt Creator 的 plugin 宏”，语焉不详 | `find_package(QtCreator)` + `add_qtc_plugin(...)`；**C++20**、CMake ≥3.20、Qt ≥6.8.3、MSVC ≥19.30 |
| 3 | 插件入口 | `bool initialize(QStringList&, QString*)` | **`void initialize()`**（另有返回 `Utils::Result<>` 的可重写版本） |
| 4 | 项目注册 | `ProjectExplorer::IProjectManager` | 该接口在 20.x 已不存在（正确替代是 `ProjectManager::registerProjectType<T>()`）；**但本项目决定不注册自定义项目类型**，生成纯 CMake 工程交给 IDE 自带支持（§6.10） |
| 5 | 调试链路 | 自研 OpenOCD/GDB 集成，排 3~4 周 | **自研 RunConfiguration + GDB Server Provider**（D20）：内置 BareMetal 插件只导出 2 个符号、不可复用（§3.4），工作量维持 3~4 周 |
| 6 | Qt 版本 | 未识别风险 | 插件必须用 **Qt 6.11.x msvc2022_64**（IDE 内置 Qt 6.11.2）；本机现装 6.12.0，**直接用会错配** |
| 7 | 工具落位 | 无 | `tools/` 已有 10 类离线包，给出解压落位、路径与校验点（附录 A） |
| 8 | 工作量 | 约 13 周（MVP） | 约 **12~14 周**（调试链路自研、Keil 工具链解析同样不可复用（§3.4），不再有 1.5~2 周折扣） |
| 9 | 调试配置体验 | “用户自己建 Device / 填 Provider / 选 cfg / 填端口” | **一键默认参数**：器件推导 → 工程生成即落位 → 工具栏一键调试（§6.6） |
| 10 | 模板形态 | 裸寄存器 / LL / HAL 三选一待定 | **四套模板并存**：寄存器 / 标准库(SPL) / LL / HAL，向导内任选（§6.4.1） |
| 11 | Pack 获取方式 | 本地目录 + 手动导入 | **内置 Pack 商店**：在线索引、主动取官网最新版、GitHub 加速、手动链接兜底（§6.8） |
| 12 | 工具链分发 | 未明确 | **不捆绑**：只检测 + 提供官方下载链接 + 支持手动指定；可选挂 **aria2 下载引擎**（§6.8.6） |
| 13 | 首批器件范围 | M3+M4（F103ZET6 / F407） | **M3 先行**：`STM32F103ZET6`（144pin）+ `STM32F103VCT6`（100pin）；**F4 列暂不做**，模板与内核解耦，后续加器件即可 |
| 14 | 架构拆分 | 只列模块名，无分层 / 无依赖方向 / 无数据流 | **五层分层**（ui → app → domain/infra/ide）+ 依赖规则 + 四条主数据流 + 8 条防上帝类硬规则（§5） |
| 15 | 知识来源 | 凭文档推测 pack 结构 | **实解两个 pack**（F1 95 器件 / F4 149 器件）：发现 Keil DFP 只有 ARM 语法 startup、`Dname` 与订购型号不同名、变体只在部分系列存在（§6.1.1） |
| 16 | 模块装载形态 | 未考虑 | **单插件 dll + 三个内部静态库**（domain / infra / app）：部署一个文件，边界由链接关系强制（§5.5） |
| 17 | 构建接入（Kit / 编译器） | 完全没写，只写了调试 | **补 §6.9**：实测确认内置 BareMetal 无 ARM GCC 工具链、`CustomToolchain`/`GccToolchainFactory` 未导出 → 定“引导式半自动 + 自包含 toolchain 文件 + CMake presets”；并纠正工程元数据目录 `.qtc/` → `mcupack/`（Qt Creator 无 `.qtc` 约定，工程设置实际在 `*.user`） |

---

## 1. 项目定位

### 1.1 一句话定位

> **基于 CMSIS-Pack 的 Qt Creator 单片机项目向导插件**：新建工程时直接选芯片（与 Keil 同源），自动生成可编译、可下载、可调试的工程；**四套模板（寄存器 / 标准库 SPL / LL / HAL）任选**，主走 **arm-none-eabi-gcc**，可选 **Keil armclang**；内置 **Pack 商店**在线获取官方最新包，不捆绑任何二进制。

### 1.2 解决的真实痛点

| 痛点 | 现状 | 本插件价值 |
|---|---|---|
| Keil 闭源、体积大、授权麻烦 | 只能用 Keil 或破解 | 开源 IDE + 开源工具链 |
| STM32CubeIDE 体验差 | Eclipse 内核，卡 | Qt Creator 原生体验 |
| 自己搭 GCC 工程门槛高 | 链接脚本、启动文件、宏全靠手工 | 从 Pack 自动带出，一键生成 |
| 芯片库维护成本高 | 自己写 JSON 表 | 直接复用厂商官方 `.pack`，与 Keil 一致 |
| 工具链版本乱配导致调试失败 | 到处踩坑 | 内置兼容矩阵 + 自动探测 + 自检 |

### 1.3 目标 / 非目标

**目标（In Scope）**
- 从本地 CMSIS-Pack 读取芯片（厂商 → 系列 → 型号），字段与 Keil 器件库一致
- 新建工程向导：芯片选择、内核 / 内存 / SVD / 启动文件自动填充
- 生成 CMake + GCC 工程，一键编译、一键下载、一键 GDB 调试
- 可选生成 armclang 工程（依赖用户本地合法 MDK 授权）
- **四套工程模板**：寄存器（REG）/ 标准库（SPL）/ LL / HAL，同一芯片可任选
- **内置 Pack 商店**：在线索引、下载/更新、GitHub 加速与手动链接兜底；**不捆绑**任何工具链或芯片包
- 工具链探测、版本兼容校验、调试链路自检
- **调试零手工**：生成工程即带完整调试配置（参数由器件推导），点一次“调试”就能停在断点

**非目标（Out of Scope，明确不做）**
- ❌ 不做 Keil 授权绕过 / 破解，不内置任何商业编译器
- ❌ 不承诺 `.uvprojx` 无损迁移（最多尽力而为导入）
- ❌ 不模拟 Keil 私有运行时（RTX 魔术寄存器、Keil 专有启动代码行为）
- ❌ 不复刻完整 Pack Installer 的组件依赖解析（交给 `cbuild` 或后续版本）
- ❌ **不自研调试协议栈**：GDB Remote 协议、flash 算法、target description XML 一律交给 pyOCD / JLinkGDBServerCL / OpenOCD 现成后端；但 **RunConfiguration、GDB Server 拉起与端口管理、断点/复位交互由本插件自己实现**（IDE 内置 BareMetal 插件零导出、不可复用，见 §3.4）
- ❌ 首版不做 SVD 外设寄存器面板（列为加分项）

---

## 2. 环境基线（实测，2026-11-09）

### 2.1 主机与磁盘

| 项 | 实测值 |
|---|---|
| 操作系统 | Windows（本地 PC，PowerShell 7.6.4） |
| Python | 3.13.16 / 3.15.0b4（可用，写解析验证工具没问题） |
| Git | 2.41.0.2（`C:\Program Files\Git`，已装） |
| 磁盘 | C: 余 151.6 GB；E: 余 89.0 GB（**构建目录放 E:**） |
| Visual Studio | **未安装**（`vswhere -all` 返回空，仅有 Installer 目录）→ 当前唯一硬阻塞 |

### 2.2 已就位资产（不是“计划下载”，是“已经躺在盘上”）

| 类别 | 实测位置 | 版本 | 状态 / 用途 |
|---|---|---|---|
| **Qt Creator（IDE）** | `D:\Qt\qtcreator-20.0.2` | 20.0.2 | ✅ **可直接开发插件**：含 `include\qtcreator\src\{libs,plugins,tools}`、`lib\cmake\QtCreator\*`（`add_qtc_plugin` 等）、`lib\qtcreator\plugins`（197 个插件文件）、导出目标 130+（`QtCreator::Core/ProjectExplorer/Debugger/Utils` 等；**`BareMetal` 只有 lib 文件、dll 内零导出，不可链接**，见 §3.4 修正块） |
| IDE 内置 Qt | 同上 `bin\Qt6Core.dll` | **6.11.2** | 插件二进制必须与之一致（决定选型，见 §2.4） |
| Qt SDK 6.12.0 | `D:\Qt\6.12.0\msvc2022_64` | 6.12.0 | ⚠️ 完整但**跨 minor，不可用于建插件**（可留作建 IDE 自版本） |
| Qt SDK 6.11.1 | `D:\Qt\6.11.1` | 6.11.1 | ⚠️ 只装了 Android ABI，**缺桌面 kit** |
| **Qt SDK 6.11.3** | `D:\Qt\6.11.3\msvc2022_64` | **6.11.3** | ✅ **当前构建实际使用者**：`bin\Qt6Core.dll` = 6.11.3.0，含私有头（`qzipreader_p.h`）；无 `Qt6::CorePrivate` 导入目标（CMake 需推算头路径，见 G.6） |
| Qt 5.15.2 | `D:\Qt\5.15.2`（mingw81 32/64） | 5.15.2 | 与本项目无关 |
| CMake | `D:\Qt\Tools\CMake_64\bin\cmake.exe`；另有 `tools\cmake-4.4.5-windows-x86_64.zip` | 可用 | ✅ 直接可用 |
| Ninja | `D:\Qt\Tools\Ninja\ninja.exe`；另有 `tools\ninja-win\ninja.exe` | 可用 | ✅ 直接可用 |
| arm-none-eabi-gcc | `tools\xpack-arm-none-eabi-gcc-{10.3.1-2.3, 12.3.1-1.2, 15.2.1-1.1}-win32-x64.zip` | 10.3 / 12.3 / 15.2 | 未解压；均含同套装 gdb |
| OpenOCD | `tools\openocd-xpack-0.12.0-7-win32-x64.zip`（另有一份 `openocd-xpack-0.12.0-7.zip` 重复） | 0.12.0 | 未解压；自带 `scripts\target` |
| pyOCD | `tools\pyOCD-0.46.1.zip`、`pyocd-windows-0.46.1.zip` | 0.46.1 | 未解压 |
| J-Link | `tools\JLink_Windows_V{798i, 812g}_{i386, x86_64}.exe` + 同名解包目录 | V7.98i / V8.12g | 建议装 **V8.12g x86_64**（含 GD32H7、STM32U5 器件） |
| Qt Creator 源码 | `tools\qt-creator-opensource-src-20.0.2.zip` | 20.0.2 | 27,559 条目；查 API / 必要时自建 IDE 的兜底 |
| Qt Creator 安装包 | `tools\qt-creator-opensource-windows-x86_64-20.0.2.exe` | 20.0.2 | 已安装完成（无需再用） |
| Qt Creator Dev 包 | `tools\qtcreator_dev.7z`（14 MB） | 未知 | ⚠️ LZMA 未解包（缺 7-Zip）；当前 IDE 已带开发文件，**大概率可不用** |
| 7-Zip | 无 | — | ❌ 缺，装一个便于处理 `.7z` / `.pack` 人工排查 |

### 2.3 缺口清单（按阻塞程度）

| # | 缺口 | 影响 | 解决方式 |
|---|---|---|---|
| G1 | ~~VS 2022 / MSVC 未安装~~ **✅ 已解决** | 无编译器，插件一行代码都编译不了 | 实装为 **VS 2026 Insiders 18.12**（`C:\Program Files\Microsoft Visual Studio\18\Insiders`），MSVC 用 **14.44**（`-vcvars_ver=14.44`），Windows SDK 10.0.26100 已在 `(x86)` 下；**不需要在 VS 里补装 SDK**，是注册表 `KitsRoot10` 指错，靠 `build.ps1` 补环境变量绕过（G.1/G.2） |
| G2 | ~~Qt 6.11.x msvc2022_64 缺失~~ **✅ 已解决** | 用 6.12.0 建插件会在加载期找不到 6.12 才有的符号 | 已装 **6.11.3**（`D:\Qt\6.11.3\msvc2022_64`），插件已用其构建并成功加载 |
| G3 | CMake / Ninja / GCC / OpenOCD / pyOCD 全在压缩包里 | 探测逻辑无对象可测 | 按附录 A 解压到 `tools\sdk\`，不改全局 PATH |
| G4 | `C:\Qt\qtcreator-20.0.2` 残留（只剩 `QtCreatorUninst.exe`） | 误当 SDK 路径 → 配置全错 | 明确只用 `D:\Qt\qtcreator-20.0.2`；残留可删（可选） |
| G5 | 无 7-Zip | 打不开 `qtcreator_dev.7z` / 手工看 `.pack` 内容 | 装 7-Zip |
| G6 | ST-Link 固件升级工具（STSW-LINK007）未下载 | 老 ST-Link V2 固件是调试失败高频根因 | P3 前下载备用，不阻塞开发 |
| G7 | 硬件回归板卡未确认 | P0/P3 的“断点停住”验收没有对象 | 需你提供：板卡型号 + 下载器（见 Q10） |

### 2.4 版本锁定结论（本节决定后面所有模板）

| 维度 | 锁定值 | 理由 |
|---|---|---|
| IDE | **Qt Creator 20.0.2**（`CompatVersion` 20.0.0） | 本机唯一实装版本，且带全套插件开发文件 |
| 编译器 | **MSVC 2022（19.30+）** | Qt Creator 20 源码里 `IDE_MSVC_VERSION_MIN 19.30`，低于此直接 FATAL_ERROR |
| 构建 Qt | **Qt 6.11.x `msvc2022_64`**（6.11.2 首选；6.11.3 同 minor patch 可用） | IDE 内置 `Qt6Core.dll` = 6.11.2；`QTC_QT_VERSION=6.11.2`。同 minor 的 patch 版本之间 Qt 保证二进制兼容，跨 minor（6.12→6.11.2）不保证。**必须整包装**（Concurrent/Core/Gui/Widgets/Network/PrintSupport/Qml/Sql 缺一不可，只装 qtbase 会 `find_package` 失败） |
| 构建系统 | CMake **3.30.5**（Qt 自带 `D:\Qt\Tools\CMake_64`）+ Ninja | `tools` 里的 CMake 4.4.5 仅备用：CMake 4 移除了旧兼容策略，Qt Creator 的 CMake 脚本可能直接报错 |
| C++ 标准 | **C++20** | 20.x 插件必须 C++20，`CMAKE_CXX_EXTENSIONS OFF` |

> **明确红线**：不要用 `D:\Qt\6.12.0\msvc2022_64` 编插件。Qt 的兼容承诺是“旧编译产物跑在新库上”，反向（6.12 编、6.11.2 跑）在插件加载期就可能因符号缺失失败。

---

## 3. 插件技术基线（Qt Creator 20.0.2 实测）

### 3.1 构建契约（从实装文件读出，非猜测）

| 项 | 值 | 出处 |
|---|---|---|
| CMake 最低版本 | 3.20 | `CMakeLists.txt` |
| C++ 标准 | C++20（强制，不回退） | `CMakeLists.txt` |
| Qt 最低版本 | 6.8.3 | `cmake/QtCreatorAPI.cmake` |
| MSVC 最低版本 | 19.30（VS2022） | 同上 |
| IDE 版本 / 兼容版本 | 20.0.2 / 20.0.0 | `QtCreatorIDEBranding.cmake` |
| 构建 IDE 所用 Qt | 6.11.2 | `lib/cmake/QtCreator/QtCreatorConfig.cmake` |
| 插件 CMake 入口 | `find_package(QtCreator REQUIRED)` → `add_qtc_plugin(target ...)` | 同上 |
| 插件安装目录 | `<IDE>/lib/qtcreator/plugins` | 实测目录结构 |
| 插件依赖声明方式 | `PLUGIN_DEPENDS Core ProjectExplorer ...` → 生成 json `Dependencies` | `add_qtc_plugin` 参数表 |

### 3.2 最小插件骨架（以 20.0.2 自带 `helloworld` 为蓝本）

```cpp
#include <extensionsystem/iplugin.h>

namespace McuPack::Internal {

class McuPackPlugin final : public ExtensionSystem::IPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QtCreatorPlugin" FILE "McuPack.json")

public:
    McuPackPlugin() = default;
    ~McuPackPlugin() final = default;

    void initialize() final;            // 20.x 样例用的是“无参 void 版”
    void extensionsInitialized() final;
};

} // namespace McuPack::Internal
```

配套 `CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.20)
project(McuPackPlugin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(QtCreator REQUIRED)

add_qtc_plugin(McuPack
  VERSION 0.1.0
  COMPAT_VERSION ${IDE_VERSION_COMPAT}
  PLUGIN_DEPENDS Core ProjectExplorer
  SOURCES
    mcupackplugin.h
    mcupackplugin.cpp
    mcuppackconstants.h
)
```

配套 `McuPack.json`（字段名按 20.0.2 实测样例）：

```json
{
  "Id" : "mcupack",
  "DisplayName" : "MCU Pack",
  "Name" : "McuPack",
  "Version" : "0.1.0",
  "CompatVersion" : "20.0.0",
  "VendorId" : "mcupack",
  "Vendor" : "",
  "Copyright" : "",
  "License" : [ "MIT" ],
  "Description" : "CMSIS-Pack based MCU project wizard for bare-metal ARM targets.",
  "Url" : "",
  "Dependencies" : [ { "Name" : "Core" }, { "Name" : "ProjectExplorer" } ]
}
```

> 注意：`IPlugin` 基类另有 `virtual Utils::Result<> initialize(const QStringList &arguments)`；样例不重写它，只重写无参 `initialize()`。若 P0 需要向 IDE 报初始化错误，再重写带参版本并确认其与无参版的调用关系（列为 P0 首个实测点）。

### 3.3 项目向导 / 项目注册（纠正 v1 的过时写法）

| 能力 | 20.0.2 实际 API | 说明 |
|---|---|---|
| 新建工程向导 | `Core::IWizardFactory`（`WizardKind::ProjectWizard`） | `setSupportedProjectTypes()` 决定归类；`setCategory()` 控制“项目”面板分组；`setDetailsPageQmlPath()` 可挂 QML 详情页；用 `registerFactoryCreator()` 注册；`runWizardImpl()` 为纯虚 |
| 向导页面 | `Utils::Wizard` + 自定义 `QWizardPage` | 与 v1 设想一致 |
| 项目类型注册 | `ProjectExplorer::ProjectManager::registerProjectType<T>(mimeType, issuesGenerator)` | v1 写的 `IProjectManager` 已不存在；**本期不注册**（§6.10），仅作知识记录 |
| Project 子类 | `ProjectExplorer::Project` | 需实现文件树 / 构建系统挂接 |

### 3.4 调试链路：内置 BareMetal **不可复用**（dumpbin 实测，2026-11-09）

> ⚠️ **2026-11-09 复审修正（本条推翻了本节的核心假设，务必先读）**
>
> 用 `dumpbin /exports BareMetal.dll` 实测：**整个 BareMetal 插件只导出 2 个符号**
> （`qt_plugin_instance`、`qt_plugin_query_metadata_v2`），`include\qtcreator\src\plugins\baremetal\`
> 下 36 个头文件里 **一个导出宏都没有**。也就是说 `BareMetalDevice`、`IDebugServerProvider`、
> `DebugServerProviderManager::registerProvider()`、`BareMetalRunConfiguration`
> **全都不可链接**——`QtCreator::BareMetal` 只是个 lib 文件名，里面没有可用的 C++ 符号。
>
> 结论：**“复用内置 BareMetal 做一键调试”这条路不成立**。**D20 已定（2026-11-09）改为路线①**：
> **自研 `RunConfiguration` + 调用 `Debugger::debuggerRecipe()`（`DEBUGGER_EXPORT` 公开导出）**，
> 调试服务器进程（默认 pyOCD、J-Link 走 JLinkGDBServerCL、OpenOCD 兜底，见 D12）由 `ide/debugserver` 自己拉起。


`BareMetal.dll` 在盘上、头文件齐全、`QtCreator::BareMetal` 也是导出目标（`BareMetal.lib`），但 **dll 里没有可用的 C++ 符号**。下表列出它“有什么”，同时标明**能不能用**——留在这里只为防止后人再走一遍这条死路：

| 内置 BareMetal 有 | 接口 / 文件 | 能不能用 |
|---|---|---|
| 裸机设备类型 | `BareMetalDevice`（`create()`、`setDebugServerProviderId()`） | ❌ 不可链接（36 个头文件无一个导出宏） |
| 调试服务器抽象 | `IDebugServerProvider` | ❌ 同上 |
| 现成 GDB Provider | `generic` / `openocd` / `jlink` / `stlinkutil` / `eblink` / `uvsc` | ❌ 注册表 `DebugServerProviderManager::registerProvider()` 同样不可链接 |
| 运行/调试配置 | `setupBareMetalDeployAndRunConfigurations()` + `BareMetalRunConfiguration` | ❌ 同上 |
| Keil / IAR / SDCC 工具链 | `keiltoolchain.h`、`keilparser.h`、`iarewtoolchain.h`、`sdcctoolchain.h` | ❌ 同上 → armclang 分支**自己解析 MDK 安装目录/注册表** |
| 串口终端 | `SerialTerminal.dll` | ✅ 独立插件，走 IDE 通用设施，可直接用（不是 BareMetal 的类） |

**结论（D20，2026-11-09 定案）**：调试章节的口径是 **“参数推导 + 自研 RunConfiguration + 拉起现成 server”**，不是“复用 BareMetal”。

- 自建（本插件）：`DebugPreset` 推导 → `McuRunConfiguration` + `McuDebugWorker` → `Debugger::debuggerRecipe()` → `DebugServerSupervisor` 拉起 pyOCD / JLinkGDBServerCL / OpenOCD（D12）
- 可复用（合法且实测可用）：`Debugger` 公开导出（`DEBUGGER_EXPORT`）、`SerialTerminal.dll`、PE 的 `Device` 抽象
- 风险：`Debugger` 公开 API 有导出但**无稳定性承诺** → 锁 20.0.2；升级 IDE 必做编译回归

> 命名避坑：`McuSupport.dll`、`QmlProjectManager` 中的 MCU module 是 **Qt for MCUs（QUL）** 专用，和本插件的“通用裸机 CMSIS-Pack”不是一回事。插件 Id 用 `mcupack`，别用 `mcusupport`。

### 3.5 两种接入方式对比（选 A）

| | A. 外部插件（推荐） | B. 源码内构建 |
|---|---|---|
| 做法 | 用已装 IDE 的 `include` + `lib/cmake/QtCreator` 单独建插件工程 | 解压源码，配置整个 IDE，插件放 `src/plugins/` |
| 优点 | 编译秒级、不占盘、不碰 IDE 安装、可直接交付 dll | 可改 IDE 本体、可断点调试插件内部、无 ABI 疑问 |
| 缺点 | 头文件/导出目标不保证 API 稳定 | 首次配置 1~2 天，磁盘 6~10 GB，编译 30~60 分钟 |
| 建议 | ✅ **主线** | 仅在“必须改 IDE 行为”或“外部方式卡死”时启用（源码 zip 已在手，随时可切） |

---

## 4. 可行性分析

### 4.1 结论

**技术可行、价值明确，属于中型工程。** 相比 v1.0 判断工作量**上升**：调试链路必须自研（内置 BareMetal 零导出，§3.4）、Keil 工具链解析也不可复用；实测拿到的收益只有工具链探测与构建双通道（§6.12 / M24）。

### 4.2 支撑事实

1. CMSIS-Pack 规范公开（zip + pdsc + 头文件 + 启动汇编 + SVD + Flash 算法），无需逆向 Keil 私有库。
2. IDE 提供完整插件开发面：导出目标 + 头文件 + CMake 宏（实测可编译）。
3. 调试链路走**自研 RunConfiguration + `Debugger::debuggerRecipe()`**（`DEBUGGER_EXPORT` 公开导出，实测可用）；server 由 pyOCD / JLinkGDBServerCL / OpenOCD 三个现成 exe 承担（D12）。
4. GCC 完全开源可自动化；armclang 仅做命令封装。

### 4.3 主要风险

| # | 风险 | 影响 | 应对 |
|---|---|---|---|
| R1 | PDSC 规范庞大、厂商包脏数据多 | 解析不全，UI 出坑 | 只解析核心字段 + 容错 + 失败可见 |
| R2 | 插件 ABI 与 IDE 小版本强耦合（20.0.x 且非 LTS） | 升级 IDE 即需重编 | 锁 20.0.2；每升一次跑一遍回归；插件页写明支持版本 |
| R3 | 链接脚本 / 启动文件生成不完美 | 生成的工程跑不起来 | 模板库 + 允许覆盖 + 真实板卡回归 |
| R4 | 工具链版本错配导致调试失败 | 用户放弃 | 兼容矩阵 + 强制同套装 + 自检（§7） |
| R5 | 芯片量巨大，全量解析慢 | 启动卡顿 | 惰性加载 + 持久缓存 |
| R6 | 组件/依赖勾选难做 | 与 Keil 差距大 | 首版不做；中期接 `cbuild` |
| R7 | 自研 `RunConfiguration` / `McuDebugWorker` 吃 `Debugger` 公开 API（`debuggerRecipe()`、`DebuggerRunParameters`） | 公开 API 有导出但无稳定性承诺，IDE 升级易断 | 收敛到 `ide/runconfig` + `ide/debugserver` 两处，升级只改这里 |
| R8 | **Qt 版本错配（6.12 建 / 6.11.2 跑）** | 插件加载失败或随机崩溃 | §2.4 锁定 6.11.x；配置阶段加版本校验 |
| R9 | 先有 Keil 用户预期过高（寄存器视图） | 心理落差 | 文档明示边界；SVD 面板列后续 |
| R10 | **内置插件只有 Keil/IAR/SDCC 工具链，没有 ARM GCC**；`CustomToolchain` 只有内部 `setupCustomToolchain()`、`GccToolchainFactory` 类未导出 → 无法 new 现成工具链 | 用户打开工程“无可用 Kit，无法构建”，比调试更早卡住 | §6.9 路线 A（引导页 + 自包含 `arm-none-eabi.cmake` + presets，命令行也能编）；P3 再评估自注册 |
| R11 | 自定义 `ProjectType` 与 IDE 自带 CMake 支持抢工程打开 | 工程树双份、重启后行为不一致 | §6.10 不做自定义 ProjectType；P0 用一条冒烟验证 Run 配置能挂 CMake 工程 |

---

## 5. 总体架构与模块拆分

### 5.1 分层与依赖方向（只允许向下依赖）

```
┌───────────────────────────────────────────────────────────────┐
│ L4  UI 层        ui/        Qt Widgets 页面与视图              │  只调 app 用例
├───────────────────────────────────────────────────────────────┤
│ L3  应用层       app/       用例编排（一个用例一个文件）        │  唯一可同时用 domain + infra
├───────────────────────────────────────────────────────────────┤
│ L2  领域层       domain/    模型 / 推导 / 模板 / 链接脚本       │  纯逻辑，无 IO、无 IDE
├───────────────────────────────────────────────────────────────┤
│ L1  基础设施层   infra/     文件 / zip / HTTP / 进程 / 缓存     │  只做"与外界打交道"
├───────────────────────────────────────────────────────────────┤
│ L0  边界适配层   ide/       唯一接触 Qt Creator API 的地方      │  Core / PE 只在这里
└───────────────────────────────────────────────────────────────┘
```

依赖规则（写成 CI 检查项，越界即失败）：

| 允许 | 说明 |
|---|---|
| `ui → app` | UI 只能发起用例、接收结果；不碰 domain 细节 |
| `app → domain`、`app → infra`、`app → ide` | 用例是唯一"同时知道领域与外界"的层 |
| `infra → domain` | 基础设施把原始数据（pdsc/zip/json）翻译成领域值对象 |
| `ide → app`、`ide → domain` | 适配器调用用例/读值对象 |
| `domain → 仅 QtCore` | **领域层禁止** include QtWidgets / QtNetwork / QProcess / ProjectExplorer，也不许开文件（见 M59） |
| **禁止反向** | `domain` 不得依赖 `app/infra/ide/ui`；`ui` 不得直接 include `infra/ide`；`ide` 不得 include `ui` |

### 5.2 模块清单（一句话职责 + 边界）

| 层 | 模块（目录） | 一句话职责 | 对外接口（唯一出口） | 明确禁止 |
|---|---|---|---|---|
| L4 | `ui/wizard` | 向导 5 页的呈现与输入校验 | `McuWizard` | 读文件、起进程、解析 pdsc |
| L4 | `ui/store` | 商店列表、版本选择、下载进度 | `StorePage` | 直接发 HTTP / 自己校验文件 |
| L4 | `ui/settings_page` | 设置页五子页（路径/生成/调试/网络/日志）+ 主控件（组装、脏检查、诊断） | `McuPackSettingsWidget` + 5 个 `SettingsTab` | 直连 IDE、直接写设置键名、把推导值当显式值写回 |
| L3 | `app/settings` | 设置的后端适配、键前缀、快照、变更信号；五组值对象与分组读写 | `SettingsStore` / `EnvironmentSettings` 等 5 个分组 / 5 个 `*Options` | 认识具体键名之外的东西；`read()` 里做推导（推导是「有效值」访问器的事） |
| L4 | `ui/actions` | 工具栏动作与诊断面板 | `ToolbarActions` | 承载业务逻辑 |
| L3 | `app/use_cases/create_project` | 编排"新建工程"全流程 | `CreateProjectUseCase::run(req)` | 操作 QWidget |
| L3 | `app/use_cases/scan_devices` | 后台扫描/刷新器件索引 | `ScanDevicesUseCase` | 解析 XML（交 infra） |
| L3 | `app/install_pack`（**未开工，P1 商店**） | 下载→校验→安装→缓存失效 | `InstallPackUseCase` | 决定 UI 文案 |
| L3 | `app/launch_debug`（**暂不抽：唯一实现是 `mcupack_debug` CLI**） | 取 `DebugPreset` → 起 server → 挂调试会话（D20 路线①） | `LaunchDebugUseCase` | 自己拼 server 命令行（交 domain `PresetDeriver`）/ 直接碰 Debugger 内部 |
| L3 | `app/use_cases/run_selfcheck` | 七步自检与错误分类 | `SelfCheckUseCase` | 直接弹窗 |
| L3 | `app/pack_report` | 把 `PackParseResult` 变成「弹窗里那几行」（成功 4 行统计 + 摘要，失败只给一行错误） | `packParseSummary(result) -> QStringList` | 认识 QWidget / 决定图标级别（交 `ide/menu_actions`） |
| L2 | `domain/device` | 器件描述符、索引、订购型号别名、pdsc 纯解析 | `DeviceIndex` / `DeviceDescriptor` / `PdscReader`（`parse(bytes)`，不碰文件） | 文件、网络、IDE |
| L2 | `domain/core` | 内核档案（CM0/CM3/CM4…） | `ICoreProfile` | 具体型号判断 |
| L2 | `domain/template` | 四套模板的生成规则与资产清单 | `ITemplateProvider` | 写盘、调外部工具 |
| L2 | `domain/linker` | 由内存映射推导 `.ld` | `LdBuilder` | 读 pack 文件 |
| L2 | `domain/debug` | 由器件 + 探针推导 `DebugPreset` | `PresetDeriver` | 起进程 |
| L2 | `domain/compat` | 工具链组合白/黑名单 | `CompatMatrix` | 探测动作（交 infra） |
| L1 | `infra/pack` | 定位、解压、读 pack 条目、入库 | `PackLocator` / `PackArchive` / `PackInstaller` | 生成工程、解析（读文件动作必须在本层，见 M59） |
| L1 | `infra/assets` | Cube / SPL 资产定位与裁剪 | `AssetResolver` | 解析 pdsc |
| L1 | `infra/net` | 索引拉取、下载引擎、完整性与哈希校验 | `IndexSource` / `DownloadEngine` / `Verifier` | UI |
| L1 | `infra/fs` | 模板渲染、原子写盘 | `TemplateRenderer` / `FileWriter` | 决定模板内容 |
| L1 | `infra/proc` | 外部工具执行与探测 | `ProcessRunner` / `ToolchainProbe` | 拼未转义命令行 |
| L1 | `infra/probe` | 探针检测（J-Link / ST-Link / DAP 驱动、占用、端口冲突，M35） | `ProbeDetector` | 起调试会话 |
| L1 | `infra/cache` | 器件索引缓存（版本号 + 失效重建，M31） | `IndexCache` | 拥有器件模型 |
| L0 | `ide/wizard_factory` | 注册 `Core::IWizardFactory` | `WizardFactoryAdapter` | 业务逻辑 |
| L0 | `ide/project_type`（**待验证，可能砍掉**） | 仅当 Run 配置无法挂到 CMake 工程时才补的薄 `Project` 子类 | `ProjectTypeAdapter` | 解析/生成 |
| L0 | `ide/kit_binding` | 指 CMake toolchain file、按器件名绑定 PE Device（§6.9） | `KitBinding` | 建编译器、改全局默认 Kit |
| L0 | `ide/runconfig` | 注册 `McuRunConfiguration` + `McuDebugWorker`，调 `Debugger::debuggerRecipe()` 起调试会话 | `McuRunConfigurationFactory` / `McuDebugWorker` | 推导参数（交 `domain/debug`） |
| L0 | `infra/debugserver` | 拉起/守护 pyOCD / JLinkGDBServerCL / OpenOCD 进程，端口占用检测与退出清理 | `DebugServerSupervisor` | 解析 pdsc、决定器件参数。**放 `infra/` 而不是原计划的 `ide/`（v2.25 落地时的改动，代码更优）**：这一层一个 IDE 类型都不认识，能拿 `cmd` 假进程做单测；`ide/` 只留 Run 配置与 QtC 适配 |
| L0 | `ide/options_page` | 注册 `Core::IOptionsPage` | `OptionsPageAdapter` | 业务逻辑 |
| L0 | `ide/menu_actions` | 「MCU Pack」菜单与四个动作：新建工程 / 环境诊断 / 设置… / 解析 Pack；含两个 worker 线程的编排与弹窗 | `MenuActions::registerActions()` / `stopTasks()` | 拼 CMake 文本、解析 pdsc、决定结论文案（文案交 `app/` 的用例与纯函数） |

> 唯一的"组装点"是 `mcupackplugin.cpp`：只做 `new + register`，**不写任何业务逻辑**。
> 这条现在是断言（v2.34）：`test_layering::pluginEntryStaysAssemblyOnly()` 扫该文件，出现 `QMessageBox` / `QFileDialog` /
> `EnvironmentCheckTask` / `PackParseTask` / `setOverrideCursor` / `new QThread` 任一即红；入口已从 271 行收回 140 行。

### 5.3 四条主数据流（模块之间的真实调用顺序）

**A. 器件索引（启动 / 刷新）**

```
*.pack ──► PackLocator.scan() ──► PackArchive.open() ──► PdscReader.parse()
                                                              │ List<DeviceDescriptor>
                                                              ▼
                                              DeviceIndex（内存 + 磁盘缓存 json）
                                                              │ devicesChanged()
                                                              ▼
                                    ui/wizard/DevicePage（QAbstractItemModel 只读消费）
```

**B. 新建工程（向导 → 落盘 → IDE 打开）**

```
Wizard 5 页 ──► CreateProjectRequest（值对象）
                     │  device / template / toolchain / backend / 外设勾选
                     ▼
        app::CreateProjectUseCase::run()
          ① DeviceIndex.find(name)            → DeviceDescriptor
          ② ITemplateProvider::generate(ctx)  → 待写文件清单
          ③ AssetResolver.resolve()           → CubeF1 / SPL / device header
          ④ LdBuilder.build(flash, ram)       → linker/xxx_flash.ld
          ⑤ PresetDeriver.derive(desc, probe) → DebugPreset
          ⑥ TemplateRenderer.render()         → 原子写入工程目录
          ⑦ ProjectWriter 写 mcupack/project.json
          ⑧ ide::KitBinding.apply()   → 指 toolchain file + 绑 PE Device
          ⑨ 打开工程（CMake 支持接管）+ ide::runconfig 落地 Run 配置（McuRunConfiguration）
```

**C. Pack 商店安装**

```
StorePage ──► app::InstallPackUseCase
                ├─ IndexSource.fetchIndex()        (index.pidx，缓存 24h)
                ├─ 用户选版本 → DownloadEngine.start([官方, 镜像…])
                │      └─ Qt 原生 / aria2（失败三级回退）
                ├─ Verifier.check(size → sha256 → zip → 含 pdsc → pdsc 可解析)
                ├─ PackInstaller.install()         → packs/<vendor>/<pack>/<ver>/
                └─ DeviceIndex.reload()            → devicesChanged()
```

**D. 一键调试**

```
ToolbarAction ──► app::LaunchDebugUseCase
                   ① SelfCheck（工具链同套装 / 探针在位 / 端口可用）
                   ② PresetDeriver（优先读 mcu_project.json，缺失则重算）
                   ③ ide::runconfig 建 McuRunConfiguration + 起 DebugServer（M29）
                   ④ RunConfigurator.apply()  → 选中 Debug Run 配置
                   ⑤ IDE 启动 Debugger（失败则退 CLI 起 server + 手连）
                   失败 → ui/actions 诊断面板（错误分类 + 可跳转到具体设置项）
```

### 5.4 防"上帝类"硬规则（评审时逐条对照）

1. **一类一职责**：类名能用一句话说清；> 400 行或 > 12 个公有方法必须先拆再合。**这条不是「评审时记得看」**：`tests/test_layering.cpp::noGodClasses()` 会扫 `src/**/*.h` 数公有方法（构造/析构不计），超过 12 直接让 ctest 变红；白名单为空。裁定与拆法见 §6.13.6.14（v2.33：76→10，一组值对象 + `read()`/`write()` 两个入口）。
2. **禁泛名**：不允许 `Manager` / `Helper` / `Util` / `Common` 这类后缀；命名用"领域名词 + 动作"（`PackInstaller`、`LdBuilder`、`PresetDeriver`）。
3. **每模块只一个聚合头**（`xxxmodule.h`）：跨模块只能 include 这个头，内部类不出模块。
4. **值对象传参**：`DeviceDescriptor` / `CreateProjectRequest` / `DebugPreset` 都是不可变值对象，**禁止全局单例传状态**。
5. **插件入口只组装**：`McuPackPlugin::initialize()` 只注册向导/设置/动作，不解析、不生成。**这条也有断言**：`tests/test_layering.cpp::pluginEntryStaysAssemblyOnly()` 扫 `src/mcupackplugin.cpp`（去注释与字符串），出现 `QMessageBox` / `QFileDialog` / `EnvironmentCheckTask` / `PackParseTask` / `setOverrideCursor` / `new QThread` 任一项即红。v2.34 之前该文件 271 行（结果文案拼接、弹窗图标分支、文件对话框、两个 worker 线程的编排都在里面），现在 140 行、只剩组装；菜单动作在 `ide/menu_actions`，结论文案在 `app/pack_report` 与 `app/use_cases/run_selfcheck`。
6. **IDE 耦合收敛**：除 `ide/` 外，任何文件出现 `#include <coreplugin/...>`、`<projectexplorer/...>`、`<debugger/...>` 即视为越界。
7. **domain 必须可脱机测试**：`domain/` + `infra/` 的纯函数部分要能在 `ctest` 里脱离 IDE 跑（不加载 Qt Creator）。
8. **用例一个文件一个**：入参是请求对象，出参是 `Result<产出, 错误>`；不允许"一个函数干七件事"。


### 5.5 单 dll 还是多 dll？（结论：**单插件 dll + 内部静态库**）

| 方案 | 优点 | 缺点 | 结论 |
|---|---|---|---|
| **A. 单插件 dll（内部拆静态库）** | 部署只有一个 `McuPack.dll`；无跨 dll ABI 风险；Qt Creator 只认一个 plugin id；升级=替换一个文件 | 单文件几 MB | ✅ **采用** |
| B. 插件 dll + 基础模块独立 dll | 理论上可只更新上层 | **两个 dll 必须版本严格同步**，用户只换一个就崩；还要处理 `Q_DECL_EXPORT` 导出表、静态初始化顺序、调试符号路径；Qt Creator 没有跨版本插件 ABI 承诺 | ❌ 不用 |
| C. 拆两个 Qt Creator 插件（core service + ui） | Qt 官方机制（`PLUGIN_DEPENDS`），可单独禁用 | 两个 plugin id、两套 metadata、版本耦合、加载顺序敏感 | ⏳ 仅当"外部项目要复用 core"时再评估 |
| D. 独立 CLI（如 `pdsc2json`） | 完全解耦，可单独发版 | 与插件有重复代码风险 → 共用 `mcupack_domain` 静态库 | ✅ 保留（P2 再做） |

**为什么不靠拆 dll 省编译时间**：Ninja 增量只编改动文件，单插件全量约 1~2 分钟、增量 5~20 秒 —— 拆 dll 的收益远小于它带来的版本耦合风险。而且"基础模块不用重编"这个想法在 IDE 升级时会直接失效：**Qt Creator 不承诺插件 ABI 稳定**（`Debugger` 公开 API 也只是“有导出”，无稳定性承诺），旧 dll 换到新 IDE 上就会错符号。

**落地方式（编译期合并，运行期只有一个 dll）**：

```cmake
add_qtc_library(mcupack_domain STATIC ...)   # 仅 Qt::Core
add_qtc_library(mcupack_infra  STATIC ...)   # Qt::Core + Qt::Network
add_qtc_library(mcupack_app    STATIC ...)   # 依赖上两个

add_qtc_plugin(McuPack
  VERSION 0.1.0
  COMPAT_VERSION ${IDE_VERSION_COMPAT}
  PLUGIN_DEPENDS Core ProjectExplorer
  DEPENDS mcupack_app mcupack_domain mcupack_infra
  SOURCES ide/... mcupackplugin.h mcupackplugin.cpp)
```

三个附带收益：

1. **边界由链接关系强制**：`domain` 没链 `ide`，误 include 会在链接期失败（比 code review 硬）。
2. **单测只链 `mcupack_domain`**（`add_qtc_test`），不用加载 IDE，跑得快。
3. 部署仍是"一个 dll + resources"，不增加安装步骤。

> 唯一允许的"第二个产物"是独立的 `pdsc2json` CLI（共用同一 `mcupack_domain` 静态库），它不属于插件目录。

### 5.6 扩展点与接口契约

设计原则一条：**生成器、UI、调试推导只认 `DeviceDescriptor` 与 `ICoreProfile`，代码里不出现具体型号分支**。P0 冒烟允许把 2 颗 F103 写死，但必须走同一套接口（`BuiltinDeviceSource`），以后换成 Pack 数据源时调用方一行不改。

| 接口（`domain/`，纯抽象类，不含 Qt Creator 头） | 职责 | 关键方法 | 换实现＝ |
|---|---|---|---|
| `IDeviceSource` | 器件来源 | `listFamilies()` / `find(name)` → `DeviceDescriptor` | Pack / 内置种子 / 自定义 JSON / 内网库 |
| `ICoreProfile` | 内核档案 | `coreHeader()`、`startupVariants()`、`defaultFlags()`、`gdbTargetXml()` | 新增内核 = 新增一个实现 |
| `ITemplateProvider` | 工程模板 | `generate(ctx)`、`requiredAssets()`、`estimateSize()` | reg / spl / ll / hal 各自一个实现 |
| `IAssetSource` | 资产来源 | `resolve(assetId, version)` → 本地路径 | Pack / STM32Cube / SPL / 内网镜像 |
| `IPackSource` | 商店源 | `fetchIndex()`、`versions(pack)`、`downloadUrl()` | Keil pidx / 厂商页 / 内网源 |
| `IDownloadEngine` | 下载 | `start(urls, dest, progress)`、`cancel()` | Qt 原生 / aria2c |
| `IDebugBackend` | 调试后端 | `resolve(device, probe)` → Provider 参数/启动命令 | OpenOCD / pyOCD / JLinkGDBServer |

发现机制：`Registry<T>` 静态注册（编译期列表），**不引入第二层动态插件**（少一个 dll 依赖、少一类加载失败）。

#### 5.6.1 `DeviceDescriptor`

| 字段 | 用途 |
|---|---|
| `vendor / family / subFamily / name` | 树形展示与搜索键 |
| `core`（M0/M0+/M3/M4/M7…） | 选 `ICoreProfile`、选 startup、选 GDB target |
| `clock`（最大主频） | 时钟初始化注释与调试期望值 |
| `flash{start,size,pageSize,algos[]}` | 链接脚本、烧录算法、`compare-sections` 校验 |
| `ram[{name,start,size,default}]` | 链接脚本多区（含 CCM） |
| `svd / deviceHeader / startupFile / systemFile` | 生成工程时的文件来源 |
| `packRef{vendor,name,version,sha256}` | 可复现、可迁移 |

**约束**：任何新增芯片，只要描述符填得满，就自动出现在列表、能生成工程、能推导调试参数 —— 不改 UI、不改生成器。

#### 5.6.2 扩展成本

**前置声明（2026-11-11 更新：M58 已完成，v2.37）**：生成器**已不再是 F1 专用** —— 时钟树（`RCC->APB2ENR` 位名）、GPIO CRL/CRH 选择、printf 串口方案、`stm32f10x.h`/`core_cm3.h`、72 MHz 上限与 cortex-m3 preset 全部搬进 `Domain::ICoreProfile`，由 `CoreProfileCatalog::forDevice()` 按器件选档案（F1 命中 `CM3F1Profile`，F4 暂无档案返回 nullptr）。`test_core_profile` 用一份假 F4 档案（`FakeF4Profile`）证明渲染器/preset 对档案接口编程、产出随档案变（F1 的 `RCC->APB2ENR`/`CRL`/72 MHz 一个不剩），即「加 F4 只加档案、生成器不改」。下表“新增系列 ≈0.5 天”的成本前提**已就位**。

| 场景 | 要改什么 | 成本 |
|---|---|---|
| 同系列再加一颗（如 F103C8T6） | 商店装 pack 即出现；**但要手工核对容量与 startup**（F1 pack 无 `<variant>`，别名靠 M38 规则） | 0 代码 + 约 0.5 h 核对 |
| 新增系列（如 F407，M4） | **M58 已完成（v2.37）**；= 加 pack 资产 + 新增 `CM4F4` 档案 + 在 `CoreProfileCatalog::all()` 注册一行 | ≈0.5 天（抽取已落） |
| 新增内核（如 M33 / RISC-V） | 新增 `ICoreProfile` 实现 + startup 模板 + 参数默认值 | 1~2 天 |
| 新增一套模板（如 CubeMX 风格） | 新增 `ITemplateProvider` + `templates/<name>/` 资产 | 2~3 天 |
| 新增下载引擎 / 商店源 / 调试后端 | 各加一个实现类 | 0.5 天 / 个 |

#### 5.6.3 验证范围

- **上板验证只做 1 颗**：`STM32F103ZET6`（LQFP144/512K，德飞莱 LY-M3S 实物在手）；`STM32F103VCT6`（LQFP100/256K）**无板，只验生成与编译**——用它的 `0x40000/0xC000` 覆盖“Flash/RAM 容量不同”的生成分支。
- 其余器件：只保证“出现在列表 / 能生成工程 / 能编译”，**不承诺上板**。
- **F4 系列本期不做**：器件表、模板资产、回归用例都不含；接口已预留（补 `STM32CubeF4` 资产 + `CM4` profile 即可接入）。

---

## 6. 核心技术方案

### 6.1 CMSIS-Pack 解析（首版范围）

```
<family>/<subfamily>/<device>
  ├─ Dname                     → 型号（与 Keil 显示一致）
  ├─ @Dvendor                  → 厂商
  ├─ @Dcore                    → 内核（M0/M0+/M3/M4/M7/M33…）
  ├─ @Dclock                   → 主频
  ├─ memory (IRAM/IROM)        → Flash/RAM 起止与大小
  ├─ compile (define/include)  → 宏、头文件路径
  ├─ <algorithm>               → Flash 编程算法
  └─ <debug svd>               → SVD 路径
```

暂不解析：组件 `<component>`、依赖 `<dependency>`、复杂 `condition` 表达式。**`<variant>` 必须做最小解析**（见下方实测：F4 的变体才是完整订购型号）。

#### 6.1.1 实测：`Keil.STM32F1xx_DFP.2.3.0.pack` 的真实结构（已用 Python 解析验证）

| 事实 | F103 的实测值 |
|---|---|
| 器件总数 | **95**（`<device Dname>`） |
| 命名层级 | `Dname="STM32F103ZE"`，**没有 `<variant>`**；用户口中的 `STM32F103ZET6` 是订购型号，库内对应到 `STM32F103ZE` |
| 内存 | `IROM1 0x08000000 / 0x80000`（512K）、`IRAM1 0x20000000 / 0x10000`（64K） |
| Flash 算法 | `Flash/STM32F10x_512.FLM`（**512K 算法 VC/ZE 共用**）+ `Flash/STM32F10x_OPT.FLM` |
| 编译定义 | `Device/Include/stm32f10x.h` + `STM32F10X_HD` |
| SVD | `SVD/STM32F103xx.svd` |
| system 文件 | `Device/Source/system_stm32f10x.c` |
| **启动文件** | 只有 `Device/Source/ARM/startup_stm32f10x_hd.s`（**Keil ARM 语法，GCC 不能直接用**） |

对照 F4（`Keil.STM32F4xx_DFP.2.13.0.pack`，149 个 device）：`Dname="STM32F407ZG"` 下**有** `<variant Dvariant="STM32F407ZGTx">` —— 所以同一套解析器必须同时兼容“有变体 / 无变体”两种形态。

**由此定下三条实现规则**：

1. **显示与选择用 `device`（必要时 `device → variant`），搜索同时索引订购型号别名**（`ZET6 → STM32F103ZE`、`VCT6 → STM32F103VC`、`ZGT6 → STM32F407ZGTx`）。别名表单独一份可编辑数据，不进代码分支。
2. **GCC 启动文件不能从 Keil DFP 取** → REG 模板由生成器**自产 `startup.c`**（`__attribute__((section(".isr_vector")))` 建向量表 + `Reset_Handler`），SPL/LL/HAL 模板从 `STM32CubeF1` 取 GNU 语法 `startup_stm32f103xe.s`。
3. **Flash 容量以 `memory/IROM1` 为准，不用 `<algorithm>` 的 size**：F1 DFP 里 256K 的 VC 也指向 512K 算法，直接照算法写 flash bank 会越界。`<algorithm>` 只用来判断“需要哪颗 FLM / 是否存在编程算法”。

工程约束：
- 解析失败的包**单独记录并标红**，绝不整体崩溃
- `.pack` 解压到 `packs/cache/<vendor>/<pack>-<version>/`，版本号入目录名
- 缓存键 = `pack 路径 + mtime + size + 解析器版本号`，解析器逻辑一变自动失效

### 6.2 芯片数据模型

```cpp
struct MemoryRegion { QString id; quint64 start; quint64 size; bool isDefault; };

struct FlashAlgorithm {
    QString name;
    quint64 rangeStart, rangeSize;
    QString filePath;      // .FLM/.elf
    quint32 ramSize;       // 算法运行所需 RAM
};

struct McuDevice {
    QString vendor, family, name;   // name 与 Keil 一致
    QString core;                   // 由 @Dcore 归一（Cortex-M4 → m4）
    quint32 maxClockHz;
    QList<MemoryRegion> memories;
    QList<FlashAlgorithm> flashAlgos;
    QString svdPath;
    QStringList defines, includePaths;
    QString startupFile;
    QString packId;                 // vendor.pack_name@version
};
```

> 模型必须能回答三件事：**内存多大、烧录怎么烧、调试看什么**。这决定工程能否真跑起来。

### 6.3 项目向导流程

```
[步骤1] Pack 来源：扫描目录 / 指定 .pack / 手工导入
   ↓
[步骤2] 芯片树（厂商→系列→型号）+ 搜索；右侧预览 内核/Flash/RAM/SVD/启动文件
   ↓
[步骤3] 工具链：○ arm-none-eabi-gcc（默认） ○ Keil armclang（检测到 MDK 才可点）
         显示探测结果与兼容状态（绿/黄/红）
   ↓
[步骤4] 工程选项：CMake（默认）/ Makefile；-O0；DWARF4；调试后端 OpenOCD/pyOCD/JLinkGDB；下载器
   ↓
[步骤5] 生成 → 打开 →（可选）立即构建一次
```

### 6.4 构建系统（CMake 主线）

```
project/
├─ CMakeLists.txt              # 插件生成，含 toolchain file
├─ cmake/arm-none-eabi.cmake   # 交叉工具链文件
├─ cmake/mcu_config.cmake      # 宏 / include / 启动文件 / 链接脚本
├─ linker/xxx_flash.ld         # 由内存映射生成
├─ startup/startup_xxx.s       # 从 Pack 拷贝
├─ third_party/cmsis/          # 从 Pack 拷贝（core + device header）
├─ src/main.c                  # 最小可运行模板
└─ mcupack/mcu_project.json       # 插件私有元数据（pack 版本 + 工具链版本）
```

`mcupack/mcu_project.json` 的作用：记录 **pack 精确版本 + 工具链精确版本 + 模板类型**，保证可复现，也给二次打开时的兼容校验用。

#### 6.4.1 四套模板矩阵（D1 已定：全部支持）

| 模板 | 代码形态 | 依赖资产（从哪来） | 典型体积 | 适用芯片 | 说明 |
|---|---|---|---|---|---|
| **REG（寄存器）** | 直接写寄存器 + CMSIS device header | Pack 内 CMSIS device header（`Device/Include/stm32f10x.h`）+ **自产 `startup.c`**（pack 只给 ARM 语法 `.s`） + 自生成 `.ld` | ~200 KB | 全系列 | 最轻、无厂商库依赖；P0 默认，验证链路用 |
| **SPL（标准库）** | `stm32f10x_xxx.c` 等 StdPeriph Driver | ST 官方 SPL 包（F1/F4 等经典系列）+ CMSIS | 3~6 MB | 仅经典系列（F1/F4/F0/F2/F3） | ST 已停更，但国内存量项目极多；新版系列没有 SPL |
| **LL** | `stm32xxxx_ll_*.c` | STM32CubeF1/F4 包中 `Drivers/.../Src/ll_*.c` | 裁剪后 1~3 MB | 主流系列 | 轻量、贴近寄存器，寄存器位域 API |
| **HAL** | `stm32xxxx_hal_*.c` + `stm32xxxx_hal_msp.c` | STM32CubeF1/F4 包中 HAL 驱动 + CMSIS | 裁剪后 10~20 MB（整包 300~600 MB） | 全系列 | 功能最全（含中间件可扩展）；体积大，必须裁剪 |

**关键事实**：LL 与 HAL **同源**于 STM32Cube 包（同在 `Drivers/STM32xxxx_HAL_Driver`），只是取用的 `.c` 集合不同 —— 所以“下载一次 Cube 包，可同时支撑 LL 与 HAL 两套模板”。

**首批只做 F1，但四套模板都能验证**：`STM32CubeF1` 同时含 HAL 与 LL 驱动，`STM32F10x_StdPeriph_Lib` 提供 SPL —— 所以 ZET6/VCT6 两颗芯片足以跑通四套模板，不必等 F4。F4 只需后续补器件条目与 `STM32CubeF4` 资产，模板代码零改动（模板与内核解耦，仅 `core_cm3.h`/`core_cm4.h` 与 startup 变量不同）。

**向导交互**：模板选择放在第 4 步（工程选项），切换模板时右侧实时显示“将引入的文件数量 / 预计体积 / 依赖是否齐全（缺则给下载入口）”。

#### 6.4.2 资产裁剪规则（避免 500 MB 级目录进工程）

1. **按需裁剪**：模板只勾选“用到的外设模块”（GPIO/USART/SPI/I2C/TIM/ADC…），生成器只拷对应 `.c/.h` 与依赖的 `_conf.h`。
2. **最小可编译集**：任何模板都必须包含 `system_<device>.c`、`startup_<device>.s`、`CMSIS Core` 头、时钟配置（SPL/HAL/LL 各自的 `msp`/`conf`）。
3. **不整包拷入**：Cube 包只做“资产源”，工程内只保留裁剪结果；源包留在 `packs/` 或 `third_party/_src/`（可选，供追溯）。
4. **体积上限**：单工程新增依赖 ≤ 20 MB（HAL 全外设场景），超出即提示“请裁剪外设”。

#### 6.4.3 工程配置对标 Keil（Target / C/C++ / Linker / 向量启动——盘点 + M64/M65，2026-11-13 补记）

以 Keil「Options for Target」六张选项卡为基准逐项对账（Debug/Utilities 已见 §6.6.9）。**现状已覆盖**：晶振 HSE（P3）、栈/堆大小（P3，且 ld 有 ≤RAM/4 校验）、优化等级 debug/release 双档（P4）、C 标准（P4）、全局宏来自 pdsc compile@define、内存布局多分区自定义（v2.35 PartitionPage 地址表）、产物 elf/hex/bin + size（POST_BUILD 固定出）。

**缺口盘点（🔴 做成 M64；向量缺陷单独 M65 提前修）**——✅ **M64 六项已于 v2.48 全部落地**（下表「缺口与方案」即实际实现；M65 VTOR 锚点已于 v2.46 落地）：

| Keil 选项 | 本插件现状 | 缺口与方案 |
|---|---|---|
| C/C++ → Define 栏（用户全局宏） | 只有 pdsc 的 define，用户不能加自己的 | M64-①（✅ v2.48）：`GenerationRequest.userDefines` → 生成器合并进 `target_compile_definitions`；UI 放 P4 工具链页（空格分隔、去重校验） |
| C/C++ → Include Paths（用户目录） | 只有 include/ 与 vendor 自动路径 | M64-②（✅ v2.48）：`userIncludeDirs` 同上；QtC 右键加文件（v2.46-A）解决 .c，头目录由 GLOB 无关仍需此口 |
| C/C++ → Warnings | `-Wall -Wextra` 写死在工具链文件 | M64-③（✅ v2.48）：警告等级下拉（默认/wall+extra/werror/无），进 preset `MCU_WARN_LEVEL` |
| Target → IROM1/IRAM1 手改 | Flash 走分区地址表（可改）；**RAM 大小/起址取 pack 不可改** | M64-④（✅ v2.48）：分区页补「RAM 覆写」行（默认取 pack，可缩——给 boot 共享 RAM 留口）；ld `__RAM_BASE/__RAM_SIZE` 已是符号位，只改赋值来源 |
| Target → 第二 RAM 块（CCM/IRAM2） | ld 里只有注释「本期未落段」 | M64-⑤（✅ v2.48）：勾选后落 `RAM2` 区 + `.data2/.bss2/.stack2` 段（CCM 不宜放栈——DMA 不可达，注释必须写明） |
| Linker → Misc controls / 自定义段 | 无入口，ld 生成物「请勿手改」 | M64-⑥（✅ v2.48）：`extraLinkFlags`（preset 注入）+ main.c 模板给 `__attribute__((section(".noinit")))` 无初始化段示例（RAM 保留区经典需求） |
| Target → Off-chip ROM/RAM（FSMC 外部存储） | 无 | ⚪ 裁定不做（极少用；真要做随 M64-⑤ 的多内存区机制走） |
| Asm 选项卡 | 不适用（startup.c 自产 C 版） | ⚪ 无缺口 |
| Output → HEX 生成 | 恒出 elf/hex/bin | ✅ |
| 编译器版本选择 | toolsRoot 推导 gcc 目录（D27 能力位） | ✅ |

**M65 向量与启动（🔴 建议随 v2.46 或紧随修复——这是正确性缺陷，不是增强）**：
1. **VTOR 写死缺陷**：`cm3_f1_clock.cpp:47` 与 `cm4_f4_clock.cpp:64` 都是 `SCB->VTOR = FLASH_BASE;`（0x08000000）。分区工程 APP 链接在 0x08004000 时，**中断会跳进 boot 的向量表**——真机上表现为 APP 一开中断就跑飞。修法：ld 已发 `__<NAME>_BASE` 符号，system_clock.c 改取 activeImage 基址（单镜像 = FLASH_BASE 不变）；host_sim 加断言（APP 基址工程的 VTOR ≠ 0x08000000）。
2. **NVIC 示例**（可选低优）：main.c 注释给优先级分组 + IRQ 使能最小示例（对齐 STM32CubeMX 习惯），不生成实际代码。

#### 6.4.4 家族扩展路线图（多核心多系列——M0/M3/M4/M7/M23/M33 全覆盖，2026-11-13 用户需求定盘）

用户明确：**支持的核心（M0、M3、M4、H7 即 CM7、M23、M33 等）全部纳入规划**，缺资料从 GitHub 下载或由用户按清单文件取。现状与本机资产（2026-11-13 盘点）：

- **pack**（`tools\`，21 个）：STM32 F1(2.4.0)/F2(2.9.0)/F4(2.17.1) 齐全 + 国产 8 包（APM32E1/F1、GD32F1x0/F4xx、HC32F460、Air001、AIR32F103×2、SWM32）+ ARM.CMSIS/CMSIS-Driver/LVGL。
- **Cube 拆分仓库**（`tools\sdk\cube`）：**只有 F1**（stm32f1xx-hal-driver + cmsis-device-f1）。
- **内核档案**（ICoreProfile）：cm3-f1 ✅、cm4-f4 ✅（v2.41）；其余系列无档案。

家族矩阵（逐家族落地顺序 = 先 CM3 补 F2/L1，再 CM4 补 F4 全模板，再 CM0+，最后 CM7/M23/M33）：

| 内核 | 家族 | pack | Cube 拆分仓库（hal-driver + cmsis-device） | CoreProfile | 现状 / 缺口 |
|---|---|---|---|---|---|
| CM3 | STM32F1 | ✅ 2.4.0 | ✅ | ✅ cm3-f1 | **全量基线**（四模板 + 外设目录 20 项 + 真机验收） |
| CM3 | STM32F2 | ✅ 2.9.0 | ❌ | ❌ | **✅ v2.73 REG 落地**：`cm3-f2` 档案（M3 无FPU/120MHz PLLCFGR N=240/3WS/APB1÷2·APB2÷1），GPIO/UART 位域工具复用 cm4_f4_pins.h（F2/F4 同代，先经"F4 代码+F2 原生头"离线真编译验证，唯一差异 PWR_CR_VOS 已按 F2 实情省去）；真编译门 reg-f2（STM32F207ZG） |
| CM3 | STM32L1 | ❌ | ❌ | ❌ | 全缺 |
| CM3 | APM32E1/F1、AIR32F103 | ✅ | —（无 Cube 拆分仓库） | 沿 cm3-f1 ❌ **证伪** | ⛔ 2026-11-19 真编译验证推翻"reg/SPL 直接可用"假设：① Geehy APM32F1 pack 的设备头是**自有寄存器 API 体系**（`RCC`→`RCM`、`GPIO_T` 无 `CRL/ODR`、`USART_T` 无 `DR/SR/BRR`、`DBGMCU_T` 无 `CR`、全部 `RCC_xxx` 宏名不同），与 ST CMSIS 头不兼容——REG/时钟/GPIO/UART 生成代码全面依赖 ST 命名，放行门槛后有 40+ 处编译错误；② APM32 设备头 include `system_apm32f10x.h`（非 ST 名）；③ AIR32 pack 自带 `system_air32f10x.h`，与合成逻辑撞"重复输出路径"。结论：支持它们 = 写全新寄存器级代码生成（新档案 + 全套时钟/GPIO/UART），等于从零支持一个家族，非白名单小改动。本轮实验改动已全部回退，构建产物已重编恢复 |
| CM0+ | STM32F0/C0/G0/L0、Air001 | ✅ 仅 Air001 | ❌ | ✅ cm0-air001 | **✅ v2.74 REG 落地（Air001）**：`cm0-air001` 档案（M0+ 无FPU/thumb v6-m/core_cm0plus.h、HSI 24MHz 固定档 + TRIM 厂校 0x1fff0f04 官方模式）；REG 设备头重定向 air001xx.h→air001_dev.h（pdsc 头 include 缺失的 hal 头）；startup 核心异常段按内核出（M0+ 16 项布局）；GPIO 复用 cm4_f4_pins.h + IOPENR 端口时钟；USART1 PA2/PA3 AF1、USART2 PA0/PA1 AF9（官方 PeripheralPins.c 实盘）；真编译门 reg-air001（AIR001Dev 7.5KB elf，先离线真编译验证）。**✅ v2.77 REG 落地（F0）**：`cm0-f0` 档案（M0 无FPU无MPU/thumb v6-m/core_cm0.h、48MHz = HSI 8M ÷2 ×12 CFGR 老结构 PLLMUL12、FLASH 1 位 LATENCY=1WS + PRFTBE）。F0 与 Air001 六处差异全部离线真编译实锤（tools/f0_exp）：Cortex-M0 无 VTOR（SystemInit 不写）、端口时钟 AHBENR、USART 新式 ISR/TDR（同 F7）、DBGMCU 成员 APB1FZ + 位宏 APB1_FZ_*、USART1 PA9/PA10 AF1 + USART2 PA2/PA3 AF1、define STM32F030x8 同 F1 风格；真编译门 reg-f0（STM32F030R8Tx，DFP 2.1.1）。**✅ v2.78 REG 落地（G0）**：`cm0-g0` 档案（M0+/core_cm0plus.h 有 VTOR 写 0x08000000、64 MHz = HSI16 ÷1 ×8 ÷2 官方 UM 达标解、PLL RCC_PLLCFGR 编码三方向 M-1/N 直接值/R-1（HAL 读回 pllm+1U/plln 原值/pllr+1U 实锤——N 与 H7 的 N-1 相反）、FLASH 2WS+PRFTEN、PWR 复位默认即 Range 1 不碰 PWR）。G0 差异全部离线真编译实锤（tools/g0_exp，armv6S-M ELF 900B）：调试外设叫 DBG（DBGMCU_TypeDef 不存在）、USART 无裸 TXE 用 TXE_TXFNF 合并位、外设时钟改名 APBENR2/APBENR1、端口时钟 IOPENR、SYSCLK 5 值编码 PLLRCLK=2、PPRE@12；真编译门 reg-g0（STM32G071RBTx，DFP 1.4.0）。**✅ v2.83 REG 落地（C031）**：`cm0-c0` 档案（M0+ 同 G0 但**无 PLL**：48 MHz HSI 直达，RCC_CR 两级分频 SYSDIV[4:2]+HSIDIV[13:11] 清 0=÷1；SYSCLK 4 值编码 HSI=0/HSE=1/LSI=3/LSE=4（G0 是 5 值含 PLLRCLK=2）；单 CFGR SW@0/HPRE@8/PPRE@12；FLASH LATENCY_1=FLASH_ACR_LATENCY_0 单 WS+PRFTEN（G0 是 2WS）；USART1=PB6/PB7 AF0（非 G0/F0 的 PA9/PA10 AF1，ST 官方 C0316-DK STCubeGenerated 实盘）、USART2=PA2/PA3 AF1；IOPENR/APBENR1-2/TXE_TXFNF/DBG 同 G0；uartCode 直接用 plan.af 保 AF0 合法；DFP 1.0.0，2.0.0+ 移除 compile device header）；离线真编译 tools/c0_exp（11KB armv6S-M ELF）；真编译门 reg-c0（STM32C031C6Tx，LED A5）。**✅ v2.83 REG 落地（C031）上一行已述；✅ v2.84 REG 落地（L072）**：`cm0-l0` 档案（M0+ 同 G0/C0 但时钟/串口寄存器形态差异最大——复位默认 **MSI 2.097MHz**（SystemCoreClock 初值 2097152，非 G0/C0 复位即 HSI）；**32MHz = HSI16 ÷PLLDIV2 ×PLLMUL4**（官方 SystemCoreClockUpdate 同口径）；**PLL 编码与前几站全不同**：PLLSRC@16 单 bit、PLLMUL@18 **查表 index**（写 1=×4）、PLLDIV@22 **写值+1=除数**（写 1=÷2）；**双 APB** PPRE1@8/PPRE2@11（G0/C0 单 PPRE@12）、SYSCLK 4 值 MSI=0/HSI=1/HSE=2/PLL=3；FLASH LATENCY 单 bit=1WS+PRFTEN；**外设时钟 APB1ENR/APB2ENR**（非 G0/C0 的 APBENR1/2），USART 裸 TXE@7（非 TXE_TXFNF）；引脚 **USART1=PA9/PA10 AF4、USART2=PA2/PA3 AF4**（pack 内 HAL AF 表实盘）；调试外设 DBGMCU（非 DBG）；DFP 2.3.0，3.0.0+ 移除 compile device header）；离线真编译 tools/l0_exp（1036B soft-float ELF）；真编译门 reg-l0（STM32L072CZTx，LED A5）。**至此 §6.4.4 家族矩阵（F1/F2/F4/Air001/F7/H7/F0/G0/C0/L0/GD32E23x/L5/U5/H5）全部落地** |
| CM4F | STM32F4 | ✅ 2.17.1 | ✅ v2.47 入库（stm32f4xx-hal-driver + cmsis-device-f4） | ✅ cm4-f4 | **v2.47 全模板落地（M67 第一站）**：reg/ll/hal + hal-peri 真编译门全绿、SPL@F4 拒绝报人话、外设目录 F4 版、FamilyTraits 家族化、J-Link@F407VE 真机验收 ✅ |
| CM4F | STM32F3/L4/G4、GD32F4xx、HC32F460、SWM32 | GD32/HC32/SWM32 ✅ | ❌ | ❌ | GD32F4 兼容 F4 HAL 资产可复用；档案逐家族写 |
| CM7 | STM32F7/H7 | ✅ F7 REG（DFP 2.13.0）| ❌（Cube 资产在 pack 内但档案未扩） | ✅ cm7-f7 | **✅ v2.75 REG 落地（F746）**：`cm7-f7` 档案（M7 DP FPU fpv5-d16 hard、216 MHz = VCO 432 ÷P=2、PWR CR1 VOS Scale1、FLASH 6WS+PRFTEN/ARTEN、APB1÷4/APB2÷2）；USART 新式 ISR/TDR/RDR 另写；GPIO 复用 cm4_f4_pins.h；真编译门 reg-f7（STM32F746ZG，先离线真编译验证）。**✅ v2.76 REG 落地（H743）**：`cm7-h7` 档案（480 MHz = VCO 960 ÷P=2、PWR D3CR VOS0 + CR3 SCUEN、FLASH 4WS+WRHIGHFREQ_1 按 ACLK 查表、D1/D2/D3CFGR 总线分频 AHB=240/APB=120）；H7 差异全部离线真编译实锤（tools/h7_exp）：PLL1 家族 M-1/N-1 编码（HAL 读回 +1U）、PWR 无时钟使能位（APB4ENR 无 PWREN）、USART 无 TXE 用 TXFE、APB1LENR/APB4ENR、DBGMCU APB3/4FZ1；真编译门 reg-h7（STM32H743ZGTx，rev V 硅限制） |
| CM23 | GD32E23x 等 | ✅ GigaDevice.GD32E23x_DFP.2.6.0（官网 AddOn 直链） | —（无 HAL，寄存器直写） | ✅ cm23-gd32e23 | **✅ v2.79 REG 落地**：`cm23-gd32e23` 档案（M23/core_cm23.h/armv8-m.base 无 FPU、**本项目第一个非 ST 寄存器 API 档案**——GD 宏式 REG32 函数宏 + 位宏，GPIO/UART 三件套另写不复用 cm4_f4_pins.h；72 MHz = HXTAL 8M ×9 PLLMF 编码=倍频-2、FMC_WS 2WS+PFEN、GPIO_TG 翻转、USART_STAT_TBE/TDATA、USART0=PA9/PA10 AF1 + USART1=PA2/PA3 **AF4**（datasheet 括号实盘）；M23 有 VTOR 写 0x08000000；startup 核心异常 16 项 = M0+ 布局；设备头"壳+全家桶"→ FamilyTraits.extraHeaderDirs 补拷首用）；离线真编译 tools/gd32e23_exp（940B armv8-m.base ELF）；真编译门 reg-gd32e23（GD32E230C8T6，LED PC13） |
| CM33 | STM32L5/U5/H5、WL(主核M4) | ✅ Keil.STM32L5xx_DFP.1.4.0（keilpack 直链，1.5+ 404） | 资产在 pack 内但未扩 | ✅ cm33-l5 | **✅ v2.80 REG 落地（L552）**：`cm33-l5` 档案（M33/core_cm33.h/armv8-m.main+FPv5-SP FPU fpv5-sp-d16 hard；TrustZone 关闭态外设别名 `_NS`）；110 MHz = MSI 4M ×55 ÷2（官方 helper 达标解；PLL N 直接值/(R/2)-1 编码，与 G0 的 R-1 不同）、VOS0 + 两段式 AHB DIV2→DIV1 + 3WS→5WS（FLASH_ACR 无 PRFTEN）、GPIO AHB2ENR、USART 裸 TXE/TDR、USART1=PA9/PA10 AF7 + USART2=PA2/PA3 AF3、向量 16 项 + SecureFault@槽7、DBGMCU APB1FZR1；离线真编译 tools/l5_exp（1132B hard-float ELF）；真编译门 reg-l5（STM32L552ZETxQ，LED PB13）。**✅ v2.81 REG 落地（U575）**：`cm33-u5` 档案（M33 同 L5，但 160 MHz = HSI16 ÷1 ×10 ÷1，ST 社区 CubeMX 达标解；**H7 家族式三输出 PLL1CFGR/PLL1DIVR** M-1/N-1/R-1 + MBOOST=DIV4 + RGE，非 L5 的单 PLLCFGR；电压档 **PWR->VOSR.VOS=SCALE1**(0b11) + PWR 时钟 **AHB3ENR** + 等 PWR_SVMSR.ACTVOSRDY，非 L5 的 CR1.VOS/APB1ENR1/SR2_VOSF；FLASH 有 PRFTEN + 单段 LATENCY_4WS，非 L5 的 3→5WS 两段；**CFGR1/CFGR2 分离**，U5 无 PPRE3 位宏；GPIO 端口时钟 **AHB2ENR1**，非 L5 的 AHB2ENR；USART 同 L5 裸 TXE/AF7-AF3；DFP 2.2.1，3.0.0+ 移除 compile device header 须取旧版）；离线真编译 tools/u5_exp（11KB hard-float ELF）；真编译门 reg-u5（STM32U575ZITxQ，LED PB13）。**✅ v2.82 REG 落地（H563）**：`cm33-h5` 档案（M33 同 U5/L5，但 250 MHz = HSE25 ÷5 ×100 ÷2，VCO=500MHz WIDE；官方 system_stm32h5xx_s.c 实锤编码：**M 直接写值 5**（非 U5 的 M-1）、N 写 N-1、SYSCLK 走 **P 输出=P-1**（非 U5 的 R）、PLL1SRC=**HSE(11b)**（非 U5 的 HSI）、新增 **VCOSEL 位=WIDE(0)**；电压档 **PWR->VOSCR.VOS=SCALE0**(0b11@4) + 等 **VOSSR.ACTVOSRDY** + **H5 无 PWR 时钟使能位**（非 U5 的 VOSR/AHB3ENR.PWREN/SVMSR）；FLASH **LATENCY_5WS + PRFTEN**（非 U5 的 4WS）；CFGR2 **有 PPRE3@12**（U5 无）；GPIO **AHB2ENR**（U5 是 AHB2ENR1）；USART2→**APB1LENR@17**（U5 是 APB1ENR1）、USART1=PA9/PA10 AF7 + USART2=PA2/PA3 **AF7**（U5 是 AF3）、USART 时钟源默认 PCLK；DFP 1.3.0，2.0.0+ 移除 compile device header 须取旧版）；离线真编译 tools/h5_exp（11KB hard-float ELF）；真编译门 reg-h5（STM32H563ZITxQ，LED PB13）。CM33 家族 L5/U5/H5 全部落地 |

**机制侧**（M66 已定）：目录/档案/模板按家族参数化，`missingAssets` 门槛兜底——本节只解决「资料在哪」，不重述机制。

**M67 家族资产清单与逐家族落地**（🔴 换家族前必做，配合 M66）：
① 按上表生成下载清单文件（仓库根 `资产下载清单.md`，git clone 拆分仓库 + Keil pack 直链/页面链接 + 放置路径 + 体积估计），用户自行下载或 GitHub 直取；② 每落地一个家族 = 下载资产 → 写 CoreProfile（时钟树/GPIO/UART）→ `deviceSupportError`/`cubeDeviceDefine` 家族分支 → build.ps1 真编译门加该家族组合（缺资产自动 skip，资产齐必须过）；③ 验收口径沿用 v2.44/v2.46：真编译过 + 真机断点 main；④ 优先级：~~F4 全模板~~（✅ v2.47）> ~~F2 reg~~（✅ v2.73）> ~~CM0+ Air001~~（✅ v2.74，F0/C0/G0/L0 待 pack）> ~~F7 reg~~（✅ v2.75）> ~~H7~~（✅ v2.76）> ~~CM23/GD32E23x~~（✅ v2.79）> ~~CM33/L5~~（✅ v2.80）> ~~CM33/U5~~（✅ v2.81）> ~~CM33/H5~~（✅ v2.82，CM33 家族 L5/U5/H5 全部落地；✅ v2.83 CM0+/C0 落地；✅ v2.84 CM0+/L0 落地——§6.4.4 家族矩阵全部收官；✅ v2.85 GD32F4xx 宏式第二档案落地（家族衍生第十四站，200 MHz，renderer LED 宏式判定改 id 含 gd32））。
**F4 落地实录（v2.47，后续家族照此走）**：资产 = 克隆两拆分仓库至 `tools/sdk/cube` + DFP 2.17.1 已在 → FamilyTraits 表加 f4 行（M66 首战：模板工厂/目录/resolveCubeDirs/missingAssets/cubeDeviceDefine 全线吃家族参数）→ SPL 整族拒绝（F4 pack 无 StdPeriph）→ 外设目录 F4 版（SPL 置空、bkp 消失、fsmc→ll_fsmc、i2c 带 _ex、rtc 带 pwr_ex、cec HAL 在）→ LL/HAL main F4 分支（AHB1 GPIO 时钟、AF7 引脚、四参 SetBaudRate、HAL Alternate）→ 分频表实盘核对（F1/F4 值一致共用）→ 真编译门 reg-f4/ll-f4/hal-f4/hal-peri-f4 → J-Link@F407VE 真机。

#### 6.4.5 分区可视化与 Boot/App 分区工程（M68，2026-11-13 定盘；**①② 已于 v2.49 落地，③ 已于 v2.50 落地**）

用户需求：**界面拖动标记分区（类似磁盘分区工具）**，分区后把参数写入对应 boot/app 等分区，并调整启动参数与分散加载文件。

可行性分析结论（2026-11-13）：**无架构障碍**。已具备的地基——v2.35 PartitionPage 地址表（手填 start/size + `PartitionLayoutValidator` 校验）、ld 按分区出 MEMORY 区与 `__<NAME>_BASE/SIZE` 符号、v2.46 VTOR 锚点修复（`__MCUPACK_ACTIVE_BASE`，分区 APP 中断不再跑飞）、startup.c 表驱动搬运循环（加段只要追表项）、CLI `--partition/--active-image`。缺口在 UI 形态（拖动条）与 boot 侧运行时（跳转样板、分区表）。

**分期规划**：

| 期 | 内容 | 难度 | 要点 |
|---|---|---|---|
| M68-① | ✅ v2.49：P3 分区页拖动分区条 UI：Flash 全容量画一条，分区块可拖边界/增删，拖完回写地址表 | ★★☆ | 复用 `PartitionLayoutValidator`（重叠/越界/擦除粒度对齐）；地址表仍是单一数据来源，UI 只是可视化编辑器；boot/app/param 三色区分；边界 1KB 对齐（表格大小列 KB 旋钮的粒度，512B 经 KB 取整漂移半格——实测抓出） |
| M68-② | ✅ v2.49：boot 跳转样板 + 编译期分区表：`bootActiveProjectReplacesMainWithJump` 样板（关中断→从分区表取第一个 App→校验 SP/Reset 向量→VTOR→换栈跳转，不过则 `boot_fail`）+ `.partition_table` 常量段（src/partitions.c，boot/app 共享 partitions.h） | ★★★ | ld KEEP 收段；DAP@F103ZET6 boot→app 接力真机验收（halt 在 boot 区→continue 命中 app main）；CRC 校验与双 App active 切换随 M68-③ |
| M68-③ | ✅ v2.50：运行期分区表：magic+version+CRC+**双槽冗余**（防写表断电变砖），param 分区读写 API，boot 按 active 标记切镜像 | ★★★☆ | ✅ 落地：`mcupack_rt_record_t{magic "MPTR"/version/seq/active[24]/crc32}`（CRC-32 反射 0xEDB88320 无表逐位，覆盖前 36 字节）；读 = 双槽过三关、seq 带符号差取最大，全无效回落第一个 App；写 = 永远只写最旧槽（best^1），erase→program→读回比对，最新有效槽永不动；`mcupack_partition_flash_erase/program` 弱符号钩子（F4 无驱动只 load）+ F1 生成 `partition_flash_f1.c` 强符号（页擦/半字编程）；真机 DAP@F103ZET6 **六场景**全过（无表兜底/改表切镜像/seq 仲裁/坏 CRC 回落/**真写路径注入 save**/no-load 复验）——「写表断电防变砖」实测成立 |
| M70-③ OTA 第一期 | ✅ v2.56 落地（2026-11-14 定盘并实现）：经调试探针的 A/B 槽更新——烧备用槽 + 探针写运行期表切 active + 坏镜像回滚（回滚=互换再执行一次），实现见本节尾定盘与版本链 | ★★★☆ | 依赖 M68-③ 运行期表；设备自更新传输层（串口/CAN/网络，boot 内下载器）留 M70-④ 远期 |
| M70-④ OTA 第二期 | 🔄 v2.58 开工（2026-11-14 定盘）：boot+app 单工程多 target 一次成链——三目标 boot/app_a/app_b，用户只改 src/boot 与 src/app 两处，一次编译全出三 bin，定盘见下方 M70-④ 段 | ★★★☆ | 依赖 M68-③ 运行期表与 M70-③ 槽语义 |

**排期裁定**：✅ M68-①②③ 全收官（①② = v2.49：拖动分区条 + boot 跳转/分区表，DAP 接力与 J-Link F4 真机验收；③ = v2.50：运行期分区表双槽冗余 + F1 Flash 驱动，真编译门 15 组 + ctest 14 组全绿 + DAP@F103ZET6 六场景真机验收，含真写路径与坏 CRC 回落——「写表断电防变砖」已在板上验证）。OTA（传输层/自动回滚）远期，依赖 ③ 的运行期表。

**M70-③ OTA 第一期（v2.56）定盘（✅ 已于 v2.56 按此落地）——「经调试探针的 A/B 槽更新」**（2026-11-14）：范围裁定——OTA 的价值内核是「**新固件进备用槽 + 表切 active + 失败可回滚**」，传输只是外壳；插件场景下第一条可落地的传输通道就是现成的调试探针（pyOCD/J-Link/OpenOCD 直接烧第二槽镜像），boot 内下载器 + 串口/CAN/网络的设备自更新（断点续传/签名校验）留 **M70-④ 远期**另议。四步：
1. **烧备用槽**：`mcupack_debug` 扩 `--flash-image <bin> --address <slotBase>`（探针 halt → flash 写指定地址 → verify；bin 一律按槽基址落位，不信任 bin 内地址）；目标槽 = **非活动** App 槽（读运行期表定活动，无表/全无效 = 第一个 App 为活动、第二个为备用；单 App 分区直接报「该工程未启用双分区，无备用槽可更新」）。
2. **写运行期表**：探针写 param 区——双槽语义复用 v2.50（只写最旧槽、seq+1、CRC-32 复用既有纯函数拼 40 字节记录）；实现走探针 flash 写（OpenOCD `flash write_image erase` / pyOCD flash / J-Link commander，方言进 debugserver 层），**不改 boot 代码**（v2.50 的 rt_save 注入是验收手段不是产品路径）。
3. **UI**：工具菜单「OTA：更新备用槽…」三步一屏（选 bin → 自动判活动/备用槽 → 烧槽 + 写表 → 完成）；文案必须带「复位后生效，旧槽仍在，异常可回切」——回滚不另做 UI（旧槽 = 现在的备用，再执行一次互换即可）。
4. **验收**：DAP@F103ZET6 双 App 三镜像（OTA_A/OTA_B 点灯节奏不同）——切槽→复位→VTOR 落新槽→再切→VTOR 回旧槽；坏镜像（假 CRC/假 magic 写表）→ boot 回落旧槽。测试：test_domain 补表记录拼装纯函数用例（seq+1 / 最旧槽选择 / CRC 字节序）；真编译门复用 m68-rt-f1。

**M70-④ OTA 第二期（v2.58）定盘——「boot+app 单工程多 target 一次成链」**（2026-11-14，方案已与用户对齐：单工程多 target，弃双工程目录）：现状一次生成只有一份 active 镜像，OTA 用户要手动跑三遍 mcupack_gen（boot 一遍、app 按 OTA_A/OTA_B 各一遍）才能凑齐三套工程——本条把这条链收进一次生成。范围：① 触发条件=分区布局含 BOOT + 恰好两个 App 分区（预设「双 App OTA」即满足）；② 工程结构=单 CMake 工程内 `src/boot/`（跳转样板 + 运行期表查询）与 `src/app/`（用户应用 main）两套源码目录，用户只改这两处；③ 顶层 CMakeLists 三个可执行目标：boot.elf（链 BOOT 基址）、app_a.elf / app_b.elf（**同一份 app 源码各链一次**，链接脚本按分区表为每 App 分区生成 FLASH 基址/长度，objcopy 出 boot.bin / app_a.bin / app_b.bin）；④ UI 语义：多 target 模式下「启动镜像」下拉禁用（产物无歧义）并在状态行说明三产物；单镜像 / Boot+App+Param 维持单 target 现状不动；⑤ OTA 对话框预填：镜像路径默认给 build/debug 下备用槽对应的 app_b.bin / app_a.bin（槽判定复用 resolveOtaSlots）；⑥ 测试：test_renderer 断言多 target CMakeLists（三 add_executable + 每 App 一份链接脚本 + 各自 objcopy 后处理）+ test_usecases 生成文件清单 + OTA 预填路径用例；⑦ 真编译门：build.ps1 新增 m70-multi-f1 组合（BOOT+OTA_A+OTA_B+PARAM，断言三 elf 三 bin 全产出）；⑧ 验收：真机一次生成三 bin 直接复走 v2.56 六场景。⑨ boot 跳转清理（用户真机语义补充）：跳转前 boot_deinit() 把 boot 开过的一切收干净——停 SysTick（CTRL/LOAD/VAL 清零）、NVIC ICER/ICPR 全 8 组关断+清 pending、RCC 外设时钟使能全清（APB1ENR/APB2ENR/AHBENR=0：时钟一关外设寄存器回复位态，残留的 TXEIE/RXNEIE 等中断使能随寄存器消失，跳转后外设不再异常）、时钟树回复位态（先 CFGR=0 切回 HSI 等 SWS 落下，再关 PLL/HSE 等 RDY 落下）、FLASH 等待周期回 0、最后 PRIMASK 恢复复位态（开中断）再设 VTOR/MSP 跳转——app 的 SystemInit 从确定态重新配时钟，app 不必替 boot 擦屁股。

> **v2.58 落地（2026-11-14，M70-④ 实现收官）**：多 target 生成三目标 boot/app_a/app_b（各链各的 ld，preset 不挂全局 MCU_LD_SCRIPT）；**A1（评审 P0）以 app_a 输出名=工程名处置**，IDE buildKey/产物定位零适配接上 F5；boot_deinit 清理序列与实跑参考工程对齐（HSI 显式开启、FAULTMASK/CONTROL/PRIMASK 复位态）；分区演进（M70-⑤）定盘 v2.59 菜单「调整分区…」+ 代码迁移；评审报告入库根目录《McuPlugin_源码评审与重构规划_v1.md》。验收：ctest 16 组 + 真编译 16 组（新增 m70-multi-f1 三 elf 三 bin）+ host_sim 全绿。

**M70-⑤ 分区页演进（v2.59）定盘——软启动 + 全表联动 + 多 RC 调试目标**（2026-11-14，用户真机现象驱动）：
- **⑤-a F5 软启动进 app（真机根因闭合）**：用户 stmfze555555 工程 F5 烧录成功但永远进不了 main——`monitor reset` 后 PC 从 boot（0x08000000）起跑，板上 boot 按参数区旧表跳去别的槽，app 槽里的 main 断点永远等不到（线程一直"正在运行"）。处置：复位停住后从 ld 锚点符号 `__MCUPACK_ACTIVE_BASE` 读向量表直接拨 SP/PC（`set $sp/*(__MCUPACK_ACTIVE_BASE)` + `set $pc/*(+4)`）——芯片是干净复位态（时钟没人动过），app 的 SystemInit 自己重配，等价"干净上电进 app"，不依赖 boot/参数区；anchor=BOOT（调 boot 本身）或非分区工程不注入。ld 读取规则：存在 ld/boot.ld（多 target 标志）读 app_a 的 ld，单 target 读 mcu_project.json 的 ld.script。
- **⑤-b 分区页编辑全表联动重排**：用户需求「拖动后自动计算其他分区容量、上方改容量也要自动算」——新增 `relayoutFrom(changedRow)`：拖边界/改容量旋钮后全表重排，规则=首行 start 不动、非 param 行按表格顺序紧贴前一行 end、param 行贴顶（code->start+code->size-size）；拖动中实时触发（语义正确）。
- **⑤-c 多 RC 调试目标**（用户提议「默认 F5 调 app，增加选项调 boot/其他 app 分区」，QtC 原生惯例）：多 target 工程（存在 ld/boot.ld）出三套运行配置——主应用（buildKey=app_a，默认 F5）/ boot / app_b，Run 工具栏下拉切换；**buildKey 必须 = CMake target 名**（QtC 按它关联 BuildTargetInfo，对不上的 RC 直接标 "unavailable"——真机踩坑：主应用用工程名当 buildKey，三 target 里没有叫工程名的，RC 被灰掉）；app_a 产物名虽是工程名（A1），file-api artifacts 报的就是 OUTPUT_NAME 后真实路径，BuildTargetInfo 直接命中，退化定位名在 RC 侧做 app_a→工程名映射；软启动 ld 按 RC 调试目标选——调 boot 复位直达（anchor=BOOT 不注入），调 app 槽各自 ld 锚点软启动；recipe 加诊断一行（buildKey/镜像/软启动判定）在"应用程序输出"给真机证据。

**M70-⑤ 收尾（v2.61）定盘——tick 带槽名 + 「调整分区…」菜单**（2026-11-14，用户真机验收驱动）：
- **⑥ tick 打印带槽名（同代码双槽一眼分槽）**：多 target 工程的 app_a/app_b 编译**同一份** src/app/main.c，串口输出 `[mcupack] tick` 分不出跑的是哪个槽——用户调试 app_b 时因 QtC 工程树「跟随编辑器」把共享 main.c 在 app_a 节点下展开而误判过槽位（树同步只认第一处，QtC 核心行为，插件控不了；判槽可靠信号=诊断行/线程地址/lr，但都不如串口直读）。实现：**槽名不能硬编码进 main.c**（两 target 共享同一物理文件）——生成器在 CMakeLists 给每 target 加 `target_compile_definitions(<t> PRIVATE MCUPACK_SLOT_NAME=\"<分区名>\")`（boot→BOOT 分区名、app_a/app_b→两个 App 分区名，用布局里的真名不假设叫 OTA_A）；单 target 分区工程给 `${PROJECT_NAME}` 定义启动镜像名；main.c 模板三处 tick printf 改 `#ifdef MCUPACK_SLOT_NAME` 拼 `"[" MCUPACK_SLOT_NAME "] tick\r\n"`、**#else 兜底 `[mcupack] tick`**——host_sim 用 cl 直编 src/user/main.c 不挂 define，老工程用户自建也不会炸。
- **⑦ 「调整分区…」菜单（已有工程改分区几何，用户代码零迁移）**：工具 → MCU Pack → 「调整分区…」。定盘裁定三条：① **范围=只改几何**（容量/基址重排，复用 PartitionPage 拖动 + relayoutFrom 全表联动）——分区**数量与类型锁死**（隐藏增删/预设按钮、禁用启动镜像下拉与名字/类型列）：结构变化=工程形态变化（单 target↔多 target、src/user↔src/app），那种迁移引导重新生成工程，不进本菜单；② **重写范围=只碰「请勿手改」生成物**：多 target 重写 ld/boot.ld + ld/app_a.ld + ld/app_b.ld + src/partitions.h + src/partitions.c 五件，单 target 重写 ld/<link.script> + partitions.h/.c 三件；CMakeLists.txt / CMakePresets.json / mcu_project.json 几何不进去、不动；src/user|boot|app、include/、cmake/ **零接触**——用户代码按角色组织（M70-④ 起）与分区几何解耦，改几何天然无需迁移源码；「代码迁移」的真语义是**用户代码必须原样保留**，不是搬文件；③ **读现状三来源**：布局=parseGeneratedPartitionTable（src/partitions.c，v2.56 已有）、启动镜像=src/partitions.h 的 `MCUPACK_ACTIVE_IMAGE_<名> 1`（单 target 重挂 ld 需要）、多 target 判定=ld/boot.ld 存在；器件（flash 上界校验用）= loadDeviceIndex(device.packPath)→find(deviceName)，pack 不在位报人话；mcu_project.json 的 link 段补读 ramSizeOverride/useRam2（ld 重建参数，McuProject 扩两字段）。校验失败/ld 生成失败**整体放弃不落半个文件**；完成提示必须带「分区几何是编译期事实：重新构建后 boot+app 全部重烧才一致，flash 里的旧镜像不会自动搬家」（v2.50 定盘语义）。测试：test_usecases 新 adjust_partitions 用例（facts 还原/文件集与内容/人话错误路径）、test_partition_page 补 loadLayout + 结构锁用例。
- **收尾**：真机验收（用户配合）：app_b 调试串口见 `[OTA_B] tick`；调整分区后重编译三 bin 尺寸随新几何变化。

**Trae 需求⑦ 定盘——单 App → Boot+双 App 结构升级（2026-11-15，独立分支 / B 方案）**

需求原文（Trae CN `project_memory.md` 待落地核心需求第 7 条）：「支持单 App 项目后期升级为 Boot+双 App 分区架构，同时自动迁移用户代码，无需用户手动重构项目」。

**与 v2.61 ⑦ 的关系**：上一条定盘明确「结构变化=工程形态变化，那种迁移引导重新生成工程，不进本菜单」「『代码迁移』的真语义是用户代码必须原样保留，不是搬文件」。本需求与之相反，**裁定另开独立分支**：几何调整链（`AdjustPartitionsDialog` / `computeAdjustPartitionsFiles`）一行不改、结构锁不放开；需求⑦ 走新的「结构升级」用例 + 入口。理由：结构升级要重写 `CMakeLists.txt` / `mcu_project.json`、搬 `src/user/ → src/app/`、补 `src/boot/main.c` 与三份 ld，与"只重写三/五件生成物、整体放弃不落半个文件"的原子性承诺不是同一个风险面，混进同一对话框会让原有保证失效。

**现状事实（本轮只读调研）**：①`readAdjustPartitionsFacts` 以「`src/partitions.c` 不存在」直接报错（`adjust_partitions.cpp:66-71`），而单 App 工程恰好没有这个文件——**现有对话框根本打不开**，需求⑦ 没有可复用的入口；②结构锁两道：UI `adjust_partitions_dialog.cpp:105` `setStructureLocked(true)` + 编排层 `adjust_partitions.cpp:105-117` 数量/名字/类型硬校验；③多 target 判定只看 `ld/boot.ld`（`:90`），单 App 走不进三份 ld 分支；④`applyAdjustPartitions` = `writeTextFiles`（`:193`），只有覆盖写，**没有 move / delete**，迁移用户代码必须扩展落盘事务；⑤目录差异：单 target 用户代码 `src/user/`（`project_renderer.cpp:1534-1545`），多 target 是 `src/boot/*.c` + `src/app/*.c` 双 App 共享（`:1623-1658`）。

**本轮落地（只做可离线断言的部分）**：新增 `src/domain/partition_upgrade.{h,cpp}` 纯函数层 + `tests/test_partition_upgrade.cpp`，挂 `mcupack_domain` 与 ctest。三组接口：
| 接口 | 职责 | 关键裁定 |
|---|---|---|
| `classifyStructure` / `structureDisplayName` | 由「有无 `src/partitions.c`」「有无 `ld/boot.ld`」「解析出的分区数」判 `SingleApp / PartitionedSingle / BootDualApp / Unknown` | 事实自相矛盾一律 `Unknown` 并拒绝升级，不在不认识的工程上动手 |
| `planStructureUpgrade` | 校验并归一化目标布局 | 只接 `SingleApp`/`PartitionedSingle → BootDualApp`；恰好 1 BOOT + 2 App、Param ≤1；名称合法且不区分大小写唯一、512 对齐、不重叠；输出顺序固定 BOOT→App(按基址)→Param，`activeImage` 钉死 BOOT（传入别的留 warning）；失败 `layout` 留空，整体放弃 |
| `planUserCodeMigration` | 生成 `src/user/<f> → src/app/<f>` 计划 | 目标已存在同名 / 大小写重复 / 路径穿越 → `Conflict`；**任一冲突即整体 ok=false**，绝不覆盖用户文件；输入是文件名清单而非绝对路径，冲突可脱机断言 |

器件 Flash 上界校验仍由 `PartitionLayoutValidator::validate` 在编排层做（需 `DeviceDescriptor`），本层不重复也不越权。**门禁（2026-11-15 实跑）**：`test_partition_upgrade` 8 slot / `Totals: 10 passed`；ctest **18/18** 全绿（含 `layering` 分层纪律）、真交叉编译 18 组全过、`McuPack.dll` 2.70.0。

**第二阶段（同日续）：落盘事务 + 编排用例已落地**。`infra/fs/file_writer` 新增 `applyFileOps`（`FileOpKind::Write/Move/Delete`）：预检全在落盘之前（路径合法性、输出去重、源/目标存在性、junction），新内容先写 staging，**删除用 rename 挪进暂存区**（提交后随暂存目录消失、回滚直接 rename 回来），失败逆序回滚并沿用既有「文件身份核对 + 回滚失败保留恢复目录」。**`writeTextFiles` 一行未改**——生成器与几何调整链已真机验收，不碰。新增 `app/use_cases/upgrade_project_structure.{h,cpp}`：`readUpgradeFacts` 另读单 App 工程现状（不复用会直接报错的 `readAdjustPartitionsFacts`）；`planProjectUpgrade` 串起三组纯函数 + `PartitionLayoutValidator` 器件上界校验，自己用 `LdScriptBuilder::buildForLayout` / `ProjectRenderer::partitionsHeader|partitionsTableSource|bootMainSource` 产出三份 ld、分区表与 boot 样板；`CMakeLists.txt` / `CMakePresets.json` / `mcupack/mcu_project.json` 由调用方（`UpgradeArtifacts`）提供——它们需要完整 `GenerationRequest` 上下文，编排层不重造生成器，但会用 `McuProject::parse` 强制校验 `link.script == ld/boot.ld`。`plan` 只算不写（UI 预览吃它），`apply` 一次性事务落盘。`src/app/`、`src/boot/` 已有文件一律整体拒绝；用户代码只搬不改。测试：`test_file_ops`（5 slot / Totals 7，含执行中途失败回滚）、`test_upgrade_project`（6 slot / Totals 8，临时工程端到端 + 6 类拒绝路径）。**完整门禁（2026-11-15 实跑）**：`build.ps1 -Test -NoSim` 退出码 0 —— 编译 OK（`McuPack.dll` 4045.5 KB / 2.70.0）、ctest **20/20**（含 `layering` 分层纪律）、真交叉编译 18 组全绿；host_sim 由 `-NoSim` 跳过。期间 `serial_pane` 出现过一次偶发红，同环境复跑 10 次（exe 直跑 5 次 + ctest 5 次）全绿，最可能是 `debounceBatchesWithinWindow` 的 `qWait(10)` / 30 ms 攒批窗口这类时序断言，**未改既有测试**，留作独立观察项。

**第三阶段（同日续）：真实生成物拼装 + 独立 UI 入口已落地**。`app/use_cases/build_upgrade_artifacts.{h,cpp}` 解决第二阶段留下的「`UpgradeArtifacts` 由调用方提供」悬空口。**裁定：不重跑 `ProjectGenerator`** —— 它要 pack / `ToolchainProbe` / `TemplateCatalog` 的完整上下文，而且会全量重建 `toolchain`、`generatedAt` 等段，冲掉工程里用户改过的字段；改成「以现有三份生成物为底做最小变换」：①`CMakeLists.txt` 从现有单 target 文本抽出器件宏 / 头目录 / vendor 源（剔除 `src/user/main.*`、生成物三件套、`${MCU_USER_SOURCES}`，剔除单 target 的 `MCUPACK_SLOT_NAME`），交给 **`ProjectRenderer::cmakeListsMultiTargetSource`**（唯一模板来源，不另写一份 CMake）；解析不出多行 `add_executable(${PROJECT_NAME}` 块即整体拒绝，不猜手写工程。②`CMakePresets.json` 只删每个 configurePreset 的 `MCU_LD_SCRIPT` 一个键（多 target 三份 ld 各挂各的，全局挂会把 boot.ld 串进 app 链接参数），其余 cacheVariables 原样。③`mcupack/mcu_project.json` 只把 `link.script` 改成 `ld/boot.ld`，其余字段原样。器件头文件名从 `DeviceDescriptor::compileHeader` 取，不猜型号。

**UI 与菜单**：`ui/upgrade_partitions_dialog.{h,cpp}` + `ide/menu_actions.cpp` 新增 `McuPack.UpgradePartitions`「升级为 Boot + 双 App…」。刻意不复用 `AdjustPartitionsDialog`（那边对无 `src/partitions.c` 的单 App 工程直接禁用）。复用 `PartitionPage`：按器件 `codeMemory()` 以 KB 粒度算出 BOOT 16K + 两 App 平分余数（余数归后槽）作默认目标，`loadLayout` 回填后 `setStructureLocked(true)` —— 这里「结构锁」的含义是**目标结构不可变**（隐藏增删/预设、禁用名字与类型列），几何仍可改，与老菜单「维持现状」的锁不是一回事。落盘前展示 Delete/Move/Write 三组清单与变换说明，`QMessageBox` 二次确认列出「三目标必须全重烧、旧单 App 镜像不会自动搬家」；点「应用升级」时按当前几何**重算一次预览**，不用可能过期的旧清单。

**边界裁定（本阶段不支持参数区）**：编排层当前只生成 `partitions.h/.c` 与三份 ld，不生成运行期表三件套 `partition_store.c` / `partition_flash_f1.c`；若允许 PARAM 分区，拼出的 CMakeLists 会引用不存在的源文件、编译期才炸。`buildUpgradeArtifacts` 对含 Param 的目标**明确拒绝**并给出「需要运行期表请先用生成器新建工程」的可操作提示；Param 支持并入第 4 项（layout 字段 / schema）一起做，不留半成品。**（历史记录：该「明确拒绝」已于下方第四阶段解除，此处保留原裁定以便追溯。）**

**测试**：`test_build_upgrade_artifacts`（5 slot / `Totals: 7 passed`）——用 `cmakeListsSource` 造真实单 target 生成物当输入，断言宏/头目录/vendor 源/槽名全部复原到三目标版、preset 只少 LD 键、JSON 其余段保真；再把真实 artifacts 喂 `planProjectUpgrade` 并 `applyProjectUpgrade` 跑完整落盘（用户代码只搬不改、旧 ld 删除、三份 ld 与 boot main 就位）；另覆盖 Param 拒绝、缺文件 / 坏 JSON / 手写 CMakeLists / 缺 compileHeader 四类拒绝、已升级工程拒绝，全部零落盘。`test_upgrade_dialog`（3 slot / `Totals: 5 passed`）——offscreen 真建控件树，断言预览三组计数（删 1 / 移 2 / 写 9）、`src/app` 已有文件与 pack 缺失时禁用落盘；不点「应用升级」以免二次确认框阻塞自动化（落盘由前一组端到端覆盖）。

**门禁（2026-11-15 实跑）**：`build.ps1 -Test -NoSim` 退出码 0（2m29s）——编译 OK、**ctest 22/22 全绿**（含 `layering` 分层纪律）、**真交叉编译 18 组全 OK**；host_sim 由 `-NoSim` 跳过。末次一句文案微调后又跑了一次增量门禁（`-NoCompile`）重编对齐产物：ctest 复核 22/22、最终 `McuPack.dll` 4215.5 KB / 版本串 **2.70.0**，并在二进制里核到新文案。快速门禁里另有两条既有 AutoMoc warning（`test_debugserver.cpp` / `test_project_page.cpp` 含 `.moc` 但无 `Q_OBJECT`），与本次改动无关。本阶段仍未 `-Install` 部署、未真机验收，IDE 里仍是 Trae 的 2.66.0。

**第四阶段（同日续）：布局回写 + 参数区支持已落地**（取代第三阶段「本阶段不支持参数区」的边界裁定，上文历史记录保留）。
- **schema 裁定：不升顶层版本号**。`McuProject::parse` 是硬门槛，把 `schema` 写成 `mcupack/2` 会让所有既有读取端（Run 页、调整分区、OTA 槽、已部署的 2.66 IDE 插件）整体拒绝老工程。改为新增**可选** `layout` 段，带自己的子版本 `layout.schema = "mcupack-layout/1"`；老读取端忽略未知段、零回归。`parse` 同时前向兼容 `mcupack/2`（写入端仍只写 `mcupack/1`）。布局的权威事实仍是生成物 `src/partitions.c`（编译期常量表），JSON 里的 `layout` 只是便于回显/校验的镜像，不参与编译。
- **字段闭环**：新增 `app/project_layout_record.{h,cpp}` 纯函数层 —— `layoutSectionToJson`（写入端唯一来源）、`readLayoutSection`（缺段不算错、段存在则严格校验 schema/字段/32 位整数）、`layoutRecordMatches`（顺序/名字/类型/基址/容量/启动镜像/多 target 标记逐项比对）。**不动 `McuProject` 结构体**，避免牵动所有读取端。`buildUpgradeArtifacts` 写 `layout` 段，`planProjectUpgrade` 校验「待写入 JSON 的布局 == 实际要落盘的 ld/partitions/CMake」，漏写或写错整体拒绝、零落盘。
- **PARAM 分区**：目标允许 1 个参数区。有 PARAM 时 `buildUpgradeArtifacts` 按 `project_generator.cpp:700-730` 同源口径把 `src/partition_store.c` 挂到 **boot 目标**（F1 家族再加 `src/partition_flash_f1.c`，强符号覆盖 store 的 weak 钩子），app 目标不查表不写表；`upgrade_project_structure` 负责生成这两份源文件并纳入同一事务。家族判定复用 `familyTraitsFor(device.name).key`，器件头文件名取 `DeviceDescriptor::compileHeader`。目标不带 PARAM 时，源工程遗留的这两份孤儿生成物随升级一起删除。
- **UI 入口**：`UpgradePartitionsDialog` 新增「包含参数区 PARAM」复选框（默认关，与向导「双 App OTA」一致）；勾选后按 `2 × Domain::rtSlotSize(device.name)` 从最后一个 App 尾部切出双槽参数区（F1 高密度 2KB/槽 → 4KB，天然 512 对齐），重算默认几何并自动刷新预览；取消勾选回到无参数区口径。结构锁仍只放行几何改动。
- **测试**：新增 `test_project_layout_record`（5 slot：往返、老工程缺段、8 类坏段、5 类不一致、顶层 schema 前向兼容）；`test_build_upgrade_artifacts` 把原「拒绝 Param」改为正向端到端（boot 块含运行期表、app 块不含，layout 段四项，落盘后 `MCUPACK_RT_BASE` / `\"PARAM\"` 就位）；`test_upgrade_project` 补带 PARAM 的 11 次写入、孤儿源文件删除、缺/错 layout 段两类拒绝；`test_upgrade_dialog` 补复选框切换 9↔11 写入的预览回归。

**落地进度与剩余项**：
| # | 状态 | 待办 | 风险 / 约束 |
|---|---|---|---|
| 1 | ✅ 已落地 | `applyFileOps`：backup → move → write → delete + 失败回滚 | 现有 `writeTextFiles` 保持不动；删除只接受普通文件，目录不删 |
| 2 | ✅ 已落地 | `upgrade_project_structure`：读现状 → 三纯函数 → 生成三份 ld / partitions / boot main → 事务落盘 | `CMakeLists`/presets 由调用方给，编排层不重造生成器；`link.script` 必须已是 `ld/boot.ld` |
| 3 | ✅ 已落地 | `McuPack.UpgradePartitions` 独立菜单 + 对话框（几何可调 / 清单预览 / 二次确认）+ `build_upgrade_artifacts` 真实拼装 | 不重跑生成器、不另写 CMake 模板；`CMakePresets.json` 只删 `MCU_LD_SCRIPT`、`mcu_project.json` 只改 `link.script`；签名见 `test_build_upgrade_artifacts` / `test_upgrade_dialog` |
| 4 | ✅ 已落地 | 字段回写：`mcu_project.json` 的 layout/activeImage/多 target 标记 + **PARAM 分区支持**（`partition_store.c` / `partition_flash_f1.c` / UI 复选框） | 顶层 schema 保持 `mcupack/1`（只前向兼容读 `/2`），新增可选 `layout` 段带子版本 `mcupack-layout/1`；写入端唯一来源 + 编排层一致性校验闭环；运行期表只挂 boot 目标；目标无 PARAM 时清理源工程遗留孤儿生成物 |
| 5 | ✅ 已落地（升级链 2026-12-05 真机验收通过；第 ⑥ 项 OTA 备用槽烧录坐实漏 `--gdb` 缺陷 → v2.161 修复，见 §6.6.20） | 真机验收：升级后 `cmake --preset debug` 三 target 全编译、boot 跳转 app_a、串口 `[OTA_A] tick` | 升级实验用临时工程（Temp 目录）完成，未动 `Documents/stmfze555555` 用户固件 |

**第四阶段门禁（2026-11-15 20:20 实跑）**：`build.ps1 -Test -NoSim` 退出码 0（2m37s）——编译 OK（`McuPack.dll` 4215.5 KB / 版本串 **2.70.0**，二进制里核到 `mcupack-layout/1` 子版本串）、**ctest 23/23 全绿**（新增 `project_layout_record` Passed、`layering` 分层纪律仍绿）、**真交叉编译 18 组全 OK**（20:18 后 `xc-build-*.log` 全刷新）；host_sim 由 `-NoSim` 跳过。四个改动测试实跑 `Totals`：`project_layout_record 7` / `build_upgrade_artifacts 7` / `upgrade_project 10` / `upgrade_dialog 6`。快速门禁首轮两个编译错误（`Domain::PartitionLayout` 缺命名空间限定、`QByteArrayLiteral` 是 const 不能链式 `replace`）已修。日志 `build/gate-20261115-2015.log`（快速）、`build/gate-20261115-2020.log`（完整）。

**未改**：版本号、版本头、`README` 版本指针、v2.61 ⑦ 定盘正文、现有「调整分区…」几何链任何一行代码。第四阶段动了 `mcu_project_file.cpp` 的 schema 判定（**只新增读取端前向兼容 `mcupack/2`，写入端仍写 `mcupack/1`**），`README` 只按实跑同步单测基线组数。IDE 里仍是 Trae 的 2.66.0，本阶段**未 `-Install` 部署、未真机验收**。

**M48 调试期外设冻结（v2.62）定盘——SystemInit 末尾无条件注入 DBGMCU 冻结位**（2026-11-14，用户拍板「继续推进」）：
- **问题**：固件里使能了 IWDG/WWDG 时，调试断点一停核心，看门狗照跑——几毫秒后复位，现象像「调试器坏了/挂不上」；Stop/Standby 低功耗调试同理。RM0008/RM0090 的 DBGMCU 外设专门提供「核心 halted 时冻结外设」的调试位，置位后只在调试器挂上时生效，正常运行零影响。
- **裁定：无条件注入，运行配置开关不做**。理由：冻结位语义 = 「调试器在位才有效」，无条件写入即「零配置正确」——不调也不烧 flash、不加一个运行期分支；加开关只会引入「忘了开 → 又一个看门狗复位悬案」，负收益。
- **落位**：挂在 SystemInit 末尾（越早越好，用户代码里喂狗之前）。查证修正：SystemInit 函数体 100% 在档案的 systemClockSource 里（渲染器不生成 SystemInit 主体），片段**直接内联进两家档案**，ICoreProfile **不加方法**（守住 §5.4「接口 ≤ 12 方法」纪律；无第二消费者，抽象无收益）。M65 的 VTOR 行保留在其上方。
- **位名以 CMSIS 头为准（已逐一 grep 实测，与口供有出入）**：F1 的看门狗冻结位在 **DBGMCU->CR**（结构体只有 IDCODE+CR，无 APB1FZ）：`DBGMCU_CR_DBG_IWDG_STOP`(bit8) / `DBGMCU_CR_DBG_WWDG_STOP`(bit9) / `DBGMCU_CR_DBG_STOP`(bit1) / `DBGMCU_CR_DBG_STANDBY`(bit2)，14 个 F1 器件头全量具备；F4 结构体 = IDCODE/CR/APB1FZ/APB2FZ，看门狗位在 **APB1FZ**：`DBGMCU_APB1_FZ_DBG_IWDG_STOP`(bit12) / `DBGMCU_APB1_FZ_DBG_WWDG_STOP`(bit11)，CR 位同名同位，F4 器件头全量具备。生成代码 include 器件头，宏全部可见，不引裸位。
- **host_sim**：桩头 stm32f10x.h 补 DBGMCU_TypeDef（IDCODE/CR）+ sim_dbgmcu 实例 + 四个宏（位值与 RM0008 一致）；sim_clock.c 的 vtor-anchor 场景扩为「SystemInit 后 CR 四位全置」断言（M48 回归点：编译过≠写对）。
- **测试**：test_core_profile 的 cm3f1/cm4f4 时钟用例各加两行断言（reachable 与 HSI 回退两分支 SystemInit 都含冻结行——无条件注入的「无条件」由 fallback 用例顺带覆盖）；真编译门组合自然覆盖（生成的 system_clock.c 对着真器件头编）。

#### 6.4.6 C++ 工程变体（M49，2026-11-15 定盘；用户裁定「全模板覆盖」）

**问题**：Qt 用户天然写 C++；纯 C 生成工程里放 `.cpp` 要么链接失败（`__libc_init_array` 没跑、静态构造不执行），要么一用 `std::` 就体积爆炸/链接报缺 unwind 桩。

**定盘（五条）**：
1. **语言开关 = `GenerationRequest.cpp`（bool）**，向导工具链页「语言」下拉（C / C++）+ 设置页 `gen/language` 持久化 + mcu_project.json 存 `language`（重新生成不丢）。C 标准（cStd）继续只管 `.c`；C++ 标准钉 `gnu++17`（工具链文件已带，与 M50 纪律一致），不做第二标准口。
2. **扩展名切换、地基不动**：cpp 时仅 main 换 `.cpp`（单 target `src/user/main.cpp`；多 target `src/boot/main.cpp` / `src/app/main.cpp`），startup/system_clock/syscalls/外设支持文件**保持 .c**——这些是生成物，锁 C 省心且 C++ 侧无需 extern"C" 兜底。CMakeLists 的 `project(LANGUAGES C ASM)` 按语言出 `C CXX ASM`，用户区 glob cpp 时加收 `*.cpp`（`src/user/*.c` + `src/user/*.cpp` 并存，用户混编自由）。
3. **C++ 兼容走 `#ifdef __cplusplus` 而非渲染分支**：四套 main 模板 + boot 跳转样板的跨文件符号声明区统一包 `extern "C" { }`（同一段声明 C/C++ 双语言通吃，host_sim 的 cl 直编 C 不受影响）——`SystemCoreClock` / `SystemClock_Config` / `g_mcupack_clock_failed` / `mcupack_uart_baud` 等全在 .c 侧定义，C++ 调用不包就是 undefined reference。
4. **工具链文件补齐**：`CMAKE_CXX_FLAGS_INIT` 现缺 charset（M50 对齐）——补 `-finput-charset=UTF-8 -fexec-charset=UTF-8`；`-fno-exceptions -fno-rtti -fno-use-cxa-atexit` 已在（§6.12.2），`__libc_init_array` 与 ld `.init_array` KEEP 已就位（v2.31 起），M49 真正剩余的就是扩展名与开关。
5. **门禁加 C++ 真编组**：host_sim 对 main.cpp 用 `/TP` 直编（断言行为与 C 变体一致）；真编译门新增 C++ 变体组合（`--cpp` 生成 → 真编真链 → elf 出产物）；测试三处断言跟进（test_renderer 渲染断言 / test_generator 端到端 main.cpp 文件名 / test_usecases 文件清单）。CLI `mcupack_gen` 加 `--cpp`（真机实测入口）。

**真机验收**：F103ZET6 烧 C++ 变体工程，静态构造实测执行（构造函数写 RAM 标志/printf，DAP 读回验证 `__libc_init_array` 链路真实生效）。

### 6.5 Keil armclang 分支（P2）

- **自己解析 MDK 安装**：读注册表 `HKLM\SOFTWARE\Keil\Products\MDK` + `ARMCC`/`ARMCLANG` 目录（内置 `keilparser.h` 零导出，不可复用）；只做路径发现，不做工程转换
- 生成 `.sct` 分散加载 + 命令行构建（`armclang` / `armlink` / `fromelf`）
- **GCC 的 `.ld` 与 armclang 的 `.sct` 不互通**，两套独立模板，不做自动转换
- 合法性：只调本机已授权 MDK 的命令行，不内置、不绕过

### 6.6 调试与烧录：一键默认参数（自研 RunConfiguration，D20）

> ⚠️ 2026-11-09 复审修正：BareMetal 插件**没有任何导出符号**（见 §3.4 顶部），"复用 BareMetal" 不成立。
> 本节参数推导逻辑（`DebugPreset`、三层优先级、后端矩阵、探针差异）**全部继续有效**，
> 只是落位方式从"注册 Provider / 写 BareMetal 设备"改为"自研 RunConfiguration 读同一份 preset 并拉起 server"。


**为什么必须做这一层**：IDE 原生的裸机调试是“手动配置驱动”的体验（设备 + Provider + Kit + GDB 命令四道手工）——用户要依次完成

1. 在 Options → Devices 里新建/选中裸机设备；
2. 在 Debug Server Providers 里**新建一个 Provider**，手填可执行文件路径、端口、interface cfg、target cfg、额外命令；
3. 回 Kit 里绑定该设备，再把 Run 配置改成 Debug；
4. 手填 GDB 初始化命令（否则芯片跑飞 / halt 不住）。

以上任何一个字段错一个，就是 `Error: init mode failed`。**这正是我们要消灭的手工环节。**

#### 6.6.1 参数推导：一次算全（`DebugPreset`）

由 `DeviceModel` + `ToolchainProbe` 一次推导出全部字段，写进工程元数据：

| 参数 | 来源 | 推导规则 |
|---|---|---|
| interface 配置 | 探测到的下载器 | ST-Link → `interface/stlink.cfg`；J-Link → `interface/jlink.cfg`；DAPLink → `interface/cmsis-dap.cfg`；探测不到 → 默认 stlink 并标黄 |
| transport | 下载器类型 | stlink → `hla_swd`（固件新／V3 用 `dapdirect_swd`）；jlink / cmsis-dap → `swd` |
| target 配置 | 厂商 + 内核 | 映射表（`stm32f4x` / `stm32f0x` / `stm32g4x` / `stm32h7x` / `nrf52` …）；GD32 以 STM32 兼容族为起点，允许覆盖 |
| flash bank | Pack 的 `<algorithm>`（`.FLM`） | 有专用算法 → 生成 `flash bank $_FLASHNAME …`；无 → 用 target cfg 自带 |
| SVD 路径 | Pack `<debug svd>` | 转到工程相对路径，供后续外设视图用 |
| gdb 端口 | 默认 3333 | 启动前探测占用，冲突则顺延 3334/3335 并写回；telnet 4444、tcl 6666 同理 |
| server 可执行文件 / scripts | ToolchainProbe | openocd.exe + 同级 `scripts`（缺 `scripts/target` 判为不完整包，标红） |
| GDB 初始化命令 | 内核 / 厂商 | 默认 `monitor reset halt` + `set mem inaccessible-by-default off`；可选 `monitor flash breakpoints 1` |
| 调试器 | 同套装规则 | 取 gcc 同目录 `arm-none-eabi-gdb.exe`，**不回退 PATH** |

#### 6.6.2 自动落位：工程生成时就做完

```
[向导完成]
   │
   ├─ ProjectGenerator 写 mcupack/mcu_project.json
   │      { device, probe, DebugPreset{...}, pack@version, toolchain@version }
   ├─ 生成 debug/mcu_openocd.cfg（带注释头：来源器件/下载器/生成时间，可手工改）
   └─ ide::KitBinding.apply(project)
          ├─ 指 CMake toolchain file（§6.9）
          ├─ 绑定/复用 PE Device（按 deviceName+probe 去重，避免每建一次工程多一条设备）
          └─ 预选 Run 配置 + 预填 GDB 命令（McuRunConfiguration，id = mcupack.<packid>.<device>）
```

结果：工程一打开，Run 配置下拉里“调试”直接可用，按 F5 就停在 `main`。

> 渐进实现（降低风险）：
> - **P0-3**：先只做“参数全预填 + 起 pyOCD + attach”，不碰任何 IDE 内部类，先验证“零手工”成立。
> - **P3**：再补自定义错误诊断（cfg 校验、端口冲突归因、驱动缺失指引），仍走 `Debugger` 公开 API，不碰内部命名空间。

#### 6.6.3 一键动作（工具栏 + 右键菜单）

| 动作 | 行为 |
|---|---|
| **MCU: 一键调试** | 保存 → 增量构建 → 起 server（端口冲突自动换）→ 用同套装 gdb attach → 停在 `main` |
| **MCU: 只烧录** | 起 server → `load` → `compare-sections` 校验 → `monitor reset run`（不 attach） |
| **MCU: 诊断** | 跑 §7.5 SelfCheck，失败项给“改哪一项”的可点击跳转（直接打开对应设置页并高亮字段） |
| **MCU: 换后端** | OpenOCD ↔ J-Link GDB Server 一键切换：复用已推导参数，只换可执行文件与 channel |
| **MCU: 恢复默认** | 丢弃手工改动，按器件重新推导（二次确认） |

#### 6.6.4 默认不等于锁死：三层优先级

| 优先级 | 来源 | 说明 |
|---|---|---|
| 高 | 工程内 `mcupack/mcu_project.json`（项目级覆盖） | 用户改过的值以这里为准 |
| 中 | 设置页（全局默认：下载器、端口起始值、后端偏好） | 一次设定，所有新工程生效 |
| 低 | 内置推导（按 §6.6.1 兜底） | 什么都不配也能跑 |

- 生成的 `debug/mcu_openocd.cfg` 与元数据都**带生成标记 + 内容 hash**；
- 打开工程时 hash 不一致（说明用户手工改过）→ 提示“检测到手工修改，是否重新生成？”，**默认不覆盖**；
- 端口默认 `localhost:3333` 顺延，不用随机端口：可复现、便于贴日志。

#### 6.6.5 后端矩阵（D12 已定：pyOCD 默认，J-Link 走自家 GDB Server，OpenOCD 兜底）

**已定案（2026-11-09）**：默认 pyOCD（免 cfg、直接吃 `.pack`、三探针统一）；J-Link 用户走 **JLinkGDBServerCL**（`tools\JLink_Windows_V812g_x86_64` 已就位）；OpenOCD 作为兜底与 GD32 等特例。

先给结论：**pyOCD 比 OpenOCD 更贴合本项目**，但 OpenOCD 不能删——它是兜底。

理由：本插件的“唯一事实来源”是 CMSIS-Pack，而 pyOCD 恰好**直接吃 `.pack`**（`--pack`/`--target`），器件参数、Flash 算法自己找，我们**不用再维护 interface/target cfg 映射表**；OpenOCD 则是 cfg 文件驱动，得靠我们推导并维护映射（尤其 GD32 这类 OpenOCD 0.12 只有 `gd32e23x` / `gd32vf103` 的芯片，根本没专用 target）。

| 后端 | 实现路径 | 定位 |
|---|---|---|
| **pyOCD**（`pyocd.exe`，独立包免装 Python） | `pyocd gdbserver --target <device> [--pack <path>] -p <port>`，由 `DebugServerSupervisor` 直接拉起 | ✅ **DAPLink / ST-Link 的默认**（P0-3 冒烟） |
| **OpenOCD 0.12** | 预填 Provider（P0）→ 自定义 auto-cfg Provider（P3） | ⚠️ **兜底**：老芯片、无 pack 目标、老 ST-Link 固件、需要特殊 transport |
| **JLinkGDBServerCL** | 内置 `jlink` Provider（可执行文件 `JLinkGDBServerCL.exe` 已在 V8.12g 包里） | ⭐ **本机首选（P0 首个上板路径）**：SEGGER 闭环最稳，不依赖 pack 也能按器件名识别 |
| UVSC（Keil 直连） | 内置 `uvsc` Provider，需 MDK | ⏳ 观察 |

**探针 × 后端自动选择规则**（`DebugPreset::derive` 里实现）：

| 探针 | 首选 | 次选 | 说明 |
|---|---|---|---|
| **J-Link（本机已有，优先级最高）** | **JLinkGDBServerCL** | pyOCD（pylink 调 SEGGER DLL） | 三个后端都能用，自家 server 最稳；`JLinkGDBServerCL.exe` 无 GUI，适合被 `QProcess` 拉起 |
| ST-Link（固件 ≥ V2J24） | pyOCD（stlink） | OpenOCD 0.12（`dapdirect_swd`） | 免 cfg，最省事 |
| ST-Link（固件 < V2J24） | 提示升级固件（STSW-LINK007） | OpenOCD 0.11 + `hla_swd` | 0.12 的 stlink.cfg 已不再支持老固件 |
| **DAPLink / CMSIS-DAP（本机可用）** | pyOCD（cmsis_dap） | OpenOCD（cmsis-dap） | 两者都要求 WinUSB 驱动；克隆版常需 Zadig |

**探测顺序（多探针同时插入时）**：J-Link → DAPLink → ST-Link。理由：J-Link 驱动最稳、无 WinUSB 换绑问题；ST-Link 最容易和 ST 官方工具抢设备，放最后。

#### 6.6.6 三个探针能不能一起支持：能，但驱动层各不相同

| 探针 | pyOCD | OpenOCD 0.12 | JLinkGDBServerCL | ST-Link 官方 server | Windows 驱动要求 |
|---|---|---|---|---|---|
| ST-Link V2 / V2-1 / V3 | ✅ `stlink` | ✅ `adapter driver st-link` + `dapdirect_swd` | ❌ | ✅（需 CubeProgrammer） | **需 WinUSB/libusb**；与 ST 官方驱动互斥（Zadig 换绑） |
| J-Link | ✅ `jlink`（pylink） | ✅ `adapter driver jlink` | ✅ | ❌ | SEGGER 驱动（装 J-Link 包即有），最省心；**本机首选** |
| DAPLink / CMSIS-DAP | ✅ `cmsis_dap` | ✅ `adapter driver cmsis-dap` | ❌ | ❌ | 正版多为 WinUSB；克隆版常需 Zadig |

必须写进 UI 的“特殊要求”提示：

1. **驱动互斥**：ST-Link 被 ST-Link Server / CubeProgrammer 占用时，OpenOCD/pyOCD 会报 `unable to open`；反之亦然。插件要能检测“谁占着 USB”并给一句人话。
2. **老固件**：ST-Link V2 固件 < V2J24 不支持 `dapdirect`；OpenOCD 0.12 里 `interface/stlink.cfg` 明确写了“老 V1/V2 不支持 dapdirect”，只能升级固件或用 0.11 + `hla_swd`。
3. **单设备独占**：三个后端都独占探针，切换后端前必须清掉残留进程（`openocd.exe` / `pyocd.exe` / `JLinkGDBServerCL.exe`），否则第二个必失败。
4. **端口统一 3333**：换后端时端口沿用同一个，避免用户在 IDE 里改了三处。
5. **J-Link 授权**：EDU/OB/克隆版有商用限制；插件只做命令封装，license 由用户自负。
6. **GD32 专项**：OpenOCD 0.12 无 `gd32f30x` target → 必须“借用 `stm32f1x`/`stm32f4x` + 覆盖 flash bank”；走 pyOCD 时交给 GigaDevice 官方 pack，反而干净。这一条直接决定“GD32 用户用哪个后端最省事”。

#### 6.6.7 pyOCD vs OpenOCD 对比（选后端的判断依据）

| 维度 | pyOCD（0.46.1，Windows 独立包） | OpenOCD 0.12.0（xpack） |
|---|---|---|
| 器件参数来源 | **直接吃 `.pack`**（`--pack` / `--target`），Flash 算法自动找 | cfg 文件驱动，需人工/插件维护 target 映射 |
| 配置复杂度 | 一条命令：`pyocd gdbserver --target STM32F103ZETx --pack xxx.pack` | 要 interface + target + transport + flash bank 多行 cfg |
| 探针覆盖 | ST-Link / J-Link / CMSIS-DAP（实测包内 `probe/stlink`、`jlink_probe`、`cmsis_dap_probe` 齐全） | 同上三方，另有大量小众探针 |
| 目标覆盖 | 依赖你手上的 pack（没 pack 就没目标） | 内置 356 个 target cfg，老/怪芯片更全 |
| 报错可读性 | 较好（Python 异常信息 + 明确提示） | 一般（`init mode failed` 这类要经验翻译） |
| 可调性 | 中等（频率、connect-mode 等参数够用） | 很强（transport/速度/reset 组合、多核） |
| 分发依赖 | PyInstaller 独立包：`pyocd.exe` + `_internal`，**免装 Python**，可直接随插件分发 | `openocd.exe` + `scripts` 目录，同样便携 |
| 老 ST-Link（<V2J24） | 需固件升级 | 0.12 不支持 dapdirect，需退 0.11 + `hla_swd` |
| 典型坑 | `--target` 名必须与 pack device 名完全一致；pack 版本不匹配会找不到算法 | WinUSB 驱动、`hla`/`dapdirect` 时代差异、端口占用 |

一句话：**“从 pack 出发”的插件，pyOCD 的默认路径更短；但老芯片/老固件要靠 OpenOCD 兜底。**

#### 6.6.8 调试如何落进 Qt Creator 原生调试界面（已确认可行）

**结论：是原生对接，不是外挂一个 gdb 窗口。** 用户在编辑器里点红点、按左下角"调试"、在"调试"视角看调用栈/变量/寄存器/反汇编 —— 全部由 Qt Creator 自己的 `Debugger` 插件渲染，我们只负责"把 server 拉起来、把参数填对"。

**证据（20.0.2 头文件，非推测）**：

| 事实 | 位置 |
|---|---|
| `DEBUGGER_EXPORT QtTaskTree::Group debuggerRecipe(RunControl*, const DebuggerRunParameters&, modifier)` | `debuggerruncontrol.h` L15~18 |
| `SimpleDebugRunnerFactory(runConfigs, extraRunModes)` 可把任意 RunConfig 挂到 Debug 模式 | 同文件 L22~33（`cloneProduct(Constants::DEBUGGER_RUN_FACTORY)` + `addSupportedRunMode(DEBUG_RUN_MODE)`） |
| `DebuggerRunParameters` 是导出类，含 `setStartMode` / `setRemoteChannel` / `setUseExtendedRemote` / `setSymbolFile` / `setCommandsAfterConnect` / `setCommandsForReset` / `setBreakOnMain` / `insertSourcePath` / `setupPortsGatherer` | `debuggerengine.h` L77~137 |
| `AttachToRemoteServer` 这个 StartMode 就是"连着已运行的 gdbserver" | `debuggerconstants.h` L32 |

**参数怎么填（pyOCD 为例）**：

```cpp
Debugger::DebuggerRunParameters p;
p.setStartMode(Debugger::AttachToRemoteServer);      // 连已运行的 server
p.setRemoteChannel(QStringLiteral("localhost:%1").arg(port));
p.setUseExtendedRemote(true);                        // target extended-remote
p.setSymbolFile(elfPath);                            // 断点/源码级单步靠它
p.setInferiorExecutable(elfPath);
p.setDisplayName(QStringLiteral("MCU Debug (%1)").arg(deviceName));
p.setCommandsAfterConnect(QStringLiteral("set remotetimeout 20"));
p.setCommandsForReset(QStringLiteral("monitor reset halt"));
p.insertSourcePath(projectRoot, projectRoot);         // 工程挪位置也能定位源码
```

启动编排（一个 `QtTaskTree::Group`，失败即停、不留孤儿进程）：

```
[探测探针] → [CLI 烧录 flash-only] → [起 gdbserver 并等端口就绪] → [debuggerRecipe(...)] → [收尾：杀 server]
```

**界面元素 ← 数据来源 ← 我们要保证什么**：

| IDE 界面元素 | 数据来源 | 我们要负责的 |
|---|---|---|
| 左下"调试"按钮 / 调试视角 | `RunControl` + `debuggerRecipe` | 一个 `McuRunConfigurationFactory` + `McuDebugWorker`（M29）；运行配置要有"调试"和"运行"两种模式 |
| 编辑器断点生效 | gdb MI `-break-insert` → server 落成**硬件断点**（`Z0/Z1`） | Cortex-M3 只有 **6 个硬件断点 / 4 个观察点**，超了必须给明确提示，而不是静默不生效；**不能靠写 flash 下软件断点**（会失败） |
| 调用栈 / 局部变量 / 表达式求值 | DWARF（模板固定 `-g3 -gdwarf-4`） + gdb MI | 模板的 Debug 配置不得被 `-s` 或 strip 破坏（M43 产物校验里加一条） |
| 反汇编、源码级单步 | gdb `disassemble`/`step` | 源码路径映射 `insertSourcePath`，工程移动后仍能定位 |
| 内存视图 | `qXfer:memory-map`（pyOCD 从 pack 直接给 `IROM1/IRAM1`） | 器件解析结果必须与 pack 一致（G.4 已验） |
| 寄存器视图（内核） | gdbserver 的 target description XML | pyOCD / J-Link / OpenOCD 都提供 core 寄存器；三后端取法不同，封装成 `ICoreRegistersSource` |
| 复位 / 停止 / 继续 | `monitor reset halt`（`setCommandsForReset`） | 三后端的复位语义差异表（见下） |
| **外设寄存器（SVD）** | IDE **没有内置视图** | 自研 dock 读 SVD（M45，可选） |
| **串口输出（printf）** | IDE 无内置 | 自研 dock 或调系统串口工具（M45，可选） |

**三后端在调试阶段的行为差异（必须写死成表，不靠猜）**：

| 动作 | pyOCD | J-Link GDB Server | OpenOCD |
|---|---|---|---|
| 起 server | `pyocd gdbserver -t <device> --pack <pack> -p <port>` | `JLinkGDBServerCL.exe -device <dev> -if SWD -speed 4000 -port <port>` | `openocd -f interface/<probe>.cfg -f target/stm32f1x.cfg -c "gdb_port <port>"` |
| 烧录 | `pyocd flash ...`（算法来自 pack） | `JLink.exe -CommanderScript` | `program <hex> verify reset exit`（不吃 `.FLM`，用内置驱动 + flash size） |
| 复位命令 | `monitor reset halt` | `monitor reset` | `monitor reset halt` |
| 断点上限 | 由 server 报告 | 由 server 报告 | 由 server 报告 |

#### 6.6.9 烧录下载选项对标 Keil（v2.45 已落 + M63 缺口盘点；M63-①② v2.48 落地）

以 Keil「Options for Target → Utilities → Flash Download」为基准逐项对标。我们的执行层是 **gdbserver + gdb load**（不自管 Flash 算法），这决定了哪些 Keil 选项有等价物、哪些在架构上天然不需要：

| Keil Flash Download 选项 | 本插件现状 | 落点 | 状态 |
|---|---|---|---|
| Erase Sectors（区域擦除） | `eraseMode=sector`（默认） | 向导 P5 下拉 + 设置页子页3 + `mcu_project.json` debug 段 | ✅ v2.45（三后端真机验收） |
| Erase Full Chip（全片擦除） | `eraseMode=chip` | 同上；pyOCD 独立预擦除进程 / J-Link `monitor flash erase` / OpenOCD `reset halt`+`mass_erase` | ✅ v2.45（DAP@F103ZET6、J-Link@F407VE） |
| Program（烧写） | gdb `load` | 执行链固有 | ✅ |
| Verify（校验） | `flashVerify` → `compare-sections` | CLI `--verify` + F5 双链路 | ✅ v2.45 |
| Reset and Run（下载后复位运行） | 下载后停机（CLI break main / F5 停断点） | Run 页「下载后」下拉（停 main/复位运行）+ CLI `--run` | ✅ v2.48（方言：J-Link `monitor reset 0`+`continue`、OpenOCD `monitor reset run`、pyOCD `monitor reset`+`continue`；J-Link@F407VE 真机验收） |
| 复位类型细分（HW/SYSRESETREQ/core/vectreset） | 只有连接模式（auto/under-reset/pre-reset） | Run 页「复位类型」下拉 + F5 同样注入 | ✅ v2.48（J-Link `monitor RSetType <n>`：0=软/2=复位引脚；OpenOCD `reset_config`；pyOCD 无等价 → UI 置灰；`--reset-type hw` 真机通过） |
| RAM for Algorithm（算法 RAM 起始/大小） | 无 | **架构上不需要**：三后端都是 gdbserver 自管算法加载，RAM 定位由 server 的器件数据库决定，用户填了也注入不进去（J-Link GDB Server 无该参数口，pyOCD/OpenOCD 同理） | ⚪ 裁定不做（将来若做「不经 gdbserver 的直烧后端」再随那条线补） |
| Programming Algorithm 多算法勾选（.FLM 列表） | 无，由 server 按 pack/器件自动选 | gdbserver 架构下无注入点；多算法器件（双 Flash bank、外部存储 loader）以**真机验收项**代替 UI | ⚪ 裁定不做 UI；M63-③ 验收项：选一台双 bank 器件实测烧录/调试正常 |
| 编程算法基址/大小（每个算法的 IROM 范围） | 链接脚本按分区/器件内存出 | 同上 | ⚪ 同上 |

**M63 烧录选项第二期（✅ ①② v2.48 落地）**：
1. ✅ **下载后运行**（v2.48）：`runAfterFlash` 贯通 `DebugOptions/McuProjectDebug/GenerationRequest` + Run 页下拉 + CLI `--run`；复位运行方言 `debugResetRunCommands`（J-Link `monitor reset 0`+`continue`——monitor reset 只认数字延时、OpenOCD `monitor reset run`、pyOCD `monitor reset`+`continue`），CLI 成功判据改「正常退出=已复位运行」。
2. ✅ **复位类型细分**（v2.48）：`resetType`（auto/hw/sysresetreq/core/vectreset）经 `debugResetTypeCommands` 按后端展开；F5 调试链同样注入（F5 永远停 main，不受 runAfterFlash 影响）；pyOCD 无等价 → Run 页置灰。
3. **多算法器件真机验收**（不做 UI，只验架构假设成立）——仍待办：选一台双 bank 器件实测烧录/调试正常。
4. **回归防线**：每次改执行链方言都要过 build.ps1 真编译门 + DAP@F103ZET6 / J-Link@F407VE 双真机（v2.45 惯例沿用，v2.48 已执行）。

#### 6.6.10 M45 串口 printf 终端（v2.64 定盘，2026-11-15；SVD 外设寄存器视图留 M45 后半）

**问题**：printf 走 MCU 串口（`gen/printfUart`，syscalls.c `_write`），但 IDE 没有串口视图——用户调试时要另开串口助手，"零手工"断在最后一环。

**定盘（六条）**：
1. **落位 = `Core::IOutputPane`**（输出窗格「MCU 串口」，与编译输出/应用程序输出并列）：不碰未导出符号（D20 纪律）；`outputWidget` = 只读 `QPlainTextEdit` + 工具行（COM 口下拉、波特率下拉、连接/断开、清屏、自动滚动勾选）——工具行直接内置在窗格 widget 顶部（QtC 20 的 `toolBarWidgets()` 有默认实现非纯虚，实测内置更简单）；`displayName`/`priorityInStatusBar`/`id` 走 protected setter（QtC 20 里均非虚）。
2. **串口底层 = QSerialPort（用户裁定）**，**部署前提**：QtC 20.0.2 自带 Qt 6.11.2 **不带** Qt6SerialPort.dll（bin 里 25 个 Qt6 模块无 Serial*）——编译用 6.11.3（同 minor ABI 兼容，patch 差异 Qt 政策保证），部署时把 `Qt6SerialPort.dll` 拷进 `QtC\bin`，`tools/setup/mcupack-setup.ps1`（M53）补拷贝与存在性校验——**缺 dll = 插件加载即失败**，部署工具必须把这一步做实。
3. **分层**：`infra/serial/serial_link.{h,cpp}`（`ISerialLink` 纯虚接口 open/close/bytesReceived 信号 + `QSerialPortLink` 实现，只链 Qt6::SerialPort/QtCore，无 IDE 依赖）→ `ide/serial_pane/serial_pane.{h,cpp}`（IOutputPane + widget，消费 link 信号渲染文本；窗格本体认识 IOutputPane 属 IDE 类型，归 ide 层）——UI↔IO 边界走信号，`domain` 不碰（M59 纪律：IO 归 infra）。
4. **可测性（CI 无真 COM）**：widget 构造收 `ISerialLink*`（默认 new QSerialPortLink，测试注入 FakeLink）——测试直接推字节流断言 pane 渲染、连接状态、自动滚动行为，offscreen 控件测试照 `test_settings_ui` 模式。
5. **设置 = `SerialSettings` 独立值对象**（`serial/lastPort`、`serial/lastBaud` 默认 115200；断开/关闭时记住上次选择，下次打开自动回填）——「一组设置一个值对象」纪律（§5.4 规则 1）。
6. **首版裁定不做**：发送/输入行（只收不写）、十六进制视图、时间戳、与 mcu_project.json 联动自动预选波特率（后续）；SVD 外设寄存器 dock（M45 后半，P3）。**回显缓冲上限** 1 MB（环形截断，防长时间运行把 IDE 内存吃爆——QPlainTextEdit setMaximumBlockCount 语义）。

**验收**：ctest 含 `test_serial_pane`（FakeLink 推流渲染/截断/记忆回填）；真机 = F103ZET6 printf 工程（printfUart=USART1，PA9/PA10 经 CH340 → PC COM5）→ IDE 输出窗格看到 tick 行，连接/断开/清屏/重连四动作闭环。

#### 6.6.11 M45 后半：串口诊断与健壮性（v2.65 定盘，2026-11-15）

**问题**：v2.64 首版只管"通"——错误提示只有 `errorString()` 裸串（"Access denied" 这类英文原文）、9600 波特率下高速刷屏会把 UI 线程淹死（每几个字节一次 readyRead 就 appendPlainText 一次）、二进制输出渲染成乱码、连接失败在界面上没有稳定可见的反馈。参考 gitee.com/smalleryuan/serial-port 的 `uartwork.cpp`（30ms debounce、errorOccurred 全枚举、worker 线程）——线程模型**不抄**（我们保持主线程 + 薄 IO，QSerialPort 本身异步，量级不需要 worker）。

**定盘（六条）**：
1. **错误全枚举（infra 层）**：`QSerialPortLink` 的 errorOccurred 分支按 `QSerialPort::SerialPortError` 逐码映射中文消息（设备不存在/权限拒绝/资源冲突/资源错误(拔出)/写错误/读错误/奇偶校验/超时…），不再漏 `errorString()` 原文；**读/写 IO 错自动重连一次**（同参数 open，成功则发人话提示「已自动重连」、失败走拔出流程）——拔出/打不开 = close + `stateChanged(false)` + 窗格内提示；`NoError` 例行复位照旧忽略。UI 仍不认识枚举，映射在 infra 层完成。
2. **30ms 批量上屏（ide 层）**：`SerialPaneWidget` 加 `QTimer` debounce（`setInterval(30)`、`setSingleShot(true)`）——`bytesReceived` 只攒进 `m_pending`，定时器触发才统一切行/上屏；连接中持续到数据则重启定时器。参考项目同参数（30ms 挡住 9600~115200 下的大多数单字节风暴），不改 UI 线程模型。
3. **hex/文本切换**：工具行加显示模式下拉（文本 / HEX）；HEX = 每字节两位大写空格分隔（`xx` 列宽 `68 65 6C 6C 6F`），**不走行缓冲**直接攒批渲染（二进制流没有行边界）；文本模式沿用既有行缓冲。当前模式下拉切换即改渲染，不重放历史。
4. **断开/连接失败状态行**：窗格内（文本区顶部独立灰色只读行，非弹窗）显示最近一次连接状态变化：`[已连接 COM5 @115200]`、`[已断开]`、`[连接失败：权限被拒绝（被其他程序占用？）]`——错误消息与状态行并存，错误跟在状态行语义里。
5. **设置记忆**：`SerialOptions.lastDisplayMode`（QString "text"/"hex"，默认 text）+ 设置键 `serial/lastDisplayMode`，照 lastBaud 模式回填。
6. **首版裁定不做**：worker 线程（量级不需要）、自动重连多次重试/退避（只重连一次）、hex 模式历史重放、发送/时间戳（§6.6.10 定盘 6 沿用）。

**验收**：`test_serial_pane` 扩用例（30ms 攒批断言、hex 渲染、错误中文消息上屏、displayMode 记忆回填、IO 错自动重连一次）；门禁 build.ps1 -Test 全绿；真机 = COM5 115200 tick 工程复测文本模式 + 拔 CH340 看断开状态行。

#### 6.6.12 M45 补全：串口时间戳 + 拔出探测补强（v2.66 定盘，2026-11-15；v2.65 真机验收追加两条）

**问题**：①tick 之类的周期输出看不出节奏与间隔；排查「MCU 卡了多久才恢复」类问题需要上屏时刻。②真机验收发现：**拔 CH340 后窗格毫无反应**（状态行停在「已连接」、无错误提示）——Windows 对 USB CDC 静默移除不触发 QSerialPort 的 ResourceError（无挂起读写就没有失败事件），§6.6.11 定盘 1 的错误枚举覆盖不到这种「无声拔出」。

**定盘（五条）**：
1. **工具行加「时间戳」复选框**（objectName `timestampCheck`），默认关；`SerialOptions.showTimestamp`（bool）+ 设置键 `serial/showTimestamp`，切换即落档、重建回填（与 displayMode 同款）。
2. **格式与落点**：本地时间 `HH:mm:ss.zzz`，行首前缀 + 一个空格（`14:23:05.128 [mcupack] tick`）。文本模式 = flushText 切出的**每行**打一戳（戳值 = flush 时刻，30ms 攒批内多行会同戳，接受）；HEX 模式 = 每次 flush 的**第一行**行首打一戳（二进制无行语义，批首标记即可）。时间戳只在**显示时**加，不进 m_pending，清屏/复制行为不受影响。
3. **模式交互**：时间戳开关切换后对后续 flush 生效（不重排历史，与显示模式同口径）；连接中断开重连不重置任何行为。
4. **首版裁定不做**：相对时间戳（连接起点 0s 起算）与运行期切换格式、时间戳着色（QPlainTextEdit 富文本会拖慢追加路径）。
5. **拔出探测（infra 层，QSerialPortLink）**：连接中启 1s QTimer 轮询 `QSerialPortInfo::availablePorts()`，端口名从名单消失 = 拔出 → `errorOccurred(「串口设备已消失（已拔出）」)` + close（stateChanged(false) 随之）→ 窗格状态行出 `[串口错误] …` + `[已断开]`；close/断开即停表，重连重启。轮询只在连接中跑（未连接零开销）。ResourceError 分支加防重复护栏：端口已 close 后再到的 ResourceError 不再发第二遍错误。

**验收**：`test_serial_pane` 新增 **1 个 slot**（`timestampPrefixAndMemory`，内含 3 组断言：开戳后行首命中 `HH:mm:ss.zzz ` 正则、关戳历史不带戳、showTimestamp 落档与重建回填），slot 数 9→10；README 单测基线按 Qt Test `Totals` 行记（10 slot + `initTestCase`/`cleanupTestCase` = 12）。收官汇报里的「10 例」是 slot 数，两个数字口径不同、并非漏 2 例。下方复核补强又新增 1 个 slot，现为 **11 slot、Totals 13**，README 已同步。门禁全绿；真机 = COM5 tick 复测开戳滚动 + 重开 IDE 回填 + **拔 CH340 → 状态行约 1s 出「串口设备已消失（已拔出）」+「已断开」**（轮询间隔 1000 ms，不是 ≤1s 的硬保证）。

**2026-11-15 复核补强（不新增版本、不改版本号）**：回查发现拔出链路 `errorOccurred → close → stateChanged(false)` 三条都写同一个 `QLabel`，原实现由最后的 `[已断开]` 覆盖掉错误提示，实际只留「已断开」——与定盘 5 / 上条验收不符，也正是用户报的「拔线没提示」。现改为状态行合并策略：错误文本暂存，断开时输出 `[串口错误] … · [已断开]`；连接成功、手动断开清暂存。`test_serial_pane` 补 `unplugKeepsErrorAndDisconnectInStatus`，用 FakeLink 复刻连续序列并守住「旧错误不带到下一次连接/手动断开」。`QSerialPortLink` 的 1s 轮询本体仍需真 COM 口，无自动化覆盖，由真机验收兜底。

**2026-12-05 真机验收结论（v2.66 收官）**：时间戳滚动/重开回填、状态行「已连接 COM5 @115200」、拔 CH340 报「已拔出·已断开」、插回手动点连接恢复正常——全过。**遗留（用户定盘「后续修复」）**：重插 CH340 瞬间窗格出现 `□◆][mcupack] tick` 乱码行、且偶有显示不完整——CH340 重插时波特率重新同步期间采样错位产生的物理层坏字节（0xFF/帧错位），非插件渲染 bug；候选修法（v2.67）：连接建立时丢弃首个 flush 窗口内的字节（等波特率稳定）或对不可解码 UTF-8 序列显示 `\xNN` 转义替代替换符。另：插回后需手动点连接属预期（无自动重连，§6.6.11 定盘 6）。

#### 6.6.13 评审 A2 处置：`--run` 复位运行的成败判据（v2.67 定盘，2026-11-15）

> ⚠️ **勘误（§6.6.17）**：定盘第 5 条「去 `continue` 须三后端真机验收后再收口」范围写宽了——v2.48 已真机通过 J-Link@F407 的 `--run`；未验的只是 **pyOCD 后端断连语义**。另：2026-11-15 真机发现本节判据仍有残留缺陷（pyOCD attach 不打 `Remote debugging using` → 烧录成功仍返回 3），修复按用户选择已回滚，详见 §6.6.17 第 2 条。

**问题**（《源码评审与重构规划 v1》A2 / P0）：`mcupack_debug --run`（Keil "Reset and Run" 对标）在 J-Link / pyOCD 上**必然**打印 `continue 没命中断点？` 并返回 3，只有 OpenOCD 能成功；CLI 里 `if (runAfterFlash) return 0` 是不可达死代码。

**根因**：`debugResetRunCommands()` 给 J-Link / pyOCD 的序列以 `continue` 结尾；`gdb -batch` 把 `continue` 发出后目标持续运行、gdb 不会自行退出，而 CLI 用 `waitForFinished(timeoutSec)`（默认 30 s）的**进程退出**当成败判据 → 必超时 → `kill` + `return 3`。OpenOCD 的 `monitor reset run` 不阻塞 gdb，所以它是唯一"碰巧能过"的后端。

**定盘（五条）**：
1. **判据搬进 infra 层纯函数 `evaluateFlashRun(gdbOutput, loadImage)`**：先扫失败行（`MIS-MATCH`、`Load failed`、`Error writing/erasing`、`Cannot access memory`、`Remote connection closed`、`Connection refused`、`Invalid remote reply`…），再看连接证据（`Remote debugging using …`），`loadImage=true` 时还要 `Loading section` 或 `Transfer rate`；**证据不足一律 `NoEvidence` 并给人话 reason，绝不静默当成功**。verify 通过时 gdb 是静默的，故不要求正面证据，失败面由 `MIS-MATCH` 覆盖。
2. **关键词刻意收窄**：不用宽泛的 `error` / `No such file or directory` —— 源码调试信息缺失的 warning 常带这些词，误判成烧录失败比漏报更烦人；测试里专门留一条回归钉住它。
3. **等待窗口 `flashRunGdbWaitMs(timeoutSec)`**：`qBound(3000, timeoutSec*1000, 8000)`，默认 30 s 不再白等；窗口只用于"攒够 load/verify 输出"，超时在 `--run` 下是**预期**而非失败。非 `--run` 路径（停 main / `--read-memory`）的超时语义原样不动。
4. **CLI 收口顺序**：`waitForFinished` → 未结束先 `kill` 再读 stdout（否则 kill 前到达的最后一批输出会丢，判据会误落 `NoEvidence`）→ 打印 → `!finished && !runAfterFlash` 才报超时 `return 3` → `runAfterFlash` 走 `evaluateFlashRun`，`Failed → 2`、`NoEvidence → 3`、`Succeeded → 0` 并打印「load/verify 证据齐全」。
5. **本版裁定不动**：三后端 `debugResetRunCommands()` 的命令序列（`monitor reset 0 + continue` / `monitor reset run` / `monitor reset + continue`）**原样保留**。评审建议的"去掉阻塞式 `continue`，改 `monitor go` / `detach`"依赖各 server 在客户端断开时是否真的 resume 目标，方言与固件版本强相关；没有真机三后端复验前改它，会把"报错但目标其实在跑"换成"静默成功但目标被 halt"，风险更高。留下一版**带真机 DWT/串口计数验收**再收口。

**边界分析**：①`--no-load --run`：`loadImage=false`，只要求连接证据 → 合法；②`--run --verify`：`compare-sections` 不一致会打 `MIS-MATCH` → 判 `Failed`；③gdb 起不来 / server 没 ready：前段已 `return 2`，到不了新判据；④`--dry-run`：只打印命令，不受影响；⑤**目标是否真的在跑，本版只能证明"load 成功 + 复位命令已发出"，不能证明 resume** —— 这是刻意保留的验收缺口，不写进"已验证"。

**验收**：`test_debugserver::flashRunVerdictUsesGdbOutputNotProcessExit`（J-Link 典型输出判成功、`--no-load`、MIS-MATCH 一票否决、连接断开/写失败、空输出与"连上却没落段"都是 `NoEvidence`、源码 warning 不误伤、等待窗口 30/5/1/0 s 边界）；门禁 `build.ps1 -Test` 全绿。**真机留项**：三后端各跑一次 `--run`，用串口 tick 或 DWT 计数确认目标持续运行，再决定要不要换非阻塞命令序列。

#### 6.6.14 评审 A3 处置：F5 调试设置不再说谎（v2.68 定盘，2026-11-15）

> ⚠️ **勘误（§6.6.17）**：边界分析与「真机留项」把 `breakOnMain`（QtC 侧行为）和「三后端 resume 语义」捆在一起写成「未真机验收」，不准确——v2.48 已有 J-Link@F407 `--run` 真机基线，pyOCD 侧也于 2026-11-15 用 DWT CYCCNT 复核通过。`runAfterFlash` 在 F5 未接线的原因应表述为 **QtC 先插 main 断点 + 尚未改 `breakOnMain`**，而不是「后端 resume 未验」。

**问题**（《源码评审与重构规划 v1》A3 / P1）：Run 页「下载后」、Settings「调试时冻结看门狗」、工程 `timeoutSec` 在 F5 主路径下无效——只有 CLI 的 `--timeout` / `--run` 读了值；F5 的 `afterConnect` 硬编码 `set remotetimeout 30`，`request.freezeWatchdog` 传下去只变成 pyOCD 的一句「本版未接线」note。评审要求逐项决定"接线 / 改名 / 下线"，禁止留点了没反应的控件。

**定盘（四条）**：
1. **`timeoutSec` 真接线**：F5 连接命令序列前缀从 `factory.cpp` 的硬编码抽成 infra 纯函数 `buildF5ConnectCommands(F5ConnectOptions)`；`clampRemoteTimeout()` 把 0 / 负数回落默认 30、合法值钳到 [1,600]（gdb `set remotetimeout` 单位是秒，0 会让每条 RSP 包立刻超时，超大值等于取消保护）。复位类型 / 全片擦除 / 烧录校验一并收进同一份事实，CLI 与 F5 不再各拼一套。
2. **逐字节回归基线**：`test_debugserver::f5ConnectCommandsHonourProjectSettings()` 断言默认参数下输出等于 v2.67 的硬编码串（`set remotetimeout 30` → `set mem inaccessible-by-default off` → `load` → `compare-sections` → `monitor reset halt`），并证明改 `timeoutSec` 只动第一行；另覆盖钳位边界、J-Link + hw + chip + 关校验的顺序、老工程大写 `CHIP`。真机验证过的 load / 复位时序不因重构悄悄变。
3. **`runAfterFlash` 让冲突显性化**：F5 是调试会话，必然停在 main 断点；旧实现静默忽略「复位运行（纯烧录）」，用户以为在烧录、实际进了调试。本版 F5 检测到该设置直接 `errorTask` 给可操作指引，Run 页控件补 tooltip 写明只对 CLI / 菜单烧录生效。**不接线**的理由见边界分析。
4. **`freezeWatchdog` 从 UI 下线**：Settings 复选框置灰 + tooltip 说明三后端均未接线；值仍照常读写 `SettingsStore` / `mcu_project.json`，后端方言真机验收后恢复即可，不用再改 UI。

**不支持矩阵**（评审要求的"写进不支持矩阵"）：

| 设置 | F5 调试会话 | CLI / 菜单烧录 | 原因 / 后续 |
|---|---|---|---|
| `timeoutSec` | ✅ v2.68 接线（`set remotetimeout N`） | ✅ `--timeout` | 语义统一为"单条调试命令超时" |
| `resetType` | ✅ 已接线（J-Link / OpenOCD） | ✅ `--reset-type` | pyOCD 无等价，Run 页置灰 |
| `eraseMode` / `flashVerify` | ✅ 已接线 | ✅ `--erase` / `--verify` | — |
| `runAfterFlash` | ❌ 显式冲突提示 | ✅ `--run` | F5 真接线要动 breakOnMain / resume，见边界分析 |
| `freezeWatchdog` | ❌ UI 已置灰 | ❌ 未接线 | pyOCD 只出 note；J-Link / OpenOCD 连 note 都没有 |

**边界分析**：①`runAfterFlash` 的"真接线"不是加一行 `continue` 就完事——QtC 会先插 main 断点，单纯 `continue` 仍会停在 main；要真正复位运行得同时关 `breakOnMain`，而三后端 gdbserver 断连时是否真 resume 尚未真机验收（与 §6.6.13 的 A2 留项同源）。本版若盲改，等于把"报错但目标在跑"换成"静默成功但目标被 halt"，所以选择显式冲突提示，台账如实记"部分处置"。②`freezeWatchdog` 置灰不影响设置读写与旧工程兼容，值不丢。③`clampRemoteTimeout` 只钳 F5 的 gdb 命令，CLI 的 `--timeout` 语义不变。④抽纯函数后 `afterConnect` 用 `join('\n')`，末尾不带换行，与旧串一致——下面的软启动 / DWT 段会自己补 `\n`。

**验收**：`build.ps1 -Test -NoSim`（ctest 17/17，`test_debugserver` +1 例，真交叉编译 18 组）；**真机留项** = 三后端 `--run` 配串口 tick / DWT 计数确认 resume 语义后，再决定 F5 是否真接线 `runAfterFlash`、是否恢复看门狗冻结控件。

#### 6.6.15 评审 A4/A5 处置：日志解码 + 回收链有界化（v2.69 定盘，2026-11-15）

**A4 问题**（评审 A4 / P1）：`debugServerProcessEnvironment()` 把 `PYTHONIOENCODING` 钉成 utf-8，但 `pumpOutput()` 用 `QString::fromLocal8Bit(readAllStandardOutput())` 解码，zh-CN Windows 上是 GBK → 中文工程路径 / pyOCD 中文错误行乱码，用户复制日志求助时信息丢失。

**A4 定盘（三条）**：
1. **字节层行缓冲**：新增 `splitCompleteByteLines(QByteArray&)`，按 `\n` 切出完整行、剥 `\r`，没切完的尾巴留在 buffer 等下一块。旧的 QString 层行缓冲是"先解码再切行"——`QProcess` 按块投递时一个 UTF-8 汉字完全可能跨两块，先解码就永久变成 U+FFFD。评审建议的"`fromUtf8` 一把梭"只会把"全乱码"变成"偶发乱码"，所以必须先修缓冲层。
2. **严格判据 + 回退**：`decodeServerLine()` 用 `QString::fromUtf8(bytes).toUtf8() == bytes` 做往返校验（非法序列被替换成 U+FFFD 后，再编码回去必然对不上原始字节），合法走 UTF-8；非法回退 `QString::fromLocal8Bit`（J-Link / OpenOCD 仍可能按本地代码页输出）。返回 `usedUtf8`，首次回退时往日志写一行"本会话按本地代码页解码"，不刷屏。
3. **`start()` 重置**：新会话清掉 `m_outBytes` 与回退提示标志，不继承上一条半行。离线用例覆盖跨块拼行、GBK 回退、纯 ASCII、BOM、CRLF、一次多行 + 末尾半行。

**A5 重新定性（重要）**：评审 v1 写"点停止 / 关闭工程时 GUI 冻结最长 6 秒"，但**回查当前源码**：`DebugServerSupervisor` 只在 `tools/debug_probe/main.cpp:458` 与 3 个测试里实例化；IDE 的 F5 走 `DebuggerRunParameters` + QtC 自管 server，根本没用这个类。所以"冻结 GUI"的前提不成立，属于评审时的旧架构快照。真实影响只有一处：CLI 是**一次性进程**，`sup.stop()` 之后 main 立即 return，而 `QProcess::execute(taskkill …)` 无超时 + `waitForFinished(3000/2000/1000)` 累计 6 s，会把退出拖慢。

**A5 定盘（两条，保留契约）**：
1. `killProcessTreeBounded(pid, 500)` 替掉静态 `QProcess::execute`：用 QProcess 对象 + `waitForStarted(300)` + `waitForFinished(waitMs)`，卡住就 kill taskkill 自身；`stop()` / `finishFailure()` 共用一套，失败路径不再单独留一个无超时的 execute。三段窗口收成 `800 / 500 / 300` ms，总上限约 2.1 s（原 6 s + 无界 execute）。
2. **`stop()` 仍保持同步回收，不改成"立即返回"**：CLI 退出前必须确认壳子与它拉起的子进程都没了，否则留孤儿占着探针；既有 `supervisorReportsReadyThenReaps` 也把 `!processExists(pid)` 写成了硬断言。要真正异步化，得同时改契约（新增 `waitForReaped()` 供 CLI 退出前调用）+ 析构兜底 + 测试改为等待回收完成，属于独立一版，本版不盲动。台账据此记 **A5 部分处置**。

**边界分析**：①`decodeServerLine` 的往返校验对含 NUL 的日志行也成立（`toUtf8` 保留 NUL）；BOM 是合法 UTF-8 标志，但 Qt 的 `fromUtf8` 会消费它、直接往返会误判成非法，实现显式剥离 BOM 后再判，正文仍走 UTF-8（首轮门禁真实抓到过这条边界，已补断言）。②GBK 回退结果与平台 locale 绑定，测试断言的是"与 `fromLocal8Bit` 一致 + 不留 U+FFFD"，不硬编"中文"两字，避免非中文机器误红。③`splitCompleteLines(QString&)` 保留不动（既有测试与 CLI 仍在用），新函数只服务 supervisor 的字节缓冲。④窗口缩短后以既有 3 个真进程用例回归（ready+回收 / 静默超时+回收 / stop 幂等），假 server 是 `cmd + ping`，`taskkill /T` 通常在百毫秒内完成。⑤CLI 里 gdb 自身的 stdout 仍用 `fromLocal8Bit`，属同类残留，本版不动（评审 A4 定位的是 supervisor 日志），记入台账留项。

**验收**：`build.ps1 -Test -NoSim` 全绿；真机留项 = 中文工程路径下跑 pyOCD 确认日志无乱码。

#### 6.6.16 评审 A7/A19 处置 + 真机验收手册（v2.70 定盘，2026-11-15）

> ⚠️ **2026-11-15 勘误（见 §6.6.17）**：本节的「没有板子 / 唯一真机堵点 / 需三后端验收」前提**不成立**——git 历史里 v2.48 已真机验过 J-Link@F407 的 `--run`、v2.64 已记录 12 MHz 晶振与 COM5 串口验收。本节保留作历史痕迹，§6.6.16.2 降级为**复核清单（非待办）**。A7 / A19 / CLI 解码三项代码改动本身仍然有效，不受此勘误影响。

**本版定位**：A2/A3/A5 的剩余项全部卡在「三后端 gdbserver 断连时是否真 resume」这**一个**真机事实上，没有板子就不盲改。所以本版只收三个可离线闭环项，并把唯一卡真机的那组整理成一次能验完的验收手册（§6.6.16.2）。

##### 6.6.16.1 三条离线收口

| 项 | 根因 | 处置 | 刻意未做 |
|---|---|---|---|
| A7（P1，**部分处置**） | `mcurunconfigurationfactory.cpp` 把脚本路径直接内插进 `python exec(open(r'%1', …))`；用户名含单引号（`O'Brien`）、路径含反斜杠 / 双引号 / 换行时整行断句，watcher 静默失效（表现为"运行中加断点不生效"且无提示） | infra 新增 `pythonPathLiteral()` / `buildGdbPythonScriptCommand()`：路径 UTF-8 → 纯 `[0-9a-f]` 十六进制，由 Python `bytes.fromhex(...).decode('utf-8')` 还原；F5 注入改调纯函数，补 `QFileInfo::exists()` 校验与 postMessage；`test_debugserver` +1 例（6 组恶意路径 / hex 逐字节还原 / 单行约束 / 防内插回归） | 评审建议的「脚本移资源文件 `:/mcupack/bp_watch.py` + Python 单测」与 A8 的 300 ms interrupt 改造属 M2 重构，且要真机验断点时序 —— 本版不动，台账如实记部分处置 |
| A19（P2，**已处置**） | `toU32` 把 `-1` / `"abc"` / `1.5` / `4294967296` / `null` 一律变 0；`stackSize=0` 进链接脚本 → 运行期 HardFault，且错误发生在几步之外 | `readU32Field(U32FieldSpec)`：缺键走 default（旧工程兼容），显式值必须整数、非负、落在字段区间；非法 → `valid=false` + `error` 含 `link.stackSize` / 允许区间 / 实际值；四个字段统一走同一份事实；`test_generator` +1 例 | 评审原文的 `stack 512..RAM/4`、`hse 4M..32M` 依赖器件 RAM / 时钟规格，解析端没有 pack 上下文 → 取保守物理上界（64 MiB / 100 MHz），避免误拒 25 MHz 之外的合法老工程；器件级校验留给 M4 的 schemaVersion 迁移 |
| A4 同类残留（**已处置**） | CLI `main.cpp` 4 处 `fromLocal8Bit(readAllStandardOutput())`：probe / gdb / pyocd erase 的 stdout 整块按本地代码页解，UTF-8 中文行乱码 | infra 新增 `decodeProcessOutput()`：逐行复用 `splitCompleteByteLines` + `decodeServerLine`（UTF-8 优先、非法行回退本地代码页），末尾无换行的尾巴不丢；4 处全替换（含 `--run` 路径的 gdb stdout —— 它要进 `evaluateFlashRun`）；`test_debugserver` +1 例 | 一次性读取不做跨块缓冲（进程已结束、输出完整）；若 gdb 被 kill 后最后一批输出切断多字节字符，尾部半字会回退本地代码页 —— 只影响最后一个字符，判据关键词全是 ASCII，不受影响 |

**边界分析**：

1. A7 的十六进制字面量让命令长度 ≈ 2×路径长度 + 骨架，典型工程 < 300 字符，gdb 单行命令无长度约束问题；`encoding='utf-8'` 保留（脚本含中文注释，Windows 默认 GBK 会 UnicodeDecodeError）。不手写引号转义表，是因为 raw / unicode / surrogate / 控制字符的组合太多，任何补丁都留边角。
2. A19 的「缺键 → default」与「显式 0 → 报错」是**两条不同路径**：`stackSize` 显式 0 报错（会进 ld），而 `heapSize` / `ramSizeOverride` / `hseHz` 的 0 都是合法语义（默认 / 用 pack 默认 RAM / 用 HSI），不能一刀切。
3. `decodeProcessOutput` 对纯 ASCII 输出逐字节等价旧实现（有用例守住），gdb / Commander 的绝大多数输出属于此类，所以本次替换不改变任何既有判据。

##### 6.6.16.2 真机复核清单（原称「验收手册 · 唯一堵点」，已降级；勘误见 §6.6.17）

> 本清单**不是待办**：所列三后端 resume 语义在 v2.48（J-Link `--run`）与 v2.43/2.45（DAP@F103 回归）已有历史真机基线；2026-11-15 又在 pyOCD 单后端用 DWT CYCCNT 复核通过。保留步骤与判定表只作后续回归参考，勿再当作「尚未验证」的进度依据。

**要验的事实**：gdb 断开（`-batch` 退出 / CLI kill / QtC 结束会话）之后，**目标是否仍在全速运行**。三个后端的 gdbserver 对断连的处理不同；这一条没实测，去掉阻塞式 `continue`、F5 接线 `runAfterFlash`、恢复 `freezeWatchdog` 控件就都不能做 —— 盲改会把「报错但目标在跑」换成「静默成功但目标被 halt」。

**测试固件**（一次性准备，三后端共用）：

- 主循环 `while (1) { printf("tick %lu\r\n", ++n); delay_ms(1000); }`，串口 115200 8N1；
- 开 DWT：`0xE000EDFC |= 1`（DEMCR.TRCENA）、`0xE0001000 = 1`（CYCCNT 使能），调试器读 `0xE0001004` 验证递增；
- 再留一个 LED 1 Hz 翻转做第二判据；固件不进低功耗、不带断点。

**步骤**（每个后端各跑一遍，结果填进记录表）：

| # | 操作 | 观察窗口 | 记录 |
|---|---|---|---|
| 1 | 烧录后不调试，直接上电 | 30 s | tick 连续 / LED 1 Hz / CYCCNT 递增（基线） |
| 2 | `mcupack_debug --elf … --backend <B> --run`（v2.67 起按 gdb 输出证据判 0/2/3） | CLI 退出后 30 s | tick / LED / CYCCNT 三项 |
| 3 | 同 2，但把 `debugResetRunCommands()` 的 `continue` 临时换成 `monitor go`（J-Link / pyOCD）或 `detach`（OpenOCD） | CLI 退出后 30 s | 同上 |
| 4 | QtC 里 F5（当前停在 main），手动 continue 后结束调试会话 | 会话关闭后 30 s | tick 是否连续 |
| 5 | A8：全速运行中连续增删 5 个断点；随后手动暂停 | 各 10 s | 有无「闪停」、手动暂停后 0.5 s 内是否被自动 `continue` 顶掉 |

**观测 → 代码决策判定表**：

| 观测（步骤 2/3/4） | 结论 | 代码动作 |
|---|---|---|
| tick 连续 ≥30 s、LED 闪、CYCCNT 递增 | 断连即 resume | 去掉 `continue`（A2 收口）；F5 接线 `runAfterFlash` 并关 `breakOnMain`（A3 收口）；`freezeWatchdog` 按 §6.6.14 后端支持矩阵决定恢复 |
| CLI 退出后 tick 停止，重连读到 PC 停在复位向量 / main | 目标被 halt | 保留 `continue`；F5 继续显式提示、不接线；复位运行在 F5 里保持「不支持」 |
| 只有某个后端 resume 成立 | 后端差异 | 按 D12 后端分派，只给成立的后端开 F5 复位运行，其余维持提示 |
| 步骤 2 成功、步骤 3 失败 | `monitor go` / `detach` 与 `continue` 不等价 | 维持现有命令序列，评审建议的替换方案作废并写明原因 |
| A8 出现闪停 / 手动暂停被顶掉 | 轮询 interrupt 语义仍有问题 | A8 改「只在新增断点时排队 + 下一个自然停点统一重建」，需 QtC 断点事件链配合，另起一版 |

**记录模板**（真机跑完把三行结果贴回来，据此收口）：

| 后端 | 步骤 2 tick / LED / CYCCNT | 步骤 3（换命令） | 步骤 4（F5 结束会话） | 判定 |
|---|---|---|---|---|
| pyOCD | | | | |
| J-Link | | | | |
| OpenOCD | | | | |

**验收**：本版门禁 `build.ps1 -Test -NoSim` 全绿；真机三项（中文路径的 pyOCD 日志、三后端 resume、A8 断点时序）按上表留项。

#### 6.6.17 进度基准校正：历史真机验收台账（2026-11-15）

> **2026-12-09 二次校正补记（F5 陈旧段落清理）**：本节 2026-11-15 的校正只清理了 §6.6.13/14/16 三处「三后端 resume 未验」，**遗漏了 P0-3 章节里同一事实的另外三处陈述**——§6.13.6.6 末「F5 仍待 P3」、§6.13.6.7「没达成·按 F5 还不会走」及「本片没做·F5 留 P3」、§6.13.6 口径提醒「F5 验收未达」，外加 P0-3 待办清单的两个 `[ ]` 复选框。这导致 2026-12-09 规划推进时误把 F5 当成"唯一可离线推进项"重复立项。本次已在这五处加醒目勘误注、把两个复选框勾为 `[x]`。**权威结论以本节台账 + P0-3 下方的「进度校正（2026-11-18）」为准；正文中任何"F5 待 P3 / 未接线 / 验收未达"字样均为未清理的历史快照，不代表当前状态。**

**为什么加这一节**：v2.67~v2.70 四版按《源码评审与重构规划 v1》附录 E.3 的「建议顺序」推进，并在 §6.6.13 / §6.6.14 / §6.6.16 反复写「三后端 gdbserver 断连是否真 resume 没实测、是唯一堵点、需要板子」。**回查 git 提交信息发现这个前提是错的**——同一批硬件的 `--run`、串口、12 MHz 晶振在 v2.40~v2.66 就陆续真机验收过了。附录 E 与 E.3 是 v2.67 起由助手维护的**内部台账，不是用户下达的计划**；推进顺序应以 git 历史与用户确认为准。本节把已提交的真机事实集中列清，后续不再重复造验收手册。

| 版本 / 提交 | 硬件 | 已真机验收的内容 | 证据 |
|---|---|---|---|
| v2.40 `bc63a5c` | — | P0-3 F5 真调试（Debugger 插件 + gdbserver） | 提交信息 |
| v2.43 / v2.45 `e9c2dc3` | DAP@F103ZET6、J-Link@F407VE | 烧录擦除选项 + 闪烁修复，两板通过；eraseMode 三后端贯通 | 提交信息 / §6.6.9 |
| v2.47 `87324c8` | J-Link@STM32F407VE | 全片擦除 → load → verify 全 matched → break main 命中 | 提交信息 |
| **v2.48 `46d61ea`** | **J-Link@F407VE** | **`--run` 烧完复位运行通过、`--reset-type hw` 通过；DAP@F103ZET6 回归通过** | 提交信息 |
| **v2.64 `23610aa`** | **F103ZET6** | **12 MHz 晶振须 `--hse 12000000`；USART1@115200 → CH340 → COM5，IDE「MCU 串口」窗格 tick 滚动、断开/清屏/重连正常**；Qt6SerialPort.dll 必须 6.11.2 才匹配 QtC 运行时 | 提交信息 |
| v2.65 `1730670` | COM5 | 串口错误中文映射、30 ms 攒批、文本/HEX、状态行；拔 CH340 探测 | 提交信息 / §6.6.11 |
| v2.66 `dd22676` | COM5 | 时间戳 + 1 s 轮询拔出探测补强 | 提交信息 / §6.6.12 |

**据此更正三处表述**（原文保留，不回溯改写历史定盘）：

| 位置 | 原文说法 | 更正 |
|---|---|---|
| §6.6.13 定盘 5 / 边界 | 「去 `continue` 须三后端真机串口 tick / DWT 计数验收后再收口」 | J-Link@F407 `--run` 在 v2.48 已真机通过；未验的只是 **pyOCD 后端断连语义**，不是三后端都没验 |
| §6.6.14 边界分析 / 验收 | 「真接线依赖未真机验收的 breakOnMain / resume 语义」「真机留项 = 三后端 `--run` 确认 resume」 | 同上；`breakOnMain` 是 QtC 侧行为，与后端 resume 是两件事，不应捆在一起当「未验收」 |
| §6.6.16 本版定位 / §6.6.16.2 | 「A2/A3/A5 剩余项全部卡在唯一真机事实、没有板子就不盲改」+ 整份验收手册 | 重复造轮子。§6.6.16.2 **降级为复核清单（非待办）**；12 MHz 晶振也不是本版发现（v2.64 已记录） |

**本轮（2026-11-15）新增真机事实**（用户授权直连板子后实测，证据在 `build/hw_*.log`；**代码修复按用户选择已回滚，未落地**）：

1. **pyOCD 0.46.1 的 `--target` 要用 pack 里的器件名** `STM32F103ZE`；传订购型号 `STM32F103ZET6` 直接 `Target type … not recognized`（exit 2），`pyocd list --targets --pack <Keil.STM32F1xx_DFP.2.4.0.pack>` 才会列出 `stm32f103ze`。与项目 M38「订购型号 vs 器件名」的既有结论一致，但 CLI 的 `--target` 是透传、没做转换 —— 记为**使用约束**，待决定是否接线。
2. **`--run` 判据仍有残留缺陷**：pyOCD attach 到运行中的目标时 gdb 不打 `Remote debugging using`，只打 `Resetting target with halt` / `Loading section` / `Transfer rate`。`evaluateFlashRun()` 只认前者 → 烧录成功且目标全速在跑，CLI 仍报 `NoEvidence` 返回 3。**这是真机复现的真实缺陷**；修复方案（连接证据放宽为 server 交互回显集合）已验证可离线断言，按用户选择回滚，留在待办。
   > ⚠️ **2026-12-10 勘误**：本条"留在待办"已过时——判据在 **v2.122**（连接证据加 detach 行 `Remote target` 等价串）、**v2.153**（load 落段证据优先收口，覆盖 gdb 10.3 extended-remote 不打 banner 的 `--run` 场景）、**v2.159**（连接证据补第三条 server 交互回显 `Resetting target`，覆盖 attach `--no-load` 场景）三次修复，正是本条描述的两类症状。test_debugserver 有 10+ 离线断言（pyOCD attach 回显样例 `pyocdAttachEcho`/`pyocdAttachLoad` 均判成功），A2 **已闭环，非待办**。
3. **pyOCD 断连后目标确实 resume**：DWT CYCCNT 连续递增（`0x181bf004 → 0x181c7555 → 0x181cfa31 → 0x181d6e98`；detach 实验 `0x02f2cffc → 0x02f361fc → 0x02f3dfca → 0x02f4664e`）。
4. **`detach` 可替代阻塞式 `continue`**：gdb `-batch` 3.3 s 正常退出（`[Inferior 1 (Remote target) detached]`），杀掉 server 后 CYCCNT 仍递增。这是 **pyOCD 单后端**结论；J-Link 侧 `--run` 另由 v2.48 覆盖，OpenOCD 本轮未复验。
5. **COM5 说明**：本会话用 .NET `System.IO.Ports.SerialPort` 打开 COM5 报「连到系统上的设备没有发挥作用」，COM3/COM4 正常；用户确认 **QtC 未打开**（不存在端口占用），项目 `QSerialPort` 侧串口调试正常。这是**工具/API 差异，原因未定位**，不作为硬件问题或功能缺陷记录。本轮判据一律用 DWT CYCCNT，不依赖串口。

**板子状态**：本轮曾把 F103 Flash 刷成 12M×6 测试固件，随后已用 `Documents/stmfze555555/build/debug/` 的 `boot.hex` + `stmfze555555.hex` + `app_b.hex` 刷回；三分区向量表读回与 hex 逐字节一致（`0x080003cd` / `0x0800c7fd` / `0x080427fd`）。

#### 6.6.13 M45 收尾：串口乱码治理（v2.158 定盘，2026-12-05；§6.6.12 真机验收遗留。注：讨论时沿用过「v2.67」旧称，落版按现行版本线 = v2.158，fix 类不 bump manifest）

**问题**（§6.6.12 真机验收遗留项）：重插 CH340 后手动点连接，开头几行出现 `□◆][mcupack] tick` 类乱码且偶有显示不完整——CH340 重新打开端口时波特率同步尚未完成，头几个字节采样错位（物理层坏字节，0xFF/帧错位），不是插件渲染 bug；另外 `QString::fromUtf8` 对坏字节统一替换 U+FFFD（�），一混进文本就破相。

**定盘（四条）**：
1. **连接静默期（ide 层，可测）**：`SerialPaneWidget` 加 50ms 单发 `m_muteTimer`——连接成功（stateChanged(true)）启动、断开停止；静默期内 `bytesReceived` 直接丢弃（queueChunk 入口短路）。CH340 同步在几十 ms 内完成，窗口取 50ms 够用；丢的是打开端口瞬间的抖动字节，tick 类周期流最多损失半个周期。放 ide 层而非 infra：FakeLink 的 stateChanged 是真信号，单测可直接断言「连接后立即 push 不显示、过窗后再 push 显示」。
2. **坏字节转义（ide 层，纯函数）**：新增自由函数 `renderTextLine(QByteArray)`（serial_pane.h 声明、Ide 命名空间，供单测直连）——先按 UTF-8 严格口径解码，结果不含 U+FFFD 原样返回（合法中文不受影响）；含 U+FFFD 的行整体降级为字节级转义：可打印 ASCII 与 `\t` 原样、其余字节显 `\xNN`（如 `OK\xFFbad`）。整行转义不逐段修复：坏行里的合法中文被拆显转义，接受（简版口径，不做逐段混合解码）。
3. **HEX 模式不动**：本来就是字节级渲染，坏字节 `FF` 自然显示，无需处理。
4. **首版裁定不做**：自动重连（§6.6.11 定盘 6 沿用，插回手动点连接属预期）、逐段混合解码、错误字节计数统计。

**验收**：`test_serial_pane` 新增 2 个 slot（`muteWindowDropsGarbledHead`：连接后立即 push 不上屏、过窗后正常；`renderTextLineEscapesBadBytes`：合法中文原样、`\xFF` 行转义）；门禁全绿；真机 = 重插 CH340 → 点连接 → 开头不再出现乱码行。

**2026-12-05 真机验收结论（v2.158 收官，虚拟桌面 computer-use 全程 UIA 断言）**：M3S 板载 CH340（此时枚举为 COM8）@115200 → 连接后状态行 `[已连接 COM8 @115200]`、tick 流带时间戳 `HH:mm:ss.zzz` 连续 49 行零乱码、断开 `[已断开]`、COM8/115200/时间戳勾选记忆回填——全过。验收过程中板载调试链（用户另接的 Air32 CMSIS-DAP，VID 0D28）曾进入故障态（目标反复复位→Lockup→SWD ACK 0），USB 重插恢复——**板级现象，非插件问题**；期间实证了窗格连接/断开/状态行的行为在「有数据」与「无数据」两种链路下都正确。

#### 6.6.18 `--run` 判据收尾：连接证据放宽为 server 交互回显集合（v2.159 定盘，2026-12-05；§6.6.17 新增真机事实第 2 条的残留缺口收口。fix 类不 bump manifest）

**问题**（§6.6.17 第 2 条的**剩余部分**；「load 证据蕴含连接」半边已由 v2.153 重排解决、attach detach 行已由 v2.157 补上，本节收的是最后一条路）：`evaluateFlashRun` 的连接证据至今只有两条串——banner `Remote debugging using` 与 detach 行 `Remote target`。loadImage=true（`--run` 默认带 load）时 load 落段证据已兜住，**不再误报**；但 loadImage=false 的会话（`--run --no-load`、attach 中途被 kill 没来得及打 detach 行）若 gdb 10.3 经 extended-remote 不打 banner、又被 kill 收口打不出 detach 行，两条串都凑不齐 → 烧录/复位实际成功、目标全速在跑，CLI 仍报 E063 退出 3。真机（pyOCD attach 运行中目标）看到的 gdb 输出是 server 交互回显：`Resetting target with halt` / `Loading section` / `Transfer rate`——**gdb 与 server 有来有回本身就是连接证据**，判据却只认两条特定串。

**定盘（两条）**：
1. **连接证据放宽为「server 交互回显集合」**：在既有两条串（`Remote debugging using` / `Remote target`）基础上，把 server 交互回显 `Resetting target`（pyOCD `monitor reset` 回显，含 `Resetting target with halt`）计入连接证据——`monitor reset` 的回应只有连上 server 才打得出。load 证据（`Loading section` / `Transfer rate`）在 loadImage=true 分支已前置判定（v2.153 语义不动），不重复计入；失败标记仍一票否决优先（v2.67 语义不动）。
2. **E063 人话同步**：NoEvidence 文案从「没看到 gdb 连上 server 的证据（Remote debugging using / Remote target）」改为涵盖回显集合的口径，不再让用户拿着不存在的 banner 对号。

**可离线断言**：pyOCD 真机 attach 场景的 gdb 输出序列（PC 行 + `Resetting target with halt`，无 banner 无 detach 行）喂进 `evaluateFlashRun`，loadImage=false 必须判 Succeeded；反例（纯 PC 行零交互回显）仍 NoEvidence——「连上但什么都没干成」与「连上了且复位过」从此分得开。**首版不做**：三后端 monitor 回显逐一采样建全量字典（先收 pyOCD 一条实证，J-Link/OpenOCD 回显撞上了再补）、把回显集合升级成每后端方言表。

**验收**：`test_debugserver` 现有判据用例全数保留不动 + 新增 2 组断言（pyOCD attach 回显序列 @ loadImage=false → Succeeded；零回显反例 → NoEvidence）；门禁全绿；真机 = M3S 板 pyOCD 后端 attach / `--run` 复测，CLI 退出码 0 且 tick 固件全速在跑。

**2026-12-05 真机验收结论（v2.159 收官，M3S 板 + Air32 CMSIS-DAP 新 UID `…68909a5a…`，pyOCD 后端）**：①T3 `--run`（gdb 10.3、--speed 4000）：`Loading section` ×4 + `Transfer rate` + **`Resetting target with halt` / `Resetting target` 回显与定盘预言完全一致**，`[result] 烧录完成，已复位运行（load/verify 证据齐全）`，退出码 0——烧录后 COM8@115200 5 秒 16 行 `[mcupack] tick`，目标全速在跑；②attach（gdb 13.2、--speed 500、under-reset）：PC 行 + `[Inferior 1 (Remote target) detached]`，退出码 0，事后 4 秒 13 行 tick（attach 未打断运行）；无残留 pyocd/gdb 进程。门禁 ctest 27/27 + 真编译 25 组 + host_sim 全绿（commit `d480286`）。

#### 6.6.19 CLI `--target` 订购型号归一化（v2.160 定盘，2026-12-05；§6.6.17 第 1 条使用约束的接线收口。fix 类不 bump manifest）

**问题**（§6.6.17 第 1 条记档的使用约束）：pyOCD 0.46.1 的 `--target` 只认 pack 里的器件名 `STM32F103ZE`，传订购型号 `STM32F103ZET6` 直接 `Target type … not recognized`（exit 2）；J-Link GDBServer 对未知 `-device` 更糟——早期退出且 banner 先打，ready 判据假阳性、gdb 连到超时（v2.157 新坑①）。与 M38「订购型号 vs 器件名」既有结论同源：**规则早就存在且测试齐全**（`App::DeviceResolver` 三级匹配 exact-name / exact-variant / order-code-prefix，test_generator 已覆盖），只是 debug CLI 的 `--target` 纯透传没接。

**定盘（三条）**：
1. **归一化收口在 `main()` OTA 分诊之前**（唯一咽喉，flash-image / read-memory / decode-fault / gdb 会话四模式全覆盖）；仅当 `--pack` 与 `--target` 同时给出才介入——J-Link 流程不传 pack、现行配方逐字节不变。
2. **复用 M38 的 `App::DeviceResolver`，不复制第二份规则**（B1 精神）：exact-name / exact-variant 命中保持输入原样（`--target stm32f103rc` 等现行配方零变化）；order-code-prefix 命中改写为 pack 器件名并打 `[target] 订购型号 X 按前缀匹配到器件 Y（--target 已归一化）` 人话行；**未命中不拦截**——pyOCD 通用目标名（如 `cortex_m`）不在 pack 里，硬拦会误伤，打一行警示后原样透传，错误仍由后端自己的报错收口。
3. `mcupack_debug` 链接 `mcupack_app`（依赖方向 tools→app→infra 不变，app 的 PUBLIC include 直接可用 `device_resolver.h`）。

**可离线断言**：DeviceResolver 三级匹配由 test_generator 既有用例覆盖（M38）；本版新增 test_layering 源码级锚（main.cpp 含 `DeviceResolver::resolve` 与 `[target]` 归一化行、CMake 对 mcupack_debug 链 mcupack_app）钉住接线不被拆。**首版不做**：未命中快速失败（cortex_m 类通用名须放行，等真实需求再议）、大小写 canonical 改写（exact 命中保持原样）、IDE 侧（生成器落 `mcu_project.json` 时已归一为器件名，F5 不受此约束）。

**验收**：门禁全绿；真机 = M3S 板 pyOCD 后端 `--target STM32F103ZET6`（订购型号）`--run` → `[target]` 归一化行 + EXIT=0 + tick 在跑；`--target stm32f103rc` 回归 EXIT=0。

**2026-12-05 真机验收结论（v2.160 收官，M3S 板 + Air32 CMSIS-DAP，pyOCD 后端）**：①订购型号 `--target STM32F103ZET6 --run`（gdb 10.3）：`[target] 订购型号 STM32F103ZET6 按前缀匹配到器件 STM32F103ZE（--target 已归一化）`，pyocd gdbserver 收到改写后的 `--target STM32F103ZE`（旧版此场景直接 not recognized exit 2），load ×4 + Transfer rate + 复位回显齐全、EXIT=0；②回归 `--target stm32f103rc --attach`：server 参数**原样零改写**（exact 语义），EXIT=0；③事后 COM8 4 秒 12 行 tick（目标全速在跑）、无残留 server 进程。门禁 ctest 27/27 + 真编译 33 组 + host_sim 全绿（commit `1a47567`）。

#### 6.6.20 OTA 对话框烧镜像两阶段漏 `--gdb`（v2.161 定盘，2026-12-05；M 表 #5 真机验收发现的真缺陷。fix 类不 bump manifest）

**问题**（M 表 #5 真机验收第 ⑥ 项坐实）：OTA「更新备用槽」对话框的三个调试器调用点里只有「检测槽」带 `--gdb`——`startDetect()` 在 `--read-memory` 参数后显式追加 `<< "--gdb" << m_gdbPath << "--port" << portBase`（ota_update_dialog.cpp L235-241），而「开始更新」的两个阶段都只拼 `debugBaseArguments() + --flash-image <bin> --address <addr>`：FlashImage 阶段（L421-431）烧备用槽、FlashRecord 阶段（L371-374）写运行期表，**两处都没传 `--gdb`**。`mcupack_debug --flash-image` 模式里 `toolRootForGdb("")` 对空 gdbPath 返回空 toolRoot → `resolvePyOcdProbeUid` 的 pyocd 查找序只剩 PATH 裸名兜底（MCUPACK_PYOCD → `<toolRoot>/sdk/pyocd/…` → PATH）→ QtC 进程环境（WMI 启动，PATH 无 pyocd）报 MCU-E061「pyocd.exe 沿能跑起来…无法核对配置的 uid」exit 2。真机已复现并坐实：同一台板、同参数命令，带 `--gdb` 的 `--flash-image` EXIT=0，不带则 EXIT=2 同报错；检测槽（带 `--gdb`）成功——**烧备用槽失败不是探针/板子问题，是对话框拼参数漏传**。

**定盘（三条）**：
1. **`--gdb` 收进 `debugBaseArguments()` 唯一来源**：函数末尾无条件追加 `<< "--gdb" << m_gdbPath`（`collectInputs()` 已保证 `m_gdbPath` 存在且可执行才放行，无需条件分支）——FlashImage / FlashRecord 两阶段经此函数自动带上，口径与 startDetect 一致。
2. **`startDetect()` 去重**：删掉 L240 的 `--gdb`/`m_gdbPath` 手工追加，只保留 `--port`（检测模式专属）；`--gdb` 从此只有 `debugBaseArguments()` 一处来源，不会再出现「加了一处漏两处」。
3. **`debugBaseArguments()` 移 public**：供 test_ota_dialog 直连断言（原本 private 仅类内可用）。

**可离线断言**：test_ota_dialog 新用例 `allPhasesCarryGdbPath`——复用 D7 fixture（mcu_project.json + 真渲染器 partitions.c + firmware.bin + 伪工具 + FailedToStart 路径让 `collectInputs` 跑通、`m_gdbPath` 已按 gcc-12.3 解析），`detect->click()` 归位后断言 `dialog.debugBaseArguments()` 同时含 `"--gdb"` 与 `<repo>/tools/sdk/gcc-12.3/bin/arm-none-eabi-gdb.exe`。**首版不做**：逐阶段命令快照回归（阶段参数在 UI 内拼装，直连 `debugBaseArguments()` + 各阶段追加段已覆盖差异点）。

**验收**：门禁全绿（ctest + 真编译 + host_sim）；真机 = M3S 板 OTA 菜单全链——重开对话框选 app_b.bin → 检测槽（活动 OTA_A @0x08004000 → 备用 OTA_B @0x08042000）→ 开始更新（烧备用槽 + 写表不再 exit 2）→ 复位运行 → COM8 断言 `[OTA_B] tick`。

**2026-12-05 真机验收结论（v2.161 收官，M3S 板 + Air32 CMSIS-DAP，pyOCD 后端，QtC 20.0.2 + 本版 DLL 全程 UIA 驱动）**：①OTA 菜单 → 对话框（工程目录预填 Temp 临时工程）→ 填 app_b.bin → **检测槽成功**：`活动：OTA_A @ 0x08004000 → 备用：OTA_B @ 0x08042000（无有效运行期表（首次更新，boot 回落第一个 App）；表记录将写入 0x0807f000）`；②**开始更新两阶段全部通过**（旧版在此 exit 2）——`[probe] Erased 2048 bytes / programmed 1024 bytes @ 9.90 kB/s (loader)`（备用槽烧录）+ 写表阶段落 0x0807F000，完成模态「更新完成：新镜像已在备用槽、运行期表已切换」、状态行「完成：OTA_B 已就绪」；③复位复验：`mcupack_debug --elf boot.elf --run`（gdb 10.3，load/verify 证据齐全）EXIT=0 → COM8@115200 6 秒 20 行**全为 `[OTA_B] tick`（OTA_A=0）**——boot 按新表跳转 OTA_B，全链闭环。附带记档：验收过程中 QtC 在关闭原生「浏览目录」对话框链时崩溃两次（Windows 事件日志 APPCRASH：COMDLG32.dll / Qt6Core.dll，c0000005，00:52:39/00:52:53）——v2.161 只改 `--gdb` 拼参、不触对话框生命周期，判定与本版改动无关，留观。

#### 6.6.21 OTA 对话框日志区中文乱码——`fromLocal8Bit` 最后一处残留（v2.162 定盘，2026-12-06；v2.161 真机验收截图坐实的 A4 同类残留收官。fix 类不 bump manifest）

**问题**（v2.161 真机验收截图坐实）：OTA「更新备用槽」对话框日志区中文行乱码——`[ota] 删除/擦除…写表` 一类行显示成 `删除/擦板擦若在蕾鐾> 腾鳃?鸌墓翠谘钎0x0807f000` 状。根因 = `onProcessFinished` 仍用 `QString::fromLocal8Bit(readAllStandardOutput/Error)` 整块硬解（ota_update_dialog.cpp L255-256）：`mcupack_debug` 自身中文行与 pyocd 子进程输出（`PYTHONIOENCODING=utf-8`）都是 UTF-8，按 zh-CN 的 GBK 解必乱。这是 v2.69 A4 / v2.70「A4 同类残留」治理的**最后一处**——CLI 4 处与 infra supervisor 都已换成字节层攒行 + `decodeProcessOutput`（严格 UTF-8 往返校验、非法回退本地代码页），唯独 UI 这处漏网。

**全面审核结论（本版一并排查全仓 `fromLocal8Bit`）**：①`ota_update_dialog.cpp:255-256` = 唯一真乱码现场（进程输出显示），本版修；②`debug_server_supervisor.cpp:919` = `decodeServerLine` 的合法回退路径本身，不动；③`probe_detector.cpp:335` = 探测后按 `utf8Output` 分支解码，语义正确，不动；④`toolchain_probe.cpp:99` / `aria2_downloader.cpp:437` = 编译器版本与 aria2 输出（ASCII 场景），无中文乱码风险，留观不动；⑤`generation_defaults.cpp:74` = Linux `dlinfo` 路径非进程输出，无关。**首版不做**：把 decodeProcessOutput 下沉成公共解码工具供更多层复用（只有一处调用，等第二处出现再抽）。

**定盘（两条）**：
1. **调用点换 `App/Infra::decodeProcessOutput`**：stdout 与 stderr 分别解码再拼（两路都可能是 UTF-8 或 GBK；拼接后再逐行会跨路混淆行界）。`mcupack_ui` 经 `mcupack_app → mcupack_infra` 已传递链接，include `debugserver/debug_server_supervisor.h` 即可，不动 CMake。
2. **测试双锚**：test_ota_dialog 新用例 `gbkOutputRendersWithoutGarbage`——`MCUPACK_DEBUG_TOOL` 指向真 `cmd.exe`（启动成功路径，非 FailedToStart），cmd 报「'--target' 不是内部或外部命令」为 GBK 中文（936 系统固定），断言日志含 ASCII 子串 `not recognized` 且**不含 U+FFFD**——GBK 回退正确解码；UTF-8 优先路径由 test_debugserver 既有纯函数用例覆盖，不重复造。test_layering 加源码级锚钉住：ota_update_dialog.cpp 含 `decodeProcessOutput` 且不含 `fromLocal8Bit`（口径同 v2.160 main.cpp 锚）。

**验收**：门禁全绿；真机 = OTA 菜单「槽互换再执行一次」（镜像选 app_a.bin，活动 OTA_B → 备用 OTA_A，兼验回滚路径）——日志区 `[probe]`/`[ota]` 中文行全部正常显示、更新完成、复位后 COM8 断言 `[OTA_A] tick`。

**2026-12-06 真机验收结论（v2.162 收官，M3S 板 + Air32 CMSIS-DAP，pyOCD 后端，QtC 20.0.2 + 本版 DLL 全程 UIA 驱动）**：①OTA 菜单 → 检测槽：`活动：OTA_B @ 0x08042000 → 备用：OTA_A @ 0x08004000（运行期表有效（seq=3）；表记录将写入 0x0807f800）`——v2.161 写入的表被正确读回（seq=3、写槽取最新槽^1）；②槽互换全链成功：烧 stm32f103ze.bin（=app_a）进 OTA_A + 写表，日志区子进程中文行**全部正常显示、零乱码**——`[ota] 镜像/记录已烧入并校验通过：0x0807f800`（v2.161 此处为 `删除/擦板擦若在蕾鐾…` 状乱码），状态行「完成：OTA_A 已就绪」；③复位复验：`boot.elf --run` EXIT=0 → COM8@115200 6 秒 19 行**全为 `[OTA_A] tick`（OTA_B=0）**——回滚路径闭环。离线侧：test_ota_dialog `gbkOutputRendersWithoutGarbage`（真 cmd.exe 报 GBK 中文 → 日志正确解码、无 U+FFFD）+ test_layering `v2162OtaLogDecodeGuard` 双锚 PASS，门禁 ctest 27/27 + 真编译 + host_sim 全绿。

#### 6.6.22 F5「复位运行（纯烧录）」真接线 + freezeWatchdog UI 清理（v2.163 定盘，2026-12-06；§6.6.14 留项收口——§6.6.16.2 判定表触发条件已满足）

**问题**（§6.6.14 留项）：Run 页「下载后 = 复位运行（纯烧录）」在 F5 只给 `errorTask` 显式冲突指引、不真执行（用户被迫改设置或去 CLI）；freezeWatchdog 在 M48 之后成了双重 obsolete——固件侧 `SystemInit` 末尾已无条件注入 DBGMCU 冻结位（位只在调试器在位时生效），Settings 的置灰复选框与向导 P5 的复选框都成了"点了没反应/不需要点"的遗留开关。当时不接线的理由（§6.6.14 边界分析 + §6.6.16.2 判定表）如今已消解：①QtC 侧 `breakOnMain` 是我们自己设的（`rp.setBreakOnMain(!attachOnly)`），关掉即行，与后端无关；②后端 resume 语义——pyOCD 于 v2.159 真机验证（`--run` 后 COM8 tick 全速在跑、attach 收尾 detach 不打断运行）、J-Link 有 v2.48 `--run` 真机基线；③CLI/F5 的复位运行方言序列 `debugResetRunCommands` 早已同源共享（v2.148 B1-1）。

**定盘（四条）**：
1. **F5 复位运行真接线（pyOCD / J-Link）**：`startMode=run` 不再 `errorTask`——调试会话照常建立（外设视图/断点/暂停全部可用），`rp.setBreakOnMain(!attachOnly && !runMode)`；连接后命令序列尾部**不再发「复位停住」**（`F5ConnectOptions` 增 `runAfterFlash` 字段：true = `buildF5ConnectCommands` 尾部省略 `monitor reset halt`），复位运行方言 `debugResetRunCommands(backend)` 由 `buildAfterConnectCommands` 在**软启动（跳过——复位运行与 CLI `--run` 同语义，经 boot 正常跳转）/ DWT 三条 / 看门脚本注入全部完成之后**尾追，但**只发方言的「复位」段（`monitor reset [0]`），不发 console `continue`**（真机首验教训：console 续跑让 QtC 引擎与 gdb 运行态失配——引擎以为停着、读寄存器又去打断目标，40s 无响应弹窗；续跑交 `rp.setContinueAfterAttach(true)` 由引擎以 MI `-exec-continue` 收口，运行态由引擎自己记账；停止会话走 **`rp.setCloseMode(Debugger::DetachAtClose)`**（gdb detach = resume，v2.159 结论）——kill 会把目标留在 halt（真机实测停止后 COM8 零字节），与纯烧录语义相悖）。会话开启 postMessage 明示「复位运行：烧录后目标全速运行，可随时暂停/下断点」。
2. **OpenOCD 维持显式指引（按 §6.6.16.2 判定表后端分派）**：其断连 resume 语义未真机验收（v2.48=J-Link、v2.159=pyOCD、OpenOCD 无基线），F5 遇「复位运行」仍 `errorTask`，文案更新为说明"OpenOCD 后端暂不支持，请改用「停在 main」/「仅连接」或命令行纯烧录"。
3. **freezeWatchdog UI 清理**：Settings「调试与烧录」置灰复选框删除；向导 P5「调试时冻结 IWDG（D31 建议③）」复选框删除（`req.freezeWatchdog` 固定 true = json 默认值，生成物与旧工程逐字节兼容）；`mcu_project.json` / SettingsStore 的 `freezeWatchdog` 字段照常读写保留兼容；pyOCD plan note 文案改为指向 M48 固件侧冻结（不再说"本版未接线"——固件侧已接线）。
4. **Run 页 tooltip 同步**：「复位运行」对 F5 也生效（OpenOCD 除外），不再写"仅命令行、菜单烧录生效"。

**可离线断言**：test_debugserver 新用例 `f5RunAfterFlashOmitsResetHalt`——`runAfterFlash=true` 时序列尾部无 `monitor reset halt`、末条为 `compare-sections`（方言留给调用方追加）；attach 与 run 同时置位时 attach 优先（只出两条连接前置）；默认 false 逐字节回归基线不变。test_layering 新锚 `v2163F5RunAfterFlashWired`——factory 含 `setBreakOnMain(!attachOnly && !runMode)` 与 OpenOCD 分派、recipe 含 `debugResetRunCommands` 尾追 + `runAfterFlash = runMode`、settings_tabs.cpp 与 debug_page.cpp 不含 freeze 复选框成员。

**验收**：门禁全绿；真机 = Temp 工程 Run 页选「复位运行（纯烧录）」（pyOCD 后端）→ F5 → 输出窗见「复位运行」诊断行且会话建立、无 errorTask → 会话期间 COM8 tick 全速滚动（全速运行证据）→ 调试器手动暂停能停住 → 结束会话后 COM8 tick 仍连续（pyOCD resume，v2.159 同源结论复核）。

**首版不做**：OpenOCD 后端 F5 复位运行（等真机验收）；`freezeWatchdog` 字段从 json/settings 删除（留兼容读写，老工程升级零迁移）。

**2026-12-06 真机验收结论（v2.163 收官，M3S 板 + Air32 CMSIS-DAP，pyOCD 后端，QtC 20.0.2 + 本版 DLL 全程 UIA 驱动）**：①Temp 工程 `startMode=run` → F5 **会话照常建立**（调试工具条/外设寄存器视图/寄存器窗口全出，无 errorTask 弹窗——旧版此处直接拦死）；②**复位运行真生效**：会话期间 COM8@115200 6 秒 19 行 tick 全速滚动；③**手动暂停能停住**：调试工具条「中断」→ COM8 4 秒零字节，「继续」→ 4 秒 13 行 tick 恢复；④**停止会话目标保持运行**：「停止调试」→ COM8 6 秒 19 行 tick 仍连续（DetachAtClose 收口）。**开发过程三轮真机排障**（全部当场修复入版）：Ⅰ.首验 COM8 零字节=QtC 引擎 attach 初始装配打断目标后停在暂停态 → 补 `setContinueAfterAttach(true)`；Ⅱ.二验 40s「GDB Not Responding」弹窗=console `continue` 让引擎与 gdb 运行态失配（引擎以为停着、读寄存器又去打断目标）→ F5 只发方言复位段、续跑归引擎 MI 收口；Ⅲ.三验停止后 COM8 零字节=kill 把目标留在 halt → `setCloseMode(DetachAtClose)`（gdb detach=resume，v2.159 结论）。**附带记档（板级现象，非本版缺陷）**：运行期表在验收期间从 seq=4/OTA_A 变为 seq=8/OTA_B——读表核实 seq=7 记录 attempts=3（Temp 工程 app 模板不调 confirm，每次复位 attempts+1，3 次触发 OTA v2 自动回退到 OTA_B）；插件全程不写参数区，tick 内容 [OTA_B] 即回退后当前活动槽，复位运行语义不受影响。离线侧：test_debugserver `f5RunAfterFlashOmitsResetHalt` + test_layering `v2163F5RunAfterFlashWired` PASS，门禁 ctest 27/27 + 真编译 + host_sim 全绿。

#### 6.6.23 OpenOCD F5 复位运行放开（v2.164 定盘，2026-12-06；§6.6.22「首版不做」留项收口——判定表后端差异分支消除）

**问题**：v2.163 按判定表把 OpenOCD 挡在 F5 复位运行之外（`mcurunconfigurationfactory.cpp` 显式 `errorTask`「OpenOCD 后端暂不支持」）——唯一依据是「OpenOCD 断连 resume 语义无真机基线」。本版开工前 `tools/sdk/openocd`（xPack 0.12.0+dev）已在位，先补真机事实再动代码：CLI 探针 `mcupack_debug --backend openocd --probe-kind cmsis-dap --uid <Air32> --speed 4000 --run`（M3S 板 / Temp 工程 stm32f103ze.elf）**EXIT=0**，load/verify 证据齐全、gdb `[Inferior 1 (Remote target) detached]` 收口；CLI 退出后 COM8@115200 **8 秒 27 行 `[OTA_B]` tick 全速滚动**——OpenOCD gdbserver 断连即 resume 成立，判定表命中「tick 连续 → 断连即 resume」分支，F5 放开的阻塞条件消解。

**定盘（三条）**：
1. **factory 放开**：删「runMode && backend==OpenOcd → errorTask」整段（`debugResetRunCommands(OpenOcd)` 无 continue 段可剥，直接尾追 `monitor reset run` 会让目标先跑、引擎再 `-exec-continue` 失配——v2.163 教训Ⅱ同型，**F5 不得复用 CLI 方言的 run 段**）。三后端 F5 复位运行语义统一：会话照常建立、`setBreakOnMain(!attachOnly && !runMode)`、`setContinueAfterAttach(true)`、`setCloseMode(DetachAtClose)` 全部按 v2.163 同一份事实生效。
2. **F5 OpenOCD 复位段 = 复位停住**：`buildAfterConnectCommands` 的 runMode 分支对 OpenOCD 尾追 `Infra::debugMonitorResetCommand(OpenOcd)`（= `monitor reset halt`，与 pyOCD 同型——复位后核心停住，续跑统一交引擎 `-exec-continue` 收口）；pyOCD/J-Link 维持 v2.163 逐字节基线不动（strip-continue 路径）。CLI `--run` 的 OpenOCD 方言 `monitor reset run` **一字不动**（真机已验）。
3. **Run 页 tooltip 不再写「OpenOCD 除外」**：「复位运行」对 F5 三后端全生效（v2.163 定盘第 4 条同步收口）。

**可离线断言**：test_debugserver 新用例 `openocdRunAfterFlashDialects`——`debugResetRunCommands(OpenOcd)` 逐字 = `monitor reset run`（CLI 方言防漂移基线）+ `debugMonitorResetCommand(OpenOcd)` = `monitor reset halt`（F5 复位停住）；test_layering 新锚 `v2164OpenOcdRunAfterFlashOpen`——factory 不含「OpenOCD 后端暂不支持」分派文案、recipe runMode 分支含 OpenOcd → `debugMonitorResetCommand` 分支。

**验收**：门禁全绿；真机 = Temp 工程 `startMode=run` + `backend=openocd` → F5 → 会话建立无 errorTask → COM8 tick 全速 → 手动暂停停住 / 继续恢复 → 停止会话后 COM8 tick 仍连续（OpenOCD detach=resume，与 CLI 探针同源复核）。

**2026-12-06 真机验收结论（v2.164 收官，M3S 板 + Air32 CMSIS-DAP，OpenOCD 0.12.0 xPack，QtC 20.0.2 + 本版 DLL）**：①Temp 工程 `startMode=run + backend=openocd` → F5 **会话照常建立**（调试工具条/外设寄存器视图全出，无 errorTask——v2.163 此处被拦死）；②**复位运行真生效**：会话期间 COM8 全速 tick（8 秒 25 行）；③**手动暂停停住**：「中断」→ 5 秒零字节，「继续」→ tick 恢复；④**停止会话目标保持运行**：「停止调试」→ COM8 8 秒 26 行 tick 连续、server 正常回收——本版核心断言 PASS。**开发过程两轮真机/离线排障**（全部当场修复入版）：Ⅰ.首验停止会话后 COM8 零字节=OpenOCD 对 halt 态目标 detach **保持 halt**（QtC 停止会话 = 引擎 interrupt+detach；pyOCD/J-Link 的 gdbserver 断连即 resume，三者语义不一致）→ `gdb_detach_resume` 命令在本构建已移除（实测 invalid command name），改钉 **gdb-detach 事件钩子** `foreach t [target names] { $t configure -event gdb-detach { resume } }`；因果用 gdb MI 级对照实验钉死——复刻 QtC 序列（mi-async + `-exec-continue` → `-exec-interrupt` 见 *stopped → `-target-detach`）：无钩子 = COM8 零字节（= QtC 现象同源），带钩子 = 恢复 19 行 tick；Ⅱ.钩子首版用 `target list` 报 invalid command name（该子命令不存在）→ 改 `target names`。**No-Giant 回收**：钩子使 `buildDebugServerPlan` 超过 120 行护栏 → 三后端 plan 拼装拆出 `appendPyOcdServerArguments` / `appendOpenOcdServerArguments` 两个 helper（零行为变化，回归基线逐字不动）。离线侧：test_debugserver `openocdRunAfterFlashDialects`（CLI 方言防漂移 + F5 复位停住口径）+ `openOcdPlanMapsInterfaceTargetAndGdbPort` 扩钩子断言 + test_layering `v2164OpenOcdRunAfterFlashOpen` PASS，门禁 ctest 27/27 + 真编译全组 + host_sim 全绿。**附记（验收环境）**：QtC 两次重启后 F5 一度完全无反应——排查确认是桌面自动化焦点被覆盖窗口劫持（SendKeys 打到浏览器浮窗），前台校验（GetForegroundWindow 断言）后重发 F5 即恢复，非插件缺陷，不作记录项。

**首版不做**：OpenOCD 的 `resetType` 已有方言命令（`monitor reset …`），接线层 v2.161 起统一，无新增；多算法双 bank 器件（M63-③）仍无硬件，维持留项。



#### 6.6.24 M51 第三方头警告隔离：`include/vendor` 进 SYSTEM include（v2.165 定盘，2026-12-06）

**问题**：M51（🟡 建议）遗留——用户勾 `-Wall -Wextra`（警告等级默认档）后，厂商头产生的警告与用户代码警告混在同一份编译输出里。HAL/LL 工程把 Cube 驱动 Inc 全量头（几十个文件、彼此互相 include）拷进 `include/vendor/`，`-isystem` 缺席意味着任何厂商头内部的推演警告都会刷屏，把用户自己代码里的真警告淹没。**勘察顺带修正两行陈旧台账**：①M40b「临时文件回收另一半没做」（§6.13.6.6 残留）——经查 OTA 对话框已用 `QTemporaryDir`、debug_probe 两处为作用域 `QTemporaryFile`、file_writer staging 为 RAII 且 rollback 失败保留是**有意为之**（防误删唯一备份），该项早已闭环；②M61「任务内部不可取消未验」——`thread_stop.cpp` 的 R-P2 契约已把 toolchain_probe / probe_detector / pack_archive 的 QProcess 阻塞等待改为 200ms 分片轮询 + `isInterruptionRequested`（v2.128），仅剩「10 万器件实机计时」无夹具维持留项。两行均在 M 表同步订正。

**定盘（四条）**：
1. **范围 = `include/vendor`（Cube LL/HAL）**：这是唯一由生成器集中落厂商头的目录（`collectCubeIncludeAssets` 一处加进 include 路径）。REG/SPL 的 pack 设备头/SPL 头落 `include/` 根（与用户头同目录，历史上就是 PRIVATE），本版**不动**——真编译门多年全绿说明其无警告噪音，拆分收益低、混合布局改动面大。范围如实写明，不假装覆盖全部厂商头。
2. **渲染层拆块**：单 target 与多 target（`${t}` foreach）两个 CMakeLists 模板都新增 `target_include_directories(... SYSTEM PRIVATE ...)` 块承接 `include/vendor`；用户目录（`include/` + `src/` + M64-② 用户头目录）维持 PRIVATE 块原样。SYSTEM 块紧跟 PRIVATE 块之后，目录引用与转义逻辑共用同一 helper（防两处漂移）。
3. **往返不丢**：分区调整（`adjust_partitions`，多 target `${t}` 块）与存量升级（`build_upgrade_artifacts`，单 target `${PROJECT_NAME}` 块）解析回读时，SYSTEM 块的目录进 `vendorIncludeDirs` 分类重渲染；**存量工程兜底**——旧生成物没有 SYSTEM 块、`include/vendor` 混在 PRIVATE 块里，解析时按固定名搬进 SYSTEM 分类（固定目录名，不猜任意路径归属）；单行写法守卫对 SYSTEM 块同样生效（fail-safe 放弃，不带病升级）。
4. **manifest bump**：feature 类 → 2.165.0。

**可离线断言**：test_generator 新用例——LL/HAL 工程 CMakeLists 含 `target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE` 且 `include/vendor` 行在其中、PRIVATE 块**不含** `include/vendor`；多 target 变体对 `${t}` 同断言；REG/SPL 工程回归（无 SYSTEM 块或块为空，不误伤）。test_usecases——分区调整往返：旧 PRIVATE-only 生成物经 adjust 后 `include/vendor` 迁入 SYSTEM 块且目录清单不丢；build_upgrade_artifacts 同口径。test_layering 新锚 `v2165VendorIncludeSystem`。

**验收**：门禁全绿（ctest + 真编译全组 + host_sim——真编译门天然验证 SYSTEM 语义不破坏编译）；真机 = LL 或 HAL 模板工程 F5/编译，确认编译输出中厂商头警告被静音、用户代码警告仍可见（有警告样本时对比），无警告则仅验收编译链不回归。

**2026-12-06 真机验收结论（v2.165 收官，M3S 板 + Air32 CMSIS-DAP + OpenOCD，QtC 20.0.2 + 本版 DLL 2.165.0）**：①**HAL 警告样本工程**（CLI 生成 + 人为植入用户侧未用变量）编译：生成物 CMakeLists 确认 `target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE` 块落位且唯一承接 `include/vendor`；`cmake --build` 全程编译输出**仅一条用户警告**（`src/user/main.c:80:9: warning: unused variable 'unused_demo_warning' [-Wunused-variable]`）、**厂商头零警告**，elf 98 544 B 正常产出——SYSTEM 语义生效且编译链无回归；②**QtC 在环回归**：新 DLL 装载后 QtC 正常启动、OTA 工程加载无异常；F5 全链（OpenOCD）会话建立 → COM8 全速 tick（8 秒 25 行）→ 停止调试 → COM8 8 秒 26 行 tick 连续——v2.164 的 gdb-detach 恢复钩子不回退，调试链完好。门禁 exit 0（ctest 27/27 + 冒烟 + 真编译全组 + host_sim 全绿）。

#### 6.6.25 M41-① UI 状态色主题一致性：语义色按 IDE 亮/暗主题自适应（v2.166 定盘，2026-12-06）

**问题**：M41（🟡 建议）实勘缺口——`src/ui` 8 个文件 ~30 处硬编码 hex 状态色（`#c0392b` 错误 / `#b8860b` 警告 / `#1e8449` 成功 / `#7f8c8d` 灰注 / 设置诊断的 GitHub 亮色三件 #1a7f37/#9a6700/#cf222e），全部按亮色背景调校；QtC 切暗色主题后这些深色文字压在深底上可读性差（`#b8860b` 深金对深灰底几乎糊掉）。UI 库（mcupack_ui）只链 Qt6::Widgets 不链 QtC，拿不到 `Utils::CreatorTheme`，历史上因此直接写死。

**定盘（四条）**：
1. **纯 Qt 语义色层**：`src/ui/theme_palette.{h,cpp}` 新增 `Ui::uiTheme()`（文件名不得带 `ui_` 前缀——AUTOUIC 把 `#include "ui_*.h"` 当生成文件找 `.ui`，定盘当天即撞）——以 `QApplication::palette()` 窗口色亮度判亮/暗主题（lightness < 128 判暗），返回 `{error, warning, success, note}` 四色：亮色主题 = 现色不变（回归零风险），暗色主题 = 亮变体（GitHub Dark 系：#ff7b72/#e3b341/#3fb950/#8b949e）。**零跨层改动**（ui 库内自洽，不引 QtC 头）；页面在每次 setStyleSheet 时取值，向导页随打开重建、设置页随刷新重渲染，无需主题切换监听。
2. **替换面 = 全部语义状态色**：向导五页（debug/project/template/toolchain/partition）样式表、summary_page 红字 span、settings_tabs 工具根警告 span、mcupack_settings_widget 诊断报告 `levelColor`（亮色档从 GitHub 亮色三件统一到全插件同一语义色，轻微变化如实记录）。`settings_tabs` 的 `[警告]` span 从可翻译源串里拆出（翻译串只留纯文本，颜色由调用点包 span）——`mcupack_en.ts` 同步改两条。
3. **partition_bar 如实留项**：分区条是自绘内容语义配色（BOOT 蓝/App 绿/Param 金 + 自带深色底牌），双主题下都可读，不属于「状态色淹没」问题，本版不动。
4. **manifest bump**：feature 类 → 2.166.0。

**可离线断言**：test_layering 新锚 `v2166UiThemeSemanticColors`——src/ui 禁 `color:#` hex 字面量（theme_palette.cpp 白名单）+ 八文件消费 `uiTheme()` 断言；settings_tabs 源串不含内嵌 span。test_settings_ui +`uiThemeAdaptsToPalette` 用例：亮/暗两套值齐全、亮色档与历史常量逐字节一致（防漂移基线）。

**验收**：门禁全绿；真机 = QtC（用户当前主题）打开向导分区页/调试页，状态标签颜色渲染正常且与主题底色可读；暗色档行为由 offscreen 单测钉住（测试环境调暗 palette 断言取到暗色变体）。

**2026-12-06 真机验收结论（v2.166 收官，QtC 20.0.2 + 本版 DLL 2.166.0，亮色主题）**：①新 DLL 装载后 QtC 正常启动、OTA 工程加载无异常、亮色主题下全部状态色与历史值逐字节一致（回归零风险——test_project_page 旧 hex 断言在真控件上自然命中自证）；②**暗色可读性**由 offscreen 真渲染截图钉死（`.workbuddy/v2166-dark-render.png`）：深底 #1e1f22 上绿 #3fb950/黄 #e3b341/红 #ff7b72/灰 #8b949e 四色对比清晰（同一 QLabel+statusStyle 控件管线，palette 真调暗；offscreen 无中文字体回退汉字呈方框，不影响取色验收点）；③QtC 向导自动化验证半途收手——新建文件对话框为模态且分类树无「项目」根可见、坐标点击在对话框上不可靠（UIA invoke 可用），代价收益比差，改以 offscreen 真渲染附证；门禁 exit 0（ctest 27/27 + 冒烟 + 真编译全组 + host_sim 全绿）。**教训入库**：强杀 QtC 不会回收其 openocd/gdb 子进程——残留 openocd 占 3333 端口让 test_debugserver 四例连红；杀 QtC 后须连 openocd/arm-none-eabi-gdb-py3 一并清（本次门禁排障实录）。

#### 6.6.26 v2.167 双小项：M7-② 旧工程 projectName 目录名派生 + M34 发布 zip（定盘，2026-12-06）

**问题**：①M7 最后一道拒收——`mcu_project_file.cpp` 对 v2.22 之前旧工程缺 `projectName` 直接报错"用当前生成器重生成一次"（Run 配置要靠它拼产物路径，不能裸容忍），但其实可从**工程目录名**无歧义派生，用户不必重生成；②M34 发布链——仓库只有 `tools/setup/mcupack-setup.ps1/.cmd`（M53 的安装/回滚工具）与 `LICENSE`，没有一键出**版本化发布包**的脚本，发版靠手工拼目录。

**定盘（五条）**：
1. **派生规则（保守）**：新纯函数 `App::deriveProjectName(dirName)`——取目录名，`[^A-Za-z0-9_] → _`，数字开头前缀 `_`，结果为空或全 `_`（如全中文目录）→ 返回空字符串沿用原报错；合法则用作 projectName。**不写回 json**（读取端兼容，原文件保持 v2.22 原貌）。
2. **接线点**：`McuProject::parse` 加默认参数 `fallbackName`（零改动既有两个调用点）；`read(path)` 传 `QFileInfo(path).absoluteDir().dirName()`。`upgrade_project_structure.cpp` 的 parse 不传（升级链自产 json，projectName 必在）。
3. **M34 发布 zip**：`build.ps1 -Package` → `dist\McuPack-<版本>.zip`（版本读 `src/McuPack.json` 的 Version），内容三件套：`McuPack.dll`（build 产物）、`tools/setup/mcupack-setup.ps1`、`tools/setup/mcupack-setup.cmd` + 根目录 `LICENSE`；Compress-Archive 打包，缺件即红灯。**不做签名**（无证书，留项）。
4. **测试**：test_project_layout_record +3 例——deriveProjectName 合法/净化/全中文目录回归 + read() 端到端（旧工程 json 缺 projectName + 目录名合法 → 解析成功且名字=目录名）。
5. **向导之谜如实留项**：QtC 20.0.2「新建项目」对话框分类树未见任何「项目」根（连 QtC 自带工程向导都缺席），本版勘察确认为探针不可靠（坐标纵向映射漂移 + 豆包浮窗焦点劫持 + 模态对话框挡菜单）而非定性；直达入口 `menu_actions.cpp` 的 runWizard 直调路径代码健全，用户可从 工具(T)→MCU Pack→新建 MCU Pack 工程… 绕过对话框树。留下版线索：UIA 遍历向导对话框树元素（而非截图坐标）定性。

**可离线断言**：ctest 3 例新增；`build.ps1 -Package` 后 zip 存在且含三件套（脚本自校验打印清单）；门禁照跑全绿。

**验收**：真机 = QtC 打开 工具→MCU Pack→环境诊断 渲染（顺带复核 v2.166 语义色）+ `-Package` 产物清单核对。

**真机结论**（2026-12-06 实测，全链 PASS）：装 DLL（kill QtC 14020 前身 + 重装 6 055 936 B）→ WMI 重启 QtC 20.0.2 → ①插件加载正常：工具(T)→MCU Pack 子菜单 12 项全量在位且全 enabled（新建工程…/环境诊断/设置…/调试器设置…/解析 Pack/工具链下载中心/检查 Pack 更新/OTA 备用槽/调整分区/升级 Boot+双 App/再生成工程/导出诊断包）；②环境诊断真跑：12 项检查 **0 错误 2 警告**（CMake 不在 PATH、aria2 未找到，均为本机已知状态非回归），结论「可以生成工程」，对话框截图渲染无错乱，UIA 读全文逐字核对通过（v2.166 语义色无回归迹象）；③`-Package` 产物核对：`dist/McuPack-2.167.0.zip`（1 680 317 B）四件齐全——McuPack.dll 6 055 936 B（与装机 dll 字节数一致）+ mcupack-setup.ps1 23 280 B + mcupack-setup.cmd 202 B + LICENSE 35 147 B，ZipFile 自校验通过。M7-② 无 UI 面，由 test_project_layout_record 10 slot 离线覆盖（9f001af 门禁 exit 0）。工程化经验：本机命令宿主退出会连带终止其 Start-Process 启动的子进程（沙箱/非沙箱皆然），QtC 常驻必须走 `Invoke-CimMethod Win32_Process Create` 脱离 job；UIA 树中 QtC 顶层菜单不在主窗口 Children 而在 Descendants 深层。

#### 6.6.27 v2.168 单项：M39 器件级多来源冲突——可见性 + 手选（定盘，2026-12-06）

**问题**：M39 台账判「两个 pack 都含 `STM32F103ZE` 时静默取后者，内存映射可能悄悄变」。勘察修正：**生成链不成立**——`project_generator` 是单 pack 选定路径（向导选定 packPath → 只在该 pack 索引里 resolve），不存在跨 pack 静默覆盖；真正的缺口在**向导聚合层**：`buildChipCatalog`（v2.53）对同名器件跨 pack 静默去重，口径是「compileHeader 优先 → 版本号取高」（防纯 Flash 算法包顶掉带头文件的描述），但用户**看不到**备选来源的存在、更无法手选——多来源的内存映射差异（两个 pack 对同 die 的 Flash/RAM/算法描述可能不同）被静默吞掉。

**定盘（五条）**：
1. **备选来源完整保留**：`ChipEntry` 加 `QVector<ChipEntry> alternatives`——去重落败者不丢 `DeviceDescriptor`，手选零重解析（不引异步任务）。去重口径**保持 v2.53 不变**（header 优先+版本号已验证；M39 原设「厂商官方包>Keil 包>手工」三级优先**不可靠落地**——「厂商官方」无法从 pack 数据可靠判定，如实留项不硬编）。
2. **来源标签纯函数**：`chipSourceLabels(const ChipEntry &)`（chip_catalog.{h,cpp}，app 层可测）——胜者在前 + alternatives 依序，拼「packName 版本」显示串。
3. **向导页可见性**（pack_device_page）：器件列表项名后缀「（N 来源）」+ tooltip 列全部来源；事实卡「来源」行从单行文本改为 `QComboBox` 手选（单来源时维持普通文本，零 UI 回归），切换 = m_entry 指向 alternatives 中的完整条目 → 事实卡全字段与 `packPath()` 跟随刷新（生成链自然用上手选 pack）。
4. **测试**：test_usecases 扩展 `chipCatalogGroupsFiltersAndDedupes`——2.3.0 落败记录进 2.4.0 胜者 alternatives（2.5.0 无头落败也记录），alternatives 条目的 packVersion/packPath/device 描述逐项断言；chipSourceLabels 单来源/多来源两态。
5. **向导之谜留项线索兑现**：真机验收 M39 在向导 P2 页操作时，用 v2.167 打通的 WMI 常驻 + UIA Descendants 遍历，对「新建项目」对话框树定性（分类树是否真无「项目」根——上版确认为探针不可靠而非功能缺失）。

**可离线断言**：test_usecases 扩展断言；layering 源码守卫照跑；pack_device_page 无离线 UI 测试（QWizardPage 依赖扫描任务链，与 v2.39 以来口径一致），UI 侧靠真机验收 + layering 守卫兜底。

**验收**：真机 = 向导 P2 页对多来源器件看到「（N 来源）」标记 + 事实卡来源下拉可切（切换后事实卡字段与后续生成用上手选 pack）+ UIA 遍历「新建项目」对话框树定性向导之谜。

**真机结论**（2026-12-06 实测，全链 PASS）：新 DLL（6 064 128 B）装机 → WMI 重启 QtC → ①P2 页搜 `STM32F103ZE`：列表「**STM32F103ZE（2 来源）**」标记出现（本机 tools 下 F1 DFP 2.3.0+2.4.0 真实多来源对聚合命中），事实卡默认胜者 2.4.0、底部「来源」下拉可见且选项「2.4.0（默认在前）/2.3.0」与 chipSourceLabels 一致；②**手选切换 PASS（用户实点留证）**：下拉切 2.3.0 → 事实卡「来源：」行 2.4.0 → 2.3.0 跟随，其余字段（内核 cm3-f1 档案/Flash 512K/RAM 64K/宏/头/SVD/算法）同 die 描述一致——`packPath()` 同步切换，生成链自然用上手选 pack；③**向导之谜完全定性（v2.167 留项兑现）**：文件→New Project 对话框左树「项目」根下「**MCU**」分类在列，点开右侧模板列表「**MCU Pack 工程**」完整呈现（描述 + 支持平台 WebAssembly Runtime/桌面）——v2.167「分类树未见项目根/向导缺席」确认为**纯探针误判**（坐标映射漂移 + Qt UIA 对树/下拉的 Select 不提交真实选择的机制限制），注册链路（category=MCU → IWizardFactory 枚举）实际完好；UIA 定性边界如实入库：Qt UIA 的 Select/Invoke 对 QComboBox popup 不触发 currentIndexChanged，手选类交互必须真人实点（本版即用此法）。验收后 pack roots 设置已复原（tests/data/packs），临时验收 pack 根已清理。

#### 6.6.28 v2.169 单项：M67 家族第十五站——HC32F460 REG 档案（定盘，2026-12-06）

**问题**（勘察盘点）：v2.168 收官后按「静态可推进项清零」口径逐项复核候选，**台账订正四处陈旧口径**——①M45「SVD 外设寄存器 dock 留 P3」早已落地（`ide/peripherals_panel/viewer/registry/window_log` 四文件在库，v2.110 拆分、v2.97/v2.123/v2.130 多会话与并发收口，D32/D33/D34 均围绕它迭代），M 表 M45 行「SVD 放 P3」过期；②M33「生成失败回滚」早已落地（`infra/fs/file_writer` 的 QTemporaryDir staging + rollback 链在库）；③M62「Run 配置实机验证待做」被多版本 F5 真机实证覆盖（RunConfiguration 挂 CMake 工程是 F5 全链成立的前提）；④M66/M67「需下载 GB 级资产」陈旧——§6.4.4 家族矩阵 **v2.85 已收官**（十四站全落）。**真实剩余缺口**：本地在位 pack 中三家无档案——HDSC.HC32F460.1.0.7、Synwit.SWM32_DFP.2.0.0、GigaDevice.GD32F1x0_DFP.3.7.0（APM32E1/F1 已证伪关闭；F3/L4/G4/L1 pack 不在位需下载，留）。选定 **HC32F460**：国产 CM4F 主力型号，pack 资产全（设备头 ~3 万行 + system_hc32f460.h + SVD + FLM 256K/512K/otp×3），HDSC 自有寄存器 API（`M4_XXX` 实例宏 + `stc_*_field_t` 位段族）与 GD32E23/GD32F4 两站「非 ST 宏式档案」先例同构，纯离线可全链。

**定盘（六条）**：
1. **档案 `cm4-hc32f460`（REG 单模板）**：domain 四件 `cm4_hc32f460_profile.{h,cpp}` + `cm4_hc32f460_clock.cpp` + `cm4_hc32f460_uart.cpp`，GPIO 沿 GD32E23 站结构（profile 内出，不复用 `cm4_f4_pins.h`——HDSC GPIO 是 PFS 功能选择体系）。时钟树以 pack 设备头实锤为基础（HRC 16/20MHz、MRC 8M、XTAL 默认 8M、MPLL/UPLL），官方达标解实现期对账 UM 后落定；M56 限时等待 + `g_mcupack_clock_failed` 降级纪律照抄。
2. **接线面**：FamilyTraits 加 hc32f460 行（deviceHeader=HC32F460JETA.h，壳头链是否「壳+全家桶」需 extraHeaderDirs 实现期核实）；CoreProfileCatalog forDevice 映射（HC32F46\* → cm4-hc32f460）；project_renderer id 判定分支（沿 v2.85「id 含 hc32」口径）；REG-only，SPL/LL/HAL 拒绝报人话（HDSC 固件库是自有 API，模板不兼容——GD 同款裁定）。
3. **离线实锤 + 真编译门**：`tools/hc32f460_exp`（main/startup/system_clock/ld 四源 + arm-none-eabi-gcc armv7E-M hard 实编译，ELF 即证据）；`tools/hc32f460_probe`（pack 解包资产，器件 HC32F460JETA）；build.ps1 真编译门加 reg-hc32f460 组合（缺资产自动 skip，资产齐必须过）。
4. **测试**：test_core_profile 断言随站扩（reachable/fallback 两态）；真编译门组合计数随 build.ps1 更新。
5. **首版不做**：SWM32 / GD32F1x0 档案（后续站）；SPL/LL/HAL 与外设目录勾选（无兼容资产）；真机断点 main（无 HC32 板，如实留项）。
6. **验收**：门禁 exit 0 + exp ELF 产出 + 装机 QtC 冒烟（向导 P2 页搜 HC32F460JETA 可见、事实卡出 cm4-hc32f460 档案字段）+ 既有 F1 工程零回归。

**实现与门禁**（2026-12-06）：离线实锤 tools/hc32f460_exp 四源（main/system_clock/startup/ld，LED PA5 + USART1 PA2/PA3）用 tools/sdk/gcc-13.2 编译 0 警告、**1436B hard-float ELF**（Flags 0x5000400）；门禁 exit 0——ctest 27 组全过 + 20 组真编译全过（reg-hc32f460：6440B text ELF）；中途修复三处：systemClockSource 拆 helper 后残留多余 `}`、三处测试断言、noGiant 120 行护栏拆分。feat 11543bc 已推送（origin/master = 11543bc，14 文件 +833）。

**真机结论**（2026-12-06 实测，全链 PASS）：新 DLL（5983KB）装机 → QtC 重启（Invoke-CimMethod）→ ①MCU Pack 子菜单 12 项全 enabled（新 DLL 加载正常）；②P2 扫到 **27 包/1888 器件**（本机 pack root 已含 tools，无需临时改 roots）；③搜索框输 HC32F460JETA → 列表命中「HC32F460JETA」（带跨系列搜索提示——HC32F460JETA 不属当前 Geehy 系列，机制正常）→ 键盘 Enter 提交跳 P3；④**P3 默认值全对**：模板=寄存器（REG）selected、printf 串口=USART1、LED=GPIOA 引脚 5（即档案门禁 A5）、HSE 8 MHz——与 uartPlans 首方案/gpioPortRange="AB"/门禁 A5 逐项吻合；⑤P4 工具链自动填 gcc-12.3、P5 后端 pyOCD+pyocd.exe 🟢、P6 汇总卡 select_text 命中 HC32F460JETA（汇总卡不含档案 id 属设计——档案 id 落在 P2 事实卡）；⑥**P2 事实卡 select_text 命中「cm4-hc32f460」**（回退到 P2 后探测）。验收通过后向导点「取消」关闭（不写盘）；本次 pack root 未改动，无需复原。UIA 边界补录：select_text 首探针 HIT 后选区/观察基线变化，后续探针报 ambiguous/stale——属探针机制限制而非功能问题。真机断点 main 仍无 HC32 板，按定盘第 5 条如实留项；既有工程零回归由门禁 27 组回归测试覆盖。

#### 6.6.29 v2.170 单项：M67 家族第十六站——GD32F1x0 REG 档案（定盘，2026-12-06）

**问题**（勘察盘点）：v2.169 留下的本地在位无档案 pack 只剩两家——Synwit.SWM32_DFP.2.0.0 与 GigaDevice.GD32F1x0_DFP.3.7.0。SWM32 pack 是 **7 系列混合核**（SWM181/190/201/211=M0、SWM260/320=M4 无 FPU、SWM341=M33），设备头逐系列独立命名（SWM320.h/SWM341.h…），档案门槛无法用统一头前缀表达、浮点口径分裂——复杂度远超单系列站，留后续。选定 **GD32F1x0**：单设备头 gd32f1x0.h（CM3，pack 25 器件全 GD32F130x/F150x），与 GD32E23/GD32F4 两站「GD 宏式」先例同构（**第三份 GD 宏式档案、首个 CM3+GD 宏式组合**），SVD 806KB（38 条 interrupt）/FLM×3/固件库头全在，纯离线可全链。

**实锤**（pack 解包 + GD32F130xx Datasheet Rev3.8 PDF）：①pdsc：Dcore=Cortex-M3、compile@header="Device/Include/gd32f1x0.h"、define="GD32F1x0 GD32F130_150 USE_STDPERIPH_DRIVER"（**全系同一头同一宏**，25 器件 F13x/F15x）；②设备头自包含枚举+基址（REG32/BIT 宏），寄存器位段经 `USE_STDPERIPH_DRIVER → gd32f1x0_libopt.h` 链引入全部外设头（libopt 与设备头同目录、外设头在 Peripherals/inc）→ **extraHeaderDirs 两目录**（E23/F4 同款处理）；③**双主频系列**：GD32F130 上限 48M（HXTAL 8M ×6，MUL6=编码 4）、GD32F150 上限 72M（×9，编码 7）——pdsc 无 Dclock，evaluate/时钟树**按器件名前缀分档**（systemClockSource 签名加第三参 deviceName，16 既有实现机械跟改，接口方法数不变破纪律问题回避）；④RCU 与 E23 同构：CFG0 PLLMF=BIT(27)|BITS(18,21) 编码=倍频−2、PLLSEL@16/PLLPREDV@17、SCS 3 值编码、AHBPSC/APB1PSC/APB2PSC ST 老式非连续编码、CTL0 PLLEN@24/PLLSTB@25/HXTALSTB@17、**端口时钟 RCU_AHBEN PAEN@17..PFEN@22 → gpioPortRange="ABCDF"**（无 E）；APB 分频位段与 E23 同位（APB1PSC@8..10/APB2PSC@11..13）；⑤**F1x0 特有差异**：APB1 上限 36M（48M 解下 24M）→ APB1 一律 DIV2（官方 system_clock_48m_hxtal 同款）；**FMC_WS 只有 WSCNT BITS(0,2) 无 PFEN 预取位**（E23 有——照抄会编译失败），48M=1WS、72M=2WS；⑥GPIO：CTL 2bit/pin（0 输入/1 输出/2 AF/3 模拟）+PUD+OMODE 同 E23/F4，**有 AFSEL0/1（4bit/pin）须配**，**无 GPIO_TG 翻转寄存器**（E23/F4 有）→ project_renderer_mains 的 gdMacroStyle 分支须按 id 含 "gd32f1x0" 细分走 `GPIO_OCTL ^= (1u<<pin)`（OCTL 读改写），否则 LED 翻转行编译失败；⑦USART 与 E23 代码同款：STAT TBE@7/RBNE@5、TDATA/RDATA 分离、BAUD INTDIV@4..15/FRADIV@0..3（16 过采样，`(pclk+baud/2)/baud` 直接写）、CTL0 UEN@0/TEN@3/REN@2；**AF 表铁实锤（Table 2-9，pdfplumber 坐标级抽取）**：USART0 TX=PA9/RX=PA10=**AF1**、USART1 TX=PA2/RX=PA3=**AF2**（注脚：PA2/3 的 AF2=USART1 仅 x6/x8 器件——门禁器件选 GD32F130C8 无冲突；与 E23 的 AF1/AF4 不同）；外设时钟 USART0=RCU_APB2EN@14/USART1=RCU_APB1EN@17；⑧DBG_CTL0 FWDGT_HOLD@8/WWDGT_HOLD@9 同 E23；M3 有 VTOR（SCB 字段在）照抄；向量 M3=16 项 v7-M 布局（渲染器已有默认分支零改动），设备头 IRQn_Type 枚举 48 项走 HeaderIrqs 路径。

**定盘（六条）**：
1. **档案 `cm3-gd32f1x0`（REG 单模板）**：domain 四件 `cm3_gd32f1x0_profile.{h,cpp}` + `cm3_gd32f1x0_clock.cpp` + `cm3_gd32f1x0_uart.cpp`。uartCode/GPIO 宏式行照抄 E23 站（AF 编号按 F1x0 表改 1/2）；时钟树照抄 E23 骨架改四处：目标主频按 deviceName 前缀 48M/72M 双解（PLLMF 编码 4/7）、APB1=DIV2、FLASH 等待删 PFEN（48M=1WS/72M=2WS）、注释口径改 F1x0；M56 双限时 + g_mcupack_clock_failed 降级纪律照抄。接口变更：ICoreProfile::systemClockSource 加第三参 deviceName（16 档案机械跟改 + 调用点传 dev->name）。
2. **接线面**：core_profile.cpp all()+include 两行；FamilyTraits 加 gd32f1x0 分支（deviceHeader=gd32f1x0.h、systemHeader=system_gd32f1x0.h、supportsSpl=false、extraHeaderDirs={Device/Include/, Device/Firmware/Peripherals/inc/}）+ traitsForFamilyKey kProbe 表加行；project_renderer_mains gdMacroStyle 内细分 gd32f1x0 翻转行；build.ps1 reg-gd32f1x0 行（dev=GD32F130C8、led=A5）+tplId 正则；CMakeLists 四件套；MasterPipeline CI 注释 33→34。
3. **离线实锤 + 真编译门**：`tools/gd32f1x0_exp`（main/startup/system_clock/ld 四源 + inc 拷 pack 头全集 + archcheck，armv7E-M soft-float，multilib 目录 thumb/v7-m/nofp 实锤进档案 processor()）；build.ps1 真编译门加 reg-gd32f1x0 组合（缺资产自动 skip，资产齐必须过）。
4. **测试**：test_core_profile 加 makeCm3Gd32f1x0 + slot（身份/门槛含 F130-48M F150-72M 分档/gpioInitLines/uartPlans+AF/clock 双解/systemHeader）；十六→十七档案注册钉扎；test_layering v170 守卫源码模式（含 `GPIO_OCTL` 翻转行与无 TG 断言）+ f72CiGateDocGuard 33→34。
5. **首版不做**：SWM32 档案（7 系列混合核，后续站）；GD32F150 的 USBD/CAN 外设；真机断点 main（无 GD32F1x0 板，如实留项）。
6. **验收**：门禁 exit 0 + exp ELF 产出 + 装机 QtC 冒烟（向导 P2 页搜 GD32F130C8 事实卡出 cm3-gd32f1x0 档案字段、P3 默认 REG/USART1（PA2/PA3）/A5/HSE 8M）+ 既有工程零回归。

**实现与门禁**（2026-12-06）：feat `c10cae5` 已推送（origin/master = c10cae5）。全量门禁 exit 0——ctest 27/27 + 34 组真编译（新增 reg-gd32f1x0，gd32f130c8.elf 33.8KB）+ host_sim 全绿；离线实锤 `tools/gd32f1x0_exp/gd32f130c8.elf`（text 996B，armv7-M soft-float）。排障两处在途遗漏：`test_core_profile.cpp` 补档案头 include；时钟源码注释里字面 `FMC_WS_PFEN` 误伤测试/layering「不得出现该宏」断言 → 改措辞（功能不变）。

**装机冒烟**（2026-12-06 实测，全链 PASS）：v2.170 DLL（6,195,712 B）部署到 `D:\Qt\qtcreator-20.0.2\lib\qtcreator\plugins\` → QtC 重启 → 工具 → MCU Pack → New MCU Pack Project 正常打开；①P2 扫到 **26 包 / 27 系列 / 1888 器件**，GD32F1x0 pack 在场；②搜索框输 `GD32F130C8` → 列表精确命中（当前 chip series 为 Geely APM32E1，提示「No match in the current series; searched across series」= 跨系列搜索机制，与 HC32F460 站同款）；③**P2 事实卡命中「cm3-gd32f1x0」**：Selection=GigaDevice GD32F130C8 · DF 3.7.0、Core=cortex-m3 (per series profile cm3-gd32f1x0)、Flash 64KB @ 0x08000000、Compile defines=`GD32F10X GD32F130_150`、Core headers=`Device/Include/gd32f1x0.h`、SVD=`SVD/GD32F1x0.svd`、Flash algorithms=1；④**P3 默认值全对**：Template=Register (REG) selected、HSE=8 MHz、printf UART=USART1（PA2/PA3 由档案 uartPlans 固定，界面仅显示串口名）、LED=GPIOA Pin 5（A5）——与定盘逐项吻合；界面另有「Stack+heap=6KB exceeds 1/4 of RAM (2KB)」提示属 64KB/20KB 器件常规警示，非缺陷。⑤Esc 关闭向导未写盘；既有工程零回归由门禁 27 组覆盖；真机断点 main 无 GD32F1x0 板按定盘第 5 条如实留项。GUI 自动化补录：本会话鼠标点击/文本注入不可靠，键盘 Tab/Shift+Tab + 剪贴板可用；搜索框此前失败主因是坐标记错（y=325 落在器件列表，实际搜索框 y=253），从列表 Shift+Tab 回搜索框后粘贴成功。

#### 6.6.30 v2.171 单项：M67 家族第十七站——SWM32 勘察与首版定盘（2026-12-07）

**问题**（勘察盘点）：v2.170 收口后本地在位无档案 pack 只剩 `Synwit.SWM32_DFP.2.0.0`（5.7MB / 1168 条目）。这是全库最复杂的一份：**7 系列 × 3 内核**（M0×5：181/190/201/211/260；M4 无 FPU×1：320；M33 SP_FPU+DSP×1：341），6 套设备头（201/211 各有独立头，`SWM2X1.h` 只是按 `CHIP_SWM201/211/200` 宏转发的壳），3 代时钟寄存器布局、2 派 GPIO 数据寄存器、7 份 FLM + 7 份 SVD + 各系列 GCC startup/system 源齐全。v2.170 定盘时因复杂度搁置，本轮先勘察再定首版范围。

**勘察实锤**（解包到 `tools/swm32_probe/`，pdsc + 设备头 + 固件库逐项核对）：

| 系列 | 内核 | Dclock | 设备头（pdsc compile@header） | SYS 前 4 字段 | GPIO 首字段 | 端口基址 | FLM |
|---|---|---|---|---|---|---|---|
| SWM181 | M0 | 48M | `CSL/SWM181/CMSIS/DeviceSupport/SWM181.h` | CLKSEL/**CLKEN**/SLEEP/TWKCR | **DATA** | APB 0x50000000 | SWM181xC |
| SWM190 | M0 | 64M | `CSL/SWM190/CMSIS/DeviceSupport/SWM190.h` | CLKSEL/**CLKDIVx_ON**/CLKEN0/CLKEN1 | **ODR** | APB1 0x40040000 | SWM190xC |
| SWM201 | M0 | 60M | `CSL/SWM2X1/SWM2X1_StdPeriph_Driver/SWM2X1.h`→`SWM201.h` | CLKSEL/CLKDIVx_ON/CLKEN0/CLKEN1 | ODR | APB1 | SWM201x6 |
| SWM211 | M0 | 60M | 同上壳→`SWM211.h` | 同上 | ODR | APB1 | SWM211x8 |
| SWM260 | M0 | 64M | `CSL/SWM260/CMSIS/DeviceSupport/SWM260.h` | 同上 | ODR | APB1 | SWM260xB |
| SWM320 | M4 无 FPU | 120M | `CSL/SWM320/CMSIS/DeviceSupport/SWM320.h` | CLKSEL/**CLKDIV**/CLKEN/SLEEP | **DATA** | APB 0x40010000 | SWM320xE |
| SWM341 | M33 SP_FPU+DSP | 120M | `CSL/SWM341/CMSIS/DeviceSupport/SWM341.h` | CLKSEL/CLKDIVx_ON/CLKEN0/CLKEN1 | ODR | APB1/APB2 | SWM341xE |

- **Flash 全是 `0x00000000` 起**（7 系列 IROM1 一致，IRAM1 0x20000000）——非常规但与生成器无冲突：`LdScriptBuilder::configFor` 从 pack 的 IROM1 取 `romStart`，不写死 0x08000000；M65 的 VTOR 走 `__MCUPACK_ACTIVE_BASE` ld 锚点（M0 无 VTOR 不写），分区链天然兼容。
- **pdsc 无 define 属性**（`compile` 只有 `header`）——与 ST/GD 不同，编译宏要从别处实锤；SWM2X1 壳要靠 `CHIP_SWM201/211` 宏选择真头，但 pdsc 也没给该宏 → 首版避开 2X1 家族。
- **设备头是 CMSIS 结构体自包含但 include SPL 头**（`SWM181.h` include `SWM181_port.h`/`SWM181_gpio.h`/`SWM181_uart.h`…；`UART_TypeDef` 在 `SWM181_uart.h`，GPIO/UART 基址宏在设备头）——`extraHeaderDirs` 须补拷 StdPeriph 目录（类比 GD 的 libopt 链）；`REG32` 风格不可用，走结构体 `SYS->CLKEN |= ...`、`GPIOA->DATA ^= ...`。
- **时钟源以内部 HRC 为主**：`system_SWM181.c` 提供 `switchToRC24/48/6/12MHz()`——`SYS->HRCCR` 的 EN/DBL 位 + `SYS->CLKSEL` 的 HFCK/SYS 位，HSE（XTALCR）是可选源而非默认；HSE 8MHz 默认值在这套时钟树里不是入口条件（与 ST/GD/HD 全不同）。
- **V2.170 前的 16 份档案 + 新 CM0 家族**全部有独立 `systemClockSource`/`gpioInitLines`/`uartCode`，3 内核混合若做单档案会出现 6 路分支——违背 §5.4「档案纯函数、不造上帝类」纪律。

**定盘（六条，首版收窄到 SWM181）**：
1. **档案 `cm0-swm181`（REG 单模板）**：domain 四件 `cm0_swm181_profile.{h,cpp}` + `cm0_swm181_clock.cpp` + `cm0_swm181_uart.cpp`。`coreHeader=core_cm0.h`、`processor()` = `-mcpu=cortex-m0 -mthumb`（armv6-m soft-float）、`maxClockHz=48M`、`gpioPortRange="ABCDE"`；时钟树照抄 `system_SWM181.c` 的 RC24/48M 双档（HSE 参数忽略，内部 HRC 入口），GPIO 初始化 `SYS->CLKEN |= SYS_CLKEN_GPIOx_Msk` + `GPIOA->DIR` 位设置，UART0 走设备头 `UART_TypeDef`（`UART0->BAUD` 的 BAUD_Pos 写 `SystemCoreClock/16/baud-1`、发送/接收统一 `UART0->DATA`——与 ST 的 TDR/RDR 分离不同，实锤 `SWM181_uart.c:57/112/125`）。
2. **接线面**：FamilyTraits 加 swm181 分支（deviceHeader=`SWM181.h`、systemHeader=`system_SWM181.h`、`supportsSpl=false`、`extraHeaderDirs` 补拷 `CSL/SWM181/CMSIS/DeviceSupport/` + `CSL/SWM181/SWM181_StdPeriph_Driver/`）+ traitsForFamilyKey kProbe 加 `{"swm181","SWM181xC"}`；CoreProfileCatalog forDevice 映射 `SWM181\* → cm0-swm181`；project_renderer_mains 新增 swm 分支（LED 翻转走 `GPIOA->DATA ^= (1u<<pin)`，无 ST/GD 的 ODR/BSRR）；build.ps1 加 `reg-swm181` 真编译门（dev=SWM181xC、led=A5）+ tplId 正则；CI 注释 34→35。
3. **离线实锤 + 真编译门**：`tools/swm181_exp`（main/startup/system_clock/ld 四源 + inc 拷 pack 头全集，armv6-m soft-float，ELF 即实锤）；build.ps1 真编译门加 `reg-swm181` 组合（缺资产自动 skip，资产齐必须过）。
4. **测试**：test_core_profile 加 `makeCm0Swm181` + slot（身份/门槛/Flash 0x0/48M/RC 双档/GPIO DATA/UART0 的 DATA 单寄存器）；档案注册钉扎 17→18；test_layering v171 守卫源码模式（SWM 分支 + 无 ST/GD 宏串）+ f72CiGateDocGuard 34→35。
5. **首版不做**：SWM190/201/211/260/320/341 六系列（3 内核 × 多代时钟，分后续独立站——每站一份档案、一次只开一个系列）；SPL/LL/HAL 模板；真机断点 main（无 SWM 板，如实留项）。
6. **验收**：门禁 exit 0 + exp ELF 产出 + 装机 QtC 冒烟（P2 搜 `SWM181xC` 事实卡出 cm0-swm181、P3 默认 REG/USART0/A5/内部 HRC 48M）+ 既有工程零回归。

#### 6.6.31 v2.172 实现：SWM181 首站落地（2026-12-08）

**实现**（domain 四件套）：`cm0_swm181_profile.{h,cpp}` + `cm0_swm181_clock.cpp` + `cm0_swm181_uart.cpp`。逐项按 pack 原生实锤出码：
- 时钟：`SYS->HRCCR EN@0/DBL@1` 的 RC24/48M 双档 + `SYS->CLKSEL HFCK@1/SYS@2`，改 HRC 频率前先切 LRC 32K（官方 `system_SWM181.c` 纪律），目标 48M，HSE 参数仅注释留痕；M0 无向量表重定位寄存器，`SystemInit` 不写锚点；`SystemCoreClockUpdate` 按 CLKSEL/HRCCR 实际位回读四路。
- GPIO：`SYS->CLKEN |= SYS_CLKEN_GPIOx_Msk` 门控 + `GPIOx->DIR` 1bit/pin 定输出；电平与翻转统一 `GPIOx->DATA` 读改写（渲染器按 `swm181` id 走新分支，不碰 ST/GD/HDSC 的 ODR/TG/OCTL 写法）。
- UART：PA0=TX / PA1=RX 由 `PORTA->FUNMUX0` 的 5bit/pin 落 `FUNMUX_UART0_TXD=101 / RXD=100`；`BAUDEN@13` 必须写 1，`BAUD = SystemCoreClock/16/baud - 1`（官方 `UART_SetBaudrate`），8N1，发送轮询 `CTRL.TXIDLE@0`、写 `UART0->DATA`（收发同一寄存器，与 ST 的 TDR/RDR、GD 的 TDATA/RDATA 全不同）。

**接线面**：档案注册 17→18（`cm0-swm181`）、CMakeLists 四源、`familyTraitsFor` 的 `SWM181` 分支（`extraHeaderDirs` 补拷 `CSL/SWM181/CMSIS/DeviceSupport/` + `CSL/SWM181/SWM181_StdPeriph_Driver/`）、`kProbe` 映射、渲染器 swm 分支、build.ps1 `reg-swm181` 真编译门与 tplId 正则、CI 注释 34→35、版本 2.171.0→**2.172.0**。

**排障三处**（已修，功能不变）：
1. `TemplateCatalog::missingAssets` 把 `compile@header` 原串与 zip 条目比对；Synwit DFP 写成反斜杠 `CSL\SWM181\...\SWM181.h`（其它 pack 均为正斜杠）→ 真实存在的头被误判缺失（MCU-E004）。改为 `/` 归一化后比对，正斜杠 pack 不受影响，护栏已钉住。
2. 时钟档案注释里写了 `SCB->VTOR` 字面串，被"不得出现该宏"的 layering 守卫误伤（与 v2.170 的 `FMC_WS_PFEN` 同款坑）→ 改成"向量表重定位寄存器"措辞。
3. layering 守卫查的是档案模板源码（`%1->DATA`），而断言写成了生成后形态（`UART0->DATA`）→ 守卫改为匹配模板形态。

**门禁与实锤**：ctest **27/27**（新增 `makeCm0Swm181` + 6 个档案用例 + v172 layering 守卫 + 注册钉扎 18 + CI 35 组计数）；CLI 生成 `SWM181xC` 工程成功，`cmake --preset debug` + 真交叉编译产出 `swm181xc.elf`（FLASH 5936B/248KB、RAM 440B/16KB）；`arm-none-eabi-readelf`：ELF32 ARM、`Tag_CPU_name=6S-M`、`Tag_CPU_arch=v6S-M`、`soft-float ABI`。离线实锤固化在 `tools/swm181_exp/`（四源 + inc 头全集 + ELF + `startup_official.s` 参考）。

**已知风险 / 留项**（如实记录，不在首版擅自扩大改动面）：
- **生成器 startup 缺 SWM181 的 boot 配置字**：官方 `startup/gcc/startup_SWM181.s` 在核心向量槽 8/9/10 填 `0x0B11FFAC` / `0x6000` / `SRAM_SWITCH`（后者决定 16K Flash / 16K RAM 等 SRAM 切换），而生成器的 `startupSources` 走通用 M0 布局（这三槽是 `Default_Handler`）。编译链接无碍，但真机能否正常启动**必须由 SWM181 板验证**；官方 startup 原件已存 `tools/swm181_exp/startup_official.s`。**→ v2.173 已补专档，见 §6.6.32。**
- 真机断点 main：无 SWM181 板，按 §6.6.30 第 5 条如实留项。
- 装机 QtC 冒烟（P2 事实卡 / P3 默认值）待部署 DLL 后执行。

#### 6.6.32 v2.173 实现：SWM181 启动向量专档（2026-12-08）

**背景**：§6.6.31 留项——生成器通用 M0 布局把核心向量槽 8/9/10 填 `Default_Handler`，而 SWM181 官方启动文件把这三槽当作启动配置魔数。编译链接无碍，但真机启动时 ROM 读不到配置字可能不启动。

**实锤（三套官方 startup 交叉核对）**：

| 工具链 | 槽 8 | 槽 9 | 槽 10（SRAM_SWITCH） |
|---|---|---|---|
| Keil ARM | `0x0B11FFAC` | `0x6000` | **0** → 16K code + 16K SRAM，Cache 使能，程序存储器 240K |
| GCC | `0x0B11FFAC` | `0x6000` | 3 → 24K code + 8K SRAM |
| IAR | `0x0B11FFAC` | `0x6000` | 3（同 GCC） |

槽 10 取值判定：DFP pdsc 的 SWM181xC `IRAM1 = 0x4000`（16K），生成链接脚本 RAM 也是 16K；GCC/IAR 示例默认 3 只有 8K SRAM，与两者冲突。故取 **0**，与 Keil 官方 ARM 版一致。x9/xB/xC 三型号的 IRAM1 均为 16K，共用该配置。

**实现**（只动渲染器布局映射；档案不动，其它 M0 档案零影响）：

- `src/app/project_renderer.cpp`：`coreVectorLayoutFor(cpu, device)` 增加 device 维度，`startupSources` 把 device 传入；m0Like 分支内 `device.startsWith("SWM181")` 时覆盖 `layout.table[6..8]`（槽 8/9/10），槽位注释同步改为“保留 4..7；槽8..10 为 SWM181 启动配置”。外部中断向量槽及槽 11..15 完全不变。
- 魔数写成 `(vector_t)0x0B11FFACu` / `(vector_t)0x6000u` / `(vector_t)0u`，与生成的 C 向量表类型 `vector_t` 兼容。

**验证**：

- `tests/test_renderer.cpp` 新增 `swm181StartupVectorMagic`：逐行钉住槽序（含槽 11 SVC 不断位）、x9/xB/xC 同配置、AIR001 零影响回归锚（仍 7+2 个 `Default_Handler`）。
- `tests/test_layering.cpp` 新增 v173 守卫：钉住 device 分派、`table[6..8]` 只覆盖三槽、三魔数、`IRAM1=0x4000` 取值理由。
- 门禁：ctest **27/27** + 真交叉编译全组（含 `reg-swm181`，ELF 37.7 KB）+ host_sim 全绿，零回归。
- CLI 重新生成 `SWM181xC` 工程：`cmake --preset debug` 通过，FLASH 5936 B / 248 KB、RAM 440 B / 16 KB；`objdump -s -j .text` 实锤向量槽偏移 `0x20/0x24/0x28` 分别为 `0x0B11FFAC / 0x00006000 / 0x00000000`，槽 11 SVC 未错位。ELF 架构 `Tag_CPU_name=6S-M`。固化到 `tools/swm181_exp/swm181xc.elf`（exp 目录按惯例不进 git）。

**留项**：真机启动仍无板验证——魔数与 Keil 官方 startup 对齐后风险已显著降低，但 `SRAM_SWITCH` 的实际效果是芯片 ROM 行为，只能上板确认；装机 QtC 冒烟仍待部署 DLL 后执行。

#### 6.6.33 v2.174 单项：M68 家族第十九站——SWM190 勘察与首版定盘（2026-12-08）

**问题**：§6.6.30 首版收窄到 SWM181，SWM190/201/211/260/320/341 六系列按「每站一份档案、一次只开一个系列」分后续独立站。本轮勘察 SWM190（同 CM0 但寄存器布局是另一代），定首版范围。

**勘察实锤**（`tools/swm32_probe/CSL/SWM190/` + pdsc 逐项核对，与已落地的 SWM181 对照）：

| 面 | SWM181（已落地） | SWM190（本站） |
|---|---|---|
| 器件 | x9/xB/xC（xC 248K/16K） | **仅 x9/xB**（96K/120K Flash，均 20K SRAM；代表 `SWM190xB`） |
| Dclock / 默认入口 | 48M / HRC 48M | 64M 上限 / **官方 `SYS_CLK = SYS_CLK_48MHz`**（HRC 48M，PLL 非默认入口） |
| SYS 前 4 字段 | CLKSEL / **CLKEN** / SLEEP / TWKCR | CLKSEL / **CLKDIVx_ON** / **CLKEN0** / **CLKEN1** |
| 时钟使能 | `SYS->CLKEN` 统一 | `CLKEN0` GPIOA-D@0..3 + UART0@6；`CLKEN1` GPIOE@0 |
| GPIO 电平 | `GPIOx->DATA` 位图读写 | **`GPIOx->ODR`** 位图读写（另有 `DATAPIN0..15` 单引脚原子写寄存器）；方向仍是 `GPIOx->DIR` |
| 端口基址 | APB 0x50000000 | GPIO **APB1 0x40040000**、PORT **APB2 0x40000000** |
| UART 头 | 独立 `SWM181_uart.h` 的 `UART_TypeDef` | **设备头内** `UART_TypeDef`（DATA/CTRL/BAUD/FIFO/LINCR/CTSCR/CFG/TOCR） |
| 波特率 | `(clk/16/baud) − 1` 单寄存器 | **`((clk/baud)−1)/16` 写 BAUD + `%16` 写 FRAC**（官方 `UART_SetBaudrate`），另有 `BAUDEN@13` |
| UART0 引脚 | PA0=TX / PA1=RX（FUNMUX 101/100） | **PA0=RX / PA1=TX**（func=1，极性相反）；备选 PA14/15 func=3、PD0/1 func=2 |
| 启动配置槽 | 槽8/9/10 = `0x0B11FFAC`/`0x6000`/`SRAM_SWITCH`（v2.173） | **仅槽10 = `MEM_CONFIG`**，0=Cache On 120K/20K（Keil ARM）、2=Cache Off 32K/4K（GCC/IAR 默认）——取 **0** 匹配 pdsc IRAM1=0x5000 |
| Flash 基址 | 0x00000000 | 0x00000000（同，生成器无冲突） |

**定盘（六条）**：
1. **档案 `cm0-swm190`（REG 单模板）**：domain 四件 `cm0_swm190_profile.{h,cpp}` + `cm0_swm190_clock.cpp` + `cm0_swm190_uart.cpp`。`coreHeader=core_cm0.h`、`processor()` = `-mcpu=cortex-m0 -mthumb`、`maxClockHz=64M`（pdsc Dclock 上限）、**目标时钟 48M**（官方 `system_SWM190.c` 默认 `SYS_CLK_48MHz`，不启用 PLL——PLL 需外部晶振/分频链，首版不碰）。时钟树照抄 `switchTo24/48MHz()`：`SYS->HRCCR ON@0/DBL@1` + `SYS->CLKSEL SYS@0`，`SystemCoreClockUpdate` 按 CLKSEL/HRCCR/CLKDIVx 回读；`CLKDIVx_ON` 在 3M/6M 档才写，48M 不写。
2. **GPIO/UART**：`SYS->CLKEN0/CLKEN1` 分档门控（GPIOE 走 CLKEN1）+ `GPIOx->DIR` 定输出；电平与翻转走 `GPIOx->ODR`（**不是** SWM181 的 `DATA`，也不是 DATAPINx 原子寄存器——后者是单引脚专用）。UART0 默认 **PA0=RX / PA1=TX**（`PORT_Init` func=1，与 SWM181 相反），`SYS->CLKEN0 |= SYS_CLKEN0_UART0_Msk`，`BAUDEN@13` 写 1，BAUD/FRAC 双段按官方公式，收发共用 `UART0->DATA`，`CTRL.TXIDLE@0` 轮询（位号以设备头为准，须实锤后再写）。
3. **启动向量**：复用 v2.173 的 device 维度，在 `coreVectorLayoutFor` 增 `SWM190*` 分支，仅覆盖 `layout.table[8]`（槽10）为 `(vector_t)0u`（MEM_CONFIG=0，Cache On + 20K SRAM，匹配 pdsc）。槽8/9 保持默认 0（SWM190 官方 startup 这两槽本就是 0，与 SWM181 的三魔数不同），槽11 SVC 及外部中断槽不动。
4. **接线面**：FamilyTraits 加 `SWM190` 分支（deviceHeader=`SWM190.h`、systemHeader=`system_SWM190.h`、extraHeaderDirs 补拷 `CSL/SWM190/CMSIS/DeviceSupport/` + `CSL/SWM190/SWM190_StdPeriph_Driver/`）+ kProbe `{"swm190","SWM190xB"}`；档案注册 18→19；`project_renderer_mains` 加 `swm190` LED 分支（`GPIOx->ODR ^=`）；build.ps1 加 `reg-swm190` 真编译门（dev=SWM190xB、led=A5）+ tplId 正则；CI 35→36。
5. **测试与实锤**：test_core_profile 加 `makeCm0Swm190` + 用例（身份/门槛/Flash 0x0/48M 目标与 64M 上限/CLKEN0+CLKEN1/ODR/BAUD+FRAC/PA0 RX-PA1 TX）；注册钉扎 18→19；test_renderer 加 SWM190 槽10 魔数（槽8/9 仍为 0）；test_layering v174 守卫；`tools/swm190_exp` 建四源 + inc 头全集产出 ELF 实锤。
6. **首版不做**：PLL 64M 档、3M/6M DIVx 档、XTAL/PLL 输入、SWM201/211/260/320/341 五系列、SPL/LL/HAL 模板、真机断点 main（无板，如实留项）。**验收**：门禁 exit 0 + exp ELF + 装机 QtC 冒烟（P2 搜 `SWM190xB` 出 `cm0-swm190`） + 既有工程零回归。

#### 6.6.34 v2.174 实现：SWM190 第二站落地（2026-12-08）

**实现**（domain 四件套，按 §6.6.33 定盘 + pack 原生源码实锤出码）：

| 面 | 实现要点 |
|---|---|
| 时钟 | 内部 HRC 48M（官方 `SYS_CLK=SYS_CLK_48MHz` 默认档）：`SYS->HRCCR ON@0/DBL@1` 双档 `switchTo24/48MHz` + `SYS->CLKSEL SYS@0`；`SYS->CLKEN0 ANAC@25` 仅 SystemInit 开；`SystemCoreClockUpdate` 按 CLKSEL/HRCCR/CLKDIVx 回读（含 PLL 公式但首版不启用）；M0 不写重定位寄存器；pdsc Dclock=64M 记上限、HSE 仅留痕 |
| GPIO | `SYS->CLKEN0` 门控 A-D @0..3、`CLKEN1` 门控 E @0；`GPIOx->DIR` 1bit/pin 定输出；电平/翻转走 `GPIOx->ODR`（非 181 的 DATA，也不用 DATAPINx 原子寄存器）；渲染器加 `swm190Style` 分支 |
| UART | PA0=RX / PA1=TX（与 181 极性相反），func=1；**内联展开官方 `PORT_Init`** 的 `FUNC0/1` 4bit/pin + `INEN`（不调库函数，见下方排障）；`BAUDEN@13` 写 1、`BAUD=((clk/baud)−1)/16` + `FRAC=…%16` 双段、8N1 清 DATA9b/PARITY/STOP2b、`CTRL.EN@9` 开；收发共用 `UART0->DATA`、`TXIDLE@0` 轮询 |
| 启动 | 复用 v2.173 的 device 维度，`SWM190*` 仅覆盖槽10 = `(vector_t)0u`（`MEM_CONFIG=0`，Cache On + 20K SRAM，匹配 pdsc IRAM1=0x5000，跟 Keil ARM 默认）；槽8/9 官方本就是 0 不动 |
| 接线 | 档案注册 18→19、CMakeLists 四源、家族分支+kProbe `SWM190xB`、`reg-swm190` 真编译门、tplId 正则、CI 35→36、版本 2.173.0→**2.174.0** |

**排障一处**（真编译实锤）：串口引脚原计划直接调官方 `PORT_Init(PORTA, PINn, func, digit_in_en)`，但生成器只产 main/startup/system_clock/syscalls 四源，链不到 CSL 的 `SWM190_port.c` → 链接报 `undefined reference to PORT_Init`。改为在 `uartCode` 内联展开其寄存器操作（`FUNC0/1` 读改写 + `INEN` 置/清），与官方 `PORT_Init` 逐句等价，不引入库依赖。

**验证**：

- 门禁：ctest **27/27** + 真交叉编译 **36 组**（新增 `reg-swm190`，ELF 39.6 KB）+ host_sim 全绿，零回归。
- CLI 生成 `SWM190xB` 工程：`cmake --preset debug` 通过，FLASH 6064 B / 120 KB、RAM 440 B / 20 KB；`objdump -s -j .text` 实锤向量槽偏移 `0x28`（槽10）= `0x00000000`（MEM_CONFIG=0），槽11 SVC 在 `0x2c` 未错位；`readelf` 架构 `Tag_CPU_name=6S-M`。固化到 `tools/swm190_exp/`（四源 + inc 头全集 + ELF + 官方 `startup_official.s`，按惯例不进 git）。

**留项**：真机断点 main / 启动（无 SWM190 板，如实留项）；装机冒烟见 §6.6.35（2026-12-08 已完成）。`MEM_CONFIG=0` 的实际 Cache/SRAM 切换效果是 ROM 行为，需上板确认。

#### 6.6.35 v2.174 装机冒烟：SWM181 + SWM190 双站事实卡（2026-12-08，全链 PASS）

**部署**：v2.174 DLL（6,291,968 B，08:42 构建）由 `build.ps1 -Install` 落到 `D:\Qt\qtcreator-20.0.2\lib\qtcreator\plugins\`，同时部署 `McuPack/cmake/arm-none-eabi.cmake`、`McuPack/bin/ninja.exe`、`bin/mcupack_debug.exe`；部署 DLL 与 `build\lib\qtcreator\plugins\McuPack.dll` 的 SHA256 均为 `CFDC9234A68A21D5177D31B9F1BC6862622C88D1D5C0A9402762116F3033BB0C`，双端一致。QtC 启动后向导 `P2` 扫到 **26 包 / 27 系列 / 1888 器件**。

**SWM190（v2.174）**：P2 搜索 `SWM190xB` → 列表精确命中，事实卡 **Core=cortex-m0 (per series profile `cm0-swm190`)**、Flash 120 KB @ 0x00000000、RAM 20 KB、DF=Synwit SWM32 DFP 2.0.0、Core headers=`CSL/SWM190/CMSIS/DeviceSupport/SWM190.h`、SVD=`SVD/SWM190.svd`、FLM×1；跨系列提示正常。P3 默认全对：Template=**Register (REG)**、Board preset=Custom、HSE=8 MHz、Stack/Heap=3KB/3KB、printf UART=**USART0**、LED=**GPIOA Pin5 (A5)** 低电平点亮——与 §6.6.33 定盘逐项吻合。

**SWM181（v2.172/173 回归）**：同一新 DLL 中 P2 搜索 `SWM181xC` → 事实卡 **cm0-swm181**、Flash 248 KB @ 0x0、RAM 16 KB、头 `SWM181.h`、SVD `SWM181.svd`。两站档案在装机态同时可见，v2.172/173 未回退。

**操作边界**：Esc 关闭向导、未写盘、未生成工程；QtC 随后关闭，不改动用户既有工程。GUI 自动化沿用 v2.170 经验：鼠标点击在此环境无效（返回 ok 但 UI 不响应），键盘 Tab/Shift+Tab + 剪贴板可用——从器件列表 5×Shift+Tab 回搜索框后 `ctrl+a`/`ctrl+v` 粘贴成功。截图留证 `.workbuddy/shots/smoke21_paste3.png`（190 事实卡）、`smoke23_back.png`（P3 默认）、`smoke26_swm181b.png`（181 事实卡）。`reg.exe` 被沙箱拦截属已知无害项（v2.174 门禁亦出现，不影响产物）。

#### 6.6.36 v2.175 单项：M68 家族第二十站——SWM201 勘察与首版定盘（2026-12-08）

**背景**：§6.6.30 定盘 SWM32 七系列，181/190 已落地+装机冒烟 PASS（§6.6.35）。本站按 pdsc 顺序推进 SWM201。勘察发现一个与之前不同的结构事实：**SWM201 与 SWM211 共用 `CSL/SWM2X1/`（同一套 SWM2X1.h 与 StdPeriph 驱动），由 `CHIP_SWM201`/`CHIP_SWM211` 宏切换设备头（SWM201.h / SWM211.h）**——与 181/190 各自独立 CSL 目录不同，但接线口径不变（每站一档案）。

**pack 实锤**（`Synwit.SWM32_DFP.2.0.0.pdsc` + `CSL/SWM2X1/`）：
- `SWM201x6`：Cortex-M0，`Dclock=60MHz`，IROM1 `0x00000000/0x8000`（32K），IRAM1 `0x20000000/0x2000`（8K），FLM `Flash/SWM201x6.FLM`，SVD `SVD/SWM201.svd`。
- compile@header = `CSL\SWM2X1\SWM2X1_StdPeriph_Driver\SWM2X1.h`（反斜杠，v2.172 已做归一化；该头按 `CHIP_SWM201` include `SWM201.h`）。
- 时钟（`system_SWM201.c` 实锤）：`__HSI=30MHz`；`SYS->HRCCR ON@0/DBL@1`（DBL=1→60M）；`SYS->CLKSEL SYS@0`（1=HRC / 0=CLK_DIVx）、`CLK@2`（0 LRC / 2 XTAL32K / 3 XTAL / 4 HRC）、`CLK_DIVx@1`；`SYS->CLKDIVx_ON=1`；`CLKEN0 ANAC@25`。官方 `SYS_CLK=SYS_CLK_XTAL`（默认外部晶振），**首版不跟**——按内部 HRC 60M 出码（与 181/190 内部 RC 口径一致，HSE 仅留痕）。
- GPIO（`SWM201.h` 实锤）：`GPIO_TypeDef` 首字段 `ODR`（电平/翻转读改写，同 190 非 181 的 DATA），方向 `DIR`；另有 `DATAPIN0..15` 原子写（首版不用）。`SYS->CLKEN0` GPIOA@0 / GPIOB@1 / GPIOM@4。
- UART（`SWM201.h` + `SWM2X1_uart.c` 实锤）：`UART_TypeDef` = DATA/CTRL/BAUD/FIFO/…；`BAUD = ((clk/baud)−1)/16`（BAUD@0）、`FRAC = ((clk/baud)−1)%16`（FRAC@28）；`CTRL EN@9 / TXIDLE@0`；`CLKEN0 UART0@6 / UART1@7`；收发共用 `DATA`。PA0=RX / PA1=TX，func=2（官方 `SWM201_port.h`：`PORTA_PIN0_UART0_RX=2` / `PORTA_PIN1_UART0_TX=2`），引脚复用写 `PORTA->FUNC0/1` 4bit/pin + `INEN`（同 190 内联展开，不调 `PORT_Init`）。
- 启动向量（`startup/gcc/startup_SWM201.s` 实锤）：核心槽 4..10 与 12..13 **官方全填 0**（非 181 的魔数、非 190 的单槽 MEM_CONFIG），槽 11 SVC、14/15 PendSV/SysTick 不变。生成器通用 M0 布局在这些槽填 `Default_Handler`——保留槽填 0 或 handler 通常都不影响启动，但**按"照抄官方"原则首版补 SWM201 专档把槽 4..10 / 12..13 置 0**，与其它 M0 档案零交叉。

**首版定盘（收窄 SWM201x6 单站，SWM211 留后续）**：
1. 档案 `cm0-swm201` 四件套：`cm0_swm201_profile.{h,cpp}` / `cm0_swm201_clock.cpp` / `cm0_swm201_uart.cpp`；身份 CM0 / 60M 上限、目标 60M HRC、Flash 0x0/32K、RAM 8K。
2. 接线面：core_profile 注册 19→20、CMakeLists 四源、FamilyTraits 分支 + kProbe `SWM201x6`、渲染器 `swm201Style`（ODR，与 190 同形）、`project_renderer.cpp` 启动槽 4..10/12..13=0 专档、build.ps1 `reg-swm201` 真编译门 + tplId 正则、CI 36→37、版本 2.175.0。
3. 测试：test_core_profile 六用例（身份/门槛/Flash0x0/60M双档/ODR/UART0 DATA+FRAC）+ 注册钉扎 20；test_renderer 启动槽专档；test_layering v175 守卫 + CI 计数 37。
4. 离线实锤：CLI 生成 `SWM201x6` 工程真编译，`tools/swm201_exp/` 固化四源 + `SWM2X1.h`/`SWM201.h` 等头 + ELF，核对向量槽与 BAUD/FRAC 出码。
5. **SWM211 不做进本站**：其 90M 需 PLL（`/3×30×4/8` + PLLLOCK 轮询）、`Flash_Param_at_xMHz(90)`、`BACKUP[3]` 校验、`PGACR` CHIPID trim、FMC CACHE，且 pdsc `Dclock=60M` 与描述 90M 冲突——单独一站定盘，避免把复杂时钟塞进首版。
6. 验收：全量门禁（ctest + 37 组真编译 + host_sim）零回归 + exp ELF + 装机冒烟（P2 搜 `SWM201x6` 出 `cm0-swm201`、P3 默认 REG/USART0/A5/内部 HRC 60M）+ 既有工程零回归。

#### 6.6.37 v2.175 实现：SWM201 第三站落地（2026-12-08）

**实现**（domain 四件套，按 §6.6.36 定盘 + pack 原生源码实锤出码）：

| 面 | 实现要点（与 SWM190 差异） |
|---|---|
| 身份 | `cm0-swm201`；门槛认 `SWM201.h` 头名或 `SWM201` 器件名前缀，**明确排除共用 CSL 的 SWM211**（不能认 `SWM2X1.h`，否则两系列互吞）；CM0 / 60M 上限 / Flash 0x0·32K / RAM 8K / 端口 A/B/M |
| 时钟 | 内部 HRC 60M：`SYS->HRCCR ON@0/DBL@1`（30M→60M）+ `CLKSEL SYS@0`；`SystemCoreClockUpdate` 分支表用 0/2/3/4（无 PLL case 1），**>48M 写 `0x4004A010` Flash 适应位**（官方实锤，60M 档必需）；`CLKEN0 ANAC@25`；不碰 DIVx/XTAL |
| GPIO | `SYS->CLKEN0` 单门控（A@0/B@1/M@4，无 190 的 CLKEN1）；`DIR` 定方向、**`ODR` 电平/翻转**（同 190，非 181 的 DATA）；另有 DATAPIN0..15 原子写首版不用 |
| UART | PA0=RX / PA1=TX 且 **func=2**（190 是 func=1）；FUNC0/1 4bit/pin + INEN 内联展开；BAUD@0 + FRAC@28 双段 `((clk/baud)−1)/16` 与 `%16`；**无波特率使能位**（190 有 @13，不能照抄）；DATA 收发同一寄存器、TXIDLE@0、CTRL.EN@9 |
| 启动 | 官方 `startup_SWM201.s` 槽 4..10 / 12..13 全填 0（既无 181 魔数、也无 190 MEM_CONFIG）——生成器加 SWM201 专档把这些保留槽置 0，槽 11 SVC / 14·15 不变 |
| 接线 | 档案注册 19→20、CMakeLists 四源、family 分支 + kProbe `SWM201x6`、渲染器 `swm201Style`（ODR）、`reg-swm201` 真编译门、tplId 正则、CI 36→37、版本 2.175.0 |

**排障一处（本站独有，关键）**：pdsc `compile@header=SWM2X1.h` 是**宏分派壳**——`#if CHIP_SWM201 → SWM201.h / #elif CHIP_SWM211 → SWM211.h / #else #error`，而 SWM32 pack 的 pdsc **没有 define 属性**，生成的工程不带 `CHIP_SWM201`。首轮 CLI 生成→真编译报 `UART_BAUD_BAUD_Pos` / `UART0` 等一系列 undeclared（壳走了 `#error` 分支，位宏全缺）。照 Air001 先例用 `FamilyTraits::regDeviceHeader = "SWM201.h"` 把 REG 的 main/syscalls include 重定向到自足设备头，一行解决——不改 define 注入机制、不影响 SWM190 与 211。layering 守卫钉住这行防回灌。

**验证**：全量门禁 `build.ps1 -Test` 通过——ctest **27/27**、**37 组真编译**（新增 `reg-swm201`，ELF 38.5 KB）+ release-size + host_sim 全分支，零回归。CLI 重生成 `SWM201x6` 工程真编译通过（FLASH 5988 B / 32 KB、RAM 440 B / 8 KB），`objdump` 实锤向量表偏移 `0x10`~`0x20`（槽 4..10）与 `0x30`~`0x38`（槽 12/13）全 0、槽 11 SVC 在 `0x2c` 非零未错位；ELF `Tag_CPU_name=6S-M`。离线实锤 `tools/swm201_exp/`（四源 + `SWM2X1.h`/`SWM201.h` 等头全集 + ELF + 官方 startup），按惯例不进 git。**装机冒烟（2026-12-08，部分 PASS）**：v2.175 DLL（6,339,072 B，12:44）由 `build.ps1 -Install` 部署到 QtC 20.0.2；QtC 启动后 New MCU Pack Project 向导正常打开，P2 扫到 26 包 / 27 系列 / 1888 器件（与 v2.174 一致，说明第 20 档案注册未破坏索引）。**P2 搜索框的 `SWM201x6` 注入在本会话未完成**——虚拟桌面鼠标点击返回 ok 但 UI 不响应，键盘焦点在搜索框/列表/详情/按钮间的 Tab 链不稳定（上一轮 v2.174 冒烟时曾成功，本会话重试 10+ 次均未落在搜索框），故 `cm0-swm201` 事实卡与 P3 默认值**未能在 IDE 内截图确认**；该档案已由 CLI 生成→真编译→ELF 反汇编三重验证，属环境限制非代码缺陷。Esc 关向导未写盘。

**留项**：P2/P3 的 IDE 内事实卡截图（待 GUI 环境稳定或用户实点）；真机启动无 SWM201 板，保留槽填 0 与 60M Flash 适应位的 ROM 行为需上板确认。

#### 6.6.38 v2.176 SWM211 勘察与首版定盘（2026-12-08）

**勘察实锤**（`Synwit.SWM32_DFP.2.0.0`，官方 `system_SWM211.c`/`SWM211.h`/`SWM211_port.h`/`SWM211_flash.c`/startup arm+gcc 逐句核对）：

1. **唯一型号 SWM211x8**：Flash 64K@0x0（IROM1=0x10000）、RAM 8K（IRAM1=0x2000）；pdsc 家族 Dclock=60M，描述 "running up to 90MHz"（PLL FBDIV 上限档）。compile@header 仍是 **SWM2X1.h 宏分派壳**（与 201 同坑）→ `regDeviceHeader="SWM211.h"`；与 SWM201 共用 `CSL/SWM2X1/`，门槛认头名 `SWM211.h` + 器件名前缀 SWM211（头名不同天然互斥）。
2. **时钟：官方默认 SYS_CLK_PLL = 60M**——HRC **12M**（HRCCR ON@0，DBL 不用；与 201 的 30/60M 双档完全不同）→ PLLInit：PLLCR.INSEL=1(HRC)、PLLDIV INDIV=3/FBDIV=30/OUTDIV=÷8（VCO=12/3×4×30=480M）、清 OFF、**while(!PLLLOCK)** 等 lock、OUTEN=1 → CLKDIVx_ON=1 → CLKSEL CLK=1(PLL)/SYS=0。FBDIV=45 档即 90M 上限，首版不碰。
3. **Flash 适应走 ROM IAP（与 201 直写 0x4004A010 完全不同）**：函数指针 `0x110004C1`（Thumb），调 `(param, 0x0B11FFAC)`；官方 `Flash_Param_at_xMHz`：<33M 与 <66M 同 0x89241（1WS 档）、≥66M 0x8A241（2WS）。官方顺序：切钟前先保守 `x=90`（0x8A241），切钟 update 后再按实际 60M 写 0x89241。
4. **SystemInit 官方全链**（照官方拆两半）：SystemInit 侧 = CLKEN0|=ANAC@25 → `BACKUP[3]>>29==5` 时写 `*(volatile uint32_t*)(&SYS->HRCCR + 8)` = `BACKUP[3] & ~(7u<<29)`（HRC trim 恢复，官方未命名保留寄存器，逐句照抄）；SystemClock_Config 侧 = flashParam(90) → PLL 切钟 → SystemCoreClockUpdate → flashParam(60) → FMC->CACHE CEN|CCLR → 7×NOP → CEN|CPEN → PORTB PULLD 清 10/11、PULLU 清 12/14 → PGACR VRTRIM/DATRIM 从 CHIPID[3] 低/高 16bit 各取 4bit。
5. **SystemCoreClockUpdate 分支表与 201 不同**：SYS@1=HRC 时恒 12M（无 DBL 分档）；CLK case0=LRC 32K / **case1=PLL**（=src/INDIV×FBDIV×4/(2<<(2−OUTDIV))，src=PLLCR.INSEL?12M:HSE——201 **没有** case 1）/ case3=HSE / case4=HRC 12M；CLKDIVx@1 → ÷8。
6. **UART 同 201 形状**：BAUD=((clk/baud)−1)/16（14bit@0，Msk 0x3FFF）+ FRAC=%16（@28），**无 BAUDEN**；TXIDLE@0、EN@9、DATA 收发合一、8N1 清 DATA9b/PARITY/STOP2b。**PA0=RX/PA1=TX func=3**（190=1、201=2、211=3，三代各不同）。
7. **GPIO 同 190/201 代**：ODR 电平/翻转、DIR、INEN、DATAPIN0..15 原子写；PORT FUNC0(n<8)/FUNC1(n≥8) 4bit/pin + INEN → 内联展开（不调 `PORT_Init`——190 同款链接坑）；端口只有 A/B/M（gpioPortRange "ABM"），PA5 存在 → LED=A5。
8. **时钟门控**：CLKEN0 GPIOA@0/GPIOB@1/GPIOM@4、UART0@6、ANAC@25；CLKEN1 只有 IOFILT/BTIMR/QEI（四源模板用不到）→ 单 CLKEN0 门控即可。
9. **启动向量**：官方 arm/gcc startup（**IAR 无 startup_SWM211.s**）槽 4..10/12..13 全 0、SVC@11、48 项（16 core+32 ext）——渲染器照 201 全 0 分支补 `device.startsWith("SWM211")`。

**定盘六条**：

| # | 决策 | 内容 |
|---|---|---|
| 1 | 档案 | `cm0-swm211` 四件套 `cm0_swm211_profile.{h,cpp}` + `cm0_swm211_clock.cpp` + `cm0_swm211_uart.cpp`；注册 20→21；evaluate 双路判定（头名 SWM211.h / 前缀 SWM211）；maxClock=90M（硬件上限，pdsc Dclock 60M 是官方默认档，门槛注释写明），首版目标 60M PLL |
| 2 | 时钟 | SystemInit 只做官方前半（ANAC + BACKUP[3] trim 恢复）；SystemClock_Config（main 调）= flashParam(90) 保守档 → switchTo12MHz → PLLInit → CLKSEL → SystemCoreClockUpdate → flashParam(60) → FMC Cache → PORTB pull 修正 → PGACR trim；flashParam 生成 ROM IAP 调用 `((int(*)(uint32_t,uint32_t))0x110004C1u)(param, 0x0B11FFACu)`，分支表照官方 |
| 3 | UART/GPIO | 照 201 四件套结构：BAUD+FRAC 无 BAUDEN、func=3、FUNC0/1 内联 + INEN、ODR 电平；渲染器加 swm211Style 与 190/201 并列钉住（ODR 分支） |
| 4 | 启动向量 | 渲染器 `device.startsWith("SWM211")` 照 201 槽 4..10/12..13 全 0 |
| 5 | 接线 | template_catalog swm211 分支（regDeviceHeader="SWM211.h"、extraHeaderDirs SWM2X1 两目录）、kProbe swm211→SWM211x8、CMakeLists 四源、build.ps1 reg-swm211（SWM211x8/swm211x8.elf/system_SWM211.h/LED A5）+ tplId 正则、CI 37→38、版本 2.176.0 |
| 6 | 测试 | test_core_profile makeCm0Swm211 + 六用例（身份/门槛/Flash0x0/时钟/GPIO/UART）+ 注册钉扎 21；test_renderer swm211StartupVector 槽全 0 + AIR001 锚；test_layering v176 守卫（regDeviceHeader、0x110004C1 IAP、PLLDIV/PLLLOCK、func=3、CI 38）；CLI 生成 SWM211x8 真编译 + objdump 槽实锤 + ELF Tag_CPU_name=6S-M；离线 exp `tools/swm211_exp/` 不进 git |

**风险留项**：真机无 SWM211 板——PLLLOCK 等待、IAP ROM 调用、BACKUP[3] trim 恢复、PGACR trim 的 ROM 行为均需上板确认；`(&SYS->HRCCR)+8` 是官方未命名保留寄存器，照抄不解读。

#### 6.6.39 v2.176 实现：SWM211 第四站落地（2026-12-08）

**实现**：domain 四件套 `cm0_swm211_profile.{h,cpp}` / `cm0_swm211_clock.cpp` / `cm0_swm211_uart.cpp`。官方默认 **60M PLL** 档（SWM32 家族首个 PLL 站）：HRC 12M → PLLInit（INSEL=HRC / INDIV=3 / FBDIV=30 / OUTDIV=÷8 / 清 OFF / **while(!PLLLOCK)** / OUTEN）→ CLKDIVx_ON=1 → CLKSEL CLK=1/SYS=0；SystemInit 拆两半——官方前半（CLKEN0|=ANAC@25 + `BACKUP[3]>>29==5` 时写 `(&SYS->HRCCR)+8` 恢复 HRC trim，官方未命名保留寄存器逐句照抄），SystemClock_Config（main 调）走官方后半顺序：flash_param(90) 保守 2WS → 切钟 → update → flash_param(实际 60) → FMC Cache CEN|CCLR→7×NOP→CEN|CPEN → PORTB PULLD/PULLU 修正 → PGACR VRTRIM/DATRIM 从 CHIPID[3]。**Flash 适应走 ROM IAP**（与 201 直写 0x4004A010 完全不同）：`((int(*)(uint32_t,uint32_t))0x110004C1u)(param, 0x0B11FFACu)`，官方三分支 <33M/<66M 同 0x89241、≥66M 0x8A241 逐句照抄。UART 同 201 形状（BAUD+FRAC 双段无使能位、TXIDLE@0、EN@9、DATA 收发合一）但 **PA0=RX/PA1=TX func=3**（190=1、201=2、211=3）；GPIO 同 190/201（ODR/DIR/INEN + FUNC0/1 4bit/pin 内联展开——190 同款链接坑：生成器四源链不到 SWM2X1_port.c）。evaluate 双路判定（头名 SWM211.h / 前缀 SWM211），maxClock=90M（硬件上限；pdsc Dclock=60M 是官方默认档）。

**接线**：档案注册 20→21、CMakeLists 四源、familyTraits swm211 分支 + regDeviceHeader="SWM211.h"（SWM2X1.h 宏分派壳同 201 坑）+ kProbe SWM211x8、渲染器 device.startsWith("SWM211") 槽全 0 分支 + swm211Style（与 190/201 并列钉住 ODR）、build.ps1 reg-swm211（SWM211x8/swm211x8.elf/system_SWM211.h/LED A5）+ tplId 正则、CI 37→38、版本 2.176.0；test_core_profile 六用例 + makeCm0Swm211 + 注册钉扎 21（含显式排除共用 CSL 的 SWM201）、test_renderer swm211StartupVectorZeros（槽序逐行 + 181/190/201/AIR001 零污染锚）、test_layering v176 守卫（regDeviceHeader 重定向、ROM IAP 0x110004C1、禁直写 0x4004A010、PLLDIV/PLLLOCK、func=3、BACKUP[3]+PGACR、CI 38）。

**排障两处（本站独有）**：① `systemClockSource` 首发 140 行超护栏（≤120 只许减不许增）→ 把 flash-param 与 PLLInit 两段发射拆成匿名命名空间独立函数（appendFlashParamEmission/appendPllInitEmission），主函数回到 120 行内；② 自踩 v2.170/v2.175 同款注释坑——v176 守卫断言 uart 源不含 `BAUDEN` 字面串，而文件头注释恰好写了它，改注释措辞（"190 头里有 @13 的波特率使能位宏，211 没有"）。另守卫首版误把 `SYS_PLLLOCK` 当位宏——211 头里 PLLLOCK 是 SYS 结构体成员（`SYS->PLLLOCK`），守卫改为成员写法。

**门禁**：ctest **27/27** + **38 组真编译**（新增 reg-swm211，ELF 40,640 B）+ release-size + host_sim 全分支，零回归（中途两轮修复后全绿：layering 90/90、core_profile 136/136、renderer 33/33）。CLI 生成 `SWM211x8` 工程真编译通过（**FLASH 6,503 B / 64 KB、RAM 461 B / 8 KB**，text 6503+data 120+bss 341），`objdump -s -j .text` 实锤：槽 0 SP=0x2000 0020（8K RAM 顶）、槽 1 Reset=0x149、**槽 4..10/12..13（偏移 0x10~0x28/0x30~0x34）全 0**、槽 11 SVC（0x2c）非零未错位、槽 14/15 PendSV/SysTick 在位；ELF `Tag_CPU_name=6S-M`（armv6-M soft-float）。离线实锤固化 `tools/swm211_exp/`（四源 + inc 头全集 + ELF/bin/ld + output.map + 官方 startup_official.s，不进 git）。

**装机冒烟（2026-12-08，PASS）**：`build.ps1 -Install` 部署 v2.176 DLL（6,396,416 B，16:46），构建与安装 SHA256 一致（DA35CD7D…91B6C6）。QtC 20.0.2 最大化主窗后走键盘通道（v2.174 成功条件复现）：向导 P2 扫 **26 包 / 27 系列 / 1888 器件**（第 21 档案注册未破坏索引）；搜索框直接键入 `SWM211` 一次命中——事实卡 **SWM211x8 / peri profile: cm0-swm211 / cortex-m0 / Flash 64KB@0x00000000 / RAM 8KB@0x20000000 / Core headers CSL/SWM2X1/…/SWM2X1.h / SVD SVD/SWM211.svd / Flash algorithms: 1**（跨系列搜索生效，"No match in the current series; searched across series"）。P3 默认值：**Register (REG)** ✓、Board Custom、HSE 8 MHz ✓、LED GPIOA / Pin 5 ✓；printf UART 下拉显示 USART1——**查明这是向导通用硬编码默认**（template_page.cpp 组合框固定 {"USART1","USART2","USART3"} + 全局设置默认值，从不出档案 plans；v2.174 日志 "printf USART0" 系记录笔误，190/201/211 同口径）；Stack 1KB/Heap 3KB 为 8K RAM 器件的向导默认（红字 "Stack+heap 4 KB exceeds 1/4 of RAM (2 KB)" 是合法告警）。截图 `​.workbuddy/shots/v2176_01~15`。Esc 关向导未写盘，随后关 QtC。本轮 GUI 通道比 v2.175 稳（窗口最大化 + 单次 Shift+Tab + 直接键入即命中，无需剪贴板）。

**留项**：真机无 SWM211 板（PLLLOCK 死等、ROM IAP、BACKUP[3]/PGACR trim 行为需上板确认）；90M FBDIV=45 档未开（首版固定官方默认 60M）。SWM32 家族余站：SWM260（共用 CSL/SWM260/，64M）视需求另开。

#### 6.6.40 v2.177 定盘：SWM260 第五站（M0 家族收官，2026-12-08）

**pdsc 实锤**：唯一型号 `SWM260xB`，Cortex-M0 **up to 64MHz**（Dclock=64M），Flash **128K@0x0** / RAM **8K@0x20000000**，SVD `SVD/SWM260.svd`，FLM 1 个。compile header=`SWM260.h` **独立自足**（非 SWM2X1.h 宏分派壳，无需 regDeviceHeader 重定向）。CSL 独立目录 `CSL/SWM260/`（DeviceSupport + SWM260_StdPeriph_Driver）。M0 家族至此 181/190/201/211/260 五站全。

**时钟（官方 system_SWM260.c）**：默认 **SYS_CLK_48MHz**（HRC DBL=1 → 48M，CLKSEL SYS=1）——非 PLL，比 211 简单一档。HRC 基频 24M、DBL 倍频到 48M。SystemInit 极简：`CLKEN0 |= ANAC` + switchTo48MHz + update——**无** 211 的 BACKUP[3] trim / PGACR / FMC Cache / PORTB 修正全套。PLL 存在（VCO = IN/INDIV×4×FBDIV，OUTDIV 编码 0/1/2=÷8/÷4/÷2，update 里 `2<<(2-PLL_OUT_DIV)`）但默认不走。**Flash 适应直写**（同 201 风格、非 211 ROM IAP）：update 末尾 `if(SystemCoreClock > 48000000) *((volatile uint32_t*)0x4004A010) |= (2<<16)`；默认 48M 不触发但 update 里照抄。CLKSEL 位：SYS@0（1=HRC 直连）、CLK_DIVx@1（÷8，需先 CLKDIVx_ON=1——260 特有开关注册）、CLK@2 3bit 分支表（0 LRC/1 PLL/2 XTAL_32K/3 XTAL/4 HRC）。

**UART0（与 201/211 差异最大）**：**引脚不在 PA0/PA1**！官方复用仅两组：`PORTD_PIN4_UART0_TX=1 / PORTD_PIN5_UART0_RX=1` 与 `PORTC_PIN13_UART0_TX=2 / PORTC_PIN14_UART0_RX=2`——选 **PORTD PIN4=TX/PIN5=RX func=1**（编号小）。PORT_Init 内联展开（PIN4<8 → FUNC0 n×4 位段 + INEN 置 1）。**BAUDEN@13 必须写 1**（同 190，异于 201/211）；**BAUD 14bit@0 无 FRAC 纯整数分频**（`BAUD = SystemCoreClock/16/baud - 1`，TXD/RXD 读位占 14/15）；CTRL EN@9、TXIDLE@0；DATA 收发合一（结构 DATA/CTRL/BAUD/FIFO/LINCR/CTSCR/RTSCR/CFG）。官方 UART_Init 顺序：CLKEN0|=UART0 → UART_Close（仅 `CTRL &= ~EN`）→ `CTRL |= BAUDEN` → 写 BAUD。UART0..3 走 CLKEN0、UART4 走 CLKEN1（双门控同 190，本站只用 CLKEN0）。

**GPIO/PORT**：GPIO_TypeDef 有 **ODR**（电平，同 190/201/211）+ DIR + INEN + DATAPIN0..15 原子位带（不用）；PORT_TypeDef FUNC0/FUNC1/PULLU/PULLD/INEN/OPEND；实例 GPIOA..GPIOD + PORTA..PORTD。LED 模板 GPIOA->ODR Pin5（swm260Style 与 190/201/211 并列）。

**启动向量**：arm/gcc startup 槽形一致且**同 SWM201/211**——槽 4..10 + 12..13 全 0、槽 11 SVC、槽 14/15 PendSV/SysTick、外设表从 UART0 起（48 槽 arm 版）。渲染器照 201 分支（device.startsWith("SWM260") 覆盖 table[2..8]+[10]/[11]）。

**实现口径**：cm0-swm260 档案，maxClock=64M（pdsc Dclock），Flash0x0 门槛 128K；四件套照 201 结构镜像，时钟走 48M HRC 档（无 PLL 发射、无 IAP），uart 走 PORTD func=1 + BAUDEN + 整数 BAUD（无 FRAC）。catalog 分支 extraHeaderDirs=CSL/SWM260 两目录、kProbe swm260→SWM260xB；CI 38→39；版本 2.177.0。

#### 6.6.41 v2.177 实现：SWM260 M0 收官站落地（2026-12-08）

**实现**：domain 四件套 `cm0_swm260_profile.{h,cpp}` / `cm0_swm260_clock.cpp` / `cm0_swm260_uart.cpp`。时钟走官方默认 **48M HRC DBL 档**（switchTo24/48MHz 双档，SystemInit 只做 CLKEN0 ANAC——无 211 的 BACKUP[3]/PGACR/FMC Cache/PLL 全套）；update 分支表 CLK@2 3bit（case 1=PLL 首版不走 default 兜底）+ **直写 0x4004A010 |= 2<<16** Flash 适应（同 201 风格，非 211 ROM IAP）。UART0 引脚**不在 PA0/PA1**（官方仅 PORTD PIN4=TX/PIN5=RX func=1、PORTC PIN13/14 func=2，选 PORTD func=1）——PORT_Init 内联展开 FUNC0（PIN4/PIN5<8）+ INEN；**BAUDEN@13 必须写 1**（官方 UART_Init 实锤，同 190 异于 201/211）+ **BAUD 无 FRAC 纯整数分频**（`SystemCoreClock/16/baud - 1`，TXD/RXD 读位占 14/15）；DATA 收发合一 + TXIDLE@0 轮询 + EN@9。GPIOA..D 四口（CLKEN0 @0..3，比 201 的 A/B/M 多 C/D），LED 走 ODR（swm260Style 与 190/201/211 并列）。启动向量槽 4..10/12..13 全 0（同 201/211 槽形）。

**接线**：档案注册 21→22、CMakeLists 四源、familyTraits swm260 分支（**CSL/SWM260 独立两目录补拷**，SWM260.h 自足非宏壳、regDeviceHeader 显式声明无害）+ kProbe SWM260xB、渲染器 device.startsWith("SWM260") 槽全 0 分支 + swm260Style、build.ps1 reg-swm260（SWM260xB/swm260xb.elf/system_SWM260.h/LED A5）+ tplId 正则、CI 38→39、版本 2.177.0；test_core_profile 六用例 + makeCm0Swm260（128K Flash 夹具）+ 注册钉扎 22（显式排除 181/190/201/211）、test_renderer swm260StartupVectorZeros（槽序逐行 + 181/190/201/211/AIR001 零污染锚）、test_layering v177 守卫（48M 档 + 直写 0x4004A010、禁 ROM IAP 0x110004C1、无 PLLInit/BACKUP/PGACR、PORTD func=1 注释锚 + BAUDEN 必须有、禁 UART_BAUD_FRAC、官方公式、CSL/SWM260 目录、CI 39）。

**排障一处**：v177 守卫首版断言 uart 源含字面 `PORTD->FUNC0`——但生成器里 PORTD 是运行时拼接（`portReg = "PORT" + portNum`），源码只有 `%1->FUNC%2` 占位符，守卫改用注释锚 `PORTD PIN4=TX/PIN5=RX func=1` + `| (1u << %3);` 占位符形式（v2.176 func=3 守卫同款）。另自纠一处 UartPlan 字段序笔误（txPin/rxPin 写反，201 实参顺序为 txPin 在前，端口字母映射 GPIOD→PORTD 正确）。

**门禁**：ctest **27/27** + **39 组真编译**（新增 reg-swm260）+ host_sim 全绿（中途 layering 一轮修复后 91/91）。CLI 生成 `SWM260xB` 工程真编译通过（**FLASH 6,079 B / 128 KB、RAM 461 B / 8 KB**，text 5959+data 120+bss 341），`objdump -s -j .text` 实锤：槽 0 SP=0x2000 2000（8K RAM 顶）、槽 1/2/3 Reset/NMI/HardFault=0x149、**槽 4..10（偏移 0x10~0x28）与 12..13（0x30~0x34）全 0**、槽 11 SVC（0x2c）非零未错位、槽 14/15 PendSV/SysTick 在位；ELF `Tag_CPU_name=6S-M`。生成代码实锤：LED 走 GPIOA->ODR Pin5、UART 配置在 syscalls.c（PORTD FUNC0 func=1 + BAUDEN + 整数 BAUD）。离线实锤固化 `tools/swm260_exp/`（四源 + inc 头全集 + ELF/bin/ld + output.map + 官方 startup_official.s，不进 git）。

**装机冒烟（2026-12-08，部分受限）**：`build.ps1 -Install` 部署 v2.177 DLL（6,443,008 B，18:17），构建与安装 SHA256 一致。QtC 20.0.2 启动后向导 P2 索引 **26 包 / 27 系列 / 1888 器件**（第 22 档案注册未破坏索引）。但本轮会话 GUI 注入通道对向导**搜索框与控件焦点完全免疫**（鼠标单击/双击落点经局部截图确认在搜索框内却无法建立焦点；Shift+Tab 焦点链只在按钮间循环；type/VK 单键/沙箱豁免均无效；重启 QtC 复现 v2.176 精确序列亦然——v2.176 同版本一次命中的通道本轮失效，与 v2.175 的 GUI 限制同型）。事实卡数据源已由 CLI 侧等价验证：cm0-swm260 档案 evaluate/uartPlans/时钟生成均被真编译与单测钉住。截图 `.workbuddy/shots/v2177_01~20`。关 QtC 未写盘。

**留项**：P2 事实卡（SWM260xB / cm0-swm260 / 128KB@0x0 / SWM260.svd）与 P3 默认值的 IDE 实点确认（待 GUI 环境恢复，通道同 v2.176）；真机无 SWM260 板（48M HRC 档行为、0x4004A010 直写分支、PORTD 复用需上板确认）。SWM32 家族 M0 五站全收；下一站 SWM320（CM4 无 FPU soft-float、官方默认 120M PLL、IAP_Flash_Param=0x11000681 四档、FUNMUX 通用引脚映射、PORT SEL 2bit+MUX 5bit 全新代际）。

#### 6.6.42 v2.178 定盘：SWM320 第六站（CM4 无 FPU，2026-12-08）

**pdsc 实锤**：两个型号——`SWM320xC`（Flash **256K**@0x0 / RAM 64K@0x20000000）与 `SWM320xE`（512K / 128K），FLM 共用 SWM320xE.FLM；SVD SWM320.svd；compile header=`SWM320.h` 独立自足。**Cortex-M4 Dfpu=0**（无 FPU！）→ 档案 processor：`cortex-m4 / soft / thumb/v7-m/nofp`（现有 cm4-f4/gd32f4/hc32f460 全 hard，SWM320 是首个 soft M4——不能复用既有 cm4 档案，新开 cm4-swm320）。CSL 独立目录 `CSL/SWM320/`。

**时钟（官方 system_SWM320.c）**：默认 **SYS_CLK_PLL = 120M**：HRC 20M → PLLInit（INSEL=HRC / IN_DIV=5 / FB_DIV=60 / OUT_DIV=÷8，VCO=20/5×4×60=480M? 官方公式 VCO=IN/INDIV×4×FBDIV=480M? ×OUTDIV 8 → 60M？——官方实算 20/5*4*60/8 = **120M**，VCO 区间 [600M,1200M] 注释与实参有出入，照抄官方实参）→ `PLLCR |= OUTEN` → CLKSEL LFCK=1（PLL）/SYS=0。CLKSEL 位代际全新：**LFCK@0**（0 LRC/1 PLL）、**HFCK@1**（0 HRC/1 XTAL）、**SYS@2**（0 LFCK/1 HFCK）；CLKDIV_SYS@0（÷2），无 CLKDIVx_ON 开关。SystemInit 官方全链：CLKEN |= ANAC@22 → **Flash_Param_at_xMHz(120) 保守** → switchCLK_PLL → CLKDIV_SYS=0 → update → 按实际频率再 Flash_Param（>80M=120 档 / >40M=80 / >30M=40 / else=30）。

**Flash 适应 ROM IAP（320 专属）**：`IAP_Flash_Param = (t)0x11000681`，**四档各参数**：30→(0x489, 0xabf41f25)、40→(0x489, 0xabf42929)、80→(0x489, 0xabf8524d)、120→(0x48a, 0xabfc7a6e)——无统一 flag（异于 211 的 0x0B11FFAC+三分支）。另有 IAP_Cache_Reset=0x11000601 / Flash_Erase=0x11000781 / Flash_Write=0x11000801。

**GPIO/PORT（全新代际）**：GPIO_TypeDef **首字段 DATA**（读写合一，同 SWM181 风格！）+ DIR + 中断寄存器——**无 ODR**（LED 走 DATA 读改写，渲染器需 swm320Style 归 181 的 DATA 分支而非 190/201/211/260 的 ODR 分支）。六口 **GPIOA/B/C/M/N/P**（CLKEN GPIOA@0/B@1/C@2/M@4/N@5/P@21）。**PORT 复用全新机制**：PORT 单例（PORT_TypeDef），每口 `PORTx_SEL` 2bit/pin（0 GPIO/1 模拟/2 数字 MUX/3 保留）+ `PORTx_MUX0/1` 5bit/pin（FUNMUX 通道号）；`PORT_Init(PORTx, n, func, digit_in_en)`：func≤99 直写 SEL、func>100 写 SEL=1 + MUX=func-100（**FUNMUX 通用映射**：`FUNMUX0_UART0_RXD=100 / FUNMUX1_UART0_TXD=100`，UART0 RXD/TXD 可映射任意引脚）——官方无固定 UART0 引脚，**约定 PA0=RX/PA1=TX（MUX 通道 0）**。

**UART**：结构 DATA/CTRL/BAUD/FIFO/LINCR/CTSCR/RTSCR；TXIDLE@0、EN@9、**BAUDEN@13 必须写 1**（官方 UART_Init：CLKEN → UART_Close（CTRL&=~EN）→ `CTRL |= BAUDEN` → BAUD）→ **BAUD 无 FRAC 纯整数**（`SystemCoreClock/16/baud - 1`，同 260 公式）；DATA9b@18/PARITY@19 3bit/STOP2b@22；DATA 收发合一。UART0..3 全在 CLKEN（UART0@11，单寄存器无 CLKEN1）。

**启动向量**：arm 版 82 DCD，系统段**标准 CM4 布局**（槽 4-6 MemManage/BusFault/UsageFault、槽 7-10 保留 0、SVC@11、DebugMon@12、槽 13=0、PendSV/SysTick）——**无需 renderer 专档系统槽**（走 cm4 默认分支）；外设从 GPIOA0..GPIOA5（每口 6 IRQ）起。gcc 版待实现时核对。

**实现口径**：cm4-swm320 档案（M4 无 FPU soft——首个 soft M4，processor runtimeDir 需真编译验证 thumb/v7-m/nofp）、maxClock=120M（Dclock）、Flash0x0 门槛 256K（xC 代表）；四件套照 260 结构镜像：clock 走 120M PLL 档（PLLInit + LFCK/SYS 切换 + IAP 四档 flash_param），uart 走 PA0/PA1 FUNMUX MUX 通道 0 + BAUDEN + 整数 BAUD，gpioInitLines 走 CLKEN + DIR；渲染器 swm320Style 归 **DATA 分支**（LED 电平/翻转 GPIOx->DATA 读改写）。catalog extraHeaderDirs=CSL/SWM320 两目录、kProbe swm320→SWM320xC；CI 39→40；版本 2.178.0。

#### 6.6.43 v2.178 实现：SWM320 首个 soft M4 站落地（2026-12-08）

**实现**：domain 四件套 `cm4_swm320_profile.{h,cpp}` / `cm4_swm320_clock.cpp` / `cm4_swm320_uart.cpp`。**multilib 实锤修正**：GCC 10.3 `-print-multi-directory` 实测 `-mcpu=cortex-m4 -mfloat-abi=soft` → **thumb/v7e-m/nofp**（非 v7-m；hard 才是 v7e-m+fp/hard）。时钟走官方默认 **120M PLL 档**：PLLInit（HRCCR DBL@0/OFF@1 位序反 M0 家族、PLLCR INSEL@1/OFF@2/OUTEN@0、**PLLDIV 全新位布局 FBDIV@0(9bit)/ADDIV@9/ADVCO@14/INDIV@16(5bit)/OUTDIV@24**，官方实参 5/60/÷8 → 120M + while(!PLLLOCK)）→ switchCLK_PLL（OUTEN → CLKSEL LFCK=1/SYS=0）；SystemInit 做 **SCB->VTOR 锚点 `&__MCUPACK_ACTIVE_BASE`**（M4 有重定位寄存器，与 M0 档案关键差异）+ CLKEN ANAC@22 + 保守 flash_param(120)；SystemClock_Config 官方四档（>80M=120 / >40M=80 / >30M=40 / else=30）。**Flash 适应 ROM IAP 四档**（0x11000681，30/40/80/120 每档独立参数对 0xabf41f25/0xabf42929/0xabf8524d/0xabfc7a6e——无统一 flag，异于 211 三分支）。UART：**FUNMUX 通用映射**（PORT 单例 `PORT->PORTA_SEL` 2bit/pin =1 + `PORT->PORTA_MUX0` 5bit/pin =0 通道 0 + `PORT->PORTA_INEN`，约定 PA0=RX/PA1=TX；**非 M0 家族 FUNC0/1 4bit/pin 机制**）+ BAUDEN@13 必须写 1 + 无 FRAC 整数 BAUD；UART0@11（CLKEN 单寄存器）。GPIO：**DATA 读写合一**（同 181 风格，无 ODR）+ DIR；六口 A/B/C/M/N/P。启动向量系统段标准 CM4 布局——**无需 renderer 专档系统槽**（走 cm4 默认分支），外设 GPIOA0..5 起每口 6 IRQ。

**接线**：档案注册 22→23、CMakeLists 四源、familyTraits swm320 分支（CSL/SWM320 两目录 + regDeviceHeader SWM320.h）+ kProbe SWM320xC、渲染器 **swm320Style 归 DATA 分支**（与 181 并列，守卫禁入 ODR 分支）、build.ps1 reg-swm320（SWM320xC/swm320xc.elf/system_SWM320.h/LED A0）+ tplId 正则、CI 39→40、版本 2.178.0；test_core_profile 六用例 + makeCm4Swm320（256K 夹具）+ 注册钉扎 23（显式排除 M0 五站 + F1/F4）、test_layering v178 守卫（120M PLL 实参、ROM IAP 四档 0x11000681 禁回灌 211/201 地址、FUNMUX PORT 单例、禁 FUNC0、BAUDEN 必须有、禁 FRAC、VTOR 锚点、swm320Style 禁入 ODR 分支、CI 40）。

**排障一处（第三次同款注释坑）**：v178 守卫断言 uart 源不含 `FUNC0` 字面串，而文件头注释写了 "FUNC0/1 4bit/pin"——改措辞 "4bit/pin 引脚功能寄存器"（v2.170 FMC_WS_PFEN / v2.175 BAUDEN / 本站 FUNC0 三犯，已属模式）。另自纠两处：PLLInit 初版按 211 位布局写 INDIV/FBDIV/OUTDIV 位段——实锤 320 位布局全新后重写；VTOR 初版漏 extern 声明与 & 取址——照 cm4-f4 档案口径改 `(uint32_t)&__MCUPACK_ACTIVE_BASE` + extern 链接脚本符号。

**门禁**：ctest **27/27** + **40 组真编译**（新增 reg-swm320）+ host_sim 全绿（layering 一轮修复后 92/92、core_profile 148/148）。CLI 生成 `SWM320xC` 工程真编译通过（**FLASH 6,284 B / 256 KB、RAM 460 B / 64 KB**，text 6164+data 120+bss 340），`objdump -s -j .text` 实锤：槽 0 SP=0x2000 1000（64K RAM 顶）、槽 1 Reset=0x149、槽 2..15 系统异常全为 Default_Handler 弱别名 0x129（标准 CM4 布局无专档槽，对位无错位）；ELF `Tag_CPU_name=7E-M`（v7E-M）且无 Tag_FP_arch——**soft-float M4 实锤**（与 hard 档案 ELF 的 Tag_FP_arch=VFPv3 形成对照）。生成代码实锤：LED 走 `LED_PORT->DATA` 读改写（main.c）、UART 走 `PORT->PORTA_SEL/MUX0/INEN`（syscalls.c）。离线实锤固化 `tools/swm320_exp/`（四源 + inc 头全集 + ELF/bin/ld + output.map + 官方 startup_official.s，不进 git）。

**装机冒烟（2026-12-08，收敛口径）**：`build.ps1 -Install` 部署 v2.178 DLL（6,495,744 B，19:05），构建与安装 SHA256 一致。QtC 20.0.2 启动 → 向导 P2 索引 **26 包 / 27 系列 / 1888 器件**（第 23 档案注册未破坏索引，插件加载正常）。搜索框注入不再尝试——本轮会话已实证 GUI 注入对向导搜索框/焦点免疫（v2.177 冒烟 20+ 次系统尝试：单击/双击落点经局部截图确认、Tab 链循环、type/VK 单键/沙箱豁免/重启 QtC 全部无效），事实卡数据源已由 CLI 侧等价验证（cm4-swm320 evaluate/uartPlans/时钟生成被真编译与 148 项单测钉住）。截图 `.workbuddy/shots/v2178_01`。关 QtC 未写盘。

**留项**：P2 事实卡（SWM320xC / cm4-swm320 / 256KB@0x0 / SWM320.svd）与 P3 默认值的 IDE 实点确认（待 GUI 环境恢复）；真机无 SWM320 板（120M PLL 锁定、ROM IAP 四档、FUNMUX 映射、VTOR 锚点行为需上板确认）；SWM320xE（512K/128K）型号 pdsc 有条目，档案 evaluate 双路已放行（首版代表器件 xC）。下一站 SWM341（CM33 **带 SP_FPU+DSP**——现有 cm33-l5/u5/h5 hard FPU 体系可直接对照）。

#### 6.6.44 SWM341（CM33）勘察评估——可实现，留下一轮实现（2026-12-08）

**pdsc 实锤**：唯一型号 `SWM341xE`，**Cortex-M33 + DSP + SP_FPU**（Ddsp=DSP / Dfpu=SP_FPU），up to 140MHz（Dclock=120M），Flash 512K@0x0 / RAM 64K，SVD SWM341.svd，头 SWM341.h 独立自足（CSL/SWM341/），startup 106 DCD。

**multilib 实锤（GCC 10.3）**：`-mcpu=cortex-m33 -mfloat-abi=hard` → **thumb/v8-m.main+fp/hard**（±nodsp 同目录，GCC 10.3 不分 DSP 变体）——与现有 cm33-l5/u5/h5 档案**完全相同的 runtimeDir**，processor 四件套可直接对照（fpv5-sp-d16 / hard）。无架构级障碍。

**寄存器形状（SWM341.h 实锤）**：混合代际——GPIO **有 ODR**（同 190/201/211/260 风格，非 320 的 DATA）；UART **有 BAUD+FRAC@28(4bit)**（同 201/211 风格，非 320 的整数分频）；无 FUNMUX 字样（引脚功能回固定复用代际：官方 SWM341_port.h `PORTA_PIN12_UART0_RX=1 / PORTA_PIN13_UART0_TX=1`，另有 PORTB 组）；时钟官方默认 SYS_CLK_PLL（120M，20M/2M5/40M/5M/XTAL/PLL/PLL_DIV8/32K 多档与 260/320 分支风格同族）。

**评估结论**：**可实现，无架构级障碍**——核与 multilib 走 cm33-l5/u5/h5 现成体系（hard FPU），寄存器形状走 M0 家族成熟模式（ODR LED 分支 + BAUD/FRAC 串口 + 固定复用引脚），工作量与 SWM320 站相当（四件套 + 接线 + CI 40→41 + 门禁 + 冒烟）。实现口径预判：cm33-swm341 档案、maxClock=140M（pdsc 描述上限；Dclock=120M 默认档）、kProbe swm341→SWM341xE、UART0 选 PORTA PIN12/PIN13 func=1。**留下一轮实现**（本轮无人值守已连推 v2.177/v2.178 两站；SW341 定盘细节——PLL 分频实参、Flash 适应机制、BACKUP/PGACR 是否存在——按惯例留到实现前专项勘察）。

#### 6.6.45 v2.179 实现：SWM341 首个 CM33 站落地（2026-12-09）

**实现前专项勘察（CSL/SWM341 官方源文件实锤，tools/swm32_probe）**：
- **PLL 源分歧**：官方 `system_SWM341.c` 的 `SYS_CLK = SYS_CLK_PLL`，但 `SYS_PLL_SRC = SYS_CLK_XTAL`（`__HSE=12MHz`），`IN_DIV=3 / FB_DIV=60 / OUT_DIV8` → 12/3×60×4/8 = 120MHz。生成器 hseHz 来自向导（默认 8M）且无板验证——照抄 XTAL 档会晶振不匹配导致 PLL 死等 → **本档改用内部 HRC 20M → IN5/FB60/OUT÷8 = 120M**（PLL 公式与 320 完全相同，VCO=960MHz 落 [600,1400] 合法区），hseHz 仅留痕。PLLDIV 位布局（FBDIV@0 9bit / INDIV@16 5bit / OUTDIV@24 2bit）与 320 同；PLLCR INSEL@1（0 XTAL/1 HRC）/ OFF@2 / OUTEN@0 / RST@3，PLLLOCK 是 SYS 结构成员。
- **Flash 适应全新代际**：`SWM341_flash.c` 实锤 ROM IAP **函数指针 `0x11000431`，三参数 `(cfg0, cfg1, flag=0x0B11FFAC)`**，五档：30→(0x8949,0x0FA1)、40→(0x8A49,0x14A9)、80→(0xD349,0x294A)、120→(0x11C89,0x3D6B)、150→(0x16589,0x4C74)。与 320（0x11000681 两参数四档）、211（0x110004C1 两参数）互斥。官方 SystemInit 先 150 保守 → switchToPLL → update → 按实际频率五档。
- **寄存器混合代际**：GPIO 有 ODR（同 190/201/211/260，非 320 的 DATA）；PORT 有 FUNC0/FUNC1 4bit/pin + INEN（固定复用，非 320 的 FUNMUX）；UART 有 BAUD@0(14bit)+FRAC@28(4bit)（官方 UART_Init：`((clk/baud)-1)/16` 与 `%16`）、**无 BAUDEN 位**（同 201/211，异于 190/260/320）；UART0 官方默认 PA12=RX func=1 / PA13=TX func=1（SWM341_port.h，异于 190/201/211 的 PA0/PA1、260 的 PD4/5）。端口时钟 CLKEN0 A@0/B@1/C@2/D@3/M@4/N@5，GPIOE 在 CLKEN1@0；UART0@6。
- **启动向量独家坑**：官方 startup_SWM341.s（arm/gcc 一致）核心段 UsageFault 后**槽 7/8/9/10/13 全 0（无 SecureFault）**——pdsc Dmpu=0 无 TrustZone。通用 CM33 分支（L5/U5/H5 用）槽7 是 SecureFault_Handler、槽8/9/10/13 是 Default_Handler，硬套会错位 → `coreVectorLayoutFor` 加 SWM341 device 专档覆盖五槽为 0，其它 CM33 站零影响。
- **内核/FPU**：pdsc Ddsp=DSP / Dfpu=SP_FPU / Dclock=120M；GCC 10.3 实测 `-mcpu=cortex-m33 -mfloat-abi=hard` → thumb/v8-m.main+fp/hard（±nodsp 同目录）——与 cm33-l5/u5/h5 完全同 runtimeDir（fpv5-sp-d16 / hard）。SWM341.h 自定 `__FPU_PRESENT=1/__DSP_PRESENT=1` 并 include core_cm33.h + system_SWM341.h。

**实现落地**：domain 四件套 `cm33_swm341_profile.{h,cpp}` / `cm33_swm341_clock.cpp` / `cm33_swm341_uart.cpp`（120M PLL 同 320 分频比 + ROM IAP 三参数五档 + VTOR/CPACR + 官方 SystemInit 尾部 PORTM/USBPHYCR；Uart0 PA12/13 func=1 + BAUD/FRAC + FUNC0/1 内联）。接线：档案注册 23→24、CMakeLists 四源、catalog 分支 + kProbe swm341→SWM341xE、渲染器 swm341Style 归 ODR 分支（与 190/201/211/260 并列、禁入 320 DATA 分支）、coreVectorLayoutFor 的 SWM341 五槽专档、build.ps1 reg-swm341 + tplId 正则、CI 40→41、版本 2.179.0。测试三件套：core_profile 六用例 + 注册钉扎 24、renderer 启动槽7 无 SecureFault + L5/U5 零污染、layering v179 守卫 + CI 计数 41。

**门禁/ELF 实锤**：`build.ps1 -Test` 全量门全绿——ctest **27/27**（layering 92/92、core_profile 148/148）、**41 组真交叉编译**（含 reg-swm341）、host_sim 全场景、release-size -Os 门禁。两轮排障：①首轮 layering 失败——`coreVectorLayoutFor` 因 SWM341 专档涨到 129 行超 120 行护栏 → 拆出 `cm33VectorLayout(device)` 助手（专档随助手走，本体重回护栏内）；②次轮 host_sim 段被宿主沙箱 safe-delete 对不存在 `run.err` fail-closed 拦截 → `Invoke-SimExe` 删除前加 `Test-Path` 判在（健壮性修复，非产品代码）。CLI 生成 SWM341xE 工程真编译通过（text 6307B / data 120B / bss 341B，Flash 512K@0x0 / RAM 64K@0x20000000），ELF 实锤 `tools/swm341_exp/swm341xe.elf`：**Tag_CPU_name=8-M.MAIN / Tag_CPU_arch=v8-M.mainline / Tag_FP_arch=FPv5/FP-D16 / Tag_ABI_VFP_args=VFP registers（hard）/ Tag_DSP_extension=Allowed**——CM33+DSP+SP_FPU 三特性全中，家族首个带 FPU 站坐实。`.isr_vector` 逐字节实锤：SP=0x120、Reset=0x155，槽7/8/9/10（0x1c/0x20/0x24/0x28）与槽13（0x34）全 0，SVC/DebugMon/PendSV/SysTick 未错位；SecureFault_Handler 仅为未引用弱符号（0x130）。离线 exp 固化 `tools/swm341_exp/`（不进 git）。

**装机冒烟（部分 PASS）**：v2.179 DLL（6,560,256B，SHA256=E7B1D6A4…C1C1C，构建/部署两侧一致）已落 QtC 20.0.2。无参数启动（`-noload` 会弹"选项需要参数"并退出，同前几轮记录），主窗正常加载插件（底部可见 MCU Serial / 编译输出插件面板），`Ctrl+Shift+N` 新建项目向导左侧**"MCU"类别可见**——证明第 24 档案注册未破坏向导链。但本会话 GUI 注入对向导控件**仍免疫**：鼠标点击（创建项目按钮/MCU 类别）、方向键、Shift+Tab、type-to-select 全部 ok 但 UI 无响应——与前两轮 v2.175/v2.177 同型环境限制，非代码缺陷（事实卡数据源已由 CLI 生成 + 六用例单测 + 41 组真编译 + ELF 四重验证）。截图 `.workbuddy/shots/v2179_01~11`。Esc 关向导未写盘，随后关 QtC。**IDE 内 P2 事实卡/P3 默认值实点留项**（待 GUI 稳定或用户实点）；真机无 SWM341 板（PLLLOCK 死等/ROM IAP 三参数五档/无 SecureFault 槽形的 ROM 行为需上板确认）。

**提交**：69f9542 feat + 6e4be2a docs，已推 origin/master。

### 6.7 IDE 集成点清单（20.0.2 版）
| 能力 | 接入点 | 备注 |
|---|---|---|
| 工程向导 | `Core::IWizardFactory` | 归类到“项目 → 裸机/Bare Metal” |
| 项目模型 | **不自定义**：直接交给 `CMakeProjectManager`（IDE 自带） | 见 §6.10：生成纯 CMake 工程即可；`registerProjectType` 只在 Run 配置挂不上时才补 |
| Kit | `ProjectExplorer::Kit` + GCC 编译器（`gcctoolchain.h`） | **插件不能 new 现成工具链**（`GccToolchainFactory` 未导出，见 §6.9）；P0 走“引导用户加一次 + 自动绑设备” |
| 构建执行 | 直接复用 `CMakeProjectManager` | 我们不重写构建流程，只生成正确的 CMake 工程 |
| 设备 | **自研 `DebugPreset`**（不建 `IDevice`）；确实需要设备面板时再包一层 `ProjectExplorer::IDevice` | §3.4 已实测：BareMetal 不可链接（零导出） |
| 调试 | `Debugger::debuggerRecipe()` + `DebuggerRunParameters`（`AttachToRemoteServer`） | D20 已定；见 §6.6.8 |
| 串口 | `SerialTerminal` | printf 观察 |
| 设置页 | `Core::IOptionsPage` | Pack 目录、工具链目录、默认后端、端口起始值 |
| 一键调试 | `Core::ActionManager` 注册工具栏动作 + Debugger 启动入口 | §6.6.3；失败回落到 SelfCheck |

---

### 6.8 Pack 商店与下载中心（不捆绑，在线获取）

> 定位：插件**只做索引、下载、校验、落库**，不内置任何 `.pack` 与工具链二进制。用户点一下就有官方最新版；下不动时能换加速线路，实在不行还能手动贴链接/选本地文件。

#### 6.8.1 数据源与优先级

| 优先级 | 数据源 | 用途 | 备注 |
|---|---|---|---|
| 1 | Keil 官方索引 `https://www.keil.com/pack/index.pidx` | 全量厂商 / Pack / 版本 / 官方下载 URL / 大小 / 日期 | 与 Keil 器件库同源，最权威；本地缓存 24h，可强制刷新 |
| 2 | 厂商官网 / GitHub Releases | 官方索引缺失、下架或版本过旧时补充 | 例如 ST 的 DFP、GigaDevice 的 pack 发布页 |
| 3 | 手动指定 | 用户粘贴 URL，或直接选本地 `.pack` 文件 | 离线/内网/私有镜像场景的兜底 |

“主动获取官网最新版本”的行为定义：进入商店页或点“检查更新”时拉索引 → 与本地已装版本比对 → 列表里标 “最新 / 可更新 / 已装”，并给出官方下载链接；**不自动覆盖已装版本**（避免破坏已有工程的可复现性）。

#### 6.8.2 下载流程与降级链

```
商店列表（厂商→系列→版本，含大小/日期/许可）
   │ 选择版本
   ▼
下载引擎（§6.8.6，可切换：Qt 原生 / aria2c）
   ├─ ① 官方 URL（index.pidx 提供）
   ├─ ② 加速前缀（GitHub 类镜像，可配置，默认关闭）
   ├─ ③ 系统代理 / 手填代理
   └─ ④ 手动链接 / 本地文件（任意一步都可切）
   ▼
校验：文件大小一致 → zip 可打开 → 含 .pdsc → pdsc 可解析 → 记录 sha256
   ▼
落库 packs/<vendor>/<pack>-<version>/ → 更新本地索引 → 向导立即可选
```

#### 6.8.3 落库、版本与冲突

- 目录：`packs/<vendor>/<pack_name>/<version>/`（版本目录并存，不覆盖）
- 同一芯片有多个 pack 版本时：**工程内锁版本**，向导默认“最新稳定版”，可下拉切换
- 已装标记：本地索引记录 `vendor / pack / version / sha256 / 安装时间 / 来源 URL`
- 删除/禁用：只影响本地索引，不动物理目录（可手动恢复）
- 更新提示：仅提示 + 给链接，更新动作由用户确认（避免静默改变工程依赖）

#### 6.8.4 工具链下载中心（D2 已定：不捆绑）

| 工具 | 最新版本获取方式 | 下载方式 | 兜底 |
|---|---|---|---|
| arm-none-eabi-gcc（xpack） | GitHub Releases API（`xpack-dev-tools/arm-none-eabi-gcc-xpack`） | 链接 / 插件内下载（Qt 或 aria2） | 手动 URL / 本地 zip（`tools/` 已有 10.3、12.3、15.2） |
| OpenOCD（xpack） | 同上（`openocd-xpack`） | 链接 / 插件内下载 | 手动 URL / 本地 zip（已有 0.12.0） |
| pyOCD | `pyocd-windows` 独立包（GitHub Releases） | 链接 / 插件内下载 | 手动 URL / 本地 zip（已有 0.46.1） |
| J-Link | SEGGER 官网下载页 | **仅链接**（官网要过许可页，禁止机器人直下） | 手动 URL |
| CMake / Ninja | 官网 / GitHub Releases | 链接 / 插件内下载 | 本地文件（`tools/` 已有） |
| aria2（可选下载器） | GitHub Releases（`aria2/aria2`） | 链接 / 插件内下载（约 5 MB） | 手动 URL / 本地文件；不可用时自动退回 Qt 原生 |

界面字段：工具名 / 检测到的本地版本 / 官方最新版本 / **下载按钮（可切 Qt·aria2）** / 打开官网链接 / “从本地文件安装” / “手动填 URL” / 状态（未装·可用·版本不匹配）。

**取不到联网数据时**（无网、API 限流、公司防火墙）：整页降级为“手动安装”模式，只展示本地检测结果 + 官方主页链接，不报错、不阻塞向导。

#### 6.8.5 商店的安全与合规底线

1. 只允许 `https`；域名不在已知厂商列表时必须二次确认并显示最终链接与大小。
2. 下载大小上限（默认 2 GB，可配）、zip-slip 防护、解压后必须能解析出 `.pdsc`，否则直接拒绝入库。
3. 每个包展示许可证/来源，首次安装需用户确认；不代替用户接受厂商协议。
4. 插件自身不重新分发任何 pack 或工具链二进制（只做“取回用户选择的东西”）。

#### 6.8.6 下载引擎：Qt 原生（默认）+ aria2（可选）

| 引擎 | 依赖 | 能力 | 默认 |
|---|---|---|---|
| **QtDownloader**（`QNetworkAccessManager`） | 零依赖，随 Qt 就有 | 单/双连接 Range 续传、超时重试、读系统代理、进度回调 | ✅ 默认 |
| **aria2c**（外部 exe） | 需 `aria2c.exe`（约 5 MB；下载中心可一键取官方 release，或用户在设置里指定已有路径） | `-x/-s` 多连接、**多源同一文件**（官方+镜像同时提交）、限速、RPC 实时进度 | 可选，按需开启 |

**什么时候切 aria2**：包 > 50 MB（Cube F1/F4 常 300~600 MB）、跨境弱网、单源老断 → 切 aria2 多源多连接；内网严格代理环境 → 保持 Qt 原生（走系统代理，少一个进程）。

**调用规范（必须遵守）**：

1. 优先 **RPC 模式**：`aria2c --enable-rpc --rpc-listen-port=<临时空闲端口> --rpc-secret=<随机>`，用 JSON-RPC `aria2.addUri` 把 **URL 数组**（官方 + 镜像）一次提交，`aria2.tellStatus` 轮询进度；完成后主动结束进程并关端口。
2. RPC 不可用（端口被占 / 被杀软拦 / 启动失败）→ 退化 CLI：`aria2c -x 8 -s 8 -c --dir=<目标目录> -o <文件名> --summary-interval=1 <url>`，解析摘要行取进度。
3. aria2 仍失败 → **自动退回 QtDownloader**，不向用户报“下载器故障”，只保留“下载失败”这一条可读错误。
4. 只允许 `https`；下载目录固定（`packs/cache` / `tools/sdk`）；**禁止把用户输入拼进命令行**，一律 `QProcess` 参数数组、URL 作为独立参数。
5. 不开启额外暴露面（不加 `--rpc-allow-origin-all`、不监听 0.0.0.0）；进程结束即释放端口。
6. 许可：aria2 为 **GPL-2.0** → 若随插件附带，需附许可证与源码获取方式（与 OpenOCD 同处理）；**默认不捆绑**，由用户自行获取或指定已有 `aria2c.exe`（约定路径 `tools\sdk\aria2\aria2c.exe`）。

#### 6.8.7 M69 分期规划（定盘）

> 一个 M69 拆两版走：v2.51 先把「索引→下载→校验→落库→可安装」的最小闭环打穿（Qt 原生下载器，能从 Keil 官方索引装上任何一个 pack），v2.52 再补速度与健壮性（加速前缀/镜像降级链、aria2 引擎）与工具链下载中心。**先闭环后加速**：闭环本身已经覆盖 6.8.1 优先级 1/3 两类数据源，内网/离线用户从第一天就有「手动 URL / 本地文件」兜底。

**M69-①（v2.51）核心链路**：

1. **pidx 索引解析** `src/infra/pack/pack_index.{h,cpp}`：`QXmlStreamReader` 解析 Keil `index.pidx` → vendor / pack / version / url / size / date（只取 `pdsc url` 引用的 vendor 目录声明，不拉全量 pdsc）；缓存 `<packsRoot>/store/index.pidx`，24h 新鲜度按 mtime 判定，刷新动作强制重下。
2. **Qt 原生下载器** `src/infra/net/pack_downloader.{h,cpp}`：`QNetworkAccessManager` 单连接（Range 续传留 M69-②）；**https-only 强制**；代理按 `NetworkOptions.proxyMode`（system / none / manual）映射；大小上限 2 GB（下载中实时累计，超限即断）；进度信号（已收字节/总字节）；超时重试 3 次；`NetworkOptions.offline` 时直接拒绝并报人话（「当前处于离线模式…」）。
3. **校验链**（§6.8.5 F.2 顺序）：文件大小 == 索引声明大小 → `PackArchive` 可打开 → `findPdsc` 找得到 → `PdscReader::parse` 可解析 → `QCryptographicHash::Sha256` 计算摘要。任一环节失败即拒绝入库，下载缓存文件删除。
4. **落库** `packs/<vendor>/<pack>/<version>/`：解压全部条目（版本目录并存**不覆盖**——目标版本目录已存在时直接报「该版本已安装」）；已装索引 `packs/store/installed.json`（字段 vendor / pack / version / sha256 / installedAt / url），`QSaveFile` 读改写。
5. **商店最小 UI** `src/ui/pack_store_dialog.{h,cpp}`：刷新 / 关键字过滤 / 树列表 vendor→pack→version（含大小、日期、状态列：已装·可更新·最新）/ 下载进度条 / 「手动 URL…」与「从本地文件安装…」两个兜底入口。安装根目录 = `settings.env().packRoots()` 第一个存在者，否则 `toolsRoot()/packs` 创建。
6. **向导接入**：P2 pack_device_page 加「在线下载…」按钮，装完刷新 pack 扫描列表。

**M69-②（v2.52）加速与健壮性**：

1. **镜像降级链 + 加速前缀**：`PackDownloader::download` 升级为候选 URL 列表（`downloadUrls`），按序尝试、全部失败才报错（错误串拼接各源失败原因）；加速前缀 = 对 `github.com` / `objects.githubusercontent.com` 的 URL 套用户配置前缀（`NetworkOptions.mirror` 从 "auto" 占位改为存前缀，空 = 关闭），商店与下载中心共用；设置页网络子页加「加速前缀」输入框。
2. **代理表单**：`NetworkOptions` 补 `proxyHost` / `proxyPort`，`proxyMode = manual` 时设置页显示 host/port 两行；`PackDownloader` 按 mode 映射 `QNetworkProxy`（system 保持默认、none → NoProxy、manual → HttpProxy(host, port)），修掉 v2.51 「manual 落 system」的欠账。
3. **双连接 Range 续传**：下载前 HEAD/首响应探测 `Accept-Ranges`，且总大小 ≥ 8 MB 时拆前后两半并行（各自 QNetworkReply + QSaveFile 分片），收齐后顺序合并；任一半失败整体退回单连接重走（不计为最终失败）。小文件与不支持 Range 的服务器走原单连接路径。
4. **aria2 RPC 引擎** `src/infra/net/aria2_downloader.{h,cpp}`：严格按 §6.8.6 调用规范——RPC 优先（`--enable-rpc --rpc-listen-port=<空闲端口> --rpc-secret=<随机>`，`aria2.addUri` 提交官方+镜像 URL 数组，`tellStatus` 轮询进度，完成即杀进程）；RPC 起不来退化 CLI（`-x 8 -s 8 -c`，解析摘要行）；aria2 整体失败回退 QtDownloader，用户只看到「下载失败」。引擎选择：`aria2Path` 可解析且包 > 50 MB 且未离线 → aria2，否则 Qt；进程一律 `QProcess` 参数数组，URL 不拼进命令行字符串；不开 `--rpc-allow-origin-all`、不监听 0.0.0.0。
5. **工具链下载中心 §6.8.4** `src/app/tool_catalog.{h,cpp}` + `src/ui/tool_center_dialog.{h,cpp}`：七工具清单（gcc/openocd/pyocd/jlink/cmake/ninja/aria2，xpack 走 GitHub Releases API 取最新版，J-Link 仅官网链接）；本地版本检测复用 `ToolchainProbe` / 目录约定；下载走第 1/4 条的降级链引擎，zip 解压进 `tools/sdk/`（复用 `PackArchive` 的 QZipReader 底座，含 zip-slip 防护）；取不到联网数据整页降级「手动安装」模式（本地检测 + 官网链接），不报错不阻塞。
6. **测试**：`test_packstore` 扩展（降级链多候选依次回退、加速前缀改写纯函数、代理映射、Range 分段合并走本地 HTTP 夹具）；新增 `test_toolcenter`（release JSON 解析、版本比较、zip 解压与 zip-slip 拒绝；aria2 真进程用例在 `aria2c.exe` 缺席时 QSKIP——插件默认不捆绑 GPL 组件）。

**M69-② 尾款（v2.53）收口**：

1. **统一引擎选择器** `src/infra/net/download_engine.{h,cpp}`：`chooseDownloadEngine(official, mirrorPrefix, expectedSize, aria2Path, toolsRoot, threshold)` 纯函数——把 v2.52 散在两处的引擎判定收成一个入口（aria2 判定：expectedSize ≥ 50MB **且** `resolveAria2Executable` 非空 → Aria2 并附解析出的可执行路径；否则 QtDownloader，其内部自带 ≥8MB 双连接升级；expectedSize < 0 = 未知大小一律 Qt）；返回值同时带 `candidateUrls` 改写好的降级链候选，调用方不再各自直调。PackStoreTask 在线下载与工具链下载中心 `downloadFile` 共用同一入口。
2. **mdwpack 类无器件包人话提示**：`PdscReader::parse` 不再把「0 器件」当解析错误（无 `<device>` 的 pdsc 是合法的驱动/中间件包，商店里存在）；安装用例照常落库但 `InstallPackOutcome.warning` = 「该包不含器件描述（驱动/中间件包），已安装但不会出现在器件向导的器件列表」，PackStoreTask 透传 warning、商店完成提示带出来（**不静默**）；本地 pack 扫描（PackLocator 状态列）与向导选包（scan_devices）同口径报「该包不含器件描述（驱动/中间件包）」；生成器 0 器件拦截改报人话。
3. **测试**：test_packstore 扩引擎选择纯函数用例（小包→Qt / 大包无 aria2→Qt / 大包+显式 aria2 路径→Aria2 / 未知大小→Qt / 前缀改写随 urls 返回）与无器件包安装用例（安装成功 + warning 带人话）；ctest 维持 16 组。

**M70-① 已装 pack 更新提示（v2.54）定盘**（§6.8.3 更新规则不变：仅提示 + 链接，更新动作由用户确认，绝不自动装）：

1. **对账用例** `src/app/use_cases/check_pack_updates.{h,cpp}`：`isNewerVersion(candidate, installed)` 纯函数——按 `.` 分段**数值**比较（2.10 > 2.9；缺段补 0，"2.4" == "2.4.0"；非数字段一律 false 防误报）；`checkPackUpdates(packsRoot)` 只吃**本地两份事实**对账——`InstalledPacks::load`（installed.json）× `PackIndexCache::load`（缓存 index.pidx），同一 vendor/pack 取已装最高版本，索引版本更新之 → `PackUpdate{vendor, pack, installedVersion, latestVersion, url, date}`（同 pack 多条索引取更高者）；**不碰网络**（无网可查、离线友好），无缓存/解析失败报人话「先打开 Pack 商店刷新一次」。`resolvePacksRoot(EnvironmentOptions)` 从 PackStoreDialog 提为公共自由函数（第一个存在的 packRoot → toolsRoot()/packs → ~/.mcupack/packs），商店与更新检查共用一份口径。
2. **提示 UI** `src/ui/pack_updates_dialog.{h,cpp}`：清单「vendor.pack：已装 x → 最新 y（日期）」+「打开 Pack 商店…」（PackStoreDialog 构造加 `initialFilter` 参数，把过滤框预设成首个更新项的 pack 名，商店打开即见目标行）+ 关闭；菜单「工具 → MCU Pack → 检查 Pack 更新…」（menu_actions 装配，与商店菜单动作同款）。
3. **测试**：test_packstore +3 例（`isNewerVersionComparesNumerically` 数值/缺段/非数字段；`checkUpdatesFlagsOutdatedPacks` 过期→恰好一条全字段、已最新不提示、索引没有的 pack 不提示；`checkUpdatesNeedsLocalFacts` 无缓存报错/无安装记录零更新）。

**M70-② 过期缓存提示（v2.55）定盘**（原「远期」行兑现）：不阻塞、不改变「在线过期自动重下」的既有行为，只是把「你在看过期数据」说清楚。① `PackIndexCache::ageMs()`（缓存 mtime 距今毫秒数，不存在 = -1）+ 纯函数 `formatCacheAge(ms)`（<1h→「X 分钟前」、<24h→「X 小时前」、≥24h→「X 天前」）进 `infra/pack/pack_index`；② PackStoreDialog 状态栏两处带出——离线+过期：「当前处于离线模式，显示的是 X 前的缓存索引…」；在线重下失败：「索引下载失败：…。当前显示的是 X 前的缓存索引，仍可『手动 URL…』…」（在线重下成功路径无需提示，索引已新）；③ 测试：test_packstore +2 例（`formatCacheAge` 纯函数边界；缓存文件 mtime 拨老后 `isFresh`=false 且 `ageMs`>24h——QFile::setFileTime 要写句柄，v2.51 实测坑复用）。

**v2.196 实现：CW32F030 与 N32G430 补齐 SPL 标准外设库模板（PY32F003/F040 仍 REG-only，2026-12-16）**
- 范围：v2.195 四家 REG-only 档案之后，本轮把两家官方 pack/官方库真正带固件库源码的家族升级为双模板（REG + SPL）；普冉 DFP 只含 CMSIS 设备头，官方 HAL/LL 不在 pack 内，F003/F040 继续只出 REG（生成 SPL 时明确拒绝）。
- 资源与 pack 事实：
  - N32G430：`tools/NSING.N32G430_DFP.1.1.1.pack` 本身带 `Device/Firmware/Peripherals/{inc,src}` 全套 NSING SPL + `Device/Include/n32g430_conf.h`，零改包直接出 SPL；生成的 `n32g430_conf.h` 由渲染器裁剪，`misc.c/h` 是裸名，`dbgmcu→dbg`。
  - CW32F030：官方 DFP 只有设备头（无库源码）；把官网 `CW32F030_StandardPeripheralLib_V2.2.zip` 的 `Libraries/{inc,src}` 合并进本地 `tools/WHXY.CW32F030_DFP.1.0.5.pack`（62 entries / 259,493 B，原包备份 `.official`），traits 指向 `splRoot=Libraries`；库无 conf 头，由渲染器生成 `cw32f030_conf.h`（先 base_types.h），串口号 `uart` 与 ST 的 `usart` 不同（新增 `ProjectRenderer::splUartStem`，模板要求资产与 conf include 同源）；外设词干映射 tim→gtim、iwdg→iwdt、wwdg→wwdt、dbgmcu→debug，CW32 无 misc 库（NVIC 走 CMSIS）。
- 代码改动：
  - `src/app/project_renderer.h/.cpp`：新增 `splUartStem()`；`splConfSource` 对 Whxy 输出 base_types.h 前置、按 splUartStem include、并跳过自身 assert_param 定义（CW32 base_types.h 无条件开 USE_FULL_ASSERT）。
  - 新增 `src/app/project_renderer_spl_v2196.cpp`：`splMainSourceWhxy`（RCC_AHBPeriphClk_Enable / RCC_APBPeriphClk_Enable1|2 / GPIO_Init / USART_Init(CW_UARTx) / 库函数按 USART_UclkFreq=SystemCoreClock 算 BRR；提供 assert_failed 空钩子）与 `splMainSourceNsing`（RCC_AHB/APBx_Peripheral_Clock_Enable / GPIO_Peripheral_Initialize / GPIO_AF5_USARTx / USART_Structure_Initializes + USART_Initializes + USART_Enable）；`splMainSource` 按 SplFlavor::Whxy/Nsing 分发；两个函数各自 <120 行（拆分独立 TU 守 800 行红线）。
  - `src/app/project_generator_assets.cpp`：SPL 必需 USART 源改用 `splUartStem`；`patchVendorSource` 转调新增 `src/app/project_generator_patch_v2196.cpp`（`patchCw32VendorSource` / `patchN32VendorSource`，只补生成副本不碰 pack）：CW32 库 .c 首个 include 前补 base_types.h、base_types.h 的 assert_param 改空断言消 -Wtype-limits、iwdt.c `void inline`→`inline void`、pwr.c `RegBack` 初值化为当前 CR0（消 -Wmaybe-uninitialized）；N32 can.c 未用 CANx / rtc.c 未用 temp / spi.c temp_vlue 只写不读三处告警清理。
  - `src/app/template_catalog_py32.cpp`：CW32/N32 traits 置 supportsSpl=true、SplFlavor::Whxy/Nsing、splRoot/splPrefix/splConfHeader；`template_catalog.h` 枚举加 Whxy/Nsing；`template_catalog_peripherals.cpp` 补两家外设词干映射与 misc 裸名/无 misc 分支。
  - CW32 兼容性关键点：SPL 编译全局定义 USE_STDPERIPH_DRIVER，合成 `system_cw32f030.h` 的 GPIOA/UART1 别名宏改为仅在 `!USE_STDPERIPH_DRIVER` 时输出（否则把厂商头 `APBRST2_f.UART1` 位域宏改坏）；`cm0_cw32f030_uart.cpp` 寄存器串口代码改直接写 `CW_GPIOx/CW_UARTx`（REG/SPL 两模板共用，不再依赖别名）；N32 合成 `system_n32g430.h` 补官方 `SYSCLK_FREQ_128M/64M/32M/39M` 宏（n32g430_rcc.c 引用）。
- 测试：`test_core_profile` CW32 断言更新为 CW_GPIOA/CW_UART1；`test_renderer` 新增 `v2196WhxyNsingSplMain`（两家 supportsSpl、main API/端口/conf include/assert_param 分支）。ctest 27/27 通过。
- e2e（gcc 12.3，`--warn-level all`，全部 0 warning）：
  - CW32F030C8 SPL 基础：text 13695 / data 116 / bss 341，UART2 变体 13707/116/341；REG 复测 5494/116/342。
  - N32G430C8L7 SPL 基础：text 6080 / data 116 / bss 340，USART2 同尺寸；REG 复测 5392/116/340。
  - 外设全集选择（CW32 adc,crc,dma,flash,i2c,iwdg,pwr,rtc,spi,tim,wwdg,dbgmcu；N32 adc,can,crc,dma,exti,flash,i2c,iwdg,pwr,rtc,spi,tim,wwdg,dbgmcu）均编译通过且 0 warning。
- 版本与交付：2.196.0；完整门禁 `build.ps1 -Test` 全绿（ctest 27/27、真编译矩阵 42 项 OK、8 项仿真 SIM OK + host_sim 通过）；dist `dist/McuPack-2.196.0-dist.zip`（43,943,172 B / 41.91 MB / 63 entries）；Qt Creator 20.0.2 已部署 `McuPack.dll`（SHA256 `FEBFEC3D334BC19BBE33C86EE4429742552B2CE48030EA7CEDE6A44949BE2ED8`，旧版备份 `.bak-2.195.0`）。

**v2.195 实现：同批补三家 —— 普冉 PY32F003/PY32F040、武汉芯源 CW32F030、国民技术 N32G430（均 REG-only，2026-12-16，已交付）**
- 资源获取（全部走官方/Keil 索引，入 `tools/` 不入 git）：
  - 普冉：复用 `tools/Puya.PY32F0xx_DFP.1.2.8.pack`（puyasemi 官网；同 pack 内含 py32f003x4/x6/x7/x8.h、py32f040x6/x8/x9/xB.h 及 C/E/EP 封装变体，system_py32f040.c 厂校 TRIM 两段字实盘）。
  - 武汉芯源：官网产品页文档列表 `whxy.com/uploads/files/20241111/CW32F030_StandardPeripheralLib_V2.2.zip`（8.46MB）内 `IdeSupport/MDK/WHXY.CW32F030_DFP.1.0.5.pack`（72KB）；另解包官方库 `Libraries/{inc,src}` 核对 rcc/gpio/uart/flash 实现（DFP 无库源码）。
  - 国民技术：Keil pidx 查得 NSING.N32G430_DFP 1.1.1，官网直链 `nsing.com.sg/public/uploads/armpacks/NSING.N32G430_DFP.1.1.1.pack`（323KB，器件 N32G430C8L7/C8Q7/K8L7/K8Q7/G8Q7/F8Q7/F8S7 等，M4F 128MHz；Device/Firmware/Peripherals 含全套 NSING SPL 源码头）。
- 新增档案 4 份（均为 `cm0/cw32f030`、`cm4/n32g430`、`cm0/py32f003`、`cm0/py32f040` 四件套，`core_profile.cpp` 各加一行注册；`template_catalog_py32.{h,cpp}` 加 `tryV2195Traits` 统一入口，`template_catalog.cpp` 的 `tryPy32f030Traits` 同行 `||` 调用、零增行；KProbe 表加 4 个 key→代表器件映射）：
  - **CW32F030（id `cm0-cw32f030`，M0+，64MHz，gpioPortRange=ABCF）**：寄存器全硬碰硬——`SYSCTRL`（CR0/CR1/HSI/PLL/AHBEN/APBEN1/APBEN2，写密钥 0x5A5A0000）、`GPIO`（DIR/OPENDRAIN/SPEED/PDR/PUR/ANALOG/AFRL/AFRH/ODR/TOG）、`UART`（CR1/CR2/BRRI/BRRF/ISR/TDR）、`FLASH`（CR2=0x5A5A0000|WAIT=1|FETCH|CACHE=0x5A5A0019）。时钟：HSI 48MHz÷6=8MHz（DIV=6，TRIM 0x12600 低 11 位）→ SYSCTRL->PLL（WAITCYCLE=16384，FREQOUT=4，MUL=8，FREQIN=1，SRC=HSI=3，即 0x7887）→ 64MHz；`SYSCTRL->CR0=0x5A5A0000|2`（SYSCLK=PLL，HCLK/PCLK÷1）。两处 0x20000u 限时（HSI stable / PLL stable）+ `g_mcupack_clock_failed` 降级 + 退回 HSI。串口 UART1 PA8/PA9 AF2（APBEN2），UART2 PA2/PA3 AF2（APBEN1）；PCLK 读 CR0.PCLKPRS(位3..4) 右移；BRRI=brr>>4、BRRF=brr&0xF（16 倍定点，官方 USART_Init 同款），CR1=TXEN|RXEN。DFP 的 device 头 include `system_cw32f030.h` 但 pack 只在 Device/Source 放实现 → 档案合成声明头，并在合成头里补 `GPIOx→CW_GPIOx`/`UARTx→CW_UARTx` 兼容别名（CW32 头把实例宏叫 CW_GPIOA/CW_UART1，通用模板按 GPIOA/UART1 写）。GPIO 初始化 `CW_SYSCTRL->AHBEN |= SYSCTRL_AHBEN_GPIOx_Msk` + ANALOG/DIR/OPENDRAIN/SPEED 位；LED main 走通用 ODR 分支无需改 mains.cpp。
  - **N32G430（id `cm4-n32g430`，M4F hard-float，128MHz，gpioPortRange=ABCD）**：`n32g430.h` 自带 `#define USE_STDPERIPH_DRIVER` → 必 include `n32g430_conf.h` → traits `extraHeaderDirs={"Device/Firmware/Peripherals/inc/"}` 补拷 20 个外设头；`overridesPackSystemHeader=true` 走合成 `system_n32g430.h`（声明 SystemCoreClock/SystemClockFrequency/System_Initializes/System_Clock_Frequency_Update，并加 `#define ODR POD` 兼容通用 LED main；实盘 n32g430.h 无 ODR 记号，安全）。时钟：HSI 8MHz → `RCC->PLLHSIPRE |= RCC_PLLHSIPRE_PLLHSIPRE`（HSI÷2）→ `CFG` 清 PLLSRC/PLLHSEPRES/PLLMULFCT 后 OR `RCC_CFG_PLLMULFCT32` → 128MHz；`FLASH->AC` 设 LATENCY_3|ICAHEN 并清 PRFTBFEN；AHB÷1/APB2÷2(64M)/APB1÷4(32M)（`RCC_CFG_APB2PRES_DIV2|RCC_CFG_APB1PRES_DIV4`）；SCLKSW=PLL 等 SCLKSTS_PLL；HSIRDF/PLLRDF/SCLKSTS 三处 0x20000u 限时 + 降级回 HSI。串口 USART1 PA9/PA10 AF5（APB2PCLKEN，APB2 64M），USART2 PA2/PA3 AF5（APB1PCLKEN，APB1 32M）；GPIO PMODE=10 + POTYPE=0 + AFL(pin<8)/AFH(pin≥8) 4bit + PUPD 上拉；BRCF=((pclk+baud/2)/baud)（16bit 定点，SPL 公式同款）；CTRL1=UEN|TXEN|RXEN；PCLK 按 `(RCC->CFG>>11或8)&7` 运行期换算。GPIO 初始化 `RCC->AHBPCLKEN |= RCC_AHBPCLKEN_IOPxEN` + PMODE/POTYPE；LED 通过 ODR→POD 别名走通用分支。
  - **PY32F003（id `cm0-py32f003`，M0+，HSI 24MHz 固定档，maxClockHz=24MHz，gpioPortRange=ABF）**：器件头无 PLL 控制位（RCC_CR 无 PLLON），时钟树固定 HSI 24MHz（HSI_FS=4，TRIM 0x1fff0f04 低 13 位），FLASH 清 LATENCY=0WS，CFGR 清 HPRE/PPRE/SW，HSIRDY 单处 0x20000u 限时 + 降级 8MHz；DFP 把该子系列标称 48MHz，evaluate 按系列上限 48MHz 拦 >48M（MCU-E005）以免误拒 pdsc 器件，实际生成提示/时钟为 24MHz（注释已说明）；串口/GPIO/头合成同 PY32F030 布局（USART1 PA9/PA10 AF1，USART2 PA2/PA3 AF4）。
  - **PY32F040（id `cm0-py32f040`，M0+，48MHz，gpioPortRange=ABF）**：器件名 PY32F040x6..xB / Cx / Ex / EPxB 同名小写设备头；时钟 HSI 24MHz（HSI_FS=4，TRIM=0x1fff3208 低 16 位 | 0x1fff3348<<16，官方 system_py32f040.c 同款）→ PLLCFGR 清 PLLSRC/PLLMUL 后 OR `RCC_PLLCFGR_PLLSRC_HSI`（PLLMUL=00×2，官方 pllMulValue[4]={2,3,2,2}）→ 48MHz；FLASH LATENCY=1WS；HSIRDY/PLLRDY/SWS 三处 0x20000u 限时 + 降级回 HSI；串口/GPIO 同 F030 布局。
- 测试：test_core_profile 新增 `cm0py32f003IdentityClock24M` / `cm0py32f040IdentityClock48M` / `cm0cw32f030IdentityClock64M` / `cm4n32g430IdentityClock128M`，并登记 `catalogSelectsByDevice` 的 ids 名单与 forDevice 四路认领断言；SPL 模板四家均明确拒绝（exit 3）。
- e2e（gcc 12.3 真编译，4 家 REG 与 --printf-uart 变体全部 0 warning）：
  - `N32G430C8L7`：FLASH 5412B/64KB，RAM 436B/16KB，text 5392/data 116/bss 340；USART2 变体同尺寸。
  - `CW32F030C8`：FLASH 5516B/64KB，RAM 436B/8KB，text 5494/data 116/bss 342；UART2 变体同尺寸。
  - `PY32F003x8`：FLASH 5496B/64KB，RAM 436B/8KB，text 5474/data 116/bss 342；USART2 变体 5458/116/342。
  - `PY32F040Cx8`：FLASH 5604B/64KB，RAM 436B/8KB，text 5583/data 116/bss 341；USART2 变体 5567/116/341。
- 门禁与交付：ctest 27/27 + build.ps1 交叉编译矩阵全绿（42 项真编译 OK + 8 项仿真 SIM OK）+ host_sim SIM OK；版本 2.195.0；dist `dist/McuPack-2.195.0-dist.zip`（43,927,615 B / 41.89 MB / 63 entries）；Qt Creator 20.0.2 已部署 `McuPack.dll`（SHA256 `CC64B6391BE17D27A546101400AE9DEE0F026003E8A00836B0134EEC385F7B18`，旧版备份 `.bak-2.194.0`）。

**v2.194 实现：PY32F030 接入（普冉 Puya PY32F0xx，Cortex-M0+，48 MHz，REG-only，2026-12-16，已交付）**
- 依据：Keil Packs 索引实盘 `Puya.PY32F0xx_DFP` 1.2.8（`https://www.puyasemi.com/uploadfiles/Puya.PY32F0xx_DFP.1.2.8.pack`，7.7 MB，148 条，14 个器件/PY32F0xx 全系），器件头在**新式布局** `Drivers/CMSIS/Device/PY32F0xx/Include/`（`py32f0xx.h` 分发头 + `py32f030x4/x6/x7/x8.h` 器件头 + `system_py32f0xx.h` + 其它子系列头），MDK 模板与启动在 `MDK/`。**pack 只有 CMSIS 头/启动/模板，不含 HAL/LL 外设库 .c/.h**（LL 在独立的 HAL_Driver 包，不在 DFP 里）→ REG-only，`supportsSpl=false`，SPL 模板明确拒绝（exit 3 提示改寄存器/LL/HAL）。官方包不入 git，留 `tools/Puya.PY32F0xx_DFP.1.2.8.pack`。
- 器件：`PY32F030x4/x6/x7/x8`（pdsc Dname 带 x 占位；x8=64K Flash/8K RAM），Cortex-M0+，标称上限 48 MHz（pdsc Dfamily Dclock=48M）。只认领 `PY32F030*` 且第 9 字符为 x 的 pdsc 器件名（兼容 x4..x8 对应各自设备头 `py32f030xN.h`）；同 pack 的 PY32F002/003/021/031/032/040/071/072 寄存器/时钟树不同，`tryPy32f030Traits` 不认领（evaluate 也不匹配），报 MCU-E005 仅针对 >48 MHz。
- 寄存器事实：ST F0 同代布局——GPIO `MODER/OTYPER/OSPEEDR/PUPDR/IDR/ODR/BSRR/AFR[2]/BRR`；USART 经典 `SR/DR/BRR/CR1..CR3/GTPR`；RCC `CR/ICSCR/CFGR/PLLCFGR/ECSCR/IOPENR/AHBENR/APBENR1/APBENR2/CCIPR`；FLASH `ACR`（LATENCY 仅 1 bit）；DBGMCU `CR.DBG_STOP`、`APBFZ1`（IWDG/WWDG_STOP）。仅 GPIOA/GPIOB/GPIOF 三端口（`IOPENR` 也只有 A/B/F 位）→ gpioPortRange=ABF。USART1 时钟在 `APBENR2_USART1EN`、USART2 在 `APBENR1_USART2EN`；只有一个 APB 分频 `PPRE`（CFGR 位 12..14）。
- 时钟方案：PY32F030 的 PLL 倍频**固定 ×2**（`PLLCFGR` 只有 `PLLSRC` 一个位），HSI 档位表 `HSIFreqTable[8]={4,8,16,22.12,24,24,24,24}`（复位 SystemInit 设 FS=1=8 MHz）。档案取 **HSI 24 MHz（`ICSCR.HSI_FS=4` + 厂校 TRIM `0x1fff0f04` 低 13 位）× PLL 固定 ×2 = 48 MHz**（官方 `LL_PLL_ConfigSystemClock_HSI` 同路径，不依赖外部晶振，hseHz 参数保留但不使用）。`>24 MHz` 先置 `FLASH->ACR LATENCY=1`（官方 `LL_SetFlashLatency`：24<HCLK≤48→1WS），`PLLCFGR.PLLSRC=0`（HSI），开 PLL 等 PLLRDY，清 `HPRE/PPRE` 为 ÷1，`CFGR.SW=PLL(2)`（`RCC_CFGR_SW_1`）等 `SWS==RCC_CFGR_SWS_PLL`。结构对齐 M56：HSIRDY/PLLRDY/SWS 三处各 `0x20000u` 限时；任一超时置 `g_mcupack_clock_failed=1`、关 PLL、SW 回 HSI、HSI_FS 回 1（8 MHz）、`SystemCoreClock=8000000u` 返回；`SystemCoreClockUpdate` 尊重降级标志。`SystemInit` 设 `SCB->VTOR=&__MCUPACK_ACTIVE_BASE`（M65）+ DBGMCU 冻结位（M48）。
- 家族特征：`template_catalog_py32.{h,cpp}` 新增 `tryPy32f030Traits`（key `py32f030`，deviceHeader=regDeviceHeader=`py32f030xN.h`（由 pdsc 名小写推导），systemHeader=`system_py32f0xx.h`，supportsSpl=false，splPrefix=`py32f0xx_`，splConfHeader=`py32f0xx_hal_conf.h`）；设备头在 `Drivers/CMSIS/...` 新式布局，`collectPackHeaderEntries` 走第二分支拷 pdsc 分发头 + define 推导；REG 重定向头 `py32f030x8.h` 命中兜底按 basename 全 pack 搜索补拷。py32f030xN.h 直接 include `core_cm0plus.h` + `system_py32f0xx.h`，**system 头不在 Device/Include 批量拷贝里** → 档案 `systemHeaderSource` 合成纯声明版 `system_py32f0xx.h`（`extern uint32_t SystemCoreClock/SystemInit/SystemCoreClockUpdate`，与 Air001 同模式，生成器给 WARN 提示但可编译）。py32f030xN.h 自足不 include HAL/conf。
- 串口：数据手册表 4-4 端口 A 复用映射实盘——USART1 TX=PA9/RX=PA10 AF1（`AFR[1]` 对应 pin9/10 的 shift 4/8），USART2 TX=PA2/RX=PA3 AF4（`AFR[0]` shift 8/12）。`uartPlans` 两个方案，`onApb1=false`（单 APB，PCLK 读 `(RCC->CFGR>>12)&7` 位 12..14，非法值 4..7 右移 ppre-3），BRR 为整数近似 `(pclk+baud/2)/baud`，CR1=`UE|TE|RE`；RX 加 PUPDR 上拉。GPIO LED 走 `IOPENR` + MODER/OTYPER，电平/翻转 generic ST 分支（ODR/BSRR）无需改 mains.cpp。
- 档案：`src/domain/cm0_py32f030_{profile.h,profile.cpp,clock.cpp,uart.cpp}`（id `cm0-py32f030`，48 MHz，M0+ `thumb/v6-m/nofp`，floatAbi=soft，gpioPortRange=ABF，复用 cm4_f4_pins.h 的 MODER/AFR 行构造）；core_profile.cpp 注册；template_catalog.cpp 加 include + `tryPy32f030Traits` 调用 + `py32f030→PY32F030x8` 映射（保持 800 行护栏：删两处空行顶账）。
- 测试：test_core_profile 新增 `cm0py32f030IdentityClock48M`（身份/内核/评估门含 x6 认领、PY32F003 拒绝、>48M MCU-E005/GPIO MODER 位域/串口引脚 AF 与 APBENR 时钟和 CFGR PPRE 读法/时钟三处 0x20000u 限时 + 无 HSE + FLASH 1WS + PLLSRC 清位 + SW/SWS/DBGMCU/合成头声明）并登记进 `catalogSelectsByDevice` ids 名单与 forDevice 断言。
- e2e（gcc 12.3 真编译，全部 0 warning）：`PY32F030x8` REG text **5558** / data 116 / bss 342（elf `py32f030x8.elf`，31 个中断向量）；`--printf-uart USART2` text 5542 / data 116 / bss 342；`PY32F030x6` text 5558 / data 116 / bss 342；SPL 模板被拒 exit=3（提示 PY32F030 暂无标准外设库模板，改寄存器模板）。
- 门禁：ctest 27/27 + build.ps1 交叉编译矩阵全绿（42 项真编译 OK + 8 项仿真 SIM OK）+ host_sim SIM OK；版本 2.194.0；dist 重建 `McuPack-2.194.0-dist.zip`；本机 Qt Creator 20.0.2 已部署。

**v2.193 实现：CH32F203 接入（沁恒 WCH32F20x 1.0.3，仅 F203 子系列，REG + SPL，2026-12-16，已交付）**
- 依据：沁恒官网 CH32F20xEVT.ZIP（v2.7，57.77 MB，relationFiles api 查得 id=364，直链 `https://file.wch.cn/download/file?id=364`）内单包 `EVT/PUB/Keil.WCH32F2xx_DFP.1.0.3.pack`（1.37 MB，120 条，11 个器件 CH32F203C6/K8/C8/CB/RB/RC/VC、F205RB、F207VC、F208RB/WB，含 Device/Include/ch32f20x.h 415 KB + system_ch32f20x.h + 全套 StdPeriph；官方包不入 git，留 `tools/Keil.WCH32F2xx_DFP.1.0.3.pack`）。
- 器件：dname CH32F203C6/K8/C8/CB/RB/RC/VC（Cortex-M3 144 MHz；C8=64K/20K）。**只接入 CH32F203 子系列**：F205/F207（D8C PLL2/EXTEN 编码）、F208（D8W HSE=32 MHz 晶振）与默认 D6 不兼容，evaluate 认领后仍明确返回 MCU-E005「CH32F20x 当前只接入 CH32F203 子系列…F205/F207/F208…」拒绝生成（gen 退出码 3）。
- 寄存器事实：与 CH32F103 同方言——RCC CTLR/CFGR0/APB2PCENR/APB1PCENR、GPIO CFGLR/CFGHR/OUTDR、USART STATR/DATAR/BRR/CTLR1；RCC_IOPAEN..D（A~D）、USART1EN/2EN 有、**RCC_USART3EN 仍漏定义**（值 0x40000）。PLL 编码（D6/D8 分支）：×2..×18 的 raw=(mul-2)（×18→raw=15，SystemCoreClockUpdate 把 17 映回 18）→ 8 MHz 写 `(15u<<18)`，12 MHz 写 `(10u<<18)`，PLLSRC=HSE、PLLXTPRE_HSE(bit17=0)、PPRE1=DIV2、PPRE2=DIV1、HPRE=DIV1；**官方 SystemInit 不碰 FLASH->ACTLR**（头也无对应位宏），时钟代码不写 ACTLR；带限时等待 + `g_mcupack_clock_failed` 三处降级，7 MHz 停 HSI。
- 家族特征：`template_catalog_ch32.{h,cpp}` 新增 `tryCh32f20xTraits`（key ch32f203，header ch32f20x.h，system system_ch32f20x.h，prefix ch32f20x_，conf ch32f20x_conf.h，SPL Flavor=St，splRoot Device/StdPeriph_Driver）；官方 system 头已是 `extern uint32_t SystemCoreClock` 与生成代码一致，**不设** overridesPackSystemHeader，无需合成头。ch32f20x.h 末尾无条件 include conf，HSE_VALUE 固定 8 MHz，沿用 ch32f103 两处既有分支（assets.cpp REG 空壳 conf 条件、renderer.cpp splConfSource `#undef HSE_VALUE` 重定义条件）扩为 `ch32f103 || ch32f203`；mains.cpp ch32Style 分支按 `profile.id().contains("ch32")` 已自动覆盖；sysTick/SysTick_Config 同 ST。DBGMCU 位宏缺失，systemClockSource 不进 DBGMCU 冻结位，仅 SCB->VTOR。
- 档案：`src/domain/cm3_ch32f203_{profile.h,profile.cpp,clock.cpp,uart.cpp}`（id `cm3-ch32f203`，144 MHz，gpioPortRange=ABCD，3 个 USART plan，USART3 寄存器代码写字面量 0x40000、SPL 走 RCC_APB1Periph_USART3）；core_profile.cpp 注册；template_catalog.cpp 加调用与 `ch32f203→CH32F203C8` 映射（保持 800 行红线，删 include 区一空行抵 +1 调用行）。
- 测试：test_core_profile 新增 `cm3ch32f203IdentityClock144M`（身份/评估门含 F207 拒绝错误检查/时钟 8M×18 与 12M×12、7M 停 HSI/GPIO/三串口）并登记进 `catalogSelectsByDevice` 名单 + forDevice 断言。
- e2e（gcc 12.3 真编译）：CH32F203C8 REG exit 0、**warning 0**，text 5034 / data 116 / bss 342；SPL exit 0、**warning 0**，text 5674 / data 136 / bss 342；`--printf-uart USART3` 两模板同样 0 warning（REG 5050/116/342，SPL 5702/136/342）；`--device CH32F207VC` 生成被拒 exit=3。
- 门禁：ctest 27/27 + build.ps1 交叉编译矩阵全绿（42 项真编译 OK + 8 项仿真 SIM OK）+ host_sim SIM OK；版本 2.193.0；dist 重建 `McuPack-2.193.0-dist.zip`；本机 Qt Creator 20.0.2 已部署。

**v2.192 实现：CH32F103 接入（沁恒 WCH，REG + SPL，2026-12-16，已交付）**
- 依据：沁恒官网 CH32F103EVT.ZIP（v2.6，17.48 MB）内的 `Keil.WCH32F1xx_DFP.1.0.2.pack`（1.37 MB，自带 Device/Include/ch32f10x.h + system_ch32f10x.h + 25 个 CH32F10x StdPeriph 模块 inc/src，**单包即可用，无需合并**；官方包不入 git，仅留 `tools/Keil.WCH32F1xx_DFP.1.0.2.pack`）。下载要点：新官网是 SPA，api1/downloadFile 恒报「请刷新页面后再重试」，真实下载直链是详情页按钮的 `https://file.wch.cn/download/file?id=299`（内置浏览器读 href 后直下成功）。
- 器件：3 个 Dname = CH32F103C6（32K Flash/10K RAM, IRAM 0x2800）、CH32F103C8、CH32F103R8（64K/20K），Cortex-M3，主频 72 MHz（官方 SetSysClockTo72_HSE：HSE 8 MHz ×9）。
- 寄存器事实（器件头 + system_ch32f10x.c 实盘）：WCH 自有寄存器命名——RCC 是 CTLR/CFGR0/APB2PCENR/APB1PCENR（非 ST 的 CR/CFGR/APB2ENR），FLASH 是 ACTLR，GPIO 是 CFGLR/CFGHR/OUTDR（CNF/MODE 4bit 布局同 ST CRL/CRH），USART 是 STATR/DATAR/BRR/CTLR1；位定义 `RCC_IOPAEN..RCC_IOPDEN`（A~D 四口）、`RCC_USART1EN/2EN`（**器件头漏定义 RCC_USART3EN**，值同 RCC_APB1Periph_USART3=0x40000，寄存器代码写字面量、SPL 常量走 ch32f10x_rcc.h 的 RCC_APB1Periph_USART3）；HSE 起振失败退回 HSI 8M，PLL×9（PLLMULL=(mul-2)<<18，×9→7<<18，清掩码 0x003FFFF0）、PPRE1=÷2、FLASH LATENCY=2 + PRFTBE；GPIO 时钟 `RCC->APB2PCENR |= RCC_IOPxEN`；串口同 ST F103 脚位（USART1 PA9/10@APB2、USART2 PA2/3@APB1、USART3 PB10/11@APB1），RX 上拉输入 mode=0x8 + OUTDR 置 1。
- 标准外设库 API 与 ST 同形（RCC_APB2PeriphClockCmd / GPIO_Init / USART_Init / USART_Cmd）→ `SplFlavor::St`；前缀 `ch32f10x_`，splRoot `Device/StdPeriph_Driver`，conf 头 `ch32f10x_conf.h`。坑 1：器件头 ch32f10x.h 末尾**无条件** `#include "ch32f10x_conf.h"`（REG 也必须给空壳 conf，不拷库头）；坑 2：头里把 HSE_VALUE 固定写成 8000000（无 #ifndef）→ SPL 生成 conf 里 `#undef HSE_VALUE` 后按请求 hseHz 重定义，官方 RCC_GetClocksFreq/USART_Init 波特率才准；坑 3：官方 system_ch32f10x.h 声明 `extern unsigned int SystemCoreClock` 与生成代码 `uint32_t`（ARM GCC 为 long unsigned int）冲突 → 家族特征置 `overridesPackSystemHeader=true`，用档案 `systemHeaderSource()` 合成 uint32_t 声明头。
- 档案：`src/domain/cm3_ch32f103_{profile.h,profile.cpp,clock.cpp,uart.cpp}`（id `cm3-ch32f103`，72 MHz，gpioPortRange=ABCD，3 个 USART plan）。evaluate 三路认领：器件头 basename=ch32f10x.h / packName 含 WCH32F1xx / 器件名以 CH32F103 开头，>72 MHz 报 MCU-E005；时钟带限时等待 + `g_mcupack_clock_failed` 三处降级（HSE/PLL/SWS 超时写回 HSI，倍频按晶振整除算 mul-2 编码，7M 等不能整除的晶振直接停 HSI 8M）。
- 家族特征：`src/app/template_catalog_ch32.{h,cpp}` 的 `tryCh32Traits` 独立 TU（template_catalog.cpp 800 行红线：加 include 与调用行靠删两处空行抵净增 0，`ch32f103→CH32F103C8` 映射追加到同行）。
- 生成器侧三处小改：① `project_generator_assets.cpp` 给 ch32f103 写 REG 空壳 conf（`__CH32F10x_CONF_H`，因器件头无条件 include conf）；② `project_renderer.cpp` 的 `splConfSource` 给 ch32f103 加 `#undef HSE_VALUE` + 按 hseHz 重定义；③ `project_renderer_mains.cpp` 给 ch32 风格 LED 电平/翻转走 `LED_PORT->OUTDR`（寄存器名不是 ODR）。
- 测试：test_core_profile 新增 `cm3ch32f103IdentityClock72M`（身份/评估门含 CH32V 拒绝/时钟 8M×9 与 12M×6、7M 停 HSI/GPIO CFGHR/三串口含 USART3 字面量 0x40000）并登记进 `catalogSelectsByDevice` 名单 + forDevice 断言。
- e2e（gcc 12.3 真编译）：CH32F103C8 REG exit 0、**warning 0**，size text 5074 / data 116 / bss 342；SPL exit 0、**warning 0**，text 5610 / data 136 / bss 342；`--printf-uart USART3` REG 5090/116/342、SPL 5638/136/342 同样 0 warning；CH32F103C6 REG 5074/116/342 0 warning，ld RAM = 0x2800 与 pdsc 一致。
- 门禁：ctest 27/27 + build.ps1 交叉编译矩阵全绿（50 项真编译/仿真通过）+ host_sim SIM OK；版本 2.192.0；dist 重建 `McuPack-2.192.0-dist.zip`；本机 Qt Creator 20.0.2 已部署。

**v2.191 实现：HK32F103xxxxA 接入（航顺 Hangshun，REG + SPL，2026-12-16，已交付）**
- 依据：航顺新官网 hsxp-hk.com 公开资料 API（/api/materials/public-summary?includeHistory=true）筛出的 X8XB Keil 资料包 V1.0.9 内 `HKMicroChip.HK32F103xxxxA_DFP.1.0.1.pack`（pdsc 只有 CMSIS/startup/FLM/SVD、**无 compile 节点、无设备头与库源码**）+ 官方 `Libraries.zip`（CMSIS 头 + HK32F103xxxxA_StdPeriphDriver 24 模块 + USB 驱动）。按 .gitignore 约定官方包不入 git，合并后的 `tools/HKMicroChip.HK32F103xxxxA_DFP.1.0.1.pack` 仅留在本机 tools/（构建脚本 `.workbuddy/hk32_probe/build_hk_pack.py`）。
- 合并 pack 做法（原文件内容一律不改）：原 39 条全保留；新增 `Device/Include/{hk32f103xxxxa.h,hk32f103xxxxa_def.h,system_hk32f103xxxxa.h}`（官方 conf 不放包内，REG/SPL 两模板 conf 由生成器渲染）+ `Device/StdPeriph_Driver/inc|src/hk32f103xxxxa_*.{h,c}`（24 模块，小写 inc/src 与 collectSplAssets 约定一致）；pdsc 给 16 个 `<device>` 的 `<debug/>` 后补 `<compile header="Device/Include/hk32f103xxxxa.h"/>`（否则 compileHeader 空 → 缺资产拦截）。
- 器件：16 个 Dname = HK32F103{R,V}{C,D,E}…与带 A 后缀的 8XB/TCU 等（Dclock 96 MHz，RAM 20K，F103CBT6A=128K/20K）。
- 寄存器事实（官方 system_hk32f103xxxxa.c `SetSysClockTo96_HSE8M_PLL` + 器件头实盘）：器件头是 bit-mask 宏风格（`RCC_CFGR_PLLMULL_Pos=18`/`_Mask`），无 ST 的 `RCC_CFGR_PLLMULL12` 等常量 → 时钟按位值字面量写：HSE 8M、`FLASH->ACR = FLASH_ACR_PRFTBE | 4`（官方 `FLASH_Latency_4`）、HPRE=÷1、PPRE2=÷1、PPRE1=÷2(2u<<8)、PLLSRC=HSE(1u<<16)、PLLXTPRE=0、PLLMULL=(mul-2)u<<18（×12 → 10u<<18 = 0x280000，与官方 `RCC_CFGR_PLLMULL12` 同值）、PLLXTPRE/HPRE 清掩码 0x003FFFF0；PLL 输入经 CFGR2 PREDIV(默认 0)、倍频高位 CFGR4 PLLMULH/PPSS 默认值；GPIO 同 ST F103（CRL/CRH 4bit/脚，APB2ENR IOPAEN~IOPEEN，仅 A~E 五口）；USART1/2/3 同 ST 脚位（PA9/10、PA2/3、PB10/11）与 SR/DR/BRR/CR1 寄存器；库 API 是 ST 风格（RCC_APB2PeriphClockCmd/GPIO_Init/USART_Init）→ `SplFlavor::St`。
- 档案：`src/domain/cm3_hk32f103a_{profile.h,profile.cpp,clock.cpp,uart.cpp}`（id `cm3-hk32f103a`，96 MHz，gpioPortRange=ABCDE）。evaluate 三路认领：器件头 basename=hk32f103xxxxa.h、packName 含 HK32F103xxxxA、或器件名 HK32F103* 且以 A 结尾（旧 HK32F103 非 A 的 RCT6 等与新版同名，不能只看前缀），>96 MHz 报 MCU-E005；时钟带限时等待 + `g_mcupack_clock_failed` 三处降级（HSE/PLL/SWS 超时写回 HSI，倍频按晶振整除算 mul-2 编码，7M 等不能整除的晶振直接停在 HSI 8M）。
- 家族特征：`src/app/template_catalog_hk32.{h,cpp}` 的 `tryHk32Traits` 独立 TU（template_catalog.cpp 卡在 800 行红线：并掉两处 `return f;` 换行后净增 0 行，include/try 调用/`hk32f103a→HK32F103CBT6A` 映射三行就地插入）。
- 生成器侧三处小改：① REG 模板 `project_generator_assets.cpp` 给 hk32f103a 写空壳 conf（器件头无条件 include conf，REG 不拷库头，只给 HSE/HSI/HSE_STARTUP_TIMEOUT 常量）；② SPL 版 `splConfSource` 在 hk32f103a 时补晶振常量（HSE_VALUE 按请求 hseHz、HSI/HSI28M/HSI56M/LSE/LSI/EXTCLK）、官方库外设基址（PERIPH_BASE/PERIPH_BB_BASE/APB1/2/AHB 等——gpio.h 的 AFIO_BASE 吃它）、并 `#include "hk32f103xxxxa.h"`（官方 .c 直接 include 外设头 → 外设头只 include conf，不 include 器件头会缺 USART_TypeDef）。
- 测试：test_core_profile 新增 `cm3hk32f103aIdentityClock96M`（身份/评估门含旧非 A 拒绝/时钟 8M×12 与 12M×8、7M 停 HSI/GPIO/三串口与 APB1 ppre1 读法）并登记进 `catalogSelectsByDevice` 名单 + forDevice 断言。
- e2e（gcc 12.3 真编译，HK32F103CBT6A）：REG exit 0、**warning 0**，FLASH 5144 B / RAM 436 B；SPL exit 0、**warning 0**，FLASH 5956 B / RAM 464 B（48 文件：3 个库 .c + 生成 conf + 库头）。
- 门禁：ctest 27/27 + build.ps1 交叉编译矩阵全绿；版本 2.191.0；dist 重建 `McuPack-2.191.0-dist.zip`；本机 Qt Creator 20.0.2 已部署。

**v2.190 实现：MM32F103x8xB 接入（MindMotion，REG-only，2026-12-16，已交付）**
- 依据：官方 DFP `MindMotion.MM32F103x8xB_DFP.1.4.8.pack`（下载自 mindmotion.com.cn/Download/MDK_KEIL，已存 tools/）。包内 62 条：**只有 CMSIS 设备头（compile@header 是分发壳 HAL_device.h → 同目录 MM32F103x8xB.h）+ 官方 system 源 + SVD，不含标准外设库源码**（HAL_conf.h 也不随包，且只在 `USE_STDPERIPH_DRIVER` 下 include）→ `supportsSpl=false`，SPL 模板报「MM32F103 系列暂不支持标准外设库（SPL）模板：该 pack 不带库源码」并提示改 REG；LL/HAL 由 cubeDeviceDefine 推不出自动拒绝。
- 器件：pdsc 8 个 Dname（RBT/CBT/KBT/KBU 128K、R8T/C8T/K8T/K8U 64K），Dclock 96 MHz，RAM 20K，define=MM32F103CBT；REG 重定向 `regDeviceHeader=MM32F103x8xB.h`（按 basename 从全 pack 补拷，同 Air001 先例），HAL_device.h 照旧随批量拷（无害）。
- 寄存器事实（DFP 头 + UM_MM32F103xx Ver1.69 第 6/20 章实盘）：GPIO 同 ST F103（CRL/CRH 每脚 4 位、APB2ENR IOPxEN A~G）；**PLL 不在 CFGR，在 CR[31:26] PLLDN(=N-1)/CR[22:20] PLLDM(=M-1)，F_CLKO=F_REFIN×N/M**，96 MHz = HSE 8 MHz × 12（CR|=0x2C000000，与官方 SetSysClockTo96 同值）、FLASH 3 等待周期、APB1=DIV2（48 MHz）；**UART 是 MM32 自有外设**（TDR/RDR/CSR/ISR/IER/ICR/GCR/CCR/BRR/FRA@0..0x24），f_baud=f_PCLK/(16×UARTDIV)、UARTDIV=BRR+FRA/16 → div16=round(pclk/baud)、BRR=div16>>4、FRA=div16&0xF；GCR UARTEN@0/TXEN@4/RXEN@3；CCR CHAR=11(0x30) 8N1；发送等 CSR.TXBUF_EMPTY@3 后写 TDR。UART1=PA9/PA10@APB2ENR@14、UART2=PA2/PA3@APB1ENR@17、UART3=PB10/PB11@APB1ENR@18。
- 档案：`src/domain/cm3_mm32f103_{profile.h,profile.cpp,clock.cpp,uart.cpp}`（cm3-mm32f103），evaluate 按「名字前缀 MM32F103 且容量位(索引9)∈{8,B}」或器件头=mm32f103x8xb.h 认领（xC/xE 等其它 DFP 子族与 MM32L 不归本档案），>96 MHz 报 MCU-E005；时钟带限时等待 + g_mcupack_clock_failed 三处降级（HSE/PLL/SWS 超时写回 HSI）；串口 APB1 方案读 CFGR.PPRE1 实际位算 pclk。
- 家族特征：`src/app/template_catalog_mm32.{h,cpp}` 的 `tryMm32Traits` 独立 TU（加进 template_catalog.cpp 后到 817 行 > noGiantFiles 800 红线，与 AT32 同法拆 TU；主文件压回 799 行，不往基线加条目）+ `traitsForFamilyKey` 映射 `mm32f103→MM32F103C8T`。
- 测试：test_core_profile 新增 `cm3mm32f103IdentityClock96M`（身份/评估门/时钟 8M×12 与 12M×8/GPIO/三串口）并登记进 `catalogSelectsByDevice` 与 forDevice 断言。
- e2e（gcc 12.3 真编译，MM32F103CBT）：REG exit 0、**warning 0**，FLASH 5096 B / RAM 436 B；`syscalls.c` 实核 `UART1->BRR/FRA/CCR/GCR` + `UART_CSR_TXBUF_EMPTY`/`TDR`，`system_clock.c` 实核 `((uint32_t)11u << 26)`；SPL 模板正确拒绝（exit 3）。
- 门禁：ctest 27/27 + build.ps1 交叉编译矩阵全绿；版本 2.190.0；dist 重建（`McuPack-2.190.0-dist.zip`，41.82 MB/63 entries）；本机 Qt Creator 20.0.2 已部署（Hash 5823B7D1… 一致）。

**v2.189.3 补丁：GD32F10x enet 头静态声明收敛（2026-12-15，用户选定方案 A，已交付）**
- 复验发现的 18 条良性告警（SPL 12/REG 6，源头同一处）：GigaDevice F10x DFP 2.0.3 的 gd32f10x_enet.h 在头内声明 static 的 enet_default_init/enet_delay，定义在未被 SPL 裁剪集编译的 enet.c → 每个包含该头的 TU 一对 -Wunused-function。实测 __attribute__((unused)) 对"声明 static 从未定义"无效（gcc 12.3）。
- 方案 A（用户选定）：生成侧**双文件成对**去 static——头 2 行声明 + enet.c 2 处定义（3010/3075），与厂商自家 enet_initpara_reset（头/源均非 static）风格对齐；成对修改保证用户手拷原版 enet.c 时不会出现 "static declaration follows non-static" 冲突。pack 原文不动。
- 接线：patchVendorSource 扩展 gd32f10x_enet.h/.c 两个分支 + 挂到三个头拷贝出口（SPL inc、Device/Include 批量、重定向兜底）——此前 patch 只覆盖 SPL .c 源。
- 护栏连带：新增的三处 patch 调用把 `copyPackDeviceHeaders` 顶到 125 行（>120 红线，test_layering noGiantFunctions 红灯）→ 把 v2.79 的「额外头目录补拷」整块抽成文件内静态函数 `appendExtraHeaderDirHeaders(RenderCtx&, bool splConfTaken)`（基线只许减不许增，不往 layering_baseline.json 加条目），语义与三处注释随迁。
- e2e（gcc 12.3 真编译）：GD32F103C8 SPL text 5954B / RAM 436B、REG text 5214B / RAM 436B，**两组 warning 均为 0**（原 SPL 12 + REG 6 全消）；生成头实核 `gd32f10x_enet.h` 两行为 `void enet_default_init(void);` / `void enet_delay(uint32_t ncount);`。
- 门禁：ctest 27/27（含 layering）+ build.ps1 交叉编译矩阵全绿；版本 2.189.3；dist zip 重建（`McuPack-2.189.3-dist.zip`，41.81MB/63 entries）。本机 20.0.2 **待部署**——安装时 Qt Creator 正持有 `lib\qtcreator\plugins\McuPack.dll`（进程占用，Copy-Item 报 IOException），关掉 IDE 后重跑 `build.ps1 -Install` 即可。

**v2.189.2 附带复验：GD32F10x / GD32F30x 同流程 e2e（2026-12-15，发布审核同标准，已交付）**
- 同一流程重生成四组：GD32F103C8 SPL/REG（M3）与 GD32F303CC SPL/REG（M4F hard-float fpv4-sp-d16），gcc 12.3 真编译退出码全 0。
- 时钟编码官方头核验：四组生成的 system_clock.c 全用厂商固件库宏（RCU_AHB_CKSYS_DIV1/APB2_CKAHB_DIV1/APB1_CKAHB_DIV2 + F10x RCU_PLL_MUL27=PLLMF_4|PLLMF(10)→108M、F30x RCU_PLL_MUL30=PLLMF_4|PLLMF(13)→120M，PREDV0=HXTAL÷2），宏值逐条对照 pack 官方 gd32f1x0/f30x_rcu.h 一致——官方宏由厂商头保证，无 AT32 手拆位域类风险。
- 尺寸（FLASH=text+data / RAM=data+bss）：F103C8 SPL 6070B/RAM 458B、REG 5330B/RAM 458B；F303CC SPL 6540B/RAM 456B、REG 5748B/RAM 456B。与 v2.188 记录差 20~22B 系当时测量口径差异（v2.188 后 GD 生成代码零改动，非回归）。
- 已知良性厂商瑕疵：GigaDevice F10x DFP 的 gd32f10x_enet.h 在头内声明 static 的 enet_delay/enet_default_init（定义在未裁剪进构建的 enet.c，gcc -Wunused-function 告警 6+6 条，SPL/REG 各半）；enet.c 内同为 static 定义，去掉头的 static 反会在编 enet.c 时报"static declaration follows non-static"——不动 pack 原文、不引入条件 patch，记录在案即可。F30x 四组零警告。

**v2.189.2 补丁：AT32F403 APB 分频非法编码修正（2026-12-15，发布前全面审核发现，已交付）**
- 审核对照 pack 官方头（at32f403_crm.h）逐枚举复核：`CRM_APB1_DIV_2 = 0x04`、`CRM_APB2_DIV_2 = 0x04`（3 位字段合法编码只有 0x00/0x04/0x05/0x06/0x07），而生成的 system_clock.c 写 `apb1div/apb2div = 0x3u`——枚举外非法值，真编译查不出（运行期 APB 实际分频未定义，UART BRR 全错）。
- 修复：cm4_at32f403_clock.cpp 生成文本 `0x3u → 0x4u`（apb1/apb2 两处）+ 注释标注官方枚举值与修正说明；uart 侧 `pclk = SystemCoreClock/2` 意图不变，随分频修正自然归位。
- 同标准复核其余三家时钟编码：GD32F10x/F30x 用官方固件库宏（RCU_APB1_CKAHB_DIV2/RCU_AHB_CKSYS_DIV2/RCU_PLL_MUL27 等，厂商头保证）、AIR32F103 用 ST 库宏（RCC_CFGR_PPRE1_DIV2）——全部安全，仅 AT32 手拆位域踩坑。
- e2e：ctest 27/27 + host_sim 全 PASS。修复后四组复验：mcupack_gen 重生成 AT32F403RCT6 SPL（FLASH 6372B / RAM 456B）与 REG（FLASH 5716B / RAM 456B）gcc 12.3 真编译零警告，两份生成 system_clock.c 均确认 `apb1/apb2div = 0x4u`。版本 2.189.2；dist zip 重建；本机 20.0.2 已部署。

**v2.189.1 补丁：AIR32F103 flash 外设恢复（2026-12-15，用户 air32f103 资料复核，已交付）**
- 复核用户资料（air32f103 目录）：DFP 1.1.6 与 tools/ 同款；数据手册/寄存器手册/LuatOS 留作后续深度对照（档案 72MHz/E005 豁免 216M 标称 v2.187 已定盘）。
- 厂商 bug 实锤：air32f10x_flash.c 的 __GNUC__ 分支 `asm("FLAGLABLE")` 缺冒号（同文件 __ICCARM__/__clang__ 分支都带），gcc bad instruction。
- 修复：pack 原文不动，**生成工程侧修正**——collectSplAssets 写入时 patchVendorSource 把该行替换为 `asm("FLAGLABLE:")`（pack 文件永远不碰）；splStem 撤销 air32f103+flash 隐藏（v2.187 的规避），flash 恢复可选。
- 连带修复：splConfSource 的 At 分支把完整文件名当词干重拼前缀 → air32f10x_air32f10x_flash.h 双前缀——extraHeaders 按**完整文件名** include，宏名剥 splPrefix 后取大写。
- e2e（gcc12.3）：AIR32F103CB SPL 带 flash 外设真编译通过（FLASH 5720B / RAM 456B）；ctest 27/27。
- 版本 2.189.1；dist zip 重建；本机 20.0.2 已部署。

**v2.189 实现：AT32F403 接入（2026-12-15，用户 AIR32F103.7z 实为 AT32F403 资料包，已交付）**
- 资料实锤：7z 内 Keil5 AddOn 的 ArteryTek.AT32F403_DFP 2.1.6 自带 Device/Firmware/Peripherals 全套 at32f403_* 固件库；另有官方固件库 V2.1.4（时钟模板/clock.c 参考）。
- 档案 cm4-at32f403：Cortex-M4F（hard-float + fpv4-sp-d16 显式 FPU）、200 MHz = HEXT 8M/2×50（pllmult 枚举值 49，寄存器 pllmult_l/h 按 crm_pll_config 拆位）、GT72MHZ、APB1/2=÷2（100M 官方上限）、AHB 官方三步切（div8→div2→div1）。29→30 档案。
- 新 SplFlavor::At（AT32 自有 API：crm_*(confirm_state)/gpio_init 结构体/usart_init 四参）；SPL main 渲染 splMainSourceAt；外设词干映射 rcc→crm、tim→tmr、exti→exint、iwdg→wdt、wwdg→wwdt、bkp→bpr、pwr→pwc、fsmc→xmc、dbgmcu→debug。
- 四个生成器坑（e2e 实锤）：① Artery pdsc Dname 带前导 '-'（-AT32F403RCT6）→ pdsc_reader 规范化掉前导杠，否则 traits 判定落空 + 工程名被判非法；② at32f403.h 无条件 include conf 且 conf 在 Device/Include → extraHeaderDirs 补拷两目录，SPL 场景 conf 由渲染版接管（拷贝链跳过同名防"重复的输出路径"）；③ 官方 system 头 #define SystemCoreClock system_core_clock 与生成代码类型冲突（uint32_t=unsigned long vs unsigned int）→ FamilyTraits.overridesPackSystemHeader 接管（pack 原版跳过，合成兼容头：官方命名与 CMSIS 命名并存）；④ SPL 源整段 #ifdef <STEM>_MODULE_ENABLED 门控 + crm.c 引用 HEXT_VALUE → 渲染 conf 对每头先 define 宏 + 补时钟值宏（splConfSource 加 hseHz 参数）。splClockStem 抽公共 helper（三处三目链同源，collectSplAssets 压回 114 行）。
- e2e（gcc 12.3 真编译）：AT32F403RCT6 SPL 6276B / REG 5620B（RAM 436B），全绿；ctest 27/27。
- 版本 2.189.0；dist zip 重建；本机 20.0.2 已部署。

**v2.188 实现：GD32F10x / GD32F30x 两家主流 GD 家族（2026-12-15，用户给出两份官方 DFP 链接，已交付）**

> 用户给出 Keil 器件页与 gd32mcu.com 直链：`GigaDevice.GD32F10x_DFP.2.0.3.pack`（985 KB）与 `GigaDevice.GD32F30x_DFP.2.2.1.pack`（880 KB），两份已下载入 `tools/` 并逐文件核对 Pdsc/固件库。这正是 v2.187 规划 P1 的「GD32F103 / F303（待 pack）」，现落地。
>
> **内核档案**：新增 `cm3-gd32f10x`（M3，108 MHz = HXTAL 8M /2 ×27，`RCU_CFG0_PREDV0 + RCU_PLL_MUL27`，AHB/APB2=DIV1、APB1=DIV2）与 `cm4-gd32f30x`（M4F，120 MHz = /2 ×30，PMU `LDOVS` + PLL 锁定后 `HDEN→HDRF`、`HDS→HDSRF` 高驱动握手，显式 `fpv4-sp-d16`/hard ABI）。时钟序列逐行对照两家 pack 自带 `Device/Source/system_gd32f{10,30}x.c`；等待全部限时 + `g_mcupack_clock_failed` 降级回 IRC8M。CL 子族（F105/107/F305/307，25 MHz HXTAL + PLL1 链路）由档案门槛明确拒绝，不生成会跑错的时钟。CoreProfileCatalog 27→29；同时把 `cm3-gd32f1x0` 的 define 门槛从 `GD32F1` 收紧到 `GD32F1X0`，防止抢走 `GD32F10X_MD`。
>
> **SPL 旧 GD API 新分支**：这两份 DFP 自带的是**旧 GD 固件库**（`gpio_init(port,mode,speed,pin)` / `gpio_bit_set/reset` / `gpio_output_bit_get` / `usart_*`），与 E23x/F1x0/F4 的新 API（`gpio_mode_set/gpio_af_set/gpio_bit_toggle`）不同 → `FamilyTraits::SplFlavor` 增 `GdLegacy`，渲染器与外设目录各加分支（旧库有 can/sdio/bkp/exmc、无 cec；fsmc→exmc）。家族特征拆到 `template_catalog_gd_legacy.{h,cpp}`，主 TU 压回 800 行护栏。旧库 `libopt.h` 是 Keil RTE 形态（`#include "RTE_Components.h"` + `RTE_DEVICE_STDPERIPHERALS_*` 条件包含），GCC 工程没有该头 → 生成器按 pack 里真实存在的 `gd32f10x_*.h`/`gd32f30x_*.h` 文件名生成一份「全开」兼容 `RTE_Components.h`（REG/SPL 都出，不改厂商文件）。REG 模板的 LED 翻转按 id 加到 `gdNoToggleReg` 分支走 `GPIO_OCTL` 读改写（旧库无 `GPIO_TG`）。
>
> **e2e（gcc 12.3 真编译，4/4 全绿）**：GD32F103C8 REG 5236 B / SPL 5976 B；GD32F303CC REG 5652 B / SPL 6444 B（RAM 均 436 B）。生成无 warning；F30x 的 hard-float ABI 显式带 `-mfpu=fpv4-sp-d16`。
>
> **后续（用户已排期）**：本批交付后接入用户资料包中的 **AT32F403**（7z 实为雅特力资料，含 `ArteryTek.AT32F403_DFP.2.1.6.pack` + 固件库 V2.1.4），再用 `air32f103/` 资料复核 AIR32F103 并解决厂商 `flash.c` 的 GCC 语法错误（不改厂商源）。

**v2.187 实现：F103 兼容替代两家 APM32F1 / AIR32F103（2026-12-15，网上调研 + 本地 pack 勘察 + 真编译，已交付）**

> 用户指令「继续增加其他器件，优先主流常用的」+「直接网上调研，然后补充规划」。① 先做调研与规划；② 用户「继续推进」后同批实现 P0 两家（下表 P0 行已落地）。
>
> **v2.187.0 实测收口**：`cm3-apm32f1`（96 MHz，PLL1MULCFG/PLL1EN 位段、FMC WS=2）与 `cm3-air32f103`（官方 72 MHz 档，pdsc 216M 标称豁免，E005 只对 >216M 报）两档案注册进 CoreProfileCatalog（27 档案）。FamilyTraits 各加分支：APM32F1→Geehy SPL（apm32f10x_）、AIR32F103→ST SPL（air32f10x_）。踩坑三则：① APM32F1 壳头 include 11 个容量头 → extraHeaderDirs 补拷；② AIR32F103 的 SPL inc/ 自带分发头与 system 头 → 按 v2.185 核心头口径跳过防「重复输出路径」，且它的分发头把 USE_STDPERIPH_DRIVER 守卫注释掉了（无条件 include conf）→ REG 场景补空壳 conf；③ 厂商 `air32f10x_flash.c` 的 __GNUC__ 分支把 label 写成 `asm("FLAGLABLE")`（缺冒号）→ gcc `bad instruction`，厂商源不补丁 → 外设目录对该家族隐藏 flash（REG 不受影响）。**e2e（gcc 12.3 真编译）**：APM32F103C8 SPL 6595 B / REG 5586 B、AIR32F103CB SPL 6870 B / REG 5574 B（RAM 116–136 B），全绿；ctest 27/27。

#### ① 网上调研：热度口径与结论（2025–2026 公开资料）

"社区使用频率"没有官方计数，采用可观察替代指标：元器件搜索榜（创芯指数 2025-04）、芯查查 2025H1 热搜、立创 11.11 开发板发货、B 站教程播放、RT-Thread BSP 覆盖、厂商年报/Omdia 份额。**社区热度与产业出货要分开看**：

| 维度 | 第一梯队 | 说明 |
|---|---|---|
| 社区热度（教程/搜索/开发板） | **STM32F103C8T6**（搜索榜第 1、立创 11.11 发货量 TOP1 开发板、江协入门教程 2637 万播放）+ **STM32F407VET6/ZGT6**（榜第 2/16）、F103RCT6/VCT6/ZET6 全部进前列 | ST 仍是社区默认入口；F030/G0/G070 是低成本默认 |
| 产业出货 / 国产替代 | **GD32 一家独大**（2025 出货约 5 亿颗、累计 25 亿、国内份额第一、工业 MCU 15–20%）→ AT32F403A、APM32F103/E103、CH32F103、HC32F460、MM32F103 | 国产 MCU 整体份额 >28%，但集中在中低端；高端工业仍进口依赖 ~75% |
| 替代热点型号 | AT32F403A（M4 pin-to-pin 替 F103，兼容度最高）、APM32F103/E103（寄存器级兼容、90% 代码复用）、GD32F103/303、CH32F103 | 从"pin-to-pin 替代"进入"生态替代"阶段；ST 以 C0 系列反攻低端 |

**对本插件的含义**：F1/F4/F7/H7/C0/G0/L0/L5/U5/H5 的 ST 线已全覆盖；国产线已覆盖 GD32E23x/F1x0/F4xx、APM32E1xx、HC32F460、SWM 八款、AIR001。**最有价值的缺口是"F103 兼容替代系"的另外两家热门派系：极海 APM32F1xx 与雅特力 AT32F403A**；CH32F103 因沁恒官方资料极简 + RISC-V 分支另有工具链，优先级后置。

#### ② 本地 pack 资产勘察（已实测，非推测）

| pack | 器件 | 内核 | 库形态 | 关键事实 |
|---|---|---|---|---|
| `Geehy.APM32F1xx_DFP.1.2.0` | 32 款（F103x4/x6/x8/xB/xC/xD/xE + F105/F107 互联型） | Cortex-M3，Dclock 96 MHz | `Device/StdPeriphDriver/`（29 个 .c） | SPL 是 **Geehy 风格**（`RCM_EnableAPB2PeriphClock` / `GPIO_Config_T` / `USART_Config_T`）——与已支持 APM32E1 同构；头 `apm32f10x.h` 包含 `apm32f103xb.h`，寄存器位段 `CFGLOW/CFGHIG/ODATA/RCM->CFG_B/SCLKSEL/SCLKSELSTS/APB2CLKEN_B` 与 E1 一一对应；conf 头需在生成器合成（pack 无现成 conf） |
| `Keil.AIR32F103_DFP.1.1.6` | 5 款（CB/CC/RP/VE/CG），Dclock 标 216 MHz | Cortex-M3 | `Device/StdPeriph_Driver/`（30 个 .c）+ `templates/air32f10x_conf.h` | SPL 是 **ST F1 同构**（`RCC_APB2PeriphClockCmd` / `GPIO_Init` / `USART_Init`）；官方 `system_air32f10x.c` 默认档 **72 MHz**（216 MHz 是营销标称/超频上限，时钟树按 72 MHz 做）；**关键因果**：v2.186 实锤 AIR001 pack 混入的正是这份 M3 库——AIR32F103 本体反而是它唯一合法宿主 |
| `Artery.AT32F403A` | **本地无 pack**，需联网获取 | Cortex-M4F 240 MHz | 官方固件库（at32f403a_xx） | 社区兼容度最高的 F103 替代方案；无 pack 前不排期，列入 P1 |

#### ③ 分批实施规划

| 批次 | 器件/家族 | 前置条件 | 技术路径（复用点） | 验收口径 |
|---|---|---|---|---|
| **P0（立即）** | **APM32F103**（32 款） | 本地 pack 齐 | `cm3-apm32f1` 档案拷贝 `cm3-apm32e1` 改头名/96 MHz（HSE ×12 @8M，PLL 上限按官方 system 核）；familyTraits 新分支 `splFlavor=Geehy`、`splPrefix=apm32f10x_`、`splRoot=Device/StdPeriphDriver`、外设映射 bakpr/fmc；渲染 Geehy 分支零改动 | APM32F103C8 全外设 SPL + REG 生成 + gcc 真编译通过（参考 E103VE 6659 B）；ctest 全绿；不碰 E1 档案回归 |
| **P0（立即）** | **AIR32F103**（5 款） | 本地 pack 齐 | `cm3-air32f103` 档案拷 `cm3-f1` 改头名 `air32f10x.h`/sys 头 `system_air32f10x.h`、**时钟上限钳 72 MHz**（忽略 pdsc 216M 标称）；familyTraits 新分支 `splFlavor=St`、`splPrefix=air32f10x_`、`splRoot=Device/StdPeriph_Driver`、conf 头取 pack 的 `templates/`；REG 复用 F1 的 CRL/CRH + RCC 位宏 | AIR32F103CB SPL 全外设 + REG 真编译通过；确认 `air32f10x_conf.h` 与 SPL 源齐全；AIR001 拒绝口径保持不变 |
| **P1（待 pack）** | AT32F403A / AT32F413 | 需下载 Artery DFP 并逐项核库 | 新 CM4F 档案；SPL 可能需 `SplFlavor::Artery`（若 API 另起命名）；先勘察再定 | 拿到 pack 后按 §6.6 系列模板走"勘察→四件套→接线→真编译"全流程 |
| **P1（待 pack）** | GD32F103 / GD32F303（国产社区热度最高的两款） | 需下载对应 DFP + 库 | 复用 `cm3-gd32f1x0`/`cm4-gd32f4` 档案骨架 + `SplFlavor::Gd`，注意 108/120 MHz 时钟树与 GD Flash 时序差异 | 真 pack + gcc 真编译；社区常见的 GD32 Flash 解锁 HardFault 属**用户代码**范畴，插件只保证模板生成正确 |
| **P2（远期）** | CH32F103 / CH32V103、MM32F103、HK32F103、CKS32F103 | 授权/工具链/资料完备度 | CH32V 是 RISC-V → 另一套工具链（当前插件只做 Arm Cortex-M）；CH32F103 资料极简，需实测寄存器模型 | 单独立项，不与本批混排 |

#### ④ 通用护栏（沿用 v2.185/v2.186 已验证的做法）

1. **每家 = 内核档案四件套 + FamilyTraits 分支 + CMake 接线 + 测试三件套**，生成器与渲染器只加分支不改主干（M58 解耦验收）。
2. **SPL 资产收集自愈校验必须保留**：外设头/源在 pack 中不存在就剔除 conf + warning（v2.186.1 的 bkp 事故教训），新家族接入时逐 pack inc 清单核对文件名映射。
3. **e2e 必须真编译**：每家至少 SPL + REG 两模板生成后用 gcc 11/12/13 真编译并记 FLASH/RAM 数；只跑 ctest 不算验收。
4. **厂商头不补丁**：pack 自带库与器件内核不兼容（AIR001 案例）时诚实拒绝，不修改厂商头制造"能编译但语义错"的假支持。
5. **版本与文档同步**：本批实现落在 v2.187.0；先 ctest 全绿 → dist → 本机部署 → 提交 → 工作日志。

**v2.186.1 SPL 外设文件名映射补齐（2026-12-11，用户 demo103vct6 勾 BKP 实测编译失败）**：apm32e10x_conf.h include 了 `apm32e10x_bkp.h` 但 Geehy 备份寄存器实叫 **bakpr**——基础三件没暴露、一勾外设就炸。逐 pack inc 清单核对补齐第二梯队映射：Geehy `bkp→bakpr`、`flash→fmc`；GD `flash→fmc`、`dbgmcu→dbg`、`sdio/bkp→无`（GD32E23x/F1x0 没有）、`cec 仅 gd32f1x0 有`（E23x 无）。另加**自愈防线**：collectSplAssets 只把 pack 里真实存在的外设头/源写进 conf 与拷贝清单，不存在的剔除 + warning「外设目录映射有误？」（GD32E230 勾 DAC 实测警告触发，不再变成编译错误）。e2e：三家全外设勾选（APM32 18 项 / GD32E230 14 项 / GD32F130 15 项）生成 + gcc 真编译全绿（6659/8295/7679 B）。ctest 27/27；版本 2.186.1。

**v2.186 真机四测修复（2026-12-11，P3 全选/反选 + 分区多行让位 + GCC 下载体验 + SPL 官方厂商库泛化 + 向导失败可回退）**：① **P3 外设批量勾选**——模板页外设组框顶部加「全选」「反选」按钮，只作用于当前可见的勾选框。② **分区"改前面锁死"修复（用户实测 BOOT 48→64 弹回）**——`relayoutFrom` 让位逻辑重写：旧逻辑只试最后一行且要求 `tailSizeKb > overflowKb` 严格大于（尾行恰好等于溢出量即拒绝），满布局扩 BOOT 必败；新语义 = **只让被编辑行下方的行让位**（行序 = 地址序，"前面改、后面跟着动"），从尾行往前逐个缩、每行保底 1 KB，尾行不够继续吃上一行；让位失败（键入超大值如 1000，全员让位也吃不掉）**回滚所有已让位行**再钳编辑行——用户敲超大值的语义是"设个上限看看"，不是"把其他分区清空"（回归钉：upgrade_dialog sizeEdits/typedEdits 的 1000→280、partition_page BOOT 99999→32 且邻行不动）。状态文案回兼容短语「已自动缩至 N KB」。③ **GCC 在线下载**——加取消按钮（busy 可用，aria2 cancel/downloader cancel/tar kill 三路收尾，"已取消"橙色中性提示）、20 秒无进度提示换源、进度文本带 MB 字节数；镜像表增 ghfast.top 并置首（ghproxy.net 用户实测不可达）。④ **SPL 官方厂商库泛化（用户定盘：GD/华大小华等带官方库的家族都按官方库渲染，不能一律标寄存器）**——FamilyTraits 增 `splRoot`（pack 内库根，默认 Device/StdPeriph_Driver）+ `SplFlavor`（St/Geehy/Gd）三元组，资产收集（`collectSplAssets`：时钟源文件名 rcc/rcm/rcu、库根 GD 在 Device/Firmware/Peripherals）与渲染（`project_renderer_spl.cpp` 三分支：ST 式 `RCC_APB2PeriphClockCmd/GPIO_Init`、Geehy 式 `RCM_EnableAPB2PeriphClock/GPIO_Config_T/USART_Config_T`、GD 式 `rcu_periph_clock_enable/gpio_mode_set/usart_transmit_config` 宏族）全按家族驱动；conf 头生成 `splConfSource` 参数化（统一守卫 + fam 前缀词干）；文件名映射 Geehy exti/tim/pwr/iwdg/wwdg/fsmc→eint/tmr/pmu/iwdt/wwdt/smc、GD tim/pwr/iwdg/wwdg→timer/pmu/fwdgt/wwdgt、GD 无 can/fsmc、APM32 无 cec；misc.c 裸名仅 ST F1/AIR 系。**支持面定盘**：APM32E1xx（Geehy 库）、GD32E23x、GD32F1x0 ✅ e2e 真编译通过（APM32E103VE FLASH 6659B / GD32E230C8 8295B / GD32F130C8 7679B，RAM 116B，链接干净）；**AIR001 ❌ 实锤不可支持**——pack 的 StdPeriph_Driver 是 AIR32F103（M3）的库，air32f10x.h 自带 IRQn_Type + 硬 include core_cm3.h + M3 system 头，与 air001_dev.h（M0+，也定义 IRQn_Type）同 TU 必然重定义冲突，厂商头不补丁 → supportsSpl 翻 false（与 HC32F460 同文案：pack 不随兼容的库源码）；HC32F460 pack 无库源码维持拒绝。实现注文案收口为"pack 不随（兼容的）库源码（.c）"。⑤ **向导失败可回退（用户实测 P6 出错闪退全重来）**——新 `McuPackWizard`（Core::BaseFileWizard 子类）拦截 `accept()`：先跑 `generateFiles` 内存渲染预检，失败弹「返回修改（回 P3 模板页）/关闭向导」——QWizard 无 setCurrentWidget（那是 QStackedWidget 的 API），经 `pageIds()` 反查模板页 id 后 `setCurrentId()` 跳页，向导保持打开、六页填写不丢；注意局部按钮变量不得叫 back/close（遮蔽 QWizard 槽）。拆分顺带把 992 行的 mains TU 拆成 `project_renderer_mains.cpp`（~530 行）+ `project_renderer_spl.cpp` + 共享 inline 头 `project_renderer_mains_util.h`，过 800 行护栏。门禁：ctest 27/27；版本 2.186.0。

**v2.185 真机四测修复（2026-12-11，APM32E103 档案 + P4 在线下载 GCC + P5 探针跳过指引）**：① **APM32E103VE 无内核档案致 P6 生成失败**——Geehy.APM32E1xx_DFP（1.0.x，8 器件 APM32E103xx）落进 familyTraitsFor 的 F1 默认分支但没有任何档案认 `apm32e10x.h`/`APM32E10X_HD`，SPL 模板直接判"没有可用档案"。新 `cm3-apm32e1` 档案（REG-only）：**F103 克隆改名**实盘映射（pack 头逐字段核对）——RCC→RCM（CTRL/CFG 位段 `CTRL_B.HSEEN/HSERDYFLG/PLLEN/PLLRDYFLG`、CFG 位段 `SCLKSEL/SCLKSELSTS/AHBPSC/APB1PSC/APB2PSC/ADCPSC/PLLSRCSEL/PLLHSEPSC/PLLMULCFG`，位位置与 F1 CFGR 同构）、CRL/CRH→CFGLOW/CFGHIG、ODR→ODATA、FLASH ACR→FMC CTRL1_B.WS/PBEN、USART CR1/SR/DR/BRR→CTRL1_B/STS_B/DATA/BR、M48 冻结走 `DBGMCU->CFG_B.IWDT_STS/WWDT_STS/STOP_CLK_STS/STANDBY_CLK_STS`；时钟树按 **120 MHz**（官方 system_apm32e10x.c 的 SYSTEM_CLOCK_120MHz 段实锤：HSE ×15→PLLMULCFG=13、FMC WS=3、APB1PSC=÷2——E103 是增强型 F103，pdsc Dclock=120M 是真值不是乐观标称）限时等待/HSI 回退同 F1 结构，uartPlans USART1/2/3（1 在前），渲染器 LED 分支加 `apm32e1Style`（ODATA 读改写）；familyTraitsFor 增 APM32E1 分支 + traitsForFamilyKey 探针（APM32E103VE），SPL 文案改为不预设原因（pack 可能不带 SPL、也可能带厂商自有 API——APM32E1 实带 Geehy 命名 StdPeriph，ST SPL 调用式不适用），LL/HAL 由 cubeDeviceDefine 推不出自动拒绝。test_core_profile +6 槽（身份/门槛/CFGLOW-CFGHIG/三方案位段串口/时钟树/合成头）+ catalog 25 档案钉。② **P4 在线下载 GCC**——新 `GccDownloadDialog`（gcc 目录行加「在线下载…」按钮）：版本下拉只列已真机验证的 xpack 12.3.1/10.3.1，镜像下拉内置 ghproxy.net/gh-proxy.com/moeyy 三加速前缀 + 官方直连 + 自定义 URL（可编辑行，「复制链接」给浏览器党）；下载走统一入口 `chooseDownloadEngine`（≥50MB 且 aria2c 在位 → aria2，否则 PackDownloader 降级链），系统自带 tar.exe（Win10 1803+）解压，自动探测 `xpack-arm-none-eabi-gcc-*/bin/arm-none-eabi-gcc.exe` 回填 P4；页面上新增版本指引文案（推荐 12.3.1/10.3.1、目录须含 bin/arm-none-eabi-gcc.exe）。③ **下载配置组装收口**（复用优先）：新 `app/net_download_options.h/.cpp` 的 `packDownloaderOptions(net)`——此前 pack_store_dialog/tool_center_dialog/gcc_download_dialog 三处各自手拼 offline/proxy 四字段，收口成一个函数，漏字段即隐性不一致的温床。④ **P5 探针缺失改引导**——扫不到探针从红色错误改橙色警告 + 三行指引（不阻塞可直接下一步 / 现在插烧录器重试 / 烧录 F5 时再插再扫），MCU-E001 前缀保留。门禁：ctest 27/27；版本 2.185.0。

**v2.184 目标机三测修复（2026-12-10，E004 复发根因 + pyOCD 随包分发）**：① **E004 复发根因——安装口径与回落口径错配**：安装器把 CMSIS 头落成**平铺** `<plugins>/McuPack/cmsis/core_cm3.h`（payload 展开口径），而 `cmsisIncludeDir()` 回落链只认 `cmsis/Include/core_cm3.h`——差一层，头装了也判缺。修复：回落链同时认 `cmsis/Include` 与平铺 `cmsis` 两种布局。② **pyOCD 随包分发（消 MCU-E030）**：新 `tools/setup/build-pyocd.ps1` 用 PyInstaller onefile 打出自包含 `pyocd.exe`（26.1MB，pyocd 0.46.1 / Python 3.10 venv，清华镜像可回落官方源），落 `tools/sdk/pyocd/`（开发机解析链直接命中）；分发包 payload 增 `pyocd.exe`，两个安装器装进插件资源 `bin\`（与 ninja 同目录），并把该目录**注册进用户 PATH**（PS 走 `[Environment]::SetEnvironmentVariable('Path',…,'User')` 自带 WM_SETTINGCHANGE 广播；GUI 走 HKCU\Environment 原生注册表 + SendMessageTimeoutW 广播；Uninstall 同步摘除）——后端解析、探针枚举、诊断、向导 P5、F5 全部靠 PATH 裸名兜底命中，**零插件代码改动**。PyInstaller 两个坑：`sequences.lark` 等包数据缺了 import 即崩 → `--collect-data pyocd`；`cmsis_pack_manager.dll`（Rust 扩展以 data 布局嵌在包内、cffi dlopen 按包相对路径加载）不收集则 frozen 崩 error 0x7e → `--collect-data cmsis_pack_manager`。③ **活体用例真踩实**：pyocd.exe 一落位，test_probedetector 两条 live 用例立刻真跑它（pyocd list 退出码 1 → 修完后 PASS 报 0 探针）；ctest 27/27 全绿。门禁：ctest 27/27；版本 2.184.0，dist zip 重建 **41.7MB / 63 entries**（pyocd.exe 占 26.1MB）。

**v2.183 软件侧收尾（2026-12-10，目标机实测前的三个待办清算）**：① **A2 `--run` 判据勘误**——§6.6.12 "留在待办"为陈旧快照，实核 `evaluateFlashRun` 已在 v2.122/2.153/2.159 三次修复（三条等价连接证据 + load 优先收口），test_debugserver 10+ 离线断言覆盖 pyOCD attach 回显场景，**已闭环**，本版只补勘误注。② **`.ld` PHDRS（RWX 警告清除）**——`assembleScript` 加显式段映射：`text PT_LOAD FLAGS(5)`（Flash 代码/常量）/ `data PT_LOAD FLAGS(6)`（.data 初始化值载体，VMA RAM、LMA AT(__etext)）/ `ram PT_LOAD FLAGS(6)`（bss/noinit 占位），Flash 节分配 `:text`、`.data :data`、RAM 占位节 `:ram`，`.heap/.stack` (COPY) 非装载不进段；单镜像与分区布局共用。42 组真编译日志 **RWX 零命中**（此前每次链接必带）。③ **简易 Pack 管理器**——`PackManagerDialog`（工具 → Pack 管理器…）：三级布局磁盘枚举（store/cache 杂质排除）、器件数直查 deviceIndex、禁用/启用（marker `.mcupack-disabled`，`scanExtractedLayout` 同步过滤）、删除版本（确认框 + removeRecursively + 登记簿精确去记录 `<vendor>/<pack>/<version>`）、登记簿孤儿记录状态列点名；test_packstore 追加 marker 跳过/恢复断言。门禁 GATE_EXIT=0（ctest 27/27 + 42 组真编译 + host_sim）；版本 2.183.0，dist zip 15.9MB/62 entries 重建，本机 IDE 已部署。

**v2.182 目标机二次反馈修复（2026-12-10，E004 + GUI 安装器打磨）**：目标机向导 P6 完成写盘报 **[MCU-E004] CMSIS Core 必需头缺失：core_cm3.h（目录空）**。根因：`EnvironmentSettings::cmsisIncludeDir()` 回落 `<toolsRoot>/sdk/cmsis/Include`，那是开发机布局——分发装机只有插件资源目录，目标机必炸。修复：**CMSIS Core 头随包分发**——① build-dist.ps1 把 `tools/sdk/cmsis/Include/*.h`（30 个）打进 `payload/cmsis/`；② dist-install.ps1 在 payload 解析后逐文件动态展开为 `cmsis` 组件（Required=$false，旧 zip 无此组不致失败），落到 `<plugins>/McuPack/cmsis/`；③ GUI 安装器 `components()` 同口径展开；④ `cmsisIncludeDir()` 回落链补第三级：显式设置 → `installedResourceRoot()/cmsis/Include`（ GenerationDefaults 反查插件 DLL 自身路径，与 toolchain/ninja 同模式）→ `<toolsRoot>/sdk/cmsis/Include`。同批完成 GUI 安装器打磨：`add_executable(... WIN32 ...)` GUI 子系统去控制台黑窗；PIL 生成芯片图标 `mcupack.ico` + `mcupack_setup.rc`（exe 图标 + VERSIONINFO）+ `setup.qrc`（`setWindowIcon` 窗口/任务栏图标）；标题带真版本 `McuPack 安装器 v2.182.0`（MCUPACK_PLUGIN_VERSION 宏同源 manifest）。踩坑记录：rc.exe 对 UTF-8 无 BOM 中文串解析错位（RC2133）→ .rc 纯 ASCII；`Copy-Item -LiteralPath` 不展开通配符 → cmsis 组拷贝改 `-Path` + 数量断言；`target_compile_definitions` 须在 `add_executable` 之后。门禁 GATE_EXIT=0；dist 15.88MB / 62 entries；GUI 启动冒烟 + 装机冒烟（installed=32 = 新 DLL + debug CLI + 30 CMSIS 头）通过；PE subsystem=2 确认无黑窗。

**v2.181 入库/扫描形态错配修复 + GUI 安装器（2026-12-10）**：目标机复测发现商店装好的 pack 向导仍「扫到 0 个 .pack」（MCU-E003）。根因是**结构性错配**：`installPackFromFile` 把 zip 解压成 `<packsRoot>/<vendor>/<pack>/<version>/` 目录、缓存 zip 即删，而 `PackLocator::ensureScanned` 只递归找 `*.pack` 文件——商店装多少都看不见（v2.180 修的是"扫哪个目录"，这版修"认什么形态"）。① `PackArchive` 增**目录模式**：`isOpen` 同时接受 zip 与目录，`findPdsc/read/filePaths` 对目录语义对齐（读前/读后 M40 限额照常把关，`resolveEntryFile` 带 M5 同源越界防护，`extractEntry` 目录形态拒绝），调用方（`loadDeviceIndex`/`PackLocator::deviceIndex`/`packs_probe`）零分支受益；② `PackLocator` 拆 `examinePackPath`（zip 与目录共用"打开→找 pdsc→解析→入列"）+ `scanExtractedLayout`（按落库三级布局发现版本目录，直下 `*.pdsc` 预筛挡掉 store/cache 等杂质），`ensureScanned` 回到 120 行护栏内（test_layering::noGiantFunctions 当场抓出 133 行超限）；③ **GUI 安装器** `src/tools/mcupack_setup`（Qt Widgets 单文件）：IDE 自动探测/下拉（20.x 主版本 + PE machine x64 + 内置 Qt 6.11.x 硬门禁，语义与 dist-install.ps1 对齐）、5 组件状态表（未安装/已是最新/需更新/缺源）、Install/Rollback/Uninstall(-Purge)、`.bak-<批次>` 备份与 SHA256 前后校验；部署在分发 zip 根，windeployqt 最小 Qt 运行时随包（dist 15.5MB），替代批处理成为目标机首选。测试：test_packstore +1 回归钉 `locatorSeesExtractedInstalls`（解压落库形态被扫描发现 / deviceIndex 与 loadDeviceIndex 直接吃目录 / 目录模式 findPdsc/read/拒绝再解压）。门禁 GATE_EXIT=0（ctest 27/27 + 42 组真编译 + host_sim）；版本 2.181.0，分发 zip 重建、GUI 启动冒烟与本机 20.0.2 装机冒烟通过。

**v2.180 目标机分发首测热修（2026-12-10，三缺陷同源复盘）**：分发包在全新目标机（无配置、无 gcc）首测暴露三缺陷。① **索引写失败（MCU-E051「系统找不到指定的路径」）**：`PackIndexCache::save` 自带 mkpath，但商店刷新走 `PackDownloader` 直写 `cache.filePath()`，`QSaveFile` 不建父目录——`<packsRoot>/store/` 从未生成即必炸。修复：`downloadUrls` 启动前统一 `mkpath(QFileInfo(destPath).absolutePath())`（索引/pack 缓存/双连接分片一并兜底）。② **下载进度条乱闪**：双连接 `connectPart` 按 `offset+part.received` 各报各的，两个 reply 交替触发 → UI 数值在「分片0 小值」与「中点+分片1」之间反复跳（实测 15% 附近乱闪），且永远到不了真实总量。修复：改报 `m_parts[0].received + m_parts[1].received`（单调合并流）。③ **装完看不到芯片（MCU-E011 死路）**：商店/更新检查用 `resolvePacksRoot`（packRoots → toolsRoot()/packs → ~/.mcupack/packs，mkpath 保证存在），向导 P2 却只看原始 `packRoots()`——全新机推导为空直接挂 E011，商店装好（或手动导入成功）也永远扫不到，用户感知「下载/手动导入都不能用」。修复：P2 空时回落 `resolvePacksRoot(settings)` 同源目录。测试：test_packstore +2 回归钉——`downloadsCreateMissingParentDirs`（嵌套不存在目录下载成功）与 `dualRangeMergesParts` 加进度单调断言（LocalHttpServer 加 `trickleBytes` 分段响应，控制单连接探测期样本量，断言合并流无 >12KB 回落）。ctest 27/27 + 42 组真编译 + host_sim 全绿；版本 2.180.0，分发 zip 重建并装机冒烟通过。

---

### 6.9 构建接入：Kit 与 arm-none-eabi-gcc（比调试更早的卡点）

**问题**：生成的是纯 CMake 工程，但 Qt Creator 打开工程必须有一个 Kit；而 **IDE 内置组件里没有 ARM GCC 工具链**（内置插件只提供 Keil / IAR / SDCC 三种）。不做处理，用户第一步就会看到“没有可用 Kit，无法构建”。

**实测（`D:\Qt\qtcreator-20.0.2` 头文件，20.0.2）**：

| API / 类 | 可用性 | 对项目的含义 |
|---|---|---|
| `ToolchainManager::registerToolchains(Toolchains)` | ✅ exported | 插件可以注册“自己构造的”工具链对象 |
| `KitManager::registerKit(init, id)` / `KitManager::kits()` | ✅ exported | 插件可以建 Kit、查 Kit |
| `ToolchainKitAspect::setToolchain(Kit*, Toolchain*)` | ✅ exported | 能把工具链塞进 Kit |
| `RunDeviceKitAspect::setDevice(Kit*, IDeviceConstPtr)` | ✅ exported | 能把 `ProjectExplorer::Device` 绑到 Kit（自动化的一半） |
| `BuildDeviceTypeKitAspect::setDeviceTypeId(Kit*, Id)` | ✅ exported | 能指定构建设备类型 |
| `ProjectExplorer::CustomToolchain` | ❌ 仅导出内部 `setupCustomToolchain()` | **不能 new** |
| `GccToolchainFactory` | ❌ 类未导出（`GccToolchain` 类导出但构造受 `friend` 限制） | **不能复用现成工厂** |
| IDE 内置工具链 | 仅 `KeilToolchain` / `IarEwToolchain` / `SdccToolchain` | **没有 ARM GCC** |

**三条路线与取舍**：

| 路线 | 做法 | 成本 | 风险 | 采用 |
|---|---|---|---|---|
| **A. 引导式半自动（P0）** | 首次使用给一页“一次性配置”（图文 3 步：加 GCC 编译器 → 指 `arm-none-eabi-g++.exe`、ABI `arm-none-eabi`、语言 C/C++；新建 Kit；选设备）；插件用 `RunDeviceKitAspect::setDevice()` 自动绑设备，省掉一半手工 | 1~2 天 | 用户仍需点几下 | ✅ P0 |
| **B. 自实现 `ArmGccToolchain` + 工厂（P3）** | 继承 `ProjectExplorer::Toolchain`，实现 8 个纯虚（`languageExtensions` / `warningFlags` / `createMacroInspectionRunner` / `createBuiltInHeaderPathsRunner` / `addToEnvironment` / `makeCommand` / `createOutputParsers` …），再 `registerToolchains()` + `registerKit()` | 3~5 天 | 基类构造可访问性需编译验证；IDE 升级易断 | ⏳ P3 |
| C. 绕过 Kit，只用命令行构建 | 插件提供“CLI 构建”动作 | 0.5 天 | 与 IDE 构建/调试按键割裂 | ❌ 只作兜底 |

**硬要求三条（任何路线都必须满足）**：

1. **工程自带 `cmake/arm-none-eabi.cmake`**：`CMAKE_SYSTEM_NAME Generic`、`CMAKE_SYSTEM_PROCESSOR arm`、`CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY`、编译器前缀、`-mcpu/-mthumb/-mfloat-abi`。**Kit 只是加速器，工具链事实来源永远在工程文件里** → 换机器、换人、命令行都能编。
2. **工程自带 `CMakePresets.json`**（`mcu-debug` / `mcu-release` 两个 preset，含 `toolchainFile`、`generator=Ninja`）。Qt Creator 原生识别 presets，做到“打开即可构建”，用户不必手填 CMake 参数。
3. Kit 侧只做三件事：绑 PE Device、指 toolchain file、生成器设 Ninja；**不改用户全局默认 Kit**，也不写 `CMakeLists.txt.user`（IDE 会重新生成，写了必被覆盖）。

### 6.10 是否需要自定义 ProjectType？（建议：**不做**）

生成物是纯 CMake 工程（`CMakeLists.txt` + presets + 源码），Qt Creator 的 CMake 支持能直接打开、构建、挂 Run 配置；`Project` 子类只在“要自定义工程模型/文件树/目标解析”时才需要。

| 方案 | 代码量 | 风险 | 结论 |
|---|---|---|---|
| `ProjectManager::registerProjectType<T>()` + `Project` 子类 | ~200 行 + 长期维护 | 与 CMake 支持抢同一个目录；重启后行为不一致；IDE 升级易断 | ❌ 本期不做 |
| 纯 CMake 工程（IDE 自带支持） | 0 | 依赖 CMake 插件（IDE 自带，无需安装） | ✅ 采用 |
| 只注册 `.mcupack` 文件类型做“标记识别” | 小 | 无 | ⏳ 需要“认出这是 MCU 工程”时再加 |

**P0-3 必做的一条冒烟**：手工生成一个工程 → 在 IDE 里选带 PE Device 的 Kit → 确认**自研 `McuRunConfiguration`** 能挂到这个 CMake 工程上并可 F5。**挂不上**才补最薄的 `Project` 子类（`ide/project_type.cpp` 因此从“P0 必做”降为“待验证”）。

---

### 6.11 存储与持久化（D22 已定：不引入 SQLite，三层文件）

**结论：不用 SQLite，全部用文件。** 三条硬理由：

1. **IDE 里跑不起来（实测）**：`D:\Qt\qtcreator-20.0.2\bin` 有 `Qt6Sql.dll`，但整个 IDE 目录下**没有任何 `sqldrivers\qsqlite.dll`**（Qt 的 SQL 驱动是按插件加载的）。要让它可用就得把 Qt **6.11.3** 的 `qsqlite.dll` 塞进 IDE 插件路径 —— 那是运行期 ABI 撞车（IDE 自己是 6.11.2），和 `QZipReader` 的私有头不是一回事：私有头错了编译期就报，驱动错了**运行期静默 `driver not loaded`**。
2. **数据量根本不需要**：两个 pack 合计 244 个器件；就算装到 10 万器件，JSON 全量载入 + 内存索引也在百毫秒级，查询是内存里走前缀表，SQL 的 B-tree 在这里没有收益。
3. **工程文件必须能 diff**：`mcupack/mcu_project.json` 要入库（D11），二进制库文件直接毁掉 code review 和冲突合并。

#### 三层存储（各管各的，不混）

| 层 | 存什么 | 落在哪 | 格式 | 生命周期 |
|---|---|---|---|---|
| 全局偏好 | 默认后端、pack 根目录、代理模式、端口起始、模板偏好 | `Core::ICore::settings()`（`Utils::QtcSettings*`，IDE 自己的 ini，键前缀 `McuPack/`） | ini（IDE 托管） | 随 IDE 设置走；插件卸载后成孤儿键，不影响 IDE |
| 派生缓存 | 器件索引、pack 摘要、pdsc hash、扫描结果 | `Core::ICore::userResourcePath("mcupack/cache/")` | JSON（一 pack 一文件 + 一份 `manifest.json`） | **可弃**：删掉即重建，绝不作为事实来源 |
| 工程态 | 选中的器件/模板/调试参数/资产清单 | `<工程>/mcupack/mcu_project.json` | JSON + `schemaVersion` | **入库**、可 diff、可手工改 |

#### 缓存文件格式（够用就好）

```json
{
  "schemaVersion": 1,
  "packId": "Keil.STM32F1xx_DFP",
  "packVersion": "2.3.0",
  "pdscSha256": "…",
  "pdscSize": 209583,
  "generatedAt": "2026-11-09T12:00:00Z",
  "deviceCount": 95,
  "devices": [ { "name": "STM32F103ZE", "irom": [[2147483648, 524288]],
                 "iram": [[536870912, 65536]], "variant": null,
                 "svd": "SVD/STM32F103xx.svd", "defines": ["STM32F10X_HD"], "clockHz": 72000000 } ]
}
```

失效规则（三条，任一命中即整包重建，不做局部合并）：

- `schemaVersion` 不符；`pdscSha256` 与包内实际 pdsc 不符；pack 文件 mtime/大小变了。

#### 什么时候才值得上 SQLite（写清楚，别到时拍脑袋）

触发条件**同时**满足才换：① 器件规模 > 5 万；② 需要跨工程共享一个器件库；③ 需要多字段组合查询或全文检索。
换的时候只换 `infra` 的存储实现（`IIndexStore` 两个方法 `load/save`），`domain` 与调用方一行不改 —— 这也是 M21「加东西不改调用方」的同一条纪律。

### 6.12 工具链抽象：用"能力位"而不是"版本号"（D27 已定）

**为什么必须这样**：D26 定的是 12.3.1，但用户同时要求 15.2 及后续版本能接、且"框架不许写死"。如果代码里出现 `if (gcc >= 15) flags += "-std=gnu11"`，那么 16/17 出来又要改代码 —— 这正是"后续框架缺失"的形态。正确做法是把"编译器会什么"变成**数据**，代码只查表。

**三份数据 + 一条纪律**：

1. **`ToolchainProfile`**（JSON，落 `mcupack/toolchains/<id>.json`，随插件升级而扩充）

```json
{
  "id": "arm-gcc-12.3.1",
  "family": "arm-none-eabi-gcc",
  "version": "12.3.1",
  "binDir": "tools/sdk/gcc-12.3/bin",
  "programs": {
    "cc": "arm-none-eabi-gcc.exe",
    "asm": "arm-none-eabi-gcc.exe",
    "objcopy": "arm-none-eabi-objcopy.exe",
    "size": "arm-none-eabi-size.exe",
    "gdb": "arm-none-eabi-gdb.exe",
    "ar": "arm-none-eabi-ar.exe"
  },
  "versionProbe": ["-dumpfullversion", "-dumpmachine"],
  "capabilities": ["specs:nano", "specs:nosys", "specs:rdimon",
                   "linker:print-memory-usage", "std:gnu11", "std:gnu17"],
  "defaultFlags": ["-std=gnu11", "-ffunction-sections", "-fdata-sections", "-fno-common"],
  "linkFlags": ["--specs=nano.specs", "--specs=nosys.specs", "-Wl,--gc-sections"]
}
```

2. **`ProcessorProfile`**（`-mcpu` 一类的开关也必须是数据，不能把 `cortex-m3` 焊进代码）

```json
{ "id": "cortex-m3", "flags": ["-mcpu=cortex-m3", "-mthumb", "-mfloat-abi=soft"], "fpu": false }
```

F4 接入只需再加一条 `cortex-m4`（`-mfpu=fpv4-sp-d16 -mfloat-abi=hard`），代码零改动 —— 这就是"F4 本期不验证但接口要通用"的落地保证。

3. **探测（`ToolchainProbe`，M44）**：`-dumpfullversion` 取版本号、`-dumpmachine` 取三元组，然后**按文件存在性**验证能力（如 `<bin>/../arm-none-eabi/lib/nano.specs` 是否在），**不靠版本号猜**。结果写入 D22 第二层缓存，下次启动 IDE 不做全量探测。

**一条纪律（进代码评审清单）**：`domain/`、`app/`、`ide/` 中**禁止出现任何 `>= 15`、`=="12.3"` 形式的版本比较**；只判断 `capabilities` 里有没有某项能力，缺了就查降级表。

| 缺能力 | 降级行为（不中断，只提示） |
|---|---|
| 无 `specs:nano` | 用全量 newlib，输出"镜像可能翻倍"警告 |
| 无 `specs:nosys` | 用模板自带 `syscalls.c` 直接满足符号，不依赖 nosys |
| 无 `linker:print-memory-usage` | 仅用 `size` 判容量 |
| 无 `gdb` | 只给烧录 + 串口，运行配置标"不可调试" |
| 无 `std:gnu11` | 退回 `gnu99` 并警告（10.3 起已支持 gnu11，实际不触发） |

**15.2 的差异全部落进 profile，不进代码**：其默认语言标准是 `gnu23`（会改 `bool`/`inline` 语义），但 profile 的 `defaultFlags` 里**显式给 `-std=gnu11`**，行为与 12.3 完全一致；其 `bin/` 是 44 个 exe（12.3 为 41），只校验 `programs` 里点名的那几个存在，**不做数量断言**。

**newlib 4 的 `_write` 签名变化**：这是唯一需要按事实分支的地方，但分支依据是编译器自带的 `__NEWLIB__` 宏，不是我们维护的版本表：

```c
#if defined(__NEWLIB__) && __NEWLIB__ >= 4
ssize_t _write(int fd, const void *buf, size_t len)
#else
int _write(int fd, char *buf, int len)
#endif
```

签名不匹配的报错是 `conflicting types for '_write'`，已列入附录 I.6 排障表。

### 6.12.2 实现状态（M44 已落地，2026-11-09）

| 文件 | 层 | 作用 |
|---|---|---|
| `src/domain/toolchain_profile.{h,cpp}` | domain | `ProcessorProfile` + `ToolchainProfile`：程序路径、能力候选、默认开关、`-mcpu` **全是数据**；`gccArm()` 是内置默认，`fromJson`/`toJson` 供 IDE 里覆盖后存盘 |
| `src/infra/toolchain_probe.{h,cpp}` | infra | 起 `gcc -dumpfullversion` / `-dumpmachine`，再按候选文件存在性填能力；**没有一处版本比较**；缺能力时直接给出"降级人话" |
| `src/tools/toolchain_probe/main.cpp` | 自检 | 对多套 gcc 跑同一份 profile，断言 JSON 往返、三元组一致、差异只能以 `missing`+降级呈现 |

**三版本实测（`tools/sdk` 里已全部解压到位）**

| 工具链 | 版本 | 三元组 | 能力 | 结论 |
|---|---|---|---|---|
| `gcc-12.3` | 12.3.1 | arm-none-eabi | nano/nosys/libc_nano/libm_nano/libnosys/libstdc++_nano/libsupc++_nano + gdb/size/objcopy | 可用 |
| `gcc-10.3` | 10.3.1 | arm-none-eabi | 同上，**唯独缺 `libm_nano.a`** | 可用（走降级：浮点拉全量 libm） |
| `gcc-15.2` | 15.2.1 | arm-none-eabi | 同 12.3 | 可用 |

`mcupack_toolchain_probe.exe` 一次跑三个根目录 → `OK 全部断言通过`（退出码 0）。

**这条实测纠正了规划里的一个假设**：原先以为"三套包能力完全同构"，实际 **10.3 的 newlib 里没有 `libm_nano.a`**（只有 `libm.a`）。这恰好证明 D27 的做法是对的 —— 差异只能靠 capability 表达；若按"版本 >= 12 才用 nano libm"判断，10.3 就会直接判错，15.2 又会漏掉真正的差异。

**两条纪律（已写进代码注释）**

1. `defaultCFlags` 显式钉 `-std=gnu11`：15.2 的 gcc 默认已是 `gnu23`，不钉就会被"静默升级标准"。
2. C++ 侧钉 `-std=gnu++17` 且默认 `-fno-exceptions -fno-rtti -fno-use-cxa-atexit`（M49），需要时由向导开。

### 6.12.3 构建接入的落地物（M24 的一半）

`cmake/arm-none-eabi.cmake` 已产出，并用一个最小 F103ZE 工程（向量表 + 最小 `.ld` + `_write` 桩）**真编真链**：

| 环节 | 实测 |
|---|---|
| 配置 | `cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=… -DMCU_GCC_DIR=… -DMCU_LD_SCRIPT=…` → `Configuring done` |
| 编译 | `arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb -mfloat-abi=soft -std=gnu11 …` |
| 链接 | `--specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,--print-memory-usage` |
| 产物 | `mcufw`(elf) 5368 B、`mcufw.bin` 136 B、`mcufw.hex` 440 B |
| 内存 | `FLASH 136 B / 512 KB (0.03%)`、`RAM 4 B / 64 KB (0.01%)` |

**撞到并修掉的三个工具链文件通病**（都写在文件注释里，换谁写都会踩）：

1. **`try_compile` 子工程不继承 cache 变量**，而工具链文件会在子工程里再被 include 一次 → `MCU_GCC_DIR` 为空，报"未指定工具链目录 + CMAKE_C_COMPILER not set"。必须声明 `CMAKE_TRY_COMPILE_PLATFORM_VARIABLES`。
2. **列表变量直接嵌进字符串会展开成 `-mcpu=cortex-m3;-mthumb;…`**，gcc 报 `unrecognized -mcpu target: cortex-m3;-mthumb;-mfloat-abi=soft` → 必须先 `string(JOIN " " out ${list})`。
3. **`string(JOIN " " out "${list}")` 仍然保留分号** —— 引号让整个列表变成"一个参数"。必须**不加引号**展开。这条比第 2 条更阴，因为看起来只差一对引号。

### 6.12.4 CMSIS 头与 startup/ld 的实测落地（2026-11-09）

`ARM.CMSIS.5.9.0.pack` 里只取三样东西，已落到 `tools\sdk\cmsis\`（合计 2.76 MB）：

| 落位 | 来源 | 实测 |
|---|---|---|
| `cmsis\Include\`（30 个头） | `CMSIS/Core/Include/*.h` | 含 `core_cm3.h`/`core_cm4.h`/`core_cm7.h`/`cmsis_gcc.h`/`mpu_armv7.h` 等 |
| `cmsis\Reference\ARMCM3|ARMCM4\` | `Device/ARM/ARMCM*/Source/GCC/startup_ARMCM*.S` + `gcc_arm.ld` | Apache-2.0，可作**自产 startup 的骨架** |
| `cmsis\LICENSE-ARM-CMSIS.txt` | 包根 `LICENSE.txt` | Apache-2.0，随包分发需保留 |

`CMSIS/DSP`（几十 MB）、`RTOS2`、`CoreValidation`、`Documentation` **一律不落盘**（体积大、首版不需要）。

**三步实测（都是真跑，不是推演）**

| 步骤 | 命令要点 | 结果 |
|---|---|---|
| 单独 include `core_cm3.h` | `-I cmsis\Include -c t.c` | ❌ **失败**：13 处 `unknown type name 'IRQn_Type'`、`__NVIC_PRIO_BITS undeclared` |
| 先器件头再 core 头（`#include "stm32f10x.h"`） | `-DSTM32F10X_HD -I <F1 Device/Include> -I cmsis\Include` | ✅ RC=0，`t2.o` 1108 B |
| 汇编 + 链接（ARMCM3 startup + `gcc_arm.ld` 改 4 个常量） | `-T f103ze.ld -specs=nano.specs -specs=nosys.specs` | ✅ RC=0；`FLASH 6056 B / 512 KB (1.16%)`、`RAM 592 B / 64 KB (0.90%)`；`Reset_Handler@0x08000470`、`__StackTop=0x20010000`、`.text VMA=0x08000000` |

**由此得到三条必须写进实现的纪律**

1. **`core_cm3.h` 不能单独 include**：它依赖器件头先定义 `IRQn_Type` 与 `__NVIC_PRIO_BITS`。正确顺序是 `#include "stm32f10x.h"`（STM32 的器件头末尾才会 include `core_cm3.h`）。模板里禁止出现裸 `#include "core_cm3.h"`。
2. **`--defsym=__ROM_BASE=…` 覆盖不了脚本里的常量**：第一次链接产物落在 `0x00000000`（objdump 实证），因为脚本内 `__ROM_BASE = 0x00000000;` 的赋值优先。→ `LdBuilder` 必须**直接改写脚本里的 ROM/RAM/stack/heap 四个常量**再交给链接器，不能靠命令行。
3. **CMSIS 的 startup 里是 `bl _start` 而不是 `bl main`**：加 `-nostartfiles` 会报 `undefined reference to '_start'`。两种正解：链接 newlib 的 crt0（去掉 `-nostartfiles`），或在自己产的模板里把这一条改成 `bl main` 并紧跟 `__libc_init_array`。

### 6.12.5 M1 起步落地：REG 模板三件套 + 生成器竖线（2026-11-09）

**已落代码（全部真编真跑，不是设计稿）**

| 层 | 模块 | 职责 | 状态 |
|---|---|---|---|
| domain | `svd_interrupts` | 从 SVD 抽 `<interrupt>`（名字+序号），同号去重、按号排序、截断不丢数据 | ✅ 单测覆盖 |
| domain | `ld_script_builder` | 由 IROM/IRAM 生成 `.ld`：6 个常量写进脚本本体 + copy/zero 表 + 栈堆断言 | ✅ 单测覆盖 |
| app | `template_catalog` | 四套模板的**数据描述**（文件清单/资产要求/是否已实现），加模板不改代码 | ✅ REG 实现，SPL/LL/HAL 明确拒绝 |
| app | `device_resolver` | 订购型号 → 器件名三级匹配：器件名 → variant → 最长前缀 | ✅ 单测覆盖 |
| app | `project_generator` | pack + 器件 + 模板 → 可构建工程（17 个文件） | ✅ 端到端实测 |
| tools | `mcupack_gen` | 生成器 CLI，不进 IDE 也能出工程 | ✅ |
| tests | `test_domain` / `test_generator` | Qt Test + ctest，13 个用例 | ✅ 8+7 全通过 |

**生成的工程结构（F103ZE / REG）**

```
<工程>/CMakeLists.txt          目标 + 头目录 + 器件宏（来自 pdsc compile@define）
<工程>/CMakePresets.json       debug/release 两个 preset，工具链文件用 ${sourceDir} 宏
<工程>/cmake/arm-none-eabi.cmake
<工程>/ld/stm32f103ze.ld       4 个内存常量 + copy/zero 表
<工程>/src/startup.c           68 项向量表（16 系统 + 52 外设，弱符号 alias）
<工程>/src/system_clock.c      HSE 8 MHz → 72 MHz，起振失败自动退回 HSI
<工程>/src/syscalls.c          _write → USART1（115200），printf 直接能打印
<工程>/src/main.c              USART1 打印 + PA5 翻转
<工程>/include/                器件头 2 个 + CMSIS Core 5 个
<工程>/mcupack/mcu_project.json 器件/模板/工具链/中断数
```

**真编真链实测（`cmake --preset debug` → `cmake --build --preset debug`）**

| 项 | 结果 |
|---|---|
| 配置 | CMake 3.30.5 + Ninja + arm-none-eabi-gcc 12.3.1，preset 的 `${sourceDir}` 宏正常展开 |
| 编译 | 4 个 C 文件全部通过（`-std=gnu11 -Wall -Wextra`） |
| 链接 | `FLASH 5088 B / 512 KB (0.97%)`、`RAM 432 B / 64 KB (0.66%)` |
| 产物 | `stm32f103ze`(elf 35964 B)、`.bin` 5184 B、`.hex` 14644 B，POST_BUILD 自动产出 |
| 向量表 | `g_pfnVectors = 0x08000000`（`nm` 实证），`__StackTop = 0x20010000` |
| 弱符号 | `USART1_IRQHandler = 0x080001b8 (W)`，可被用户代码覆盖 |
| 第二器件 | `STM32F103VCT6` → 器件 `STM32F103VC`，`__ROM_SIZE=0x00040000`、`__RAM_SIZE=0x0000C000` |

**这次真编译暴露的 5 个坑（已修，都是"看着对、一编就错"）**

1. **生成的源码不能照抄 pdsc 的 header 相对路径**：pdsc 写 `Device/Include/stm32f10x.h`，头拷到 `include/` 后必须 `#include "stm32f10x.h"`（basename）。否则 `fatal error: Device/Include/stm32f10x.h: No such file or directory`。
2. **`compile@define` 必须落到 `target_compile_definitions`**：`stm32f10x.h` 靠 `STM32F10X_HD` 分派器件定义，漏了就是 `#error "Please select first the target STM32F10x device"`。
3. **copy/zero 表符号不能用 CMSIS 的保留名**：`cmsis_gcc.h` 已声明 `extern const __copy_table_t __copy_table_start__`，若再声明 `uint32_t[]` 直接 `conflicting type qualifiers`。→ 链接脚本与 startup 统一改用 `__mcupack_copy_table_start__` 等前缀名。
4. **`-nostartfiles` 下 `__libc_init_array` 找不到 `_init`**：crti.o 不参与链接，`undefined reference to '_init'`。→ startup.c 里给 `_init`/`_fini` 空实现（固定在模板里，不靠链接参数绕）。
5. **`startup.c` 不要 include `core_cm3.h`**：§6.12.4 纪律①在这里第二次复现（`IRQn_Type` 未定义）。startup 只需要 `stdint.h`，器件头由其他 `.c` 负责引入。

**另有一条 pack 事实（推翻原假设）**

`Keil.STM32F1xx_DFP.2.4.0` 整包**没有任何 `<variant>` 节点**（全包搜索 `STM32F103VCT6` 零命中）。所以 M38 的别名规则不能依赖 pack，必须有"最长器件名前缀 + 残差 ≤4 字符"的推导兜底（实测 `STM32F103VCT6 → STM32F103VC`、`STM32F103ZET6 → STM32F103ZE` 均命中）；命中后必须**明确告知用户这是推导结果**，不能静默替换。

### 6.12.6 板级实测：德飞莱 LY-M3S V1.0（STM32F103ZET6）

原理图 `开发板原理图/德飞莱STM32开发板尼莫M3S V1.0电路图.pdf` 有文字层，用 PyMuPDF 按坐标抓网标 + 600 DPI 局部放大逐块核对，得到下面这些**板级事实**（不是猜的）：

| 项 | 实测值 | 依据 |
|---|---|---|
| 主控 | **STM32F103ZET6**（LQFP144，144 脚全引出） | U3 符号 + 1..144 引脚表 |
| HSE | **8 MHz**（Y1 `8M` + C11/C12 22pF） | 晶振网络 |
| LSE | 32.768 kHz（Y2 MC306） | RTC 网络 |
| 用户 LED | **LED2→PE5、LED3→PB5**，阳极经 R18/R20 1K 接 3.3V，**低电平点亮** | 局部放大：3.3V→LED→1K→PE5/PB5 |
| 电源 LED | LED1 由 3.3V→R2 1K→LED→GND，**不可控** | 电源稳压块 |
| 按键 | KEY0=**PA0**（接 3.3V，需下拉）；KEY1=PE4、KEY2=PE3、KEY3=PE2（接 GND，需上拉） | 用户按键块 |
| 串口 | **PA9/PA10 = USART1**，同时接 MAX3232（DB9）与 CH340G（USB 虚拟串口，网标 TXD1/RXD1） | 两处网络核对 |
| 调试 | J7 SWD：3.3V / TMS(PA13) / TCK(PA14) / GND；另有 20 芯 JTAG | SWD 接口块 |
| 蜂鸣器 | PB8（Q1 9014 驱动，低电平鸣） | 蜂鸣器块 |

**据此生成并真编译了一版可烧固件**（`out\board-m3s`）：

```powershell
mcupack_gen tools\Keil.STM32F1xx_DFP.2.4.0.pack --device STM32F103ZET6 `
           --out out\board-m3s --hse 8000000 --led E5 --led-active-low
cmake --preset debug
cmake --build --preset debug
```

| 项 | 结果 |
|---|---|
| 器件解析 | `STM32F103ZET6` → `STM32F103ZE`（前缀推导，带告警）；IROM `0x08000000/0x80000`、IRAM `0x20000000/0x10000` |
| 编译 | 4 个 C 文件通过；`FLASH 5384 B / 512 KB (1.03%)`、`RAM 432 B / 64 KB (0.66%)` |
| 产物 | `.hex` 15483 B（首记录 `:020000040800F2` → 基址 **0x08000000**）、`.bin` 5480 B |
| 向量表 | 首字 `00000120` = **0x20010000**（栈顶），第二字 `1D020008` = **0x0800021D**（Reset_Handler，Thumb 位） |
| 串口 | USART1 115200（PA9 复用推挽 50 MHz、PA10 浮空输入），`printf` 走 `_write` → 硬件串口 |

**顺手修掉的一处写死**：生成器原来把点灯脚写死成 `PA5` —— 而这块板 PA5 是 **SPI1_SCK**（接 W25Q64 与 nRF24L01），点它没有任何可见效果。现改为 `GenerationRequest.ledPort/ledPin/ledActiveLow` + CLI `--led <Pn>` / `--led-active-low`，默认仍 A5（不破坏既有工程），板级值由调用方给。

### 6.12.7 仿真链路：QEMU 实测（本机 D:\Program Files\qemu）

**先给结论**：QEMU 能当「编译 → 链接 → 启动 → 串口打印」的冒烟台，但**不能替代上板**。原因是它没有 STM32F103 机型，且不建模 GPIO/RCC。

| 事实 | 实测证据 |
|---|---|
| QEMU 版本/路径 | `D:\Program Files\qemu\qemu-system-arm.exe`（用户自装） |
| 可用 ARM 机型里的 STM32 家族 | `microbit`(M0)、`netduino2`(M3/F205)、`netduinoplus2`(M4/F405)、`olimex-stm32-h405`(M4/F405)、`stm32vldiscovery`(M3/F100, 128 KB/8 KB) |
| **没有 F103 机型** | `-M help` 全表无 stm32f103；F103ZE 固件（512 KB/64 KB）喂给 `stm32vldiscovery` → `qemu: fatal: Lockup: can't escalate 3 to HardFault (current priority -1)` |
| F103ZE 喂给 F4 机型 | `netduinoplus2` / `olimex-stm32-h405`：**无任何输出、也不崩**（F1 的 RCC(0x40021000)/GPIO(0x40010800) 在 F4 地址空间不成立，写被丢弃） |
| **能跑通的组合** | 用同一个 pack 生成 **STM32F100RB**（128 KB/8 KB，LED=PC8 低有效）→ `-M stm32vldiscovery` 真启动，串口输出 `[mcupack] STM32F100RB ready, core 8000000 Hz` + `LED = PC8` + 3 秒内 **437 行 tick** |

**为什么主频打印成 8 MHz**：QEMU 不建模 RCC，`RCC->CR` 读回 0 → `HSERDY` 永不为 1 → `system_clock.c` 里那段 `for (i<0x2000)` 超时回退分支生效 → HSI 8 MHz。副作用是好事：这条「晶振没起振就退回 HSI」的保命路径被真跑过一次（板上晶振虚焊/没焊时走的就是它）。

**由此暴露的两个待办**（已记入 M 表）：

1. `system_clock.c` 里 `while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {}` 与 `while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}` 是**无超时死等**。QEMU 里因为 HSE 先失败没走到；但真实板上若 HSE 起振而 PLL 不就绪（供电不足/晶振抖动），固件会永久卡在这里。→ 两处都加超时 + 退回 HSI。
2. QEMU 不建模 GPIO：写 `ODR` 被丢弃、不 fault，所以**灯看不到**。仿真只能验「启动 + 串口 + 主循环在转」，不能验点灯。

**工具与用法**（已落地脚本，可直接跑）：

```powershell
# 生成与 QEMU stm32vldiscovery 内存完全对齐的 F100RB 工程 → 编译 → 跑 3 秒 → 截串口
.\scripts\qemu-run.ps1                 # 退出码 0 = 看到 ready 且 tick >= 2
.\scripts\qemu-run.ps1 -Seconds 6 -Keep # 跑 6 秒，保留生成工程和日志
.\scripts\qemu-run.ps1 -Device STM32F103ZET6 -Machine netduinoplus2   # 反例：机型不匹配，退出码 2
```

**零依赖的补充：主机桩仿真**（`tests/host_sim/`，不需要 QEMU、不需要硬件）

- 做法：把生成的 `main.c` 用 MSVC 编到 PC 上，`stm32f10x.h` 换成假寄存器头，`__NOP()` 换计数桩，每跑满一次 `delay(200000)` 采样一次 LED 端口 `ODR`。
- 实测：`SIM samples=0101 bad=0 first=0 baud=115200 clockBit=1 APB2ENR=0x00000040 GPIOE_CRL=0x00200000` —— 点灯真的在翻转、首拍是低电平（低有效一致）、波特率传对、GPIOE 时钟位已置、CRL 的 MODE=10 推挽 2 MHz 也对。
- 定位：它验的是**代码逻辑**（极性/翻转/参数），QEMU 验的是**镜像能不能启动 + 串口通路**，两者都不能替代板上的时序与外设。

**想要 F103 的外设级仿真**：只有 Renode（官方支持板列表里有 `ST Micro STM32F103 Blue Pill` / `stm32f103.resc`）。本机 `github.com` 直连不通、`ghproxy.net` 403、`gh-proxy.com` 502，安装包暂时拿不到；等有可用通道再装，届时在这里补一节实测。

**已知小噪音**：gcc 12 链接时报 `warning: stm32f103ze has a LOAD segment with RWX permissions`——`.ld` 没写 `PHDRS`，不影响功能，后续在 `ld_script_builder` 里补上收掉。

**外部资料辨伪（2026-11-09）**：网上那篇《Qemu 模拟 STM32F103》给的整套命令在**官方 QEMU 上跑不通**，别照抄：

| 文中说法 | 本机实测 |
|---|---|
| `-M stm32f103 -cpu cortex-m3 -bios bios.bin -dtb stm32f103.dtb` | `unsupported machine type: "stm32f103"`（rc=1）——上游 QEMU 从来没有 F103 机型，也没有哪个机身会为 STM32 吃 `-dtb` |
| “社区 dts 把 SYSCFG 错标 0x40010000，真实是 0x40013000” | 恰好反了：F1 的 **AFIO 就是 0x40010000**（重映射就在 AFIO_MAPR 里），0x40013000 在 F1 上是空的 |
| “`-s` 会自动带上 `-S`” | 也反了：`-s` 只是 `-gdb tcp::1234` 的缩写，**不会暂停 CPU**，要暂停得自己加 `-S` |
| “QEMU 对 GPIO/USART 四星可靠” | 只在**存在该机型的芯片**上成立；F103 压根没有机身，谈不上可靠 |

真正能用的是它的边界观：**电相关、时序精度、外部物理事件一律不模**。这与本节的实测结论一致（GPIO 写被丢弃、RCC 不建模、PLL 永远不就绪）。F103 的外设级仿真只有 Renode 这一条路。

### 6.12.8 官方文档对账：QEMU 到底能给 MCU 插件做什么

QEMU 官方文档 `docs/system/arm/stm32.html` 写得很清楚，逐条和本机实测对上了：

| 官方文档 | 本机实测对账 |
|---|---|
| STM32F1 系列只有 `stm32vldiscovery`（STM32F100RBT6），其余 F1 机型没有 | `-M help` 里 F1 只有它；F103ZE 固件喂进去直接 `Lockup: can't escalate 3 to HardFault` |
| **Missing devices 里第一项就是 GPIO controller** | GDB 在 `led_toggle` 断点命中 3 次，每次读 `0x4001100C`（GPIOC->ODR）都是 `0x00000000` —— 翻没翻根本看不见，是建模缺失，不是我们代码错 |
| Serial ports (USART) 在 Supported | 我们 F100RB 固件串口真出数据（ready + 437 行 tick/3 秒） |
| RCC 只对 **STM32F4** 建模（且仅 reset/enable） | F1 上 `HSERDY` 永不置位 → 走 `system_clock.c` 的 HSI 8 MHz 回退，打印 `core 8000000 Hz` |
| SPI / TIMER / ADC / EXTI / SYSCFG 在 Supported | 可用：做定时器/SPI/ADC 的**逻辑**冒烟是可行的 |
| DMA / Flash Interface / USB / CAN / I2C / GPIO / 看门狗 全在 Missing | 不能验：点灯、Flash 擦写、DMA 搬运、USB 枚举，一个都别指望 |

**QEMU 的能力边界（对插件的实际定位）**

| 能验 | 不能验 |
|---|---|
| 链接脚本是否让镜像落在正确地址、向量表前两个字对不对 | 点灯有没有亮（GPIO 不建模） |
| 启动流程能不能跑到 `main`、`__libc_init_array` 有没有炸 | 主频是不是真的 72 MHz（RCC 不建模，恒退 8 MHz） |
| `printf` → `_write` → USART 这条通路通不通 | Flash 擦写/选项字节/读保护 |
| 中断向量挂没挂上、SysTick/TIMER 逻辑对不对 | DMA、USB、CAN、I2C 时序 |
| GDB 断点/单步/读寄存器（见下） | 任何"电"相关（电平、驱动能力、噪声） |

**GDB 预演结果（这条对 D20 自研 RunConfiguration 有用）**

用 `-S -gdb tcp::1234,ipv4` 起 QEMU，再用 `arm-none-eabi-gdb` 连：

- 连上即停在复位处：`pc 0x800021c <Reset_Handler>`、`sp 0x20002000`
- `break main` → 命中 `main.c:41 SystemClock_Config();`，`print SystemCoreClock` 得 `8000000`
- `break led_toggle` → 三次命中都在 `main.c:29 LED_PORT->ODR ^= ...`

说明**「GDB Server + ELF + 符号 + 断点」这套链路在没有板子时就能先跑通**，P0-3 的调试接入可以拿它当第一道验证（真机只是把 `tcp::1234` 换成 J-Link/pyOCD 的端口）。

**唯一能真跑 F103 的第三方分支**：`qemu-system-gnuarmeclipse`（GNU MCU Eclipse / xPack 打包）

- 用法：`qemu-system-gnuarmeclipse --board BluePill --image xxx.elf`，`--board help` 里列了 `BluePill`(STM32F103C8T6)、`STM32-H103` / `STM32-P103`(F103RB)、`NUCLEO-F103RB`；它会画出板子、LED 真的闪，还支持 `-S -s` 接 GDB。
- 障碍：该分支**已于 2022 年 deprecated**，二进制只在 GitHub Releases（本机不可达）；npm 上的 `@xpack-dev-tools/qemu-arm@8.2.6-1.1` 只有 8.9 KB 的空壳（二进制靠 postinstall 从 GitHub 拉）。**拿不到包，这条路暂时走不了**。
- 拿到之后的用法（先记下）：生成 STM32F103C8 工程（64 KB/20 KB）→ `--board BluePill` → 按 §6.12.7 的 GDB 参数调试；要模拟我们的 ZET6 板子则没有对应 board，只能自己改 machine。

**结论**：QEMU 这条线到此为止，别再往"让 QEMU 变真板"上投时间。冒烟验证用 `scripts/qemu-run.ps1`（F100RB profile）+ `tests/host_sim`（逻辑），真实外设留给上板；外设级仿真若要补，优先级排在 Renode 之后。

#### 6.12.8.1 外部资料定级（2026-11 共 5 篇，按可用性排序）

| 资料 | 级别 | 判断依据 |
|---|---|---|
| QEMU 官方 `docs/system/arm/stm32.html` | **A 权威** | 机型表、Supported/Missing 设备清单与实测逐条吻合；F1 只有 `stm32vldiscovery`，GPIO 明确在 Missing |
| 博客园《qemu上跑stm32》（netduinoplus2 + F405 CubeIDE 工程） | **B 可用经验** | 给的是官方机型能跑的路径，`-kernel <elf>` + USART1 映射到控制台 + `-gdb tcp::10101 -S` 都对；还贴了 `stm32f405_soc.c` 的 `usart_addr[]`（`0x40011000`＝USART1）。**顺带解释了我们的惑**：F103ZE 固件跑 netduinoplus2 为何静默——F1 的 USART1 在 `0x40013800`，而 F405 这个地址是 **SYSCFG**，写进去等于写进配置寄存器，串口永远没被碰到 |
| hawkinchina《QEMU 仿真模拟 STM32F103 开发板》 | **B- 有价值但有门槛** | 指出唯一能真跑 F103 的 `qemu-system-gnuarmeclipse --board BluePill`（F103C8T6，还能画板子、LED 真闪）。但该分支 2022 年已 deprecated，二进制只在 GitHub Releases，本机不可达 |
| CSDN《Qemu-STM32(十二)：STM32F103 框架代码添加》（yanl1229 系列） | **C 技术参考** | 真在给 QEMU 源码加 `stm32f103_soc` + 板级 + 逐篇加 GPIO/UART 模型，是"自己造 F103 机型"的完整蓝图。但它是**源码级 fork**，不是能直接用的二进制 |
| CSDN《手把手教你为 Qemu 添加 STM32F103 芯片支持》（blue42，2026-02） | **C- 二手改写** | 内容与上一篇同源、更泛（大段讲 QOM/MemoryRegion 概念），代码被截断，实际信息量低于原作。看原作即可 |

#### 6.12.8.2 自建 F103 机型的成本（若真要做，才照这个估）

| 步骤 | 内容 | 估时 |
|---|---|---|
| 0 | Windows 上编 QEMU 的环境（MSYS2/mingw-w64 + glib2 + pixman + ninja + python） | 1~2 天（本机目前没有 MSYS2） |
| 1 | `stm32f103_soc.{h,c}`：SoC 骨架、内存映射（作者那份是 FLASH 128K / SRAM 20K 硬编码，代表 F103RB/C8 档） | 1 天 |
| 2 | 板级文件 + 内存按型号参数化（要让 ZET6 的 512K/64K 也能用，就不能写死） | 1 天 |
| 3 | GPIO 模型（`CRL/CRH/ODR/IDR/BSRR`，引脚状态→可视化 LED） | 1~2 天 |
| 4 | RCC 模型（`CR/CFGR`，让 `HSERDY/PLLRDY/SWS` 真能置位，主频才对） | 2~3 天 |
| 5 | USART 复用现成 `stm32f4xx-usart`，改基址表 | 0.5 天 |
| 合计 | 到"能点灯 + 串口 + 主频对"约 **1~2 周**，且要长期跟着上游 QEMU 维护 | — |

#### 6.12.8.3 直接把 Qemu-STM32 系列补丁套到现版 QEMU 上：三处硬伤

那套补丁给的是 **QEMU 5.0 时代**的写法，贴到我们这台 8.x/9.x 上是不通的：

| 硬伤 | 具体位置 | 后果 |
|---|---|---|
| ① 设备模型 API 过期 | `sysbus_init_child_obj()`（5.0 后改为 `object_initialize_child()`）、`qdev_create()`（已废弃为 `qdev_new()`/`qdev_realize()`）、`.props`/`dc->props`（已改为 `device_class_set_props()`） | 直接编译报错，要按新 API 逐处改写 |
| ② 构建体系过期 | 改 `hw/arm/Makefile.objs` + `default-configs/*.mak` | 现在全是 meson + `hw/arm/Kconfig`，这部分要重写成 `meson.build` 里的 `arm_ss.add(when: 'CONFIG_STM32F103_SOC', ...)` |
| ③ 只有骨架、没有外设 | 这篇（十二）只加了 `stm32f103_soc.{h,c}` 和板级内存映射 | 照做完只能"启动、跑、**无输出、无灯**"——USART/GPIO/RCC 在后续篇（十三…）才有 |

另外两处与我们目标不符：内存 **写死 128 KB / 20 KB**（作者板子是 F103C8/RB 档），要模拟我们的 **ZET6（512 KB/64 KB）** 就得把这四个宏改成按机型参数传入；工程源码仓库在 GitHub（`yanl1229/qemu-5.0`），本机同样拿不到。

**判定**：值得收藏当"自建机型"的思路参考，**不能当可复用补丁**；真要做得按 §6.12.8.2 重新实现一遍。优先级仍排在 Renode 之后。

**结论（架构层面，比省不省事更重要）**：模拟器**不进插件包**。插件只维护一份 `SimulatorProfile` 数据（机型名、内存覆盖参数、启动命令行模板、串口怎么接），QEMU / Renode / xPack 都只是它背后的一个可执行文件——和 pyOCD、J-Link GDB Server 的定位一样。这样"QEMU 只有 F100 机型"这种上游限制，就只是 profile 表里一行数据的问题，不会把插件绑死在某一个模拟器版本上。

### 6.13 设置页与新建工程向导（字段级规格）

> 回答两个必答问题：**插件有没有"必要参数"的设置入口？新建工程有没有引导？**
> 结论：规划里早就有这两个模块（§6.7 集成点、M3 原型、M32 持久化），但一直只有"文字流程"，没有字段级定义。本节把它钉死，作为 P0-2 的施工图。

#### 6.13.1 为什么这两个东西不能再拖

| 缺了会怎样 | 具体表现 |
|---|---|
| 没有设置页 | 每次生成都要手填 pack 路径 / gcc 目录 / CMSIS 目录，"一键"直接不成立；换台机器就得改一遍命令行 |
| 没有向导 | 器件选择、模板、时钟、栈堆、调试参数全靠命令行猜，P0-2 这个里程碑根本不存在 |
| 两者边界不清 | 全局设置和每工程参数混在一个文件里 → 两个工程互相覆盖（D22 已经踩过一次） |

#### 6.13.2 设置页（工具 → 选项 → **MCU Pack**，`Core::IOptionsPage`，**五个子页**）

> 口径修正（2026-11-09）：本节早先写作"三个子页"，实际字段表列了 5 组，
> 实现按 **5 个子页**走（环境与路径 / 生成默认 / 调试与烧录 / 网络与下载 / 诊断与日志）。

**子页 1「环境与路径」**

| 键（前缀 `McuPack/`） | 类型 | 默认 | 校验 | 现状 |
|---|---|---|---|---|
| `packs/roots` | stringList | 空 → 用 `tools/packs` | 目录存在，重复自动去重 | ✅ 已实现（`PackLocator`，实测 17/21 可解析） |
| `packs/autoScan` | bool | true | — | ✅ 已实现（`PackLocator` 懒扫描 + (size,mtime) 缓存） |
| `toolchain/gccDir` | string | 自动探测（PATH + `tools/sdk/gcc-*`） | 存在 `bin/arm-none-eabi-gcc.exe` | ✅ 已实现（`<工具根>/sdk/gcc-<prefer>` → 回退扫 `gcc-*`） |
| `toolchain/gccPrefer` | string | `12.3` | 必须在已探测列表里 | ✅ 已实现（只当目录名用，不做版本比较，D27） |
| `cmsis/includeDir` | string | `tools/sdk/cmsis/Include` | 含 `core_cm3.h` | ✅ 已实现 |
| `tools/pyocdDir` / `jlinkDir` / `openocdDir` | string | 空 = 自动探测 | 可执行文件存在 | ✅ 键与诊断已实现（P0-3 消费） |
| `tools/aria2Path` | string | 空 = 用 Qt 原生下载 | 存在 `aria2c.exe` | ✅ 键与诊断已实现（§6.8.6 消费） |

**子页 2「生成默认」**

| 键 | 默认 | 说明 | 现状 |
|---|---|---|---|
| `gen/defaultTemplate` | `reg` | 必须是 `implemented=true` 的模板，否则下拉里置灰 | ✅ 已支持（`TemplateCatalog.implemented`） |
| `gen/hseHz` | `8000000` | D24；生成 `system_clock.c` 用 | ✅ 已支持（`hseHz`） |
| `gen/stackSize` / `heapSize` | `0x400` / `0xC00` | 压到 RAM 的 1/4 以内 | ✅ 已支持 |
| `gen/optLevel` | `-O0`（debug）/ `-Os`（release） | 写进 preset | ✅ 已补（`MCU_OPT_LEVEL`） |
| `gen/cStd` | `gnu11` | D26 | ✅ 已补（`MCU_C_STD`，默认 gnu11） |
| `gen/printfUart` | `USART1` | `syscalls.c` 的 `_write` 走哪个串口 | ✅ 已补（USART1/2/3；`-` = 关闭） |
| `gen/led` | `A5` | 示例代码点灯脚（`A5`/`E5`/`-`） | ✅ 已支持（`ledPort/ledPin/ledActiveLow`） |
| `gen/autoBuildAfterGenerate` | true | 生成后自动 configure + build | 键已实现（执行留给向导第 3 步） |
| `gen/force` | false | 目标目录非空是否覆盖 | ✅ 已支持 |

**子页 3「调试与烧录默认」**

| 键 | 默认 | 说明 | 现状 |
|---|---|---|---|
| `debug/backend` | `pyocd` | D12：pyOCD 默认 / J-Link 自家 GDB Server / OpenOCD 兜底 | ✅ 设置页+向导+`mcu_project.json` 全链（设置子页 v2.32；server 消费见 §6.6.5） |
| `debug/probePreference` | `jlink-first` | D30 建议②：优先级 + 记序列号 | ✅ v2.35 全链：设置键 + DebugPage 探测自动预选（probe_selector 纯函数）+ 真机冒烟 |
| `debug/lastProbeSerial` | （空） | D30「记住上次序列号」：探测/手选时写、下次扫描优先 | ✅ v2.35（选择时写；P0-3 真连接时也可覆盖） |
| `debug/connectMode` | `auto` | M47 连接模式：auto / under-reset / pre-reset（仅 pyOCD 有等价参数） | ✅ v2.35：向导下拉 → `mcu_project.json` debug 段 → `--connect` |
| `debug/portBase` | `3333` | gdb server 起始端口，冲突顺延（§6.6.4） | ✅ 设置页+向导+json（顺延逻辑在 buildDebugServerPlan/pickFreeTcpPort，16 例） |
| `debug/freezeWatchdog` | true | D31 建议③：调试时冻结 IWDG | ✅ 设置页+向导+json（pyOCD 侧接线留 note，见 M48） |
| `debug/flashVerify` | true | 烧录后 `compare-sections` | ✅ 设置页+向导+json（P0-3 烧录链路消费） |
| `debug/timeoutSec` | `30` | 只烧录超时 | ✅ 设置页+向导+json |

**子页 4「网络与下载」**（§6.8 用）：`net/offlineMode`(false)、`net/proxyMode`(system/none/manual)、`net/mirror`(auto = 官网 → GitHub 加速 → 手动链接)、`net/concurrent`(4)、`net/keepPacksDays`(30)。

**子页 5「诊断与日志」**：`log/level`(info)、`log/keepDays`(7)、`diag/lastCheck`（上次 SelfCheck 结论缓存）。

**归属规则（这条最重要，写错就会互相覆盖）**

| 参数 | 放哪 | 理由 |
|---|---|---|
| HSE、栈/堆、printf 串口、优化等级、LED 脚 | **每工程**（向导页写入 `mcupack/mcu_project.json`），设置页只提供"新建时的默认" | 不同板子晶振不同，全局写死必然错 |
| 探针序列号、后端选择 | 全局默认 + 工程可覆盖（三层优先级 §6.6.4） | 同机两台探针要按工程绑定 |
| gcc 目录、pack 根、CMSIS 目录、代理、镜像源 | **只放全局** | 与工程无关，属机器环境 |
| 端口起始值 | 全局默认，工程可覆盖 | 一个工程被占用时另一个要能换 |

存储：全局走 `Core::ICore::settings()`（`Utils::QtcSettings`，键前缀 `McuPack/`），工程态只进 `mcupack/mcu_project.json`，多版本 pack 用 `packId@version` 区分缓存（D22）。**除 `app/SettingsStore` 外，任何模块不许直接摸 QSettings。**

#### 6.13.3 新建工程向导（`Core::IWizardFactory` + `Utils::Wizard`，6 页）

| 页 | 字段 | 默认来源 | 校验 |
|---|---|---|---|
| **P1 工程** | 工程名、目录、语言（C/C++）、生成后打开 | 上次使用值 → `untitled` | 目录可写、非空时提示会覆盖 |
| **P2 Pack 与器件** | pack 下拉（已装）、搜索框（支持 `ZET6` 这种订购型号）、器件树（厂商→系列→型号）、右侧事实卡（内核/Flash/RAM/算法/SVD 中断数/core 头） | `packs/roots` 扫描结果 + 上次器件 | 器件存在；无 variant 时显示"按前缀推导到 X，确认？"（复用 M38 告警，不静默替换） |
| **P3 模板与时钟** | 模板单选（REG/SPL/LL/HAL，未实现的置灰并显示原因）、HSE（8/12/16/25/自定义）、栈/堆、printf 串口（USART1..）、LED 引脚（`-` 表示不点灯） | 设置页 `gen/*` | 栈+堆 ≤ RAM × 1/4；HSE 1~50 MHz；模板必须 implemented |
| **P4 工具链与构建** | gcc 目录（带探测结果绿/黄/红）、preset（debug/release）、优化等级、C 标准、生成后立即构建 | `toolchain/gccDir` | 编译器可执行存在且 `--version` 成功 |
| **P5 调试与烧录** | 后端（pyOCD/J-Link/OpenOCD）、探针（枚举到 J-Link/DAPLink，带序列号）、端口起始、冻结看门狗、烧录后校验 | 设置页 `debug/*` + 探针枚举 | 后端可执行存在；端口未被占用时给提示 |
| **P6 汇总** | 将写入的文件树、将执行的命令（`cmake --preset debug`）、冲突提示、预计 Flash/RAM 占用 | 前 5 页结果 | 生成按钮 = 唯一出口 |

交互底线：**每一页都有"恢复默认"**，P1 上有 **「全部用默认」**（M2 一键默认的直接落点）；`Next` 时校验不通过就不让翻页（而不是到最后才报错）。生成动作仍然只经 `ProjectGenerator::generate()`，页面不写文件。

**6 页落地状态（v2.22）**：P1~P3 ✅（v2.20）、P4~P6 ✅（v2.22）。P4 的"preset（debug/release）"未做成开关——生成器两种 preset 都写，选哪个是构建时的事，多一个开关只会制造歧义；P4 的"生成后立即构建"也没做：`autoBuildAfterGenerate` 仍只有键无执行体，页面上已写明"尚未接线（P0-3）"，不放假开关。P6 的"预计 Flash/RAM 占用"同理——生成阶段没有 size 结果，改为如实说明"编译后才知道"。"恢复默认"按钮尚未加（各页当前以设置页默认值初始化一遍，功能等价，按钮只是再点一次），记为 P0-2 收尾项。

#### 6.13.4 字段 ↔ `GenerationRequest` 映射（看契约够不够）

| 向导/设置字段 | `GenerationRequest` | 状态 |
|---|---|---|
| 器件（含订购型号） | `deviceName` | ✅ 已有（内部走 `DeviceResolver`） |
| 模板 | `kind` | ✅ 已有 |
| 输出目录 / 工程名 | `outputDir` / `projectName` | ✅ 已有 |
| gcc 目录 / 工具链文件 / CMSIS 目录 | `gccDir` / `toolchainFile` / `cmsisIncludeDir` | ✅ 已有 |
| HSE / 栈 / 堆 | `hseHz` / `stackSize` / `heapSize` | ✅ 已有 |
| 点灯脚 | `ledPort`/`ledPin`/`ledActiveLow` | ✅ 本轮新增 |
| 优化等级 / C 标准 | `optLevelDebug` / `optLevelRelease` / `cStd` | ✅ 2026-11-09 补齐（写进 preset 的 `MCU_OPT_LEVEL` / `MCU_C_STD`） |
| printf 串口 | `printfUart` | ✅ 2026-11-09 补齐（USART1/2/3，选错当场 warning 并回退） |
| 后端 / 探针 / 端口 | `debugBackend` / `probeSerial` / `portBase` | ✅ **v2.22 已落盘**：写进 `mcu_project.json` 的 `debug` 段（P0-3 的 RunConfiguration 读这一段，不再猜 QSettings） |
| 冻结看门狗 / 烧录校验 | `freezeWatchdog` / `flashVerify` | ✅ **v2.22 已落盘**：同上 |
| Ninja 路径 | `ninjaPath` | ✅ 2026-11-09 新增（空 = 交给 PATH，不再写死 `D:/Qt`） |
| 调试超时 | `debugTimeoutSec` | ✅ v2.22 新增（P5 的 `timeoutSec`） |
| printf 串口 / 点灯脚（镜像） | `runtime.printfUart` / `runtime.led` | ✅ v2.22 落盘（给 P0-3 的调试面板读；源码里已有同样的值） |

结论：**核心垂直链路（器件→内存→SVD→ld→源码→CMake）的字段已经齐了**，缺的都是"调试与构建偏好"，补 6 个字段即可，不需要重构生成器。

#### 6.13.5 分层与"不许造上帝类"

| 模块 | 职责（一句话） | 禁止 |
|---|---|---|
| `app/settings`（`SettingsStore` + 5 分组） | 唯一读写 `McuPack/` 键的入口：后端 + 键前缀 + 快照 + 变更信号；字段级读写走五个分组类的 `read()` / `write()`（v2.33） | 页面/生成器直接读 QSettings；`read()` 里做推导 |
| `app/GenerationDefaults` | 由"设置页值 + 器件事实"推出建议值 | 页面自己算默认值 |
| `infra/pack` `PackLocator` | 扫 `packs/roots` 建 pack 列表与器件索引 | 页面里解压/读 zip（**归属已落地 2026-11-09（M59）**：代码在 `src/infra/pack/`，命名空间 `McuPack::Infra`） |
| `app/ProjectGenerator`（+ `ProjectRenderer`） | 纯函数：Request → 文件（渲染在 `ProjectRenderer`，写盘在 `infra/fs`，v2.31） | 认识 QWizardPage / 弹窗 |
| `app/pack_report` | 纯函数：`PackParseResult` → 弹窗行文本（v2.34） | 认识 QWidget / 选图标 |
| `ide/menu_actions` | 菜单与四个动作、worker 线程编排、弹窗（v2.34） | 拼 CMake 文本 / 解析 pdsc / 定结论文案 |
| `ui/settings_page/*` | `McuPackSettingsWidget` + 5 个 `SettingsTab`，只绑字段 + 校验（`IOptionsPage` 在 `ide/options_page`） | 拼 CMake 文本、写工程文件、include coreplugin |
| `ui/wizard/*` | 每页一个 `QWizardPage` 子类，只收集字段 | 跨页直接互相调用内部状态 |

数据流：`设置页 → SettingsStore → GenerationDefaults → 向导页 → GenerationRequest → ProjectGenerator → 文件 → （P0-3）DebugPreset 预填`。单向，不回头。

#### 6.13.6 P0-2 拆成四步，每步都能验

| 步 | 内容 | 验收（可执行） |
|---|---|---|
| 1 | `SettingsStore` + 设置页骨架（路径/生成/调试三页 + 校验） | 改 gcc 路径后「诊断」由红转绿 |
| 2 | `PackLocator` 扫目录 + 器件索引 | 不传 `--pack` 也能列出 F1/F4 全部器件 |
| 3 | 向导 P1~P6 + 直接调 `ProjectGenerator` | 向导产出的工程 `cmake --preset debug` 一次通过（**✅ 已验**：等价参数端到端 4.9 s 配置通过、5 步构建全绿；IDE 内手点待人工复验） |
| 4 | 向导 P4~P6 + 写 `mcu_project.json` + 预填调试参数 | F5 停在 `main`（与 P0-3 合并验收） |

##### 6.13.6.1 第 1~3 步实施记录（2026-11-09/10，已完成）

落到仓库的模块（全部已进 `src/CMakeLists.txt`，不再是"只在磁盘上"的文件）：

| 层 | 文件 | 职责 | 验收证据 |
|---|---|---|---|
| app | `settings_store.{h,cpp}` | §6.13.2 全部键的唯一入口；30+ 键名集中为 `.cpp` 里的 `constexpr` 常量，页面里不出现 `QSettings` | `ctest -R settings` 通过：默认值、`<工具根>` 推导、脏检查快照、越界钳制（端口 80→3333、并发 99→4） |
| infra | `pack/pack_locator.{h,cpp}` | 扫根目录递归找 `*.pack`，按 (size, mtime) 缓存器件索引（M59 后归 `infra/pack`） | `mcupack_packs tools` 输出 **可用 pack 17/21**（F1 2.3.0/2.4.0 各 95 器件、F4 2.13.0/2.17.1/3.1.0 各 149、F2 38） |
| app | `environment_check.{h,cpp}` | 设置页「诊断」与工具菜单「环境诊断」同一份检查：tools 根 / pack 根 / gcc 版本 / 7 个工具链程序 / CMSIS 头 / ninja / cmake / pyocd·jlink·openocd·aria2 | 分级规则 Error 阻断、Warn 不阻断；`ok() = errors()==0` |
| ui | `ui/settings_page/mcupack_options_page.{h,cpp}` | 5 个子页；`apply/cancel/isDirty` 全走 `SettingsStore`；诊断前把界面待生效值灌进临时 `QSettings` 再跑检查 | 编译通过、随插件加载（工具菜单新增「设置…」直达 `Core::ICore::showSettings`） |
| tools | `tools/packs_probe/main.cpp` | `mcupack_packs <根目录...> [--find 器件] [--devices pack]`，第 2 步的脱机验收 | `--devices Keil.STM32F4xx_DFP.3.1.0.pack` 列出 149 器件 |
| plugin | `mcupackplugin.{h,cpp}` | 组装：`SettingsStore` + 设置页 + 「环境诊断」菜单（原「骨架已加载」弹窗删除） | 构建通过 |

**实测踩到的三件事（已修，写进代码注释）：**

1. **`Utils::QtcSettings` 私有继承 `QSettings`** —— 直接把 `Core::ICore::settings()` 传进 `QSettings*` 形参编译报 `C2243`。改法：`SettingsStore` 接收 `App::ISettingsBackend`（5 个纯虚函数），插件里用 `QtcSettingsBackend` 适配（键用 `Utils::keyFromString`，`allKeys()` 原样返回 `QStringList`）。好处顺带成立：单测/CLI 用临时 INI，完全脱离 IDE。
2. **`QZipReader` 解不开某些 pack** —— 中央目录条目 `extra field` 为 36 字节的包会打 `QZip: .ZIP specification version 788` 并返回空数据，`ARM.CMSIS.5.9.0.pack` 与 `Keil.STM32F4xx_DFP.3.1.0.pack`（最新 F4 包）全中。Python `zipfile` 能正常读出（204024 / 238665 字节），确认是 Qt 读取器限制而不是包损坏。改法：`PackArchive::read()` 在"条目存在但数据为空"时退回单条抽取，**先钉 `%SystemRoot%\System32\tar.exe`（bsdtar），再按名字找 `bsdtar/tar/7z/7za/unzip`**，并把用了哪个工具记进 `PackEntry.reader`。注意：PATH 上的 `tar` 可能是 GNU tar（不支持 zip），只按名字找会静默失败 —— 这正是第一次修完仍 15/21 的原因。
3. **`printfUart` 不能全串口支持** —— F103 高密度只有 USART1/2/3（USART6 属互联型、UART4/5 属超大容量）。生成器内置 `kUartPlans` 数据表，只列这三个；选到别的型号当场给 `warnings` 并回退 USART1，而不是生成一份编不过的代码。

**同时清掉的两处写死（D27）：**

- `CMakePresets.json` 的 `CMAKE_MAKE_PROGRAM` 不再写死 `D:/Qt/Tools/Ninja/ninja.exe`：默认不写（交给 CMake 从 PATH 找），只有用户显式给 `--ninja` / 设置项时才落盘。
- 优化等级与 C 标准改由 preset 的 `MCU_OPT_LEVEL` / `MCU_C_STD` 传入，`cmake/arm-none-eabi.cmake` 里只做 `CACHE STRING` 声明并拼进 `CMAKE_C_FLAGS_INIT` —— 12.3.1 + `-std=gnu11` 是默认值，15.2 及以后换 preset 就行，工具链文件不用改。

**端到端证据（不是推演）**：`mcupack_gen ... --device STM32F103ZET6 --printf-uart USART2 --opt-debug -Og --cstd c11` → 生成 → `cmake --preset debug` → `cmake --build --preset debug` 全绿；产物 `FLASH 5040 B / 512 KB (0.96%)`、`RAM 432 B / 64 KB (0.66%)`；`syscalls.c` 里是 `RCC->APB1ENR |= RCC_APB1ENR_USART2EN;`、`GPIOA->CRL` 的 PA2/PA3 位段、`USART2->BRR/CR1`；`CMakePresets.json` 里 `"MCU_C_STD": "c11"`、`"MCU_OPT_LEVEL": "-Og"`（release 为 `-Os`），且没有 `CMAKE_MAKE_PROGRAM`。

**第 1~2 步仍留的口子（不影响验收，写进待办）：**

- 工具根默认值现在有三级来源：设置项 `McuPack/paths/toolsRoot` → 环境变量 `MCUPACK_TOOLS_ROOT` → **自动探测**（各盘的 `mcuPlugin/tools`、`work/mcuPlugin/tools`、`tools`、`~/mcuPlugin/tools` 等处找含 `sdk/gcc-*/bin/arm-none-eabi-gcc.exe` 的目录）。实测 IDE 进程没有环境变量，靠自动探测命中 `E:\work\mcuPlugin\tools`；仍然不做“首次启动写回设置项”，只做派生。
- 4 个"非器件包"（`ARM.CMSIS-Driver.2.6.1`、`LVGL.lvgl.8.3.11/8.4.0/9.5.0`）在列表里显示为 `pdsc 内没有解析到任何 <device>` —— 这是正确结论（它们是驱动/中间件包），但后续商店里应加一列"包类型"，避免看起来像解析失败。（v2.53 已收口：解析不再当错误，各处提示改「该包不含器件描述（驱动/中间件包）」，安装可成功但带 warning，见 §6.8.7 尾款。）
- `packsContaining` 只能按"器件名"命中；F1 pack 整包无 `<variant>` 节点，所以输入订购型号 `STM32F103ZET6` 命中 0 个 —— 向导里的"订购型号 → 器件"换算要靠 `DeviceResolver` 的别名规则，不能指望 pack。
- 设置页的 `apply()` 还没接"改完立即刷新向导默认值"（等第 3 步向导落地后用 `SettingsStore::changed()` 订阅）。

##### 6.13.6.2 第 3 步实施记录（2026-11-10，已完成）

| 层 | 文件 | 职责 | 关键决定 |
|---|---|---|---|
| ui | `ui/wizard/project_page.{h,cpp}` | P1：工程名 + 目录 + 覆盖 | 目录默认 `QStandardPaths::DocumentsLocation`（不写死盘符）；工程名留空 = 用器件名小写；`isComplete()` 逐条判非法字符 `\/:*?"<>|`、目录可写、目标非空且未勾覆盖 |
| ui | `ui/wizard/pack_device_page.{h,cpp}` | P2：pack 下拉 + 器件搜索 + 事实卡 | 扫描用 `App::PackScanTask`（M61：不在 UI 线程递归扫）；搜索同时匹配 `name` 与 `variants`；事实卡列内核/Flash@地址/RAM/编译宏/core 头/SVD/算法数 |
| ui | `ui/wizard/template_page.{h,cpp}` | P3：模板 + HSE + 栈堆 + printf 串口 + LED | 模板来自 `TemplateCatalog::all()`，`implemented=false` 的一律置灰并显示 `implementedNote`；栈+堆 > RAM/4 直接判不完整 |
| ui | `ui/wizard/mcupack_wizard_factory.{h,cpp}` | `Core::BaseFileWizardFactory` 子类 | `create()` 拼三页并把 P2 的 `deviceChanged` 接到 P3 的 `setDevice`；`generateFiles()` 只拼 `GenerationRequest`，**不写任何文件内容** |
| app | `app/generation_defaults.{h,cpp}` | 仓库根 → `cmake/arm-none-eabi.cmake` | ① `MCUPACK_REPO` ② 可执行文件上溯 6 层找含该文件的目录 ③ 放弃（生成器只 warning）。D29 落地后改为随插件资源分发 |

**三条纪律及其落地方式：**

1. **写盘只由生成器做**：`generateFiles()` 返回的 `GeneratedFile` 全部标 `CustomGeneratorAttribute | ForceOverwrite`，框架既不重复写、也不再问"覆盖吗"；冲突检测与 `force` 仍归 `ProjectGenerator`（它已经有这套逻辑）。
2. **UI 不拼路径**：向导不自己算 toolchain 文件路径，统一走 `GenerationDefaults`；`gccDir` / `cmsisIncludeDir` 直接取 `SettingsStore`（已含 `<工具根>` 推导）。
3. **不许造上帝类**：三个页面各管一段字段、互不 include；工厂只做"字段 → `GenerationRequest`"的搬运，编排逻辑仍在 `ProjectGenerator`。

**线程安全（本轮补的一处）**：`PackScanTask` 原先只有 `run()`，页面析构时若扫描未完会触发 `QThread: Destroyed while thread is still running`。现三个任务类（`EnvironmentCheckTask` / `PackScanTask` / `PackParseTask`）析构统一走 `App::stopThread(this)`（v2.21：`requestInterruption()` + `wait(20 s)`，超时 `terminate()` + `wait(2 s)`）；插件侧 `aboutToShutdown()` 与析构也先停线程，否则 Qt 会在 `QThread` 仍在 run() 中被 delete 时 qFatal 掉整个 IDE。

**端到端证据（真跑）**：等价于向导默认参数
`mcupack_gen Keil.STM32F1xx_DFP.2.4.0.pack --device STM32F103ZET6 --hse 8000000 --led E5 --led-active-low --template reg --toolchain cmake/arm-none-eabi.cmake`
→ 生成 17 个文件 → `cmake --preset debug` **一次通过（4.9 s）** → `cmake --build --preset debug` 5/5 全绿 → `stm32f103ze.bin` **5732 B**、`FLASH 5636 B / 512 KB (1.07%)`、`RAM 436 B / 64 KB (0.67%)`；唯一的链接警告仍是已知的 `LOAD segment with RWX permissions`（`.ld` 未写 `PHDRS`，独立待办）。

**本轮没做的（写进待办，不许当"已完成"）**：
- IDE 内手点向导：本轮桌面控制不可用（虚拟桌面初始化失败、主桌面未授权），只做到"dll 内字符串 + 导入符号 `registerFactoryCreator` / `runWizardImpl` 均存在 + 插件加载无错误"，**真实点击仍待人工复验**。
- P2 事实卡的"SVD 中断数"：解析 867 KB SVD 属重活，按 M61 应在 worker 线程，留 P4 与器件树一起做。
- `cmake/arm-none-eabi.cmake` 的发布形态（D29）：当前靠上溯找仓库，装到 IDE 的插件在别人机器上找不到 → 生成器只给 warning。
- 设置页 `apply()` 仍未订阅 `SettingsStore::changed()`：向导每次打开时读一遍设置，改完设置后已打开的向导不会刷新（下次打开才生效）。

##### 6.13.6.3 第 4 步实施记录（2026-11-10，P4~P6 已完成；调试消费端仍归 P0-3）

| 层 | 文件 | 职责 | 关键决定 |
|---|---|---|---|
| ui | `ui/wizard/toolchain_page.{h,cpp}` | P4：gcc 目录 + 探测 + 优化等级 + C 标准 | 探测走 `ToolchainProbeTask`（M61：`QProcess::waitForFinished` 不能在 GUI 线程）；`isComplete()` 只判 `bin/arm-none-eabi-gcc.exe` 是否存在——探测红也允许继续（用户可以先出工程再装工具链），但页面如实标红 |
| ui | `ui/wizard/debug_page.{h,cpp}` | P5：后端 / 探针 / 端口 / 超时 / 冻结看门狗 / 烧录校验 | 后端可执行按 `EnvironmentCheck` 同一套名字找（`pyocd.exe` / `JLinkGDBServerCL.exe` / `openocd.exe`）并给红绿提示；**不拦**翻页（工程本身没问题）；探针只收序列号文本，**不做枚举**——枚举要跑 `pyocd list`，属 P0-3 的 `ProbeDetector` |
| ui | `ui/wizard/summary_page.{h,cpp}` | P6：汇总 + 冲突提示 | 只读，`initializePage()` 里现读前五页（改完前页再回来能刷新）；**不给"预计 Flash/RAM"**——生成阶段没有 size 结果，宁可空着 |
| app | `app/toolchain_probe_task.{h,cpp}` | P4 的后台探测 | `run()` 里调 `Infra::ToolchainProbe::probe(root, ToolchainProfile::gccArm(), 15000)`；析构走 `stopThread` |
| app | `project_generator.cpp` 的 JSON 段 | 字段落盘 | 新增 `debug{...}` 与 `runtime{printfUart, led}`；`GenerationRequest` 补 `debugTimeoutSec = 30` |

**为什么必须补 JSON 这一段**：v2.21 之前，`debugBackend` / `probeSerial` / `portBase` / `freezeWatchdog` / `flashVerify` 五个字段在 `SettingsStore`（有键有默认值）和 `GenerationRequest`（有默认值）里都存在，但 `mcu_project.json` 里一个都没有——如果 P5 只收集不落盘，就是又一次"字段只写不读"。现在的口径是：**工程跟着人走（参数进 JSON），设置跟着机器走（默认值留 QSettings）**。P0-3 的 `McuRunConfiguration` 读 JSON，不再从 `SettingsStore` 猜。

**端到端证据（真跑，v2.22）**：`mcupack_gen Keil.STM32F1xx_DFP.2.4.0.pack --device STM32F103ZET6 --hse 8000000 --led E5 --led-active-low --template reg --gcc tools/sdk/gcc-12.3 --toolchain cmake/arm-none-eabi.cmake --force`
→ 17 个文件 → `mcu_project.json` 的 `debug` 段实测：`backend=pyocd, portBase=3333, freezeWatchdog=true, flashVerify=true, timeoutSec=30, probeSerial=""`；`runtime` 段：`printfUart=USART1, led={port:"E", pin:5, activeLow:true}, interrupts=60`
→ `cmake --preset debug` + `--build --preset debug` 5/5 全绿 → `FLASH 5636 B / 512 KB (1.07%)`、`RAM 436 B / 64 KB (0.67%)`（与 v2.20 一致，本轮只加 JSON 字段，未动源码生成）。

**验证方式**：`test_generator` 的 `generateF103Ze` 里加了 10 条 JSON 断言（debug 六个键全查 + runtime 的 printfUart / led.pin）。这些断言与端到端是同一份证据的两端：单测锁住字段名，端到端锁住"真生成真编译"。

**本轮没做的**：
- IDE 内手点 P4~P6：桌面控制仍不可用，只到"编译通过 + 单测 + CLI 端到端"这一层。
- P4 的"生成后立即构建"：`autoBuildAfterGenerate` 仍只有键无执行体（页面上已写明）。
- P5 的探针枚举：留给 P0-3 的 `ProbeDetector`（`pyocd list` / `JLinkGDBServerCL -timeout 0`）。
- 各页的"恢复默认"按钮：未加（等价功能已有）。
- P2 事实卡的 SVD 中断数：仍标"解析 SVD 后补"，本轮没动。
- `cmake/arm-none-eabi.cmake` 的发布形态（D29）、设置页 `apply()` 订阅 `SettingsStore::changed()`：均未动。

##### 6.13.6.4 P0-3 读取端预置（v2.23）

| 层 | 文件 | 职责 | 关键决定 |
|---|---|---|---|
| app | `app/mcu_project_file.{h,cpp}` | `mcu_project.json` → `McuProject` 结构体 | 纯数据 + `read(path)` / `parse(bytes)`；`schema != "mcupack/1"`、JSON 坏、`device.name` 空都返回 `valid=false` 且 `error` 是人话；`gccDir`/`ldScript` 读回来统一成正斜杠（Windows 路径进 JSON 是反斜杠，比对时容易踩） |
| app | `project_generator.cpp` | 写入端补 `projectName` | 生成器本来就有 `projectName`（空则器件名小写），此前没写进 JSON |

**为什么先做读取端**：P0-3 的第一件事是 `McuRunConfiguration` 从工程里取"用什么 gcc、烧到哪、调试走哪个后端"。没有读取端，它只能自己 `QJsonDocument::fromJson` 再手抄字段名——那就是第二份事实来源，迟早与生成器不一致。现在写端和读端共用一份字段契约，且用一条**闭环用例**锁住：`generate()` 真落盘 → `McuProject::read()` 真读回 → 20+ 个字段逐个 `QCOMPARE`。

**闭环用例的坏输入三分支**：`schema` 不对 / 不是 JSON / `device.name` 空，都必须 `valid=false` 且带原因——避免 P0-3 拿着半份数据去起调试（那时错误会以"连不上探针"的面目出现，极难查）。

**仍归 P0-3 的**：`McuDebugWorker`、`DebugServerSupervisor`、`ProbeDetector`。（`McuRunConfiguration` 本体、`src/ide/` 目录与 `McuPack.json` 的 ProjectExplorer 依赖已在 v2.24 落地，见 §6.13.6.5。）

##### 6.13.6.5 P0-3 第一片：Run 配置工厂（v2.24）

目标只有一个：**让生成出来的工程在 IDE 的 Run 配置里出现，且参数来自工程文件本身**。不碰 GDB、不装配 `DebuggerRunParameters`，那属于第二片（`McuDebugWorker` + `runnable()`）。

| 层 | 文件 | 职责 |
|---|---|---|
| ide | `ide/mcurunconfiguration.{h,cpp}` | `McuRunConfiguration : ProjectExplorer::RunConfiguration`；`Utils::Id = "McuPack.RunConfig"`；构造 `(BuildConfiguration*, Id)` → `setDefaultDisplayName(tr("MCU Pack 调试"))`；`ensureLoaded()` 懒读 `projectDirectory()/mcupack/mcu_project.json`；`projectData()` 交给第二片；`refresh()` 供工程文件变更后重读；`disabledReason()` 只判两条 |
| ide | `ide/mcurunconfigurationfactory.{h,cpp}` | `QObject + RunConfigurationFactory` 公有继承；`registerRunConfiguration<McuRunConfiguration>(id)`；`addSupportedProjectType("CMakeProjectManager.CMakeProject")`；`availableCreators()` 按文件判据过滤，`buildKey = data.projectName` |
| 插件 | `mcupackplugin.{h,cpp}` | `QPointer<QObject> m_runConfigFactory`；`initialize()` 末 `PluginManager::addObject`；`aboutToShutdown()` 开头 `removeObject` + `delete`，**先摘工厂再停线程** |
| 构建 | `src/CMakeLists.txt` / `src/McuPack.json` | 新静态库 `mcupack_ide`（include dir `ide/`，链 `mcupack_app + QtCreator::ProjectExplorer + QtCreator::Core`）；`PLUGIN_DEPENDS` 加 ProjectExplorer；`target_link_libraries(McuPack PRIVATE mcupack_ui mcupack_ide)`；MSVC `/utf-8` 目标列表加 `mcupack_ide`；Dependencies 加 `ProjectExplorer required` |

**四处取舍，都是「别造第二份事实来源」**

1. **参数不自己解析 JSON**：走 v2.23 的 `App::McuProject::read()`。Run 配置若自己 `fromJson` 抄一遍字段名，字段改名时必然一边改一边漏——`generatedProjectJsonReadsBack` 那条写→读闭环用例也守不住它。
2. **按文件判、不按工程类型判**：生成的工程是 CMake 工程（`CMakeProjectManager.CMakeProject`），按类型挂会给每个 CMake 工程都造一条 MCU Run 配置。判据落在 `availableCreators()`：目录里没有可读的 `mcupack/mcu_project.json` 就返回空列表。
3. **`disabledReason` 只拦两条**：读不到工程文件（说明这不是 MCU 工程）、没有构建产物 elf（说明得先 Build）。gcc 缺失、探针没插都不拦——这些是调试阶段才该报的事，提前拦只会让人卡在 Run 页又不知道去装什么。
4. **工厂先摘再停线程**：ProjectExplorer 关项目时会回查工厂，插件池销毁顺序不保证。`aboutToShutdown()` 里 `removeObject` + `delete` 放在停止 worker 线程之前，避免退出时被悬空指针回调。

##### 6.13.6.6 P0-3 第二片 a：DebugServerSupervisor（v2.25）

规划口径（§6.6.2）是 P0-3 只做「参数全预填 + 起 pyOCD + attach」，**不碰 IDE 内部类**。所以第二片先做 server 这一半：它一个 IDE 类型都不认识，能脱机测。

| 层 | 文件 | 内容 |
|---|---|---|
| infra | `infra/debugserver/debug_server_supervisor.{h,cpp}` | `DebugBackend`（pyocd/jlink/openocd）+ `buildDebugServerPlan()`（纯函数拼命令行）+ `pickFreeTcpPort()` + `DebugServerSupervisor`（`QProcess` 起停、ready 检测、回收） |
| 构建 | `src/CMakeLists.txt` / `CMakeLists.txt` | `mcupack_infra` 加两文件并链 `Qt6::Network`（端口探测要 `QTcpServer`）；顶层 `find_package` 加 `Network` |
| 测试 | `tests/test_debugserver.{h,cpp}` | 9 例：3 个后端的命令行形态 / 缺可执行与缺器件名的人话 / 端口顺延 / 后端名往返 / 真起假 server 的 ready+回收 / 静默 server 的超时+回收 / `stop()` 幂等 |

**四条设计判断**

1. **`start()` 不等 listen，只等进程起来**（3 s）。`waitForReadyRead(15 s)` 会把 GUI 卡 15 秒，正好踩 M4/M61 的同一条纪律。listen 交给 `QProcess` 的 `readyReadStandardOutput` 驱动，超时由 `QTimer` 兜（默认 15 s），超时即 `failed(reason)` 并把进程收干净。
2. **端口先探测再拼命令**：`plan.gdbPort` 只是「希望值」，`start()` 里 `pickFreeTcpPort()` 拿到实际值后**重拼一次命令行**，否则 server 会去绑一个已被占的端口然后失败。这是 §6.6.1「3333 → 3334/3335 顺延」那条的落点。
3. **回收要杀进程树**（M40b）。Windows 上 GDB server 常是个壳（`cmd` / python launcher），`QProcess::kill()` 只杀壳，真正占探针的子进程会留下——下次「连不上」就被当成插件坏了。用 `SystemRoot\System32\taskkill.exe /F /T /PID`，再落到 `terminate`/`kill`。
4. **OpenOCD 宁可报 error 也不拼假命令**。它的命令行需要 `interface/*.cfg` + `target/*.cfg` 映射（§6.6.1 那张映射表还没落），现在拼一条 `openocd -f ???` 只会在用户面前报一串看不懂的错。`buildDebugServerPlan()` 返回 `error`，UI 原样显示「未接线」。

**测试怎么真跑（不装 pyOCD 也能验）**

假 server 用 `cmd.exe /c "echo listening on port 3333 & ping -n 25 127.0.0.1 >nul"`：真进程、真 stdout、真需要被杀。断言三条：`ready` 信号在 8 s 内到、`ready` 带出 3333、`stop()` 之后 `tasklist /FI "PID eq <pid>"` 查不到该 pid。静默分支用不带 `echo` 的同一条命令 + `readyTimeoutMs=700`，断言等到 `failed` 且进程同样被收掉。

**这一片没接上的**

- ~~**没人调用它**：Run 配置还没有 `runnable()`，所以它目前只被测试用到。v2.26 已由 `mcupack_debug` 接上（见 §6.13.6.7），但只接到「运行」模式，F5 仍待 P3。~~
  > ⚠️ **2026-12-09 二次进度校正（见 §6.6.17）**：本句「F5 仍待 P3」是 v2.26 当时的历史快照，**现已作废**。F5（`DEBUG_RUN_MODE`）走官方 `debuggerRecipe()` 的 `McuDebugWorker` 于 **v2.40（`bc63a5c`）真机通过**，v2.149（B1-3 拆减 `mcurundebugrecipe`）、v2.163（复位运行）多轮返修成熟。原文保留仅作痕迹，勿再据此判断 F5 未做。
- 看门狗冻结没接线（pyOCD 侧要靠 target 描述），只写进 `plan.notes`。
- ~~临时文件回收（M40b 的另一半）没做。~~ **v2.165 勘察订正：早已闭环**——OTA 对话框 `QTemporaryDir`、debug_probe 作用域 `QTemporaryFile`、file_writer RAII staging（rollback 失败保留是有意防误删唯一备份）。

##### 6.13.6.7 P0-3 第二片 b：`runnable()` 接上 debug CLI（v2.26）

第二片 a 的 `DebugServerSupervisor` 是"已就绪未接线"。这一片给它接上一条真命令，并把 Run 配置的 `runnable()` 指过去。

| 层 | 文件 | 内容 |
|---|---|---|
| tools | `tools/debug_probe/main.cpp` → `mcupack_debug.exe` | `--elf/--gdb/--target/--backend/--port/--timeout`，起 server → 等 ready → gdb `-batch` 跑 `target extended-remote / monitor reset halt / load / break main / continue / info registers pc / bt` → 回收 server；退出码 0 命中 / 2 server 起不来 / 3 gdb 超时 / 4 没命中 / 5 参数错 |
| ide | `mcurunconfiguration.{h,cpp}` | `debugToolPath()`（三条来路）+ `debugCommandLine()`（参数全从 `mcu_project.json` + 构建目录推）；构造里 `setCommandLineGetter` + `setRunnableModifier`（工作目录 = 构建目录）；`disabledReason()` 加第三条拦截 |
| 构建 | `src/CMakeLists.txt` / `build.ps1` | 新 target `mcupack_debug`（链 `mcupack_infra`）；`-Install` 顺手把 exe 拷进 `<IDE>\bin` —— 这样 `debugToolPath()` 的第 2 条来路就是自动成立的，用户不用设环境变量 |

**五条设计判断**

1. **为什么用 CLI 而不是自己写 `RunWorker`**。要"起 server 但不等它结束，同时把 gdb 的输出接进 Application Output"，得在 `QtTaskTree::Group` 的 recipe 里做副作用 + 接管 `RunControl` 输出——这套在 IDE 里没有可自动验证的手段（本仓库至今没有 GUI 实机验收能力），盲写 recipe 只会得到一个"编译通过但没人敢按 F5"的东西。CLI 这条路能真跑、能回归（QEMU 就是夹具），先把链路跑通，recipe 化留给 P3 和 `Debugger` 一起做。
2. **`disabledReason()` 加第三条**：找不到 `mcupack_debug.exe` 时拦。前两条（读不到 json / 没产物）都是"用户能动手"的；这一条同理（提示三个来路），而"pyOCD 没装 / 探针没插"仍然不拦——那种情况要让调试跑起来去报错，比在 Run 页锁死有用。
3. **`setCommandLineGetter` 每次求值**。配置建立后再 rebuild、或用户改了 `mcu_project.json`，不用重建配置就能拿到新路径；`refresh()` 仍保留，用于显示名/禁用原因刷新。
4. **不传 `--pack`**。`mcu_project.json` 的 `device.pack` 是 id（`Keil.STM32F1xx_DFP@2.4.0`），不是落盘路径；拿 id 去拼一个"大概在那儿"的路径就是第二份事实来源（P0-3 读取端立这条规矩的原因）。pyOCD 用已安装的 pack 也能起；真要指定路径，写在 `debug.probeSerial` 之外的字段是后续 D29 的事。
5. **旧工程当场报错**。v2.22 之前的生成器只在 `device` 段写字号，顶层没有 `projectName`；`runnable()` 要靠它拼 `<构建目录>/<projectName>` 找 elf，所以 `McuProject::parse()` 现在把"缺 `projectName`"也判为 `valid=false`，理由写成"旧工程，重新生成一次"。不这么做的后果是 Run 页显示"还没构建产物（）"——一个空路径的提示，比直接说原因更费解。

**证据（真跑，不是推演）**

`%TEMP%\p03-fresh`（当前生成器产出，顶层有 `projectName: stm32f103ze`）→ `cmake --preset debug` + `--build` 5/5 → text 5615 B / RAM 436 B。然后用装上 IDE 的 `mcupack_debug.exe`、按 `runnable()` 会算出的同一组参数（`--target STM32F103ZET6 --backend pyocd --port 3333 --timeout 30`）跑：

- server 起来 → warmup 800 ms → gdb attach → `break main` → `continue`；
- gdb 输出 `Breakpoint 1 at 0x80001b0: file .../main.c, line 42`，随后 `Breakpoint 1, main () at .../main.c:42` / `42 SystemClock_Config();` / `pc 0x80001b0 <main+4>` / `#0 main () at ...:42`；
- 退出后 `taskkill /F /T` 打印两条"已终止 PID …（属于 PID … 子进程）"，`[result] 命中断点 main，server 已回收`，退出码 0。

server 用的是 QEMU（`-M netduinoplus2 -kernel <elf> -S -gdb tcp::3333`）而不是 pyOCD：本机没有探针，pyOCD 起来就报"没找到调试器"，验不了"停住"。QEMU 只证明"命令拼对了 + attach 成了 + 断点真停了 + 进程真回收了"，**不证明 pyOCD/J-Link 的参数在实际板子上成立**。

**这一片没达成的**（v2.26 历史快照）

> ⚠️ **2026-12-09 二次进度校正（见 §6.6.17）**：下面第一条「F5 还不会走」当时属实，**现已作废**——v2.40 起 F5 已走官方 `debuggerRecipe()` 并真机通过，`McuDebugWorker` + `RunWorkerFactory` + `addSupportedRunMode(DEBUG_RUN_MODE)` 全部落地。第二条「真板 pyOCD 未验」也已由 §6.6.17 台账的多批次真机验收覆盖（v2.43/45 DAP@F103+J-Link@F407、v2.47/48 J-Link@F407、v2.64 F103ZET6、v2.159 pyOCD T3、v2.163 F5 复位运行）。原文保留仅作痕迹。

- ~~**按 F5（调试模式）还不会走这条命令**。`runnable()` 只服务 `RunMode`；F5 是 `DEBUG_RUN_MODE`，要 `RunWorkerFactory` + `addSupportedRunMode(DEBUG_RUN_MODE)`（连带 `Debugger` 依赖与 recipe）。所以现在的口径是"**Ctrl+R 能起、能停在 main**"，不是"F5 能停"。这条必须写在这里，否则下一轮又会把它当成已完成。~~
- ~~真板 pyOCD 路径未验（需要板子 + 探针）。~~
- 看门狗冻结（`freezeWatchdog`）仍只写进 `plan.notes`。
- `probeSerial` 没传给 pyOCD（`--probe`/`--uid` 的写法要按 pyOCD 0.46 的 CLI 核对，没查）。



**本片没做、也不能假装做了的**

- ~~`runnable()` 没实现~~ → **v2.26 已实现**（见 §6.13.6.7：`setCommandLineGetter` + `setRunnableModifier` + `mcupack_debug`，QEMU 实跑停在 `main.c:42`）。~~**仍然成立的只剩一半**：它服务 `RunMode`（Ctrl+R），**F5 的 `DEBUG_RUN_MODE` 还需 `RunWorkerFactory` + `Debugger::debuggerRecipe()`**，那条留 P3。~~
  > ⚠️ **2026-12-09 二次进度校正**：划掉的后半句「F5 留 P3」同属陈旧快照，F5 已于 v2.40 完成（见上注）。注意：这句与 §6.13.6.7「没达成」段是**同一件事的两处陈述**，2026-11-18 只校正了 P0-3 待办清单（§6.6.17），这两处漏网，本次一并订正。
- 没有任何 aspect（没有「程序路径 / 参数 / 工作目录」可编辑控件）。参数全部只读自 `mcu_project.json`，改参数 = 重新生成或改 JSON，不是改 Run 配置。
- **IDE 内实机未验**：`RunConfigurationFactory::canHandle()` 怎么对待 `m_supportedProjectTypes`（空 = 不限制，还是空 = 不匹配）是 ProjectExplorer 内部实现，IDE 安装目录只有 `include/` 头与 `lib/`，没有源码可核。本轮取保守写法（显式设 CMake project type，两种语义下都能命中）。能离线确认的只有一条：`"CMakeProjectManager.CMakeProject"` 在 `CMakeProjectManager.dll` 里 ASCII 出现 6 次，且紧邻 `…CMakeBuildConfiguration`（同一个 id 池），拼写不是猜的。

##### 6.13.6.8 第二片 b 的返修（v2.27）：端口、合成头、行缓冲、自定义就绪

外部审计报 10 条，逐条独立复核后 **7 条属实、2 条归因需校正、1 条是我自己写错的计数**。这一节记返修，每条都能对上代码与用例。

| # | 缺陷 | 修法 | 守卫 |
|---|---|---|---|
| 1 🔴 | **端口顺延后没回写 gdb 命令**。`debug_probe/main.cpp` 用解析出来的 `port` 拼 `target extended-remote`；`readyPort` 只在判空与打印时用过。端口被占 → server 在 3492，gdb 去连 3491 —— 在真机上那可能是另一个调试会话或任意 TCP 服务，`monitor reset halt` / `load` 就发给它 | gdb 参数统一由 `buildGdbArguments(GdbSessionOptions)` 生成；CLI 在收到 `ready` 之后把 `gdbOptions.gdbPort = readyPort` 再拼 | `gdbArgumentsUseThePortServerActuallyListens`（3492 必须在命令里、3491 必须不在）；`gdbArgumentsHonourNoLoadAndNoMonitor` |
| 2 🔴 | **夹具生成的工程编不过**。`stm32f10x.h:487` 无条件 `#include "system_stm32f10x.h"`，而夹具 `Device/Include` 只有器件头；生成器只拷不补、零警告。真 pack 里恰好有这张头，于是本机「端到端已验」成立、新 clone 用夹具就是假的（真 pack 与 `out/` 都在 `.gitignore` 里） | 生成器在拷完 `Device/Include/*.h` 后检查 `include/system_stm32f10x.h`，缺则按 `src/system_clock.c` 的实际实现合成一份**只含声明**的头（不引 ST 原版，避免 `SystemInit`/`HSE_VALUE` 重复定义），并打一条 warning | `generateF103Ze` 断言该文件存在 + 含 `extern void SystemInit(void);`；`build.ps1 -Test` 新增**真交叉编译**段（夹具生成 → cmake → arm-none-eabi-gcc → 必须有 elf） |
| 3 🟡 | **自定义 server 的 warmup 假报就绪**。`QThread::msleep` 完无条件 `readyPort = plan.gdbPort`，不进 `loop.exec()`；server 中途崩掉的 `failed` 是排队信号，msleep 期间不处理，于是照样「就绪」 | 改成**真去连一次**：`portAcceptsConnections()` 用 `QTcpSocket` 探测（窗口 ≥3 s），连不上走失败分支 | QEMU 实测：800 ms 窗口下报「端口 3333 在 800 ms 内连不上」（QEMU 起得比这慢）；改成 3 s 后 `ready on 3333` 且 `Breakpoint 1, main () at main.c:42` |
| 4 🟡 | **readiness 缺行缓冲 + 端口不校验**。每块 `readAllStandardOutput()` 直接 `split('\n')`，`listening on port 3333` 被切成两段时两半都匹配不上（「明明在 listen 却等满超时」）；日志里任意数字都能覆盖端口 | `splitCompleteLines(QString&)` 跨调用保留半行（>8 KB 只留尾巴）；端口解析抽成 `parseListeningPort()`，抽到 0 或 >65535 一律不认 | `halfLineIsNotTreatedAsALine`、`listeningPortIgnoresUnrelatedNumbers` |
| 5 🟡 | **看门狗冻结仍只是 UI 勾选**（`plan.notes` 一句「本版未接线」），用户勾了没有任何效果 | **未修**：要接 pyOCD 侧的 target/SVD 或 J-Link 的 `-noreset` 组合，得先有真板 | 仍列在 §6.13.6.6 的「没达成」里，不假装已做 |

**审计里需要校正的三处**

- 第 2 条说「端到端已验靠一个 gitignore 掉的手工文件」——`out/board-m3s/include/system_stm32f10x.h` 其实是从**真 pack 拷出来的**，不是手工放的；`out/` 确实被忽略、`git ls-files out/` 为 0。真正的洞是「生成器依赖 pack 提供这张头，而夹具没有」，已按这条修。
- 第 6 条（`.elf` 后缀死代码）**属实**：`cmake/arm-none-eabi.cmake:93` 的 `set(CMAKE_EXECUTABLE_SUFFIX ".elf")` 在 `project()` 之后被 CMake 清掉，ninja 目标实为无后缀的 `stm32f103ze`；`mcurunconfiguration.cpp` 硬拼 `buildDir/projectName` 因此「碰巧对」。**未修**：改成问 `ProjectExplorer::BuildTargetInfo::targetFilePath` 要动 Run 配置的取数路径，而 IDE 内还无实机验证手段，留下一轮连「后缀该不该是 .elf」一起定。
- 「9 条新用例真起假 server」**是我写夸了**：`test_debugserver` 里真起子进程的只有 2 条（`supervisorReportsReadyThenReaps` / `supervisorFailsWhenServerStaysSilent`），其余 11 条是纯函数与幂等断言。已在 §6.13.6.6 与 §8.3 处改正。

**计数口径（定死）**：一律取 Qt Test 的 `Totals` 行（含 `initTestCase`/`cleanupTestCase`），不取 slot 数。v2.26 写「52」是把 `debugserver` 按 slot 记（9）而其余组按 `Totals` 记，混了两个口径，真值 54；v2.27 加 4 例后为 **58**（11 / 9 / 13 / 10 / 15）。

**新增 M63**：「生成器产出的工程必须能真编译」。`ctest` 全是对生成文本的断言，「少一张头导致编不过」它照不出来；对策是 `-Test` 末尾那一步真交叉编译，缺 elf 即红。


##### 6.13.6.9 M35 探针枚举（v2.28）与附录 B 铁律 2 的补课

**为什么这层要拆成"纯函数 + 真跑"两半**：本机一个探针都没有（`pyocd list` → `No available debug probes are connected`），如果解析代码只在"有探针"时才走到，那它永远没被真跑过 —— 这正是 v2.27 抓出的那类洞（"54 例全绿照不出端口连错"）。所以：

- `parseProbeListing(kind, output, exitCode)` 是**纯函数**：喂文本就能测"表格长什么样""工具报 0 个""输出是 Traceback"三种输入；
- `ProbeDetector::scan()` 只负责跑进程，把 stdout/exitCode 交给上面那个函数。

**三种状态必须分开报**（这是这块最容易做错的地方）：

| 状态 | 表示 | UI 该怎么说 |
|---|---|---|
| `!ok` | 工具没装 / 起不来 / 输出认不出 | 失败 + 原因（不能显示成"没插探针"） |
| `ok && noProbesReported` | 工具正常回答"0 个" | 警告：上电并接好 SWD（Q11 的预填默认值场景） |
| `ok && probes 非空` | 真列出了探针 | 正常，按 D30 让用户选或按序列号记 |

若把三种都塌成"空列表"，用户在 IDE 里看到的是"没探针"，而真实原因是解析崩了 —— 排查方向会被带偏一整天。

**解析怎么做到不写死**：

- pyOCD：**按表头定位列**（找含 `Probe` + `Unique ID` 的那一行，记下 `Probe/Board`/`Unique ID`/`Target` 的字符起点，数据行按同一位置切），而不是按固定空格数切。列宽变了、多了或少了一列都不会静默错位；`Target` 列不存在时也能退化成两列。
- J-Link：SEGGER 没有一行式枚举命令，靠 `JLink.exe -CommandScript <tmp>`（脚本 `ShowEmuList` + `Exit`），解析 `S/N:` 与 `Firmware:` 行。
- 环境变量 `MCUPACK_PYOCD` / `MCUPACK_JLINK` 优先；其次 `<toolsRoot>/sdk/pyocd/pyocd.exe`、`Program Files/SEGGER/JLink*/JLink.exe`；最后交给 PATH。

**接进环境诊断（否则就是死代码）**：`EnvironmentCheck` 新增 `probes` 项，只枚举"真的装了"的后端（没装的那一侧由原有的 `optionalTool` 报，避免同一个"未找到"出现两遍）。本机实测输出：

```
[警告] 调试探针（真枚举）：pyocd: 没有可用探针（工具明确报告 0 个）（上电并接好 SWD 后再试）
```

**未验证的部分（不假装做了）**：J-Link 分支的两条用例只覆盖解析（喂 SEGGER 风格文本），**本机没装 SEGGER**（`C:/Program Files/SEGGER` 为空），所以 `JLink.exe -CommandScript` 这条真跑路径没验过；等装 SEGGER 或接真板再补。

---

**附录 B 铁律 2 的补课（同一版）**：文档写了 `-gdwarf-4` 兜底，但仓库里**从来没有这行**（`gccMajor >= 11` 分支也早被 D27 作废）。GCC 11 起默认发 DWARF5，若用户换的工具链里 gdb 落后于 gcc，就会出现"能编译、能下载、断点落不到源码行"。现在真写进 `cmake/arm-none-eabi.cmake` 的 `CMAKE_C_FLAGS_INIT` / `CMAKE_CXX_FLAGS_INIT`，验证方式是 `arm-none-eabi-readelf --debug-dump=info` 看 `Version: 4`，且真编 elf 仍只有 36 KB。

**§13 Q3 的旧口径**：原写"armclang 走复用 Keil 工具链解析路线"，把"支持 armclang"与"导入 .uvprojx"混成一件事。现改为：armclang = 再加一份 `ToolchainProfile` JSON（`kind="armclang"`）走现有探测框架；`.uvprojx` 导入归 Q5。

##### 6.13.6.10 产物路径的单一事实来源 + 两处 UI 同步阻塞下掉（v2.29）

**一、`.elf` 后缀：从"死代码"到"两处都对"**

v2.27 审计第 6 条说的是一个很典型的形态：两个地方各自成立，合起来是假的。

- `cmake/arm-none-eabi.cmake` 里写着 `set(CMAKE_EXECUTABLE_SUFFIX ".elf")`。工具链文件在 `project()` **之前**被 include，CMake 在 `project()` 之后重新推导后缀，把这一行覆盖掉 —— 配置完看 `TARGET SUFFIX` 是 `S-NOTFOUND`。这行从来没生效。
- `mcurunconfiguration.cpp` 里硬拼 `buildDir/projectName`（无后缀）。它之所以"能用"，正因为上一条没生效。

所以只改一处就会把另一处弄坏：把后缀修对 → Run 配置永久报「还没构建产物」；把 Run 配置改成猜 `.elf` → 旧工程（无后缀）立刻坏。这就是"没有单一事实来源"的代价。

这一版三件事一起做：

| 落点 | 改法 | 为什么只能在这里 |
|---|---|---|
| 生成工程的 `CMakeLists.txt` | `set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX ".elf")`（放在 `add_executable` 之后） | target 属性是唯一不会被 CMake 重新推导冲掉的位置 |
| `cmake/arm-none-eabi.cmake` | 删掉那行死代码，留注释说明"为什么不能在这里设" | 留着会持续误导下一个人 |
| `mcurunconfiguration` | 先问 `RunConfiguration::buildTargetInfo().targetFilePath`；拿不到再退化 | 构建系统是唯一知道真实后缀的人 |

退化逻辑抽成了纯函数 `App::locateExecutable(buildDir, projectName, targetFilePath)`，三档：

1. `targetFilePath` 存在 → 用它（`source = buildTargetInfo`）；
2. 否则试 `buildDir/projectName.elf`（`elfSuffix`）；
3. 再试无后缀（`noSuffix`）；
4. 都不在 → 返回**期望路径**（`<project>.<elf>`）交给 UI 报「还没构建产物（…）；先 Build 一次」，而不是返回空让用户看不见原因。

注意第 1 档有个细节：CMake 给了路径但文件不存在（还没构建）时**不能直接采信**，要继续往下退化 —— 否则 `buildTargetInfo()` 一旦返回一个"未来路径"，Run 配置就永远拦着说没产物。

**二、真证据（不是看配置日志）**

```
$ grep 'build debug/stm32f103ze' build.ninja
build stm32f103ze.elf: C_EXECUTABLE_LINKER__stm32f103ze_Debug CMakeFiles/...

$ cat .cmake/api/v1/reply/target-stm32f103ze-Debug-354a0915....json
  "artifacts": [ { "path": "stm32f103ze.elf", ... } ]
```

第二行是关键：**Qt Creator 的 CMake 插件就是读这份 FileAPI 数据来填 `BuildTargetInfo::targetFilePath` 的**，所以 `artifacts` 里写 `.elf`，Run 配置拿到的就是 `.elf`。我没有 GUI 自动化（本机虚拟桌面起不来），但读的是同一份数据源，不是推演。

downstream 也没坏：拿这个新生成的 `stm32f103ze.elf`（36892 B）跑 QEMU 冒烟，仍然

```
[server] ready on 3335
[gdb] Breakpoint 1, main () at ...main.c:42
[result] 命中断点 main，server 已回收
```

`-Test` 里那道真交叉编译门也**变严了**：断言从 `build\debug\stm32f103ze`（无后缀，谁都能过）改成 `…\stm32f103ze.elf`。门没松，是收紧了。

**三、两处同步阻塞（审计连续两轮点名的同一处）**

| 位置 | 原来 | 现在 |
|---|---|---|
| 设置页「诊断」`mcupack_options_page.cpp` | `EnvironmentCheck::run(pending)` 在 UI 线程跑 gcc `--version`、`pyocd list`、探针枚举、aria2 —— 网络盘/杀毒拦一下就是几秒白屏 | `EnvironmentRequest::from(pending)` 在主线程取快照 → `EnvironmentCheckTask` 在 worker 线程跑 → `finished` 回主线程 `renderReport()`；`QPointer` 防重入，再点提示「上一次诊断还在进行」 |
| 向导器件列表 `pack_device_page.cpp` | `m_locator.deviceIndex(packPath)` 在 UI 线程解 zip + 解析 pdsc（95 器件包，走外部解压时 >1 s）；`showFacts()` 里还有第二次调用 | 缓存命中就查表；未命中走 `PackParseTask`（worker）→ 回主线程 `primeIndex()` 塞进 `PackLocator` 缓存 → `showFacts()` 只 `m_index->find()`，不再回调 locator |

`primeIndex()` 是这一版给 `PackLocator` 加的两个小接口之一（另一个是 `hasCachedIndex()`）。设计上刻意让**缓存归属不变**：索引仍然活在 `m_locator` 里，页面/模板页持有的 `DeviceDescriptor*` 指针依旧指向它 —— 如果改成"后台任务各自返回一份索引"，那些跨页指针就会悬空。

**四、这一版的账**

| 项 | 结果 |
|---|---|
| 单测 | **7 组 / 79 例**（domain 11 / generator 9 / settings 13 / pack_locator 10 / debugserver 15 / probedetector 12 / **locator 9**），0 skip |
| 真交叉编译门 | `stm32f103ze.elf` 36 KB（36892 B），ninja 链接行带后缀 |
| QEMU 冒烟 | 新 elf 断点命中 `main.c:42`，rc=0 |
| `McuPack.dll` | 1338.5 KB，已装进 IDE |
| 未验 | IDE 里点 Run 时 `buildTargetInfo()` 的实际取值（无 GUI 自动化）；用 FileAPI 间接证了同一份数据 |

**还没动的**：§5.2 五个用例文件（架构老账的核心，也是这两处"各写一套编排"的根因）、~~`McuPackOptionsWidget` 508 行、`SettingsStore` 76 方法无豁免裁定、`ui` 直接依赖 IDE 6 处~~（v2.32/v2.33 依次收，仅剩下面最后一项未动）、`mcupackplugin.cpp` 越界。看门狗冻结（D31）仍只写 notes，`probeSerial` 仍未传给 pyOCD。

##### 6.13.6.11 §5.2 用例层：三个真用例 + 调用方改造（v2.30）

**一、这一步不是"建目录"**

§5.2 把五个用例写在表里已经很久了，但一直没落地。落地之前要先回答一个问题：如果只是新建
`app/use_cases/*.cpp` 而没人调用，那就是又一次"打勾"——目录建了、功能没变、单测还没有。

所以这一版只做**能同时满足三个条件**的用例：① 编排现在真的重复或散在别处；② 抽出来之后
有调用方真去调它；③ 抽出来的东西能被单测直接断言。三条缺一条就不做。

按这个标准，五个用例里落地三个：

| 用例（§5.2 的名字） | 现状 | 这一版做了什么 |
|---|---|---|
| `app/create_project` → `CreateProjectUseCase` | 编排在 `mcupack_wizard_factory.cpp:generateFiles()` 里（30 行读页面 + 组装 + 调生成器 + 包 `Core::GeneratedFiles`） | `App::createProject(GenerationRequest) → CreatedProject`；"哪个文件算工程"的规则从 UI 回调搬进用例 |
| `app/scan_devices` → `ScanDevicesUseCase` | 两条路径各写一遍"开 zip → 找 pdsc → parse"：`PackLocator` 的懒加载、`PackParseTask::run()` | `scanDevicePacks(roots)` + `loadDeviceIndex(packPath)`；两个线程类退化成壳 |
| `app/run_selfcheck` → `SelfCheckUseCase` | 菜单入口和设置页各写一遍"跑检查 → 判 ok → 拼结论 → 选弹窗图标" | `runSelfCheck(request) → SelfCheckOutcome{report, errors, warnings, headline, plainText}`；结论措辞只在这里定 |
| `app/install_pack` | **下载/安装整条链路还没做**（商店是 P1） | 不做。建个空用例比不做更坏 |
| `app/launch_debug` | 编排已集中在 `mcupack_debug` CLI（v2.26/v2.27），Run 配置只指过去 | 暂不抽。它已经有唯一实现，抽它只是换层名字 |

**二、抽出来的直接收益（可验证，不是感受）**

1. **"哪个文件算工程"只有一处判断。** 以前在 `generateFiles` 的回调里写
   `if (QFileInfo(path).fileName() == "CMakeLists.txt") setAttributes(OpenProjectAttribute)`
   —— CLI (`mcupack_gen`) 想打开工程时只能抄一遍。现在 `CreatedProject::projectFile` 由用例给，
   判断函数还顺手认了 `.uvprojx` / `.ewp`（为将来 Keil 导入留口子，不影响现在）。
2. **诊断结论的措辞只有一处。** 以前菜单入口判 `report.ok()` 选图标，设置页自己拼
   `"可以生成工程" / "先修掉错误项再生成"`。两处各有一份，改一处忘一处。现在
   `SelfCheckOutcome::headline` 给结论，`plainText` 给落盘/粘贴文本，UI 只决定图标和颜色。
3. **编排第一次能在单测里跑。** 以前验"扫 pack"和"生成工程"只能点向导；现在 `test_usecases`
   拿真实夹具断言，0.25 s 跑完。

**三、"两套 locator 生命周期"这条老账**

v2.29 修向导同步阻塞时给 `PackLocator` 加了 `primeIndex()`，当时是"缓存留在 locator、worker
只负责算"。这一版把"算"这一步也搬到用例层（`loadDeviceIndex` 不持有任何状态），于是：

- 向导页：`PackParseTask`（壳）→ `loadDeviceIndex`（用例）→ 主线程 `primeIndex` 进缓存；
- CLI/诊断：直接调 `loadDeviceIndex`，不碰 UI 的任何对象。

以前这两条各自 `new PackArchive`、各自 `findPdsc`、各自判错。现在一套。

**四、账**

| 项 | 结果 |
|---|---|
| ctest | **8/8**（新增 `usecases`） |
| 用例 | **90 例，0 skip**（domain 11 / generator 9 / settings 13 / pack_locator 10 / debugserver 15 / probedetector 12 / locator 9 / **usecases 11**） |
| 真交叉编译 | `stm32f103ze.elf` 36 KB（用例层改动后重跑通过） |
| host_sim | 两模式 OK（`SIM samples=0101 bad=0` / `SIM OK: pll-never-ready + sws-never-pll`） |
| `McuPack.dll` | 1350.5 KB，已装进 IDE |

`test_usecases` 的 9 个 slot：`createProjectReportsEntryFile`（真生成一次，断言 `projectFile`
是 `CMakeLists.txt`）、`createProjectRejectsEmptyOutputDir`、`createProjectRejectsMissingPack`、
`scanFindsMiniPack`（断言至少一个 usable pack）、`scanReportsBadRoot`（根目录问题与"包坏了"分开）、
`loadIndexFindsDeviceByVariant`（订购型号别名）、`loadIndexFailsOnMissingPack`、
`selfCheckHeadlineAgreesWithCounts`、`selfCheckPlainTextCarriesHeadline`。

**还没动**：`app/install_pack`（功能未开工）、`app/launch_debug`（已有唯一实现，暂不抽）；
~~`WizardFactoryAdapter` / `OptionsPageAdapter` 两个 `ide/` 适配器仍未建；`ui` 直接依赖 IDE 6 处~~（v2.32 已全部收：两适配器落地、ui 链接期不再依赖 `QtCreator::Core`）；
~~`McuPackOptionsWidget` 508 行；`SettingsStore` 76 方法仍无豁免裁定~~（v2.32 拆成 5 个 `SettingsTab`、v2.33 拆成 5 个分组值对象）；`ProjectGenerator` 950 行
（生成器内部"编排 vs 渲染"尚未切开，是本项目最后一块大的上帝类）。

##### 6.13.6.12 生成器拆分：编排 vs 渲染 vs 写盘（v2.31）

**一、1001 行里真正属于"编排"的只有 280 行**

拆分之前 `project_generator.cpp` 是 1001 行。按职责切开一看：

| 职责 | 行数 | 落点 |
|---|---|---|
| 编排（读 pack → 器件 → SVD → ld → 探工具链 → 落盘 → 元数据） | ~280 | `app/project_generator.cpp`（现 339 行含注释） |
| 渲染（每个文件长什么样：startup / system_clock / syscalls / main / CMakeLists / presets / README / 合成 system 头） | ~680 | `app/project_renderer.{h,cpp}` |
| 写盘（建目录 + UTF-8 写 + 长度复核） | ~20 | `infra/fs/file_writer.{h,cpp}` |

这不是"按行数平均切"，而是按**能独立断言的最小单位**切。渲染函数的输入输出全是值，所以可以脱离
临时目录、脱离 pack 直接验；写盘归 infra 是 §5.1 的规则（文件 IO 只能在 infra），原先它藏在
生成器的匿名 namespace 里，还顺手往 `GenerationResult::files` 里塞路径——"写"和"记账"绑死，
想复用就得先造一个 `GenerationResult`。

**二、拆完立刻能做的 6 条断言**

新增 `tests/test_renderer.cpp`（6 slot），全部是"给参数 → 断言字符串"，2 ms 跑完：

| 断言 | 为什么值得单独钉 |
|---|---|
| `cmakeListsCarriesElfSuffix` | v2.29 的教训：后缀只能由 target 属性给。以前只能生成整个工程再 `grep CMakeLists.txt` |
| `presetsToggleNanoAndNosys` | M60：工具链没 `nano.specs` 时 preset 必须真的写 OFF。这条路径以前只有"整链生成 + 真编译"才能覆盖 |
| `presetsOmitNinjaWhenNotGiven` | D27：早先写死过 `D:/Qt/Tools/Ninja/ninja.exe`，换机器就崩。断言"没给就不出现" |
| `mainSkipsLedWhenPortEmpty` | 板子上没有 LED 时不该凭空生成点灯代码 |
| `systemClockCarriesHse` | D24：HSE 值必须落进 `MCU_HSE_HZ`，而不是只在注释里提一句 |
| `readmeCountsInterrupts` | 中断数来自 SVD，不能是编的 |

**三、一个写错的断言（记下来，因为它很典型）**

第一版 `mainSkipsLedWhenPortEmpty` 里我写了 `QVERIFY(!withoutLed.contains("led"))`，结果红了。
原因不是代码错，是**断言太宽**：`main.c` 的注释里就写着 "LED"。改成断具体符号
（`static void led_init(void)`、`#define LED_PORT`）之后才是有意义的断言。

这条值得写下来：断言过不了不一定是代码坏，也可能是断言本身在证明不了任何事——
和"测试全绿但功能是坏的"是同一个问题的两面。

**四、顺手收掉三条构建期警告**

| 位置 | 警告 | 改法 |
|---|---|---|
| `device_resolver.cpp:65` | C4018 有符号/无符号不匹配 | `dn.size() > static_cast<size_t>(bestLen)` → `dn.size() > bestLen`（两边本来就都是 `int`，那个 cast 是我自己加错的） |
| `mcurunconfiguration.cpp:36` | C4996 `Utils::FilePath::toString` 已废弃 | 改 `toFSPathString()`（本地路径语义本来就是它） |
| `mcurunconfigurationfactory.cpp:36` | 同上 | 同上 |

构建日志现在零 C 级警告。

**五、账**

| 项 | 结果 |
|---|---|
| ctest | **9/9**（新增 `renderer`） |
| 用例 | **98 例，0 skip**（domain 11 / generator 9 / settings 13 / pack_locator 10 / debugserver 15 / probedetector 12 / locator 9 / **renderer 8** / usecases 11） |
| 真交叉编译 | `stm32f103ze.elf` 36 KB |
| host_sim | 两模式 OK |
| 构建期警告 | **0**（C4018 / C4996 ×2 已收） |
| `McuPack.dll` | 1355.5 KB，已装进 IDE |

拆分是**纯移动 + 显式调用**：`test_generator` 那 9 例端到端断言（含字段级 JSON 比对）全绿，
说明生成行为没变——这才是"拆分不是重写"的证据，而不是"我改完看着像对"。

**还没动**：`install_pack`（功能未开工）、`launch_debug`（已有唯一实现）；
`ide/` 两个适配器（`WizardFactoryAdapter` / `OptionsPageAdapter`）未建；`ui` 直接依赖 IDE 6 处；
`McuPackOptionsWidget` 508 行；`SettingsStore` 76 方法无豁免裁定；`mcupackplugin.cpp` 越界；
看门狗冻结（D31）仍只写 notes；`probeSerial` 未传给 pyOCD。

##### 6.13.6.13 UI/IDE 分层 + 设置页按子页拆分（v2.32）

这一节做的是「架构老账」，难点不在写代码，而在**怎么证明拆完还是好的**。前九轮审计反复点名三件事：`ui` 直接依赖 IDE、`McuPackOptionsWidget` 一个类建五个子页、适配器没建。添上它们不难，难的是不加一句「已拆分 ✅」就完事 —— 那正是用户连着几轮批的「移动验收口径打勾」。

所以这版先定两条判据，两条都当场跑过：

1. **纪律要能拦人**，不能只写在文档里。`mcupack_ui` 不链 `QtCreator::Core`（链接期拦）+ `test_layering` 扫源码（编译期拦）。
2. **拆分要能被断言**，不能只能说「看着一样」。设置页用 offscreen 平台真建控件树、真 setValue、真 apply，再从 `SettingsStore` 读回字段。

第 2 条当场抓出三个真 bug（见 §6.13.6.13.4），这比「拆分 ✅」有价值得多 —— 它说明之前的「已验」其实只是「没坏到肉眼可见」。

##### 6.13.6.13.1 先把向导工厂整体搬走（拿到第一盏编译绿灯）

`Core::BaseFileWizardFactory` 是 IDE 类型，却写在 `ui/wizard/mcupack_wizard_factory.{h,cpp}` 里 —— 这是 §5.1 第 6 条最大的单点越界（一个文件把 `ui` 和 IDE 焊在一起）。搬法就一句：改名为 `ide/wizard_factory/wizard_factory_adapter.{h,cpp}`，类名 `WizardFactoryAdapter`，命名空间 `McuPack::Internal`，插件侧改 include 与成员类型。

搬完 `ui/wizard/` 只剩 5 个纯 Qt Widgets 页面（`project_page` / `pack_device_page` / `template_page` / `toolchain_page` / `debug_page` / `summary_page`），一个 IDE 头都不 include。装配方向变成 **ide → ui**（`mcupack_ide` 加 `PRIVATE src/ui`，`mcupack_ui` 不认识 ide）。

这一步刻意做小：先让「最重的越界」消失，拿到一次 rc=0 的构建，再去动设置页。**一次只搬一件事**，出问题时不用猜是哪一处改坏的。

##### 6.13.6.13.2 设置页切三段：控件本体 / IDE 适配器 / 临时存储

原 `ui/settings_page/mcupack_options_page.{h,cpp}` 684 行里混着三种东西：`Core::IOptionsPage` 的注册、`IOptionsPageWidget` 的虚函数、以及 35 个控件。切法：

| 目标文件 | 行数 | 职责 | 认识 IDE 吗 |
| --- | --- | --- | --- |
| `ide/options_page/options_page_adapter.{h,cpp}` | 62 | `McuPackOptionsPage : Core::IOptionsPage`（注册分类、id、显示名、关键词）；匿名 namespace 里 `OptionsPageWidgetAdapter final : Core::IOptionsPageWidget` 只做 `apply/cancel/isDirty` 转发 + `setDirtyChecker` | 只此一处 |
| `ui/settings_page/mcupack_settings_widget.{h,cpp}` | 172 | 组装五个子页、跑诊断、渲染报告、脏检查 | **不认识** |
| `ui/settings_page/settings_tabs.{h,cpp}` | 556 | 五个 `SettingsTab` 子类，各自 build / load / save | **不认识** |
| `app/settings_scratch.{h,cpp}` | 37 | `InMemorySettingsBackend`（`QMap`，不落盘）+ `ScratchSettingsStore` RAII | 不适用（app 层） |

三个钩子从 `IOptionsPageWidget` 的虚函数（`apply()` / `cancel()` / `isDirty()`）改名为 `applyToStore()` / `revert()` / `isDirtyNow()` —— 名字变了，行为不变，由适配器转发。**这么改的理由不是洁癖**：只要页面还 override 那两个虚函数，它就必然 include `coreplugin/dialogs/ioptionspage.h`，`ui` 就永远摘不干净。

`settings_scratch` 替换的是「设置页自己建临时目录 + QSettings」的老办法。设置页有两处需要「把界面待生效值灌进一个存储里」：脏检查要比对快照、诊断要喂 `EnvironmentRequest`。原来两处各写一遍 `QTemporaryDir` + `QSettings`，既让 ui 直接依赖存储实现，又绕开 `SettingsStore` 这个唯一入口。现在 `ScratchSettingsStore scratch; saveTo(scratch.store());` —— 后端在内存里，与 store 同生共死，禁拷贝，析构即消失。

##### 6.13.6.13.3 两条防线，都做了反向验证

| 防线 | 内容 | 反向验证（真跑） |
| --- | --- | --- |
| `test_layering`（6 slot / Totals 8） | `QDirIterator` 递归扫 `src/<layer>` 下 `*.h`/`*.cpp`，只看以 `#include` 开头的行；domain / infra / app 不许 `<QtWidgets/`、`coreplugin/`、`projectexplorer/`，ui 不许 `coreplugin/`、`projectexplorer/`、`extensionsystem/`，且页面里不出现 `QSettings` | 往 `ui/wizard/project_page.cpp` 注入一行 `#include <coreplugin/icore.h>` → `uiStaysOffIde` 立刻红（`ui 有分层：1 处`），恢复文件后绿。**没有这条反向验证，"全绿"只证明脚本能跑完** |
| `test_settings_ui`（5 slot / Totals 7） | `QTEST` 自定义 `main` 里先 `qputenv("QT_QPA_PLATFORM","offscreen")` 再建 `QApplication`（本机 computer-use 初始化三次超时，没有可用 GUI 会话）；真建控件 → 真改值 → 真 apply → 读 `SettingsStore` 断言 | 第一次跑就红了 3 条（见下节）。控件用 `setObjectName()` 命名，测试 `findChild<T*>("portBase")` 取 |

`test_layering` 只链 `Qt6::Test Qt6::Core` —— 它读文件，不需要任何业务库，所以永远不会因为业务代码编译失败而误红（`test_settings_ui` 相反：必须链 `mcupack_ui`，因为它要真建控件）。

`sideLayersExist()` 这条容易漏：分层断言写「ui 下没有 coreplugin」时，如果哪天 `ui/` 被清空或改名，扫描结果为空 → 零违规 → 全绿。所以额外断言「ui 下至少扫到 5 个 cpp」。**没有这条，"通过"可以是"什么都没扫到"**。

##### 6.13.6.13.4 三条真 bug：都是「拆完才第一次被真跑」照出来的

`test_settings_ui` 第一次运行 3 红。三条都不是这版引入的，是这页以前只能肉眼验收的后果。

| # | 症状 | 根因 | 修法 |
| --- | --- | --- | --- |
| ① | `defaultsAreClean` 红：刚建的设置页就 `isDirtyNow()==true` | 脏检查基线取 `SettingsStore::snapshot()`，而它序列化的是**后端里恰好存在的键**；`load → save` 会把 30 多个「值为默认」的键写进去 → 键集合变了 → 判定"有改动" | 新增 `interfaceSnapshot()`：基线取「界面值写进临时存储后的指纹」，两边都走同一条路（界面 → 临时存储 → snapshot），才谈得上可比 |
| ② | `revertDropsEdits` 红（同上） | 与 ① 同源 | 同上；`revert()` / `applyToStore()` 之后都重取 `interfaceSnapshot()` |
| ③ | `derivedFieldsFillOnlyEmptyOnes` 红：`gccDir` 仍是空 | `refreshDerivedFields()` 只在 `<toolsRoot>/gcc-*` 下找 gcc，而真实布局是 `<toolsRoot>/sdk/gcc-12.3`（`SettingsStore::gccDir()` 的推导是 `sdk/gcc-<prefer>`）。**同一个事实，界面一处、存储一处，写法不一样** | 候选顺序改成与推导对齐：`sdk/gcc-<prefer>` → `sdk/<prefer>` → `sdk/gcc-*` → `<root>/gcc-*`，逐个 stat `bin/arm-none-eabi-gcc.exe` |

②还牵出一个**静默污染配置**的路径，比 ③ 更值得记：`paths/toolsRoot`、`packs/roots`、`toolchain/gccDir`、`cmsis/includeDir` 四个键的 getter 都是「空则推导」。页面 load 时显示的是**推导值**，用户什么都没改、点一下 OK，这四个推导值就被 `put()` 成显式值 —— 用户的配置被"自动填"了，而工具根一改，这些被固化的旧路径还会继续生效。修法是新增四个 `*Raw()`（只读显式值，不推导、不读环境变量、不猜），页面只显示 raw。**这条不修，脏检查改了也一样会污染。**

##### 6.13.6.13.5 账

| 项 | 值 |
| --- | --- |
| `ui` 里 IDE 头 include | **0 处**（`grep` 复核输出 `UI IDE includes: NONE`；v2.31 时 6 处） |
| `mcupack_ui` 链接 | `mcupack_app Qt6::Widgets`（**不含 `QtCreator::Core`**） |
| `McuPackSettingsWidget` | 585 → 172 行；五子页成员从「一个类里的 35 个字段」变成 5 个类各管一组 |
| 单测 | **115 例、11 组**（domain 11 / generator 9 / settings 15 / pack_locator 10 / debugserver 15 / probedetector 12 / locator 9 / renderer 8 / usecases 11 / **settings_ui 7** / **layering 8**），0 skip |
| ctest | **11/11** |
| `McuPack.dll` | 1385.5 KB（v2.31 是 1355.5 KB），已装进 `D:\Qt\qtcreator-20.0.2\lib\qtcreator\plugins` |
| 真交叉编译门 | OK，`stm32f103ze.elf` 36 KB |
| host_sim | 两模式 OK（点灯/波特率/端口时钟；PLL 不锁 / SWS 切不过两条超时分支回退 HSI） |
| 构建期警告 | 零条 C 级（C4018 / C4996×2 / C4099 四条在本轮或上一轮收掉；C4099 来源是头文件把 `SelfCheckOutcome` 写成 `class` 前向声明，而定义在 `run_selfcheck.h` 里是 `struct`） |

##### 6.13.6.13.6 这版踩的坑（都记着，免得再踩）

- **临时脚本不能用 stdlib 模块名**：把 Python 补丁脚本写到 `%TEMP%\re.py`，与 `re` 模块同名，`import re` 拿到了自己 → `AttributeError: module 're' has no attribute 'subn'`。改名即好。
- **`SettingsTab` 不是 `QObject`，`connect()` 用不了**：子页类刻意不继承 `QObject`（它只是一个「控件束 + 字段映射」，不需要信号槽），所以 `connect(...)` 报 C3861，必须写 `QObject::connect(sender, &Type::signal, contextObject, lambda)`，且 `contextObject` 要选真 `QObject`（页面 widget 本身），否则 lambda 里的 `this` 会在页面销毁后悬空。
- **`SelfCheckOutcome` 前向声明写 `class` 吃 C4099**：定义处是 `struct`，两处不一致就有警告。这类警告不报错但会掩盖真问题，逐条收干净。
- **`tests` 里 `App::Xxx` 简写不可见**：测试文件的 `using` 列表里没有 `namespace App = ...`，一律写全 `McuPack::App::`。
- **`SettingsStore` 没有通用 `put(QString, QVariant)` / `value(QString)`**：只有强类型访问器（`setCStd/cStd`、`setPortBase/portBase`），测试里别想用字符串键硬塞 —— 顺带说明这正是「单一入口」的好处：外部没法绕开语义去乱写键。

##### 6.13.6.13.7 还没动的

- ~~`SettingsStore` 76 个方法 vs §5.4 规则 1（没有豁免裁定）~~ —— **v2.33 已裁定并拆完**：不做豁免，按「一组设置一个值对象」拆成 5 个分组 + 5 个值对象，`SettingsStore` 76→10，并新增 `noGodClasses()` 断言（见 §6.13.6.14）。这版留下的 4 个 `*Raw()` 也一并消失 —— 显式值/有效值改为两套 API 后不再需要它们。
- `mcupackplugin.cpp` 越界（结果文案拼接、`QMessageBox` 图标分支、`QFileDialog` 仍在入口）。
- §5.2 剩两个用例：`install_pack`（下载/安装整链路未开工，属 P1）、`launch_debug`（已有唯一实现 `mcupack_debug`，暂不抽）。
- `ide/options_page` 这个目录名与 §5.2 表里写的 `OptionsPageAdapter` 是否统一成一种叫法，本节先按「目录 = `ide/options_page`，类 = `McuPackOptionsPage` + 内部 `OptionsPageWidgetAdapter`」处理，表未改。
- 设置页的**视觉**未验（offscreen 只证明控件树与字段映射成立，不证明布局好看、不证明焦点顺序对）。真 GUI 验收仍缺，本机 computer-use 三次初始化失败。


##### 6.13.6.14 §5.4 规则 1 落地：`SettingsStore` 76→10，并把「≤12 个公有方法」变成断言（v2.33）

**一、先裁定，再动手：这不是「把 76 个方法平均分到 5 个类」**

规则 1 写的是「> 12 个公有方法必须先拆再合」。最省事的拆法是按子页平均分，但那样每个类仍有 15 个上下，
只是把上帝类切成 5 个小上帝类 —— 数着合规，读者照样得在一堆 `setXxx/xxx` 里找自己要的那一个。

真正的病根是**「一个字段一个访问器」这个形状本身**：`SettingsStore` 的 76 个方法里，每一个都是
`xxx() const` + `setXxx(v)` 成对出现，没有一处逻辑是「一个字段专属」的。所以按**数据所属的那一组**拆：

- 五组值对象（`app/settings_options.h`，纯头、只 include `<QString>`/`<QStringList>`）：
  `EnvironmentOptions` / `GenerateOptions` / `DebugOptions` / `NetworkOptions` / `LogOptions`。
- 五个分组访问器（`app/settings_groups.h`）：`EnvironmentSettings` / `GenerateSettings` / `DebugSettings` /
  `NetworkSettings` / `LogSettings`，每个只有 `read()` 与 `write(const XxxOptions &)` 两个入口。
- `SettingsStore` 只剩**后端 + 键前缀 + 快照 + 信号**：`env()` / `generate()` / `debug()` / `network()` / `log()`、
  `snapshot()`、`sync()`，两个构造与析构，**公有方法 76 → 10**。

一个字段一次读写的写法变成「一组一次读写」：

```cpp
auto opt = store.generate().read();     // 一次把 11 个字段全取出来
opt.hseHz = 8000000;                    // 改你要改的那一个
store.generate().write(opt);            // 一次写回这一组
```

代价是「改一个字段要写三行」。这个代价是**故意的**：以前那种 `store.setHseHz(x)` 的写法，让调用方
从来不需要想「我这一改，同一组里别的字段是什么值」—— 而这正是 v2.32 那个 bug 的成因（见第三节）。

**二、显式值与有效值必须分成两套 API（这是 v2.32 那个 bug 的根治，不是顺手重构）**

v2.32 的 `test_settings_ui` 抓出：用户什么都没改，点 OK 就把**推导值**固化成**显式值**。
根因是两者共用一个 getter —— 页面显示 `toolsRoot()` 得到推导出来的路径，写回时同一份值就成了「用户填的」。

现在：

- `read()` **只返回用户显式填的**。键缺失 = 默认值，**不做任何推导**。
- `EnvironmentSettings` 额外保留四个**有效值**访问器 `toolsRoot()` / `packRoots()` / `gccDir()` /
  `cmsisIncludeDir()`，供业务代码（环境诊断、生成器、探测按钮）用「最终生效的路径」。
  这四个名字与旧的 76 个方法里的同名方法语义一致，所以调用点换过去之后行为不变。
- 推论：`read()` 之后 `write()` 同一个对象必须是**幂等**的。这条现在是断言
  `test_settings::roundTripIsIdempotent`（干净存储上整组 `read→write` 零键、写一个非默认值只产生一个键、
  再 `read→write` 快照不变、改回默认键消失），而不是注释里的承诺。

**三、`remove()` 与「空值 = 键不存在」**

`ISettingsBackend` 从 5 个纯虚加到 6 个，新增 `remove(key)`：

- `QSettings` 上 `setValue(key, QVariant())` **等价于删除**；
- 但内存后端（`InMemorySettingsBackend`，设置页的「待生效」暂存）会留下一个「存在但值为空」的键，
  `snapshot()` 看得见它 —— 于是「页面开一次、什么都不改、点取消」也能让指纹变掉。

配套的语义修在 `SettingsStore::rawPut`：**空值一律落成「键不存在」**（先 `remove()`，若本来就没有则不写不发信号）。
没有这条，把界面 load 一遍再 save 一遍就凭空多出三十几个空键 —— v2.32 抓到的「一开页就 dirty」正是这么来的。

再往上一层，`write()` 也**不落「与默认相同」的字段**（`SettingsGroup::putIfNotDefault`）：
一个值对象里 11 个字段，用户只改了 `hseHz`，落盘的就只有 `gen/hseHz` 一个键。
理由不是省字节：默认值一旦改版（`portBase` 默认从 3333 换掉之类），老用户会被自己历史里那串
「值为老默认」的键锁住，永远看不到新默认 —— 这正是"load 一遍就写 30 个键"的长尾代价。
`test_settings::roundTripIsIdempotent` 盯这条：干净存储上五组各 `read()` 再 `write()`，快照必须仍是空的；
写一个非默认值只产生 1 个键；改回默认键要消失。

键名常量、默认值、钳制规则全部搬进 `settings_groups.cpp`（匿名 namespace），`SettingsStore` 不再认识任何一个键名。
钳制保持不变：`portBase` 1..65500 之外回 3333、`concurrent` 1..16 之外回 4、`keepPacksDays` <0 回 30、
`logKeepDays` <0 回 7、`timeoutSec` <=0 回 30、`hseHz`/`stackSize`/`heapSize` 为 0 回默认。

**四、测试当场抓出的语义回退：一次保存发了 11 次 `changed()`**

改完之后 ctest 红了两条，都是同一个原因：

```
FAIL!  : TestSettings::putSkipsUnchangedValue()  Actual (spy.count()): 11   Expected: 1
FAIL!  : TestSettings::putEmitsWhenValueChanges() Actual (spy.count()): 11   Expected: 1
```

setter 时代「一次保存 = 写 1 个键 = 发 1 次信号」；改成整组 `write()` 后，一次保存写十几个键、逐个 emit。
这不是测试太严 —— 向导页、设置页都 `connect(store, &SettingsStore::changed, ...)`，11 次信号就是 11 次刷新。

修法是新增 `SettingsBatch`（RAII，定义在 `settings_store.h`，不占 `SettingsStore` 的方法数）：
构造时 `++m_batchDepth`，析构时若深度归零且 `m_batchDirty` 则**只发一次** `changed()`。
五个 `write()` 各加一行 `SettingsBatch batch(m_store);`。修完 16 例全绿。

**五、把规则本身变成断言：`test_layering::noGodClasses()`**

规则 1 靠人记了三版：`SettingsStore` 从 40 个方法长到 76 个，中间每一版都写着「得单独定口径」。
这次连断言一起加。做法（`tests/test_layering.cpp`，与既有的 include 扫描同一文件）：

1. 扫 `src/**/*.h`，先**去掉注释与字符串字面量**（注释里的 `{` 会把类体配平算错，字符串里的 `(` 会被当成函数）；
2. 用 `class|struct 名字 … {` 定位类体，花括号配平取整段；
3. 只取 `public:` 段（`signals:` 也算接口面），按 `名字(` 计数；
4. **构造 / 析构不算**（`PackArchive()` / `~PackArchive()` 不是「方法」），参数默认值里的 `= Type()` 不算，
   关键字（`if`/`for`/`return`/`connect`…）不算；
5. 超过 12 个即红，白名单**故意留空**。

反向验证（不是看它绿）：临时给 `LogOptions` 注入 13 个假方法，立刻红 ——

```
QWARN  : TestLayering::noGodClasses()   src/app/settings_options.h  LogOptions  13 个
FAIL!  : TestLayering::noGodClasses() 'offenders.isEmpty()' returned FALSE. (有 1 个类的公有方法超过 12 个)
```

恢复后绿。这样下一个人再想「先长到 76 个再说」，ctest 会先拦住他。

**六、门禁证据**

| 项 | 结果 |
|---|---|
| 单测 | **11 组 / 117 例**（domain 11 / generator 9 / settings 16 / pack_locator 10 / debugserver 15 / probedetector 12 / locator 9 / renderer 8 / usecases 11 / **layering 9**（7 slot，新增 `noGodClasses`）/ settings_ui 7），0 skip |
| ctest | **11/11 passed**，7.59 s |
| 真交叉编译门 | `stm32f103ze.elf` 36 KB |
| `McuPack.dll` | **1397.5 KB**（1385.5 → +12 KB：多了一个值对象头 + 分组实现 + `putIfNotDefault`），已 `-Install` 装机 |
| 构建期警告 | 零 C 级 |
| 全库公有方法数 | > 12 的类 **0 个**（`SettingsStore` 76→10、`PackArchive` 13→11 按「不计构造析构」口径、`DebugServerSupervisor` 12、`TemplatePage` 11 在界内） |

**七、这版踩的坑（都记着，免得再踩）**

- **Python `re.subn` 的回调把接收者吞掉了**：回调里写成
  `m.group(1).replace(...).join(["",""]) + "" if False else (...)` 这种怪表达式，结果 `group(1)`
  （也就是变量名 `store` / `settings`）丢了，产出 `QCOMPARE(.generate().read().defaultTemplate, …)` 这种坏代码。
  发现时已写坏 8 个文件，只能 `git checkout --` 全部回滚重跑。正确写法是直白拼接：
  `return m.group(1) + m.group(2) + mapping[m.group(3)]`。
- **`const SettingsStore &` 形参必须全部去掉 const**：分组访问器 `env()` 等返回非 const 引用（`read()` 要能改缓存语义、
  `write()` 要能写），波及 `environment_check`、`run_selfcheck`、`settings_scratch`、6 个向导页与设置页。
- **`ScratchSettingsStore::store() const` 的返回类型**要写成 `const SettingsStore &`（写成 `SettingsStore &` 会 C2440）。
- **`SettingsGroup::m_store` 必须 `protected`**，且要给派生类一个受保护的 `value(suffix)` 助手 ——
  派生类不能直接调 `m_store->rawValue()`（那是 `SettingsStore` 的 private，只有 `SettingsGroup` 是 friend）。
- **`SettingsTab::load(const App::SettingsStore &)` 必须改成非 const**，否则 C2511「没有找到重载的成员函数」，
  随后连带一串 C2065。
- **debug 组的字段名是 `backend` / `timeoutSec`，不是 `debugBackend` / `debugTimeoutSec`** ——
  机械替换脚本会按旧访问器名去猜字段名，猜错就 C2039。这类「按名字猜字段」的脚本一律要先 `Read` 头文件。
- **`QtcSettingsBackend`（`mcupackplugin.cpp` 里的匿名适配类）要补 `remove()` override**，否则 C2259 无法实例化抽象类。
  这个类在入口文件里、不在 `app/`，加接口时最容易漏。
- **换了「写默认 = 删键」的语义，两条信号测试必须改用非默认值**：`putSkipsUnchangedValue` 原来首次写的是
  `hseHz = 8000000u`（正好是默认），新语义下不落盘、`spy.count()` 直接是 0；`putEmitsWhenValueChanges` 写的
  `defaultTemplate = "reg"` 同理。这不是测试太严 —— 是测试一直在测「写默认值会不会落盘」这件事，而答案变了。
- **`test_settings.cpp` 里不要 `store.store().toolsRoot()` 这种双 store 写法**：`ScratchSettingsStore::store()`
  返回的是 `SettingsStore &`，再取字段要走分组（`store.store().env().read().toolsRoot`）。

**八、还没动的（本版收窄后的事实）**

- ~~`mcupackplugin.cpp` 越界仍在（结果文案拼接、`QMessageBox` 图标分支、`QFileDialog` 在入口）；§5.4 规则 5。~~→ **v2.34 已做**：入口 271→140 行，动作搬进 `ide/menu_actions`、文案搬进 `app/pack_report`，并加断言（见 §6.14）。
- `PackArchive` 14 个公有声明（13 个函数 + `Limits()` 默认参数被误计）—— 按「不计构造析构」口径 11 个，合规；
  但它的职责确实偏多（打开 / 列条目 / 读 / 安全解压 / 外部工具兜底）。真要拆，切口是「zip 读取」与「安全落盘」两部分，
  留给下一轮，不在这版为了数字好看硬拆。
- §5.2 剩两个用例：`install_pack`（下载/安装整链路未开工，属 P1）、`launch_debug`（已有唯一实现 `mcupack_debug`，暂不抽）。
- 设置页**视觉**仍未验（offscreen 只证明控件树与字段映射成立，不证明布局与焦点顺序）。


### 6.14 v2.34：插件入口只组装（§5.4 规则 5 的可执行版）

**一、先把越界数清楚（不靠感觉）**

`mcupackplugin.cpp` 271 行里，越界的东西正好五类：

| # | 越界内容 | 改前位置 |
|---|---|---|
| 1 | 四个 `Core::ActionBuilder` + 菜单容器 | L139~256 |
| 2 | 诊断的 worker 编排（`EnvironmentCheckTask` + 完成回调 + 忙碌光标） | L161~196 |
| 3 | 解析的 worker 编排 + `QFileDialog` + 结果文案 `lines << ...arg(...)` | L212~256 |
| 4 | `QMessageBox` 图标分级（`!ok()` → Warning，`warnings>0` → Information） | L182~190 |
| 5 | 两个 `QPointer<...Task>` 成员 + `stopThread` 调用 | `mcupackplugin.h` L42~43 |

数出来的结论：**入口不是因为「懒」才长成 271 行的，是三件不同的事叠在一起** —— 注册（该留）、编排（该走）、
呈现（该走）。以前三件混在一个 `initialize()` 里，所以任何一件改一版都得整体复审。

**二、搬去哪，为什么是那里**

| 出去的东西 | 落点 | 为什么是这个层 |
|---|---|---|
| 菜单 + 四个动作 + 两个 worker 线程 | `ide/menu_actions`（`MenuActions`） | 要碰 `Core::ActionBuilder` / `ActionContainer`，`ui/` 不许 include IDE 头；也不属于用例（用例是同步纯函数，不碰线程） |
| 解析结果的 5 行文案 | `app/pack_report::packParseSummary()` | 纯函数、无 UI 依赖、可逐字断言。放 app 是因为它描述「结果怎么读」，不是「窗口怎么画」 |
| 诊断结论文本 | `app/use_cases/run_selfcheck`（v2.30 已搬） | —— |
| 图标分级 | 留在 `MenuActions` | `QMessageBox::Icon` 是 Widgets 类型，app 层不许认识；分级判据（`errors` / `warnings`）仍由用例给出 |
| 后端适配 `QtcSettingsBackend` | 仍在入口 | `Utils::QtcSettings` 私有继承 `QSettings`（C2243），这层适配没有别的地方可去；6 个函数、一个实例 |

搬完的入口只剩五步：建设置后端 → `registerSettingsPage()` → 注册向导工厂 → `mActions->registerActions()` →
注册 Run 配置工厂；`aboutToShutdown()` / 析构只做「摘工厂 + `stopTasks()`」。
**271 → 140 行，零 `QMessageBox`、零 `QFileDialog`、零 `*Task`。**

**三、断言与反向验证**

断言在 `test_layering`（第 10 例）：

```cpp
static const QStringList forbidden{
    QStringLiteral("QMessageBox"), QStringLiteral("QFileDialog"),
    QStringLiteral("EnvironmentCheckTask"), QStringLiteral("PackParseTask"),
    QStringLiteral("setOverrideCursor"), QStringLiteral("QFileDialog::")};
// 逐行 stripCommentsAndStrings() 后查；命中打印 "文件:行   原文"
QVERIFY2(hits.isEmpty(), ...);
QVERIFY2(!...contains(QStringLiteral("new QThread")), "插件入口不该自己起 QThread");
```

反向验证是**真注入、真红**（不是看它绿）：

```
QWARN  : TestLayering::pluginEntryStaysAssemblyOnly()    src/mcupackplugin.cpp:18  #include <QMessageBox>
QWARN  : TestLayering::pluginEntryStaysAssemblyOnly()    src/mcupackplugin.cpp:132  QMessageBox::warning(nullptr, ...);
FAIL!  : TestLayering::pluginEntryStaysAssemblyOnly() 'hits.isEmpty()' returned FALSE. (入口越界 2 处)
Totals: 9 passed, 1 failed
```

恢复（`.bak` 拷回 + 删 bak，校验 `QMessageBox` 出现 0 次、行数 140）后 `Totals: 10 passed`。

文案那两条断言在 `test_usecases`：

- `packSummaryListsCounts()`：`lines.size() == 6`（4 行统计 + 1 空行 + 1 行摘要），且「器件数：3」取自
  `deviceCount` 而不是数摘要行 —— 这条以前只靠「点菜单看弹窗」验，而弹窗里的数字对不上是看不出来的。
- `packSummaryReportsErrorAlone()`：`error` 非空时 `lines.size() == 1`、内容等于错误文本，且**不含**「器件数」
  （失败时留着「器件数：0」会让人以为解析成功但没器件）。

**四、踩的坑**

- **`register` 是 C++ 关键字**：`void register();` 在类声明里能过编译器语法，但 moc 生成的
  `mocs_compilation.cpp` 直接 `error C2059: 语法错误: ")"`。改名 `registerActions()`。
  这类错只看自己写的源文件永远想不到，得看 moc 的输出。
- `ide/menu_actions.cpp` include `mcupacktr.h` → `fatal error C1083`：`mcupack_app` / `mcupack_ide` 的 PUBLIC
  include 目录分别是 `src/app`、`src/ide`，`src/` 根不在其中（入口能用是因为插件主 target 自己加了）。
  给两个 target 各加一条 `PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}`，**不给 `ui`** —— 别顺手把 IDE 能力漏给控件层。
- `pack_report.h` 里 include `mcupacktr.h` 会让 `test_usecases` 也编不过（PRIVATE 目录不传播）。头文件只留
  `pack_parse_task.h`，`Tr` 的 include 挪进 `.cpp`。这是「头文件只 include 自己需要的东西」的一次实际收益。
- `QString::fromUtf8(raw.join(QLatin1Char('\n')))` → `C2665`：`QStringList::join` 返回 `QString`，不是 `QByteArray`。

**五、还没动的**

- `PackArchive` 职责仍偏多（打开 / 列条目 / 读 / 安全解压 / 外部工具兜底）；按「不计构造析构」11 个公有方法，合规。
  真要拆，切口是「zip 读取」与「安全落盘」。
- `QtcSettingsBackend` 认识 IDE 类型、理论上该在 `ide/`，这轮没搬（记在这里，免得下次被当成「漏了」）。
- 设置页**视觉**仍未验：offscreen 只证明控件树与字段映射成立，不证明布局与焦点顺序。


## 7. 工具链版本兼容策略

### 7.1 三条铁律

1. **编译器与调试器同套装**：从 `arm-none-eabi-gcc` 所在目录取 `arm-none-eabi-gdb`，禁止全局 PATH 搜索。
2. **不绑定 OpenOCD 与 GCC 版本号**：真正的耦合点是 DWARF 版本与 target description XML。
3. **默认保守**：`-gdwarf-4 -O0 -g`；DWARF5 / `-Og` 需显式开启并提示。

### 7.2 推荐配对白名单（按本机实际包）

| # | GCC 套件 | 内置 GDB | 推荐 OpenOCD | 覆盖内核 | 备注 |
|---|---|---|---|---|---|
| 1 | `10.3.1-2.3`（tools 已有） | 10.2 | 0.12.0 | M0/M0+/M3/M4/M7 | ⭐ **MVP 默认，坑最少** |
| 2 | `12.3.1-1.2`（tools 已有） | 12.1 | 0.12.0 | M0~M33 | ⭐ 主力推荐 |
| 3 | `15.2.1-1.1`（tools 已有） | 15.x | 0.12.0 | 新内核 | ⚠️ **实验**：DWARF5 默认，必须强制 `-gdwarf-4` |
| 4 | 老 ARM 官方 `9-2019-q4` | 8.3 | 0.11.0 | 老芯片/老 ST-Link | 仅兜底（未下载） |

**黑名单 / 降级**
- GCC 8 及更早：内置 GDB 易 segfault → 标黄
- 包管理器自带 gdb（`--without-expat`）：无法解析 target XML → 标红并阻止
- 任意 git 无版本 OpenOCD：缺 flash 算法 → 标黄

### 7.3 OpenOCD 选择

| 场景 | 建议 |
|---|---|
| 通用基线 | **0.12.0（xpack，本机已备）** |
| ST-Link V2 老固件（< V2J24） | 0.11.0 或先升级固件（STSW-LINK007） |
| Cortex-M33 / TrustZone / M55 | 最新快照，标“实验性” |
| Windows | xpack 二进制优先（官方零散 build 常缺算法） |

### 7.4 调试失败高频根因 → 对策

| # | 根因 | 典型报错 | 插件对策 |
|---|---|---|---|
| 1 | DWARF 不匹配 | 断点无效、单步跳错行 | 模板强制 `-gdwarf-4` |
| 2 | GDB 与 GCC 不配套 | `Can not parse XML target description` | 强制同目录取 gdb，不同套件直接拦截 |
| 3 | cfg 选错 | `Error: init mode failed` | 由 DeviceModel 自动生成，不让选 board |
| 4 | 下载器固件过旧 | `unable to open ftdi` / `stlink error` | 探测固件版本并提示升级 |
| 5 | 缺 `-g` / 已 strip | 无符号，无法设断点 | 模板默认 `-g`；检查 ELF `.debug_info` |
| 6 | `--gc-sections` + GCC11+ | 单步异常 | 检测 GCC≥11 加 workaround 开关 |
| 7 | 缺 GDB 初始化命令 | 芯片跑飞 | 自动下发 `monitor reset halt` |
| 8 | 端口 3333 被占用 | `Address already in use` | 启动前清理残留，或随机端口 |
| 9 | 优化过高 | `<optimized out>` | 默认 `-O0` |

### 7.5 调试点前自检（SelfCheck，P0 功能）

```
1. 工具链套装完整性（gcc/gdb/objcopy 同目录）
2. gcc --version 与 gdb --version 是否在白名单
3. ELF 是否含 .debug_info（readelf -S）
4. DWARF 版本 ≤ 4（readelf --debug-dump=info）
5. 启动 openocd（3s 超时）→ 端口是否监听
6. 用配套 gdb：target remote + monitor reset halt（5s 超时）
7. 失败 → 按 §7.4 分类给出可读提示
```

---

## 8. 工程与目录结构

### 8.1 仓库布局（基于 `E:\work\mcuPlugin` 现状演进）

```
E:\work\mcuPlugin\
├─ QtCreator_MCU插件开发规划.md      # 本文档
├─ tools\                            # 离线安装包（保持现状，勿随手改）
│  ├─ 配置.txt                       # 工具下载清单（已有）
│  ├─ *.zip / *.exe / *.7z
│  └─ sdk\                           # ★ 新增：解压后的“可运行”工具
│     ├─ gcc-10.3\ gcc-12.3\ gcc-15.2\
│     ├─ openocd-0.12.0\
│     ├─ pyocd-0.46.1\
│     ├─ cmake-4.4.5\ ninja\
│     └─ SEGGER\JLink_V812g\
├─ packs\                            # ★ 新增：CMSIS-Pack 仓库（可写）
│  ├─ ST\  GigaDevice\  Nordic\      # 解压后的 pack（按 厂商/包/版本 分层）
│  ├─ store\                         # 商店索引缓存（index.pidx + 本地清单 json）
│  ├─ third_party\                   # Cube 包 / SPL 包等模板资产源（LL/HAL/SPL 取用）
│  └─ cache\                         # 解析缓存（可删可重建）
├─ src\                              # ★ 新增：插件源码（严格按 §5.1 分层）
│  ├─ CMakeLists.txt
│  ├─ McuPack.json
│  ├─ mcupackplugin.{h,cpp}          # 唯一组装点：只 new + register
│  ├─ domain\                        # L2 纯逻辑，仅 QtCore，可脱机单测
│  │  ├─ device\{descriptor.h, device_index.cpp, alias_table.cpp}
│  │  ├─ core\{core_profile.h, profile_cm3.cpp, profile_cm4.cpp}
│  │  ├─ template\{template_provider.h, reg_provider.cpp, spl_provider.cpp, ll_provider.cpp, hal_provider.cpp}
│  │  ├─ linker\{ld_model.h, ld_builder.cpp}
│  │  ├─ debug\{debug_preset.h, preset_deriver.cpp}
│  │  └─ compat\{compat_matrix.cpp}
│  ├─ infra\                         # L1 与外界打交道
│  │  ├─ pack\{pack_locator, pack_archive, pack_installer}   # pdsc_reader 在 domain/device（纯解析）
│  │  ├─ assets\{asset_resolver, cube_asset_source, spl_asset_source}
│  │  ├─ net\{index_source, download_engine.h, qt_downloader, aria2_downloader, verifier}
│  │  ├─ fs\{template_renderer, file_writer}
│  │  └─ proc\{process_runner, toolchain_probe}
│  ├─ app\                           # L3 用例：一个文件一个 use case
│  │  ├─ create_project.cpp
│  │  ├─ scan_devices.cpp
│  │  ├─ install_pack.cpp
│  │  ├─ launch_debug.cpp
│  │  └─ run_selfcheck.cpp
│  ├─ ui\                            # L4 只依赖 app
│  │  ├─ wizard\{mcuwizard, devicepage, templatepage, toolchainpage, summarypage}
│  │  ├─ store\{storepage, downloadprogress}
│  │  ├─ settings\{settingspage, toolchainpage}
│  │  └─ actions\{toolbar_actions, diagnostics_view}
│  ├─ ide\                           # L0 唯一接触 Qt Creator API
│  │  ├─ wizard_factory.cpp
│  │  ├─ project_type.cpp            # 待验证，可能砍（§6.10）
│  │  ├─ kit_binding.cpp             # §6.9：绑设备 + 指 toolchain file
│  │  ├─ runconfig.cpp              # 全项目只此一处 include debugger/
│  │  └─ options_page_adapter.cpp
│  └─ resources\                     # 模板静态文件（非二进制）
│     └─ templates\{reg,spl,ll,hal}\ + {cmake,linker,startup,armclang}
│        └─ cmake\{arm-none-eabi.cmake, CMakePresets.json.in}   # §6.9 自包含构建
├─ tests\                            # ★ 新增：解析器与模板单测（Qt Test）
└─ build\                            # ★ 新增：构建输出（CMake 生成，勿入库）
```

### 8.2 关键设计约束

1. `domain/` **不包含任何** Qt Creator 头文件（只用 Qt Core）→ 可在普通 Qt 工程里跑单测，也给未来移植留路。
2. `ide/runconfig.*` + `ide/debugserver.*` 是唯一引用 `Debugger` 公开 API 与 `QProcess` 起服的文件 → IDE 升级时只改这两处（对应风险 R7）。
3. 模板文件全部是“可读的纯文本 + 变量占位”，用户可覆盖，不允许二进制模板。
4. **依赖方向由 CI 扫描强制**：`ui→app`、`app→domain/infra/ide`、`infra→domain`；出现反向 include（如 `domain` 里 include `ui/` 或 `coreplugin/`）即失败。
5. **单 dll 交付**：`mcupack_domain / mcupack_infra / mcupack_app` 一律编成 **STATIC**，只允许 `McuPack.dll` 一个产物进 `plugins/`（§5.5）。

---

### 8.3 模块就绪矩阵（P0-2 第 1~2 步之后，2026-11-09）

**已落地：有代码、有实测证据**

| 层 | 模块 | 文件 | 证据 |
|---|---|---|---|
| domain | 器件事实模型 | `devicedescriptor` | F1 95 / F4 149 器件解析通过 |
| domain | pdsc 解析 | `pdsc_reader` | 族/子族继承、variant 拼回均实测 |
| domain | 工具链数据 | `toolchain_profile` | JSON 往返 + 三版本探测通过 |
| infra | pack 只读访问 | `pack/pack_archive` | QZipReader 按需读单文件；与 `pack/pack_locator` 同属 `src/infra/pack/`（M59） |
| infra | 工具链探测 | `toolchain_probe` | 能力位 + 降级说明 |
| 入口 | 插件骨架 | `mcupackplugin` | 两个菜单动作在 IDE 里可点 |
| 构建 | 工具链文件 | `cmake/arm-none-eabi.cmake` | 最小固件 elf/bin/hex 真产出 |
| infra | CMSIS 基础资产 | `tools\sdk\cmsis` | ✅ Core 头 30 个 + ARMCM3/4 参考 startup/ld，实测编译与链接均通过（§6.12.4） |
| domain | SVD 中断抽取 | `svd_interrupts` | F1 SVD 67 个 `<interrupt>` → 68 项向量表；单测 2 例 |
| domain | 链接脚本生成 | `ld_script_builder` | 由 IROM/IRAM 生成 `.ld`，F103ZE 真链通过（§6.12.5） |
| app | 生成器竖线（REG） | `template_catalog` / `device_resolver` / `project_generator` | F103ZE 工程 17 文件 + `cmake --preset debug` 真编译；FLASH 5040 B / RAM 432 B |
| app | 设置与持久化 | `settings_store` | `McuPack/` 30+ 键、接口化后端（单测脱 IDE）、越界钳制；IDE 内持久化实测生效 |
| infra | pack 目录与索引 | `pack/pack_locator` | `mcupack_packs tools` 实测 **17/21** 可解析；F4 3.1.0 走 bsdtar 兜底（M59 后从 app 迁入 infra/pack） |
| app | 环境诊断 | `environment_check` | 13 项分级检查（M60 后工具链 3 项全部来自 `ToolchainProbe`），IDE 内实跑（3 错 8 警 → 配好路径后转绿） |
| ui | 设置页五子页 | `ui/settings_page/mcupack_options_page` | 已注册「工具 → MCU Pack → 设置…」，实机截图确认 5 个子页与持久化 |
| tests | 单测基线 | `test_domain` / `test_generator` / `test_settings` / `test_pack_locator` | ctest **7/7 通过**（11 + 9 + 13 + 10 + 15 + 12 + 9 = **79 例**，0 skip；计数一律取 Qt Test 的 `Totals` 行（含 `initTestCase`/`cleanupTestCase`）—— v2.26 写的 52 是把 `debugserver` 记成 slot 数 9 造成的，真值 54，v2.27 又加 4 例；generator 的 `generatedProjectJsonReadsBack` 里补了「旧工程缺 projectName 判红」一条断言（未新增 slot，故计数不变）；`debugserver` 13 例，其中**只有 2 例真起 `cmd` 假 server 进程**（ready+回收 / 静默超时+回收），其余是纯函数与幂等断言；v2.27 新增 4 例：端口回写进 gdb 命令、`--no-load`/`--no-monitor`、半行不算一行、无关数字不当端口；`PackArchive` 的条目数/单条/总量三例与 `PdscReader` 的深嵌套/元素数/体积三例判红路径均已覆盖）；夹具 `tests/data/` 入库，`build.ps1 -Test` 一键跑；`tests/host_sim` 另有两类真跑：默认跑生成工程 `main.c`（点灯/波特率），`-Clock` 跑 `system_clock.c` 的两条超时分支（PLL 不锁 / SWS 切不过）；`build.ps1 -Test` 会自动生成临时工程把两种模式都跑一遍（`-NoSim` 可跳过） |

**未落地：目录都还没建**（这是下一阶段的实打实工作量，不是"再补点代码"）

| 层 | 模块 | 目录 | 卡在谁身上 |
|---|---|---|---|
| ui | 器件树、向导页、SVD dock、串口终端 | `src/ui/wizard/` 等 | **设置页（第 1 步）+ 向导全部 6 页（第 3~4 步）已完成**；向导 P4~P6 / 器件树 / SVD dock / 串口终端待后续 |
| app | 向导编排、调试预设、Kit 引导、诊断包 | `src/app/` | 生成器 + 设置 + 索引 + 路径推导（`GenerationDefaults`）已通；**向导编排已由 P0-2 第 3 步接上，调试预设待 P0-3** |
| ide | runconfig、debugserver、QtC 适配 | `src/ide/` | **runconfig 已落地（v2.24）**：`mcurunconfiguration` + `mcurunconfigurationfactory`，链接 `QtCreator::ProjectExplorer`；debugserver 待 P0-3 第二片 |
| infra | 缓存、下载引擎、探针枚举 | `src/infra/` | **debugserver 已落地（v2.25）**：`DebugServerSupervisor`（起 server / 端口顺延 / 回收）；缓存与下载引擎未开工，探针枚举待 P0-3 |
| domain | 模板引擎（SPL/LL/HAL 裁剪规则） | — | REG 已通；其余三套要等 Cube 资产落位（D23） |

**一句话结论**：地基（domain + infra）**10/11**（`pack_locator` 归位 infra/pack、`pdsc_reader` 纯化、`toolchain_probe` 已被诊断与生成两处共用），app **4/5**（生成器竖线、设置、诊断已通；索引已迁 infra；只差向导编排），ui **2/3**（设置页 + 向导 P1~P3 上线，器件树仍空），ide **1/3**（Run 配置工厂已落地，debugserver 待 P0-3 第二片）。已经从 pack 一路走到"能烧的 elf"，也在 IDE 里有了可配置、可自检的入口；**下一步是 P0-3 第二片（`McuDebugWorker` + `runnable()`）**。

## 9. 分阶段实施路线

> **进度口径校正（2026-11-18）**：下方各阶段的 `- [ ] / - [x]` 是 **2026-11-09 开工前的原始计划快照，不随实现更新**；实际状态以每阶段末尾的「进度校正」行、README「当前状态」表与 git 历史为准。校正依据：git 历史 `5effabd`~`a1c99c7`、ctest 23/23 全绿、v2.40/2.43/2.47/2.48/2.64~2.66 真机验收记录。**未勾 ≠ 未做，已勾 ≠ 当前仍成立**。

### P-1 — 环境准备 ✅ 已完成（2026-11-09，见附录 G）

**目标**：`cmake --build` 能编译出一个可被 IDE 加载的空插件。

- [ ] 安装 **VS 2022**（社区版或“生成工具”），勾选“使用 C++ 的桌面开发”（MSVC v143 + Windows SDK）
- [ ] MaintenanceTool 增装 **Qt 6.11.x `msvc2022_64`**（目标 6.11.2；6.11.1 可接受）
- [ ] 解压工具包到 `tools\sdk\`（附录 A），验证 `--version`
- [ ] 安装 7-Zip（处理 `.7z`，可选解 `qtcreator_dev.7z` 确认内容）
- [ ] 清理 `C:\Qt\qtcreator-20.0.2` 残留（可选，避免误配）
- [ ] **冒烟**：以 `helloworld` 为蓝本建外部插件工程，编译 → 拷 dll 到 `D:\Qt\qtcreator-20.0.2\lib\qtcreator\plugins` → 启动 IDE 看到插件

**验收**：插件出现在“帮助 → 已安装插件”，无加载错误；`%APPDATA%\QtProject\qtcreator` 日志无 `.dll` 加载失败。

### P0 — 原型打通（1~2 周）— 拆成 P0-1~P0-4 四个子阶段；**P0-1 ✅、P0-2 四步落地 ✅（第 4 步的验收已移交 P0-3）**

> ⚠️ 口径提醒（历史快照）：§6.13.6 表里第 4 步的验收原写「F5 停在 `main`（与 P0-3 合并验收）」，实际 P0-2 只做到「向导写 `mcu_project.json` + 预填调试参数」，Run 配置与调试链路归 P0-3。把验收项挪走再打勾，等于用移动口径替代完成 —— 所以当时写**四步落地 ✅、F5 验收未达**。
>
> ⚠️ **2026-12-09 二次进度校正**：本条「F5 验收未达」在写下的当时成立，**现已作废**——F5 于 v2.40 真机通过、v2.149/163 返修成熟（见下方进度校正与 §6.6.17 台账）。本条保留是为了记录"移动口径"这个教训，不是当前状态。

**总目标**：能生成一个真能编译、烧录、并在断点上停住的工程。四个子阶段的验收互不牵连，谁完成谁打勾。

#### P0-1 解析与生成竖线 ✅ 已完成（2026-11-09）
- [x] `PackArchive`（`QZipReader`，含 36 字节 extra-field 的 bsdtar 兜底）→ `PdscReader` 解析器件/内存/算法/SVD/编译宏
- [x] `DeviceResolver`（订购型号 → 器件名别名，M38）→ `LdBuilder` 由 IROM/IRAM 生成 `.ld`
- [x] `ProjectGenerator` 产出 REG 工程 17 个文件 + `CMakePresets.json` + `cmake/arm-none-eabi.cmake`
- **验收（已达成）**：`mcupack_gen` 生成 F103ZE 工程 → `cmake --preset debug` + `--build` 全绿（FLASH 5040 B / RAM 432 B）；板级 `out\board-m3s` 产出 hex/bin

#### P0-2 设置页 + 新建工程向导（四步，见 §6.13.6）
- [x] 第 1 步 `SettingsStore`（`McuPack/` 全部键 + 接口化后端）+ 设置页 5 子页 + `EnvironmentCheck` 诊断
- [x] 第 2 步 `PackLocator` 扫目录 + 器件索引 + `mcupack_packs` CLI（实测 17/21 可解析）
- [x] 第 3 步 向导 P1~P3（器件 → 模板/内存 → 输出目录）直接调 `ProjectGenerator`（2026-11-10：`src/ui/wizard/` 四单元 + `IWizardFactory` 注册 + 菜单直达；端到端 4.9 s 配置通过）
- [x] 第 4 步 向导 P4~P6 + 写 `mcupack/mcu_project.json` + 预填 Run 配置参数（v2.22：P4~P6 与 JSON `debug` 段已落地；**Run 配置本身仍归 P0-3**，因为要 `McuRunConfiguration` 才有人读这段）
- **验收**：向导产出的工程 `cmake --preset debug` 一次通过（不依赖 IDE Kit）；设置页改 gcc 路径后诊断由红转绿

#### P0-3 调试接入（自研，D20 / M29）
- [x] `McuRunConfiguration` 工厂与配置本体（v2.24）：出现在 Run 列表、参数从 `mcupack/mcu_project.json` 读、`disabledReason` 只拦「没有工程文件 / 没有 elf」（§6.13.6.5）
- [x] `DebugServerSupervisor`（v2.25）：三后端命令行、端口顺延、进程树回收（M40b）；OpenOCD 缺 cfg 映射先报 error；~~**还没接到 F5**~~ → v2.40 已接（§6.13.6.6）
- [x] `runnable()` + `mcupack_debug`（v2.26）：起 server → attach → `break main`，QEMU 实跑命中并回收；~~**只接 `RunMode`（Ctrl+R），F5 待 P3**~~ → v2.40 后 F5 亦通（§6.13.6.7）
- [x] `McuDebugWorker` + `runnable()`：组装 `DebuggerRunParameters`（`AttachToRemoteServer` + channel + symbolFile + reset 命令）→ `Debugger::debuggerRecipe()`（**v2.40 落地，真机 pyOCD / J-Link 双后端通过**）
- [x] 由器件推导 interface / target / flash bank / SVD（§6.6.1 全字段）（**v2.42 落地，OpenOCD cfg 选型 + SVD derivedFrom 继承 + 缓存，F407VG 真机复验**）
- **验收（真机口径）**：**STM32F103ZET6（德飞莱 LY-M3S）上板**，F5 → `break main` + `continue` 停住；server 进程随会话退出（`tasklist` 无残留）
- **进度校正（2026-11-18）**：5 项**全部落地**。`McuDebugWorker` 走官方 `debuggerRecipe()`（v2.40，真机 pyOCD / J-Link 双后端通过）；器件→interface/target/flash bank/SVD 推导见 v2.42（OpenOCD cfg 选型 + SVD derivedFrom 继承 + 缓存，F407VG 真机复验）。**残留**：`runAfterFlash` 在 F5 仍为显式冲突指引、`freezeWatchdog` 置灰（§6.6.14）；A8 `_TICK_MS` 轮询 + 主动 `interrupt` 未改。

#### P0-4 模板扩展（SPL / LL / HAL）
- [ ] 三套模板的资产来源与裁剪规则（M1 / M18 / D23）
- **验收**：同一 ZET6 工程分别生成 4 套模板并 `cmake --build` 通过
- **进度校正（2026-11-18）**：**已完成**。v2.44 reg / SPL / LL / HAL 四套真编译全过（36.1 / 58.2 / 47.3 / 96.1 KB）；v2.47 补 F4 四模板与家族化资产（11 组真编译门）。资产来源与裁剪规则见 M1 / M18 / D23 与 §6.4.2。

> 口径修正（2026-11-09）：原 P0 验收写作“ZET6 与 VCT6 **两块板**都 `break main`”，现**依赖调试的部分整体移入 P0-3**，且**只要求 ZET6 上板**；VCT6 无板，只验生成与编译（见 §11 硬件回归、M2）。

### P1 — CMSIS-Pack 接入 + Pack 商店 + 四套模板（3~4 周）

- [ ] `PackRepository` 扫描与解压（含 zip-slip 防护）
- [ ] `PdscParser` 解析核心字段（§6.1）
- [ ] `PackCache` 持久化 + 失效策略
- [ ] 向导芯片树 + 搜索 + 右侧预览
- [ ] 错误包可见化（红标 + 原因）
- [ ] **Pack 商店 MVP**（§6.8）：拉 `index.pidx`、列表/搜索/版本选择、官方下载、断点续传、校验落库
- [ ] **下载降级链**：官方 → 加速前缀（GitHub 镜像）→ 系统代理 → **手动链接 / 本地文件**
- [ ] “检查更新 + 官网最新版链接”（不自动覆盖）
- [ ] **四套模板**：REG / SPL / LL / HAL 可切换；资产裁剪规则（§6.4.2）
- [ ] 工具链下载中心（不捆绑，只给链接 + 本地/手动路径）

**验收**：联网状态下一键装好 `STM32F1xx_DFP`；断网时可用“手动链接/本地文件”完成同样安装；F103ZET6 能分别生成 4 种模板并编译通过（F4 待后续补器件）。

> **进度校正（2026-11-18）**：10 项中 **9 项已落地**：Pack 扫描/解压与 zip-slip（M40a）、pdsc 解析（F1 95 / F4 149 器件）、缓存失效（v2.51）、芯片树+搜索+预览（v2.20）、错误包红标、**商店 MVP + 下载降级链 + 手动链接/本地文件**（v2.51/2.52：pidx、镜像前缀、系统代理、Range 续传、aria2 三级回退）、四套模板（v2.44/2.47）、工具链下载中心（v2.52）。**待确认**：「检查更新 + 官网最新版链接」在 git 历史/README 无单列证据，按未验收处理；F4 器件已补（v2.41），不再是缺口。

### P2 — 双工具链 + 工程生成完善（2~3 周）

- [ ] `LinkerTemplate`：`.data/.bss/heap/stack`、多 RAM 区、CCM RAM
- [ ] CMake 模板库（CMAKE_PRESET 支持）
- [ ] **模板资产裁剪器**：按外设勾选只拷必要 `.c/.h`（HAL/LL/SPL 各自规则）
- [ ] armclang 分支：自己解析 MDK 安装（注册表 + `ARMCLANG` 目录）+ `.sct` + 命令行构建
- [ ] 构建输出解析、问题面板映射
- [ ] 兼容矩阵 UI（绿/黄/红）+ 一键切推荐组合

**验收**：同一芯片，两条工具链各自产出可运行 bin；HAL 模板工程新增体积 ≤20 MB。

> **进度校正（2026-11-18）**：6 项中 **5 项已落地**：LinkerTemplate（.data/.bss/heap/stack + 多 RAM 区 + CCM，M42/M64）、CMake 模板库 + presets（M24，CLI 真构建）、模板资产裁剪器（v2.46-B / v2.47 家族化 + 外设勾选导入）、构建输出解析与问题面板（QtC 原生 CMake 通道）、兼容矩阵与推荐组合（工具链页下拉 + 探测）。**未落地**：`armclang` 分支——仓库仅在 `cmsis_compiler.h` 出现该词，无 MDK 注册表 / `.sct` / 构建实现；故「两条工具链各自产出 bin」的 armclang 半边**未验收**。

### P3 — 调试集成（2~3 周；D20 已定自研 RunConfiguration）

- [ ] 自研 `McuRunConfiguration` + `McuDebugWorker`：`DebuggerRunParameters` 组装（`AttachToRemoteServer` + channel + symbolFile + reset 命令）→ `Debugger::debuggerRecipe()`
- [ ] `DebugServerSupervisor`（**进程侧已提前在 v2.25/v2.27 落地**，见 §6.13.6.6 / §6.13.6.8）：这里剩下的只有「随会话退出」的 GUI 侧接线与多探针场景
- [ ] `ProbeDetector`：驱动/占用/端口检测（M35），失败给“装哪个驱动、关哪个进程”
- [ ] 由器件推导 interface / target / flash bank / SVD（§6.6.1 全字段）
- [ ] 一键动作：调试 / 只烧录 / 诊断 / 换后端 / 恢复默认（§6.6.3）
- [ ] 诊断失败可跳转到具体设置项并高亮
- [ ] `SelfCheck` 全流程 + 错误映射
- [ ] 端口冲突处理、残留进程清理
- [ ] J-Link GDB Server 一键切换
- [ ] **后端 A/B 回归**：pyOCD（默认）vs J-Link vs OpenOCD 各跑一遍（起服耗时、烧录成功率、报错可读性）——D12 已定，不再选型

**验收**：新用户“选芯片 → 断点停住”零手工配置，成功率 > 90%。

> **进度校正（2026-11-18）**：主体已落地（v2.40 F5 真调试、v2.42 三后端 + SVD 面板、v2.43 Kit 接管、v2.45 擦除/校验、v2.47 F4、v2.52 工具链下载中心、v2.64~2.66 串口终端）。**未闭环**：`runAfterFlash` 在 F5 未真接线、`freezeWatchdog` 置灰（§6.6.14）；A2 `--run` 判据残留、A8 主动 `interrupt` 未改；「成功率 >90%」无 3~5 人样本统计，三后端 A/B 中 OpenOCD 仅命令序列层验证。

### P4 — Pack 增强与 pyOCD（3~4 周）

- [ ] `cbuild` 后端接入（组件依赖交给官方）
- [ ] 简易 Pack 管理器（列表、启用/禁用、版本锁定）
- [ ] pyOCD 后端（generic Provider + `pyocd gdbserver`）
- [ ] SVD 寄存器面板
- [ ] 在线 Pack 索引与下载（可选）

> **进度校正（2026-11-18，2026-12-10 更新）**：`pyOCD` 后端（v2.40）、SVD 寄存器面板（v2.42）、在线索引与下载（v2.51/2.52）**均已落地**；**简易 Pack 管理器**（列表/禁用启用/删除/登记簿对账）于 **v2.183 落地**——`PackManagerDialog`（工具 → Pack 管理器），禁用语义 = 版本目录 marker 文件 `.mcupack-disabled`（`scanExtractedLayout` 过滤，向导不可见、磁盘保留、可逆），删除版本同步去 installed.json 登记，孤儿记录在状态列点名；test_packstore 回归钉（marker 跳过/恢复）。**仍未启动**：`cbuild` 后端。

### P5 — 打磨与生态

- [ ] `.uvprojx` 尽力而为导入
- [ ] 工程导出（脱离插件也能构建）
- [ ] 多板卡示例库、文档、安装包
- [ ] IDE 新版本适配（每次升级跑回归）

> **进度校正（2026-11-18）**：工程导出（生成纯 CMake 工程、脱离插件可构建）**已兑现**；IDE 新版本适配在 v2.43 / 2.48 做过 20.0.2 回归，无跨版本自动化；`.uvprojx` 导入与多板卡示例库 / 演示视频**未启动**。

### P6 — GUI（LVGL）与中间件（后期；接口已在 P1 预留）

> 不进首版，但**架构上必须能接**：中期用户板子要跑界面时，不能再回头改生成器与商店分类。

- [ ] 商店 `kind` 字段启用：`dfp` / `cmsis` / `middleware`（LVGL 8.4.0 LTS、9.5.0 各一档）
- [ ] 组件"叠加层"落地：在已生成的裸机工程上追加 `lvgl` + 显示驱动（ST7789/ILI9341 等）+ 触摸，不改四套模板本体
- [ ] LVGL 8.x 与 9.x 的接口差异隔离（`lv_disp_drv_t` vs `lv_display_t`，用适配层而非 `#if` 满天飞）
- [ ] 显示/触摸总线参数（SPI/I2C 速率、DMA、双缓冲）进向导"板级参数"页
- [ ] 内存预算：F103ZE 64 KB RAM 下 LVGL 的显存与堆配置下限（超了就明确提示"换 F4"）
- [ ] 验收：F103ZE + SPI 屏跑通一个 LVGL demo（8.x 与 9.x 各一次）

**验收**：在不改四套模板的前提下，用"叠加层"给已有工程加上 GUI 并跑起来。

---

## 10. MVP 清单

- ✅ 插件骨架 + 新建 MCU 工程向导
- ✅ 指定本地 Pack 目录并解析器件
- ✅ **Pack 商店**：在线索引、下载/更新、加速线路、手动链接/本地文件兜底（不捆绑）
- ✅ 下载引擎：Qt 原生为默认，**aria2 可选**（多源多连接，大包/弱网用）
- ✅ 芯片搜索 / 树形选择 / 参数预览
- ✅ **四套模板**：寄存器 / SPL / LL / HAL（按需裁剪；ZET6 上板验证，VCT6 只验生成与编译）
- ✅ **可扩展结构**：器件 / 内核 / 模板 / 后端全走接口注册，加芯片不改架构（§5.6）
- ✅ 生成 CMake + GCC 工程（ld + startup + cmsis + main）
- ✅ 自动探测 gcc/gdb/openocd/pyOCD（同套装强制，不捆绑）
- ✅ 一键编译 / 一键下载 / 一键调试（自研 RunConfiguration + 现成 GDB Server，D20）
- ✅ **一键默认调试参数**：零手工配置，工程生成即带 Run 配置 / 端口 / cfg / GDB 初始化命令
- ✅ 调试点前自检 + 可读错误提示
- ✅ Options 页：工具链路径、Pack 路径、默认后端

> 之外的一切（armclang 完善、组件、SVD、cbuild）均为增强。

---

## 11. 测试与验证

| 层级 | 内容 | 方式 |
|---|---|---|
| 单元测试 | PDSC 解析、内存映射、ld 生成、preset 推导、兼容判定 | **D21 已定：Qt Test + ctest**；每个模块一个 `tst_*.cpp`，`build.ps1 -Test` 一键跑；`domain/` + `infra/` 脱 IDE 可跑 |
| 回归用例（M21） | ①加一颗 F103C8T6（零代码）②加假内核 profile ③加 stub 模板 | 进 ctest，改调用方即判红 |
| 脏数据测试 | 缺字段 / 错命名空间 / 多 variant | 断言“不崩溃 + 有可读错误” |
| 集成测试 | 生成工程 → cmake 配置 → 编译 → 产物校验 | 脚本化 |
| 插件加载测试 | dll 放入 IDE 后能正常加载、卸载、二次启动 | 手工 + 日志检查 |
| **运行配置回归（D20）** | 工程 → F5 → 断点停住 → 停会话 | server 进程必须随会话退出（`tasklist` 断言无残留） |
| 硬件回归 | **ZET6 上板实测**（LQFP144/512K，德飞莱 LY-M3S）；**VCT6 只验生成 + 编译**（无板）；F4/GD32/nRF 后续补 | 人工 + 脚本 |
| 工具链矩阵 | 白名单组合 × 2 后端 | 逐组合验证断点/单步/变量 |
| **构建通道 A（IDE Kit）** | 新建工程 → 选 MCU Kit → 构建成功，elf 大小与 map 合理 | 手点一次 + 产物尺寸断言 |
| **构建通道 B（纯 CLI）** | 在**没有 IDE** 的目录里 `cmake --preset mcu-debug` + `cmake --build` 成功 | 本地 `-Test` 与 M11b 的 CI 都跑（防止“只靠 Kit 才能编”） |
| 体验测试 | 新用户 0→断点停住的耗时与成功率 | 3~5 人试用 |

---

## 12. 里程碑与工作量（单人全职参考）

| 阶段 | 周期 | 累计 | 里程碑 |
|---|---|---|---|
| P-1 | 0.5~1 天 | 1 天 | 能编译并加载空插件 |
| P0 | 1~2 周 | 2 周 | 解析 + 设置页 + 向导 + 调试验收（P0-1 ✅ / P0-2 进行中） |
| P1 | 3~4 周 | 6 周 | Pack 商店 + 四套模板（ZET6 上板验证，VCT6 只编译） |
| P2 | 2~3 周 | 9 周 | 双工具链 + HAL/LL/SPL 裁剪 |
| P3 | 2~3 周 | **12 周** | 零配置调试打通（**MVP 完成**） |
| P4 | 3~4 周 | 16 周 | 组件 / cbuild / SVD |
| P5 | 持续 | — | 生态与适配 |

> 口径修正（2026-11-09）：**“复用 BareMetal 省 1.5~2 周”这条脚注作废**（内置 BareMetal 零导出，§3.4）。重算：P3 由 1~2 周恢复为 **2~3 周**，MVP 由 11 周改为 **12 周**（含 15% 缓冲约 14 周）；§1.2 工作量行的同口径已同步。

---

## 13. 待决问题

| # | 问题 | 结论 / 建议 |
|---|---|---|
| Q1 | 目标 IDE 版本 | ✅ **已闭合：20.0.2**（本机实装，Compat 20.0.0） |
| Q2 | 构建后端主线 | CMake 先上，`cbuild` 作 P4 增强 |
| Q3 | armclang 是否首发 | **P2 再做，但不再走「复用 Keil 项目文件解析」这条路**（原口径作废，2026-11-10）。armclang 与 arm-none-eabi-gcc 的差别只是「程序名 + 开关拼法」，属于同一类工具，接法就是**再加一份 `ToolchainProfile` JSON**（`toolchain.kind = "armclang"`，`capabilityCandidates` 填 armlink/fromelf 的路径）走现有探测框架；`.uvprojx` 的解析是**导入已有工程**的需求，归 Q5，与 armclang 支持是两件事 |
| Q4 | 调试后端优先级 | **按探针分配**（见 Q12）：J-Link → `JLinkGDBServerCL`；DAPLink / ST-Link → pyOCD；OpenOCD 兜底。原“OpenOCD 默认、pyOCD 到 P4”的判断已作废（pyOCD 能吃 `.pack`，与包同源更省事） |
| Q5 | `.uvprojx` 导入 | P5，尽力而为 |
| Q6 | 开源协议 | ⚠️ **原判断需修正**：插件链接的是 Qt Creator 的 GPL-3.0 库，按惯例须 GPLv3 兼容（或持 Qt 商业许可）；MIT 只适用于不链接 IDE 库的独立工具（如 `pdsc2json`）。见 §15 D9 |
| Q7 | 首批厂商 | ST + GD（国内量大），Nordic 次之 |
| **Q8** | **Qt 6.11.x 从哪来** | **推荐** MaintenanceTool 增装 `6.11.x msvc2022_64`（能选 6.11.2 更稳；**6.11.3 同 minor patch 也可用**，patch 之间 Qt 保证二进制兼容）；**备选** 自建 IDE（用现成 6.12.0）。安装时必须整包 `MSVC 2022 64-bit`，不要只勾 qtbase |
| **Q9** | 插件分发形态 | 首版：直接拷 dll 到 IDE 插件目录（免安装）；后期再做独立安装包 |
| **Q10** | 硬件目标 | ✅ **已定**：器件 `STM32F103ZET6` / `STM32F103VCT6`；探针 **J-Link 优先、DAPLink 备用**（两者本机都能上板验证）；F4 暂不做 |
| **Q11** | 探针探测不到时的默认值 | 默认 **`J-Link + SWD`**（本机已装 SEGGER V8.12g），界面标黄“未探测到探针，当前为预填默认值”，一键可改 DAPLink / ST-Link |
| **Q12** | 默认后端最终定谁 | **按探针分配**：J-Link → `JLinkGDBServerCL`；DAPLink / ST-Link → pyOCD；OpenOCD 为兜底。A/B 只对 DAP/ST-Link 路径做，J-Link 路径不必比 |

---

## 14. VS 安装完成后的执行清单（照做即可）

> 前提：VS 2022 已装完，且勾选了 C++ 桌面开发。

1. **验证 MSVC**
   ```powershell
   & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest `
     -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion
   # 期望 ≥ 19.30（VS2022）
   ```
2. **补 Qt 6.11.x**：`D:\Qt\MaintenanceTool.exe` → 添加组件 → Qt 6.11 → `MSVC 2022 64-bit`
   - 能选 **6.11.2** 优先（与 IDE 完全一致）；只有 **6.11.3** 也可用（同 minor patch，BC 范围）
   - 必须整包安装（Concurrent / Core / Gui / Widgets / Network / PrintSupport / Qml / Sql 都要在）
   ```powershell
   (Get-Item 'D:\Qt\6.11.3\msvc2022_64\bin\Qt6Core.dll').VersionInfo.FileVersion   # 应为 6.11.x
   # CMake 用 Qt 自带 3.30.5：D:\Qt\Tools\CMake_64\bin\cmake.exe，不要用 tools 里的 4.4.5
   ```
3. **解压工具到 `tools\sdk\`**（附录 A），并逐个验证 `--version`
4. **建插件工程**：复制 `helloworld` 的 `CMakeLists.txt` / `*.json` / 插件类为蓝本到 `E:\work\mcuPlugin\src`
5. **配置**（Qt 路径按实际 6.11.x 目录替换；vcvars 路径按 VS 版本/安装类型替换）
   ```powershell
   $qt  = 'D:/Qt/6.11.3/msvc2022_64'      # 或 6.11.2
   $vc  = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
   $cmd = "`"$vc`" && D:\Qt\Tools\CMake_64\bin\cmake.exe -S E:\work\mcuPlugin\src -B E:\work\mcuPlugin\build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_PREFIX_PATH=`"D:/Qt/qtcreator-20.0.2;$qt`" -DCMAKE_MAKE_PROGRAM=`"D:/Qt/Tools/Ninja/ninja.exe`""
   cmd /c $cmd
   ```
6. **编译 + 安装到 IDE**
   ```powershell
   cmd /c '"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" && `
     D:\Qt\Tools\CMake_64\bin\cmake.exe --build E:\work\mcuPlugin\build --target McuPack --config RelWithDebInfo'
   # 产物 dll 拷到 D:\Qt\qtcreator-20.0.2\lib\qtcreator\plugins
   ```
7. **启动验证**：`D:\Qt\qtcreator-20.0.2\bin\qtcreator.exe -settingspath %TEMP%\qtc-test` → 帮助 → 已安装插件 → 看到 “MCU Pack”
8. **注册空向导** → 重启 → “新建项目”里出现入口（P0 第一个交付）
9. **接 ToolchainProbe** → 设置页显示探测到的 gcc/openocd/J-Link
10. **接 PdscReader → 真实 pack（`tools\Keil.STM32F1xx_DFP.2.3.0.pack`）** → 器件列表出现 F103ZE / F103VC → 生成 REG 模板工程能编译
11. **自研 RunConfiguration + 起 pyOCD server** → 断点停住（内置 BareMetal 零导出，不复用）
12. 把上述每个结论回写本文档（版本号、命令、踩坑），滚动到 v2.x

---

## 15. 规划缺口与决策登记（开工前必须补齐）

> 本节的定位：**v2.0 正文讲“怎么做”，本节讲“还缺什么、要你定什么”。**
> 判定标准只有一条：**晚定就会返工**的，列为“必须”。

### 15.1 内容缺口

| # | 缺口 | 为什么重要 | 补法 | 优先级 |
|---|---|---|---|---|
| M1 | **模板规范（四套）**（REG/SPL/LL/HAL 各自的文件清单、`main.c` 结构、startup 用 `.s` 还是 `.c`、`system_xxx.c`/`msp`/`conf` 处理、裁剪规则） | 四套模板 × 裁剪规则，是本项目最重的资产层；改一次＝跑全量回归 | 一份《模板规范》+ 每套 1 个完整样例工程（F103ZET6、F407ZGT6） | 🔴 必须（**REG ✅ 已实现**：`startup.c`（C 形态，非 `.s`）+`system_clock.c`+`syscalls.c`+`ld`，F103ZE 真编真链通过；SPL/LL/HAL 待 Cube 资产） |
| M2 | **首批器件清单（已定，仅 M3）**：`STM32F103ZET6`（LQFP144，512K Flash/64K RAM）、`STM32F103VCT6`（LQFP100，256K Flash/48K RAM）；**F4 本期不做** | 两款同系列、不同封装与容量，覆盖“引脚数/Flash 大小”两条生成分支 | 补 Pack 版本与探针型号即可开工 | 🔴 必须 |
| M3 | **UI 原型**（向导 5 页字段、芯片树布局、搜索与预览、设置页、首次启动引导） | 现在只有文字流程，没有字段级设计；边写边改 UI 是最常见返工 | 一页线框图 + 字段清单。**字段级规格已定**：§6.13 给出设置页 5 个子页的全部键/默认/校验、向导 6 页的字段与默认来源、字段↔`GenerationRequest` 映射；线框图与实现待 P0-2 | 🔴 必须（规格 ✅ / 实现待做） |
| M4 | **非功能指标**（向导打开 ≤2s（命中缓存）；首扫 10 万器件 ≤30s 且不阻塞 UI；内存 ≤300MB；插件包 ≤15MB） | 没有阈值就没有“通过/不通过”，性能问题只能事后补救 | 写进 §11 测试表，做成可测项 | 🔴 必须 |
| M5 | **安全边界**（`.pack` 解压的 zip-slip 防护；调用外部工具用 `QProcess` 参数数组而非拼命令行；路径含空格/中文/超长） | 恶意或损坏 pack 可写到 `C:\Windows`；拼命令行会被路径里的空格/引号打穿 | 写进 8.2 设计约束 + 单测用例 | 🔴 必须 |
| M6 | **Pack 资产策略**（默认复用 Keil `Packs` 目录？在线 `index.pidx`？缓存位置？同芯片多版本冲突？厂商许可提示？） | 决定 P1 的数据来源与法律风险 | 默认“本地目录 + 手动导入”，在线下载留到 P4 | 🔴 必须 |
| M7 | **配置 schema 版本与迁移**（`mcupack/1` → `/2` 怎么升级旧工程） | 一旦用户建了工程再改 schema，旧工程会打不开 | 定迁移规则：读旧版→内存升级→写新版，保留备份 | 🟡 建议 |
| M8 | **日志与诊断包**（日志目录、级别、一键导出 log+cfg+版本+探针信息） | 没它就只能靠用户截图，远程排障成本极高 | 加“MCU: 导出诊断包”动作 | ✅ 已落地（2026-11-18：菜单「导出诊断包…」；`infra/diagnostic_bundle` 纯函数打包，收版本+build stamp、平台、脱敏设置快照、最近诊断缓存、窗口日志、当前工程 setup_log；manifest 列条目 + 发送提示；脱敏/非法路径/读回内容 3 例回归，门禁 23/23） |
| M9 | **国际化**（`Tr::tr` 基础 + 英文 `.ts`） | 后期补 i18n 要通改所有字符串 | 从 P0 起就用 `Tr::tr`，翻译文件后补 | ✅ 已落地（2026-11-18）：中文定源语言（zh 免 .qm），英文全量 613 串见 `src/i18n/mcupack_en.ts`；维护入口 `tools/i18n_update.py`（lupdate+context 归一化）/`tools/i18n_apply.py`（回填+占位符校验）；语言设置 `McuPack/General/language`，CMake lrelease+qt_add_resources 进 DLL；ui/ide 126 处硬编码中文 QStringLiteral 转 `Tr::tr`、4 类补 `Q_OBJECT`；test_domain +3 |
| M10 | **安装/升级/卸载与 IDE 版本校验**（dll 放哪、升级 IDE 后怎么办、CompatVersion 不匹配时给什么提示） | 20.0.x 非 LTS，升级冲突几乎必然发生 | 写“版本检测 + 明确提示 + 一键禁用”路径 | 🔴 必须 |
| M11a | **本地测试入口**（构建完即跑单测；夹具缺失直接红） | 没有入口时“能编/能跑”只能靠人肉验证 | 已接：`build.ps1 -Test` → `ctest --output-on-failure`，实测 5/5、**58 例**、0 skip；v2.27 起同一条入口还会**真交叉编译**一份夹具工程（生成→cmake→gcc→必须有 elf），`-NoCompile` 可跳 | ✅ 已实现 |
| M11b | **远端 CI**（push 自动编译 + 跑单测 + 冒烟） | 本地入口不等于 CI：**没人在 push 时自动跑**，回归要靠人记得敲命令 | Gitee Go 流水线：`build.ps1 -Clean -Test` + `mcupack_packs <pack目录>` 冒烟 | 🟠 **骨架已落地（2026-11-18），待配自有 Windows 主机**：`.workflow/MasterPipeline.yml`（push master 触发 → shell@agent 跑 build.ps1 + packs 冒烟 + 上传 dll）；`build.ps1` 已参数化（`MCUPACK_*` 环境变量覆盖本机路径，默认值不变、本机重建已验证）。**未完成项**：① Gitee Go 公共 runner 是 Linux，跑不了 MSVC+QtC 插件——必须在自有主机接入 Windows 主机组并把 `hostGroupID` 占位符替换；② 填流水线 `variables` 里的实际路径；③ assets（gcc/pack/cube）不入库，默认 `-NoCompile -NoSim`，如需 19 组真交叉编译需自有主机预置 tools/ 资产后去掉开关。YAML 结构/变量一致性已离线校验，冒烟命令本机实测退出码 0。 |
| M12 | **测试数据资产**（真实 pdsc 样本：ST/GD/Nordic 各 1~2 包；脏数据样本：缺字段/错命名空间/多 variant） | 解析器质量全靠样本覆盖，临时找包会拖慢 P1 | 建 `tests/data/packs/` 清单与来源说明；**已落地**：`mini-f1.pack`（pdsc + F103 SVD + 器件头，105 KB）与 `core_cm3.h`，路径自带说明与再生成脚本，**7 处 QSKIP 已全部删除**（缺夹具就是红灯） | ✅ 已完成 |
| M13 | **竞品对照**（PlatformIO / EIDE(VSCode) / STM32CubeIDE / Keil / IAR）与定位口径 | 决定宣传话术与“为什么还要做这个”的说服力 | 一页五列对比表（配置成本、工具链、Pack、调试、授权） | 🟡 建议 |
| M14 | **交付文档清单**（快速上手、FAQ、故障排查表、演示视频脚本） | P5 只写了“文档”两个字，实际是交付门槛 | 列清单 + 责任人 + 完成定义 | 🟡 建议 |
| M15 | **printf 通道选择**（串口 / RTT / SWO / semihosting） | 影响工程模板与调试集成；RTT 需要 J-Link 或额外实现 | 建议首版：串口（SerialTerminal 现成）+ semihosting 兜底 | 🟡 建议 |
| M16 | **商店 UI 与交互**（列表/筛选/搜索、版本下拉、大小与日期、下载进度与取消/重试、本地已装标记、许可弹窗） | 商店是“第一印象”，交互没定就写不出可用界面 | 出一页线框 + 状态机（idle/下载中/校验/失败/已装） | 🔴 必须 |
| M17 | **下载可靠性与校验**（Range 续传、大小上限、sha256、zip 可开、含 `.pdsc`、`.pdsc` 可解析） | 断网/半包/被劫持的包直接进库会污染器件列表 | 写进 6.8.5 + 单测（假 zip / 缺 pdsc / 超大文件） | 🔴 必须 |
| M18 | **四套模板的资产来源与许可**（Cube 包（LL+HAL 同源）、SPL 包（经典系列）、各自许可文本） | 不写清楚，生成器就不知道去哪取 `.c`，也不知道能不能随工程分发 | 定目录约定 + 首次使用时的许可提示 | 🔴 必须 |
| M19 | **内网/离线场景**（公司防火墙、无外网、只允许白名单域名） | 目标用户大量在企业内网，联网下载会直接失败 | “全手动模式”：选本地 zip / 填内网镜像 URL，商店页降级不报错 | 🟡 建议 |
| M20 | **aria2 集成与回退链**（RPC 提交多源、进度解析、进程清理、失败退 Qt 原生、GPL 声明） | 大包（Cube 300~600 MB）用单连接下载极易中断；aria2 又能显著提速 | 写成 `DownloadEngine` 抽象（Qt / aria2 两后端）+ 集成测试（拉 200 MB 假包） | 🔴 必须 |
| M21 | **接口稳定性回归**（新增器件/内核/模板时必须“只加实现不改调用方”） | 这是“后续方便增加”的唯一保证；否则一年后又是硬编码 | 建 3 条扩展用例：① 加一颗 F103C8T6（零代码）② 加一个假内核 profile ③ 加一套 stub 模板；进 ctest（本地 `-Test` 已接），远端 CI 见 M11b | 🔴 必须 |
| M23 | **Kit / 编译器接入**（内置无 ARM GCC；`CustomToolchain`/`GccToolchainFactory` 不可用） | 不解决则“打开工程无法构建”，比调试更早卡 | 按 §6.9 路线 A：引导页 3 步 + `RunDeviceKitAspect::setDevice()` 自动绑设备；验收 = 新机器从零到能点“构建”≤5 分钟 | 🔴 必须 |
| M24 | **构建双通道**（`cmake/arm-none-eabi.cmake` + `CMakePresets.json`） | 只靠 Kit 才能编＝换机器就废；也挡住 CI 与团队协作 | 两个 preset（debug/release）；验收 = 无 IDE 环境纯 CLI 构建成功。**已产出** 工具链文件与生成器自动写出的 `CMakePresets.json`（`${sourceDir}` 宏 + 缓存变量），F103ZE 工程 `cmake --preset debug` 实测构建成功（§6.12.5） | 🔴 必须（✅ 已实现） |
| M25 | **ProjectType 取舍验证**（§6.10） | 做错会与 CMake 支持抢工程，返工成本高 | 一条冒烟：自研 `McuRunConfiguration` 能否挂 CMake 工程（P0-3 首件事）；挂不上再补薄子类 | 🔴 必须 |
| M26 | **烧录（Flash-only）通道** | “只烧不调”是产线/量产场景刚需；`compare-sections` 校验也依赖它 | 自研 flash-only：直接调 `pyocd flash` / `openocd -c "program … verify reset exit"`，不经 IDE 内部类；回读校验用 `compare-sections` | 🟡 建议 |
| M27 | **已有工程接入**（给现有 CMake 工程“加 MCU 支持”） | 用户常常已有工程，只能新建会流失 | 明确取舍：P1 前不做，文档写清“本期只做新建”；P4 加向导第二模式 | 🟡 建议 |
| M28 | **错误码与诊断 ID**（`MCU-E0xx` 表） | 报障只能靠截图；诊断包、UI 提示、文档三处对不上 | 一张表：ID / 一句话原因 / 修复动作 / 文档锚点；UI 与诊断包共用同一 ID。**✅ v2.86 首期落地**：`domain/error_codes.h`（header-only 唯一数据源，5 条核心码 E001 探针/E002 工具链/E003 pack/E004 资产/E005 超频）；诊断包恒导出 `diagnostics/error_codes.txt`；`formatError()` 供后续 UI 提示逐处迁移（首期不改散落字符串）；test_domain 真值表 + test_layering v286 护栏。**✅ v2.87 第二步——挂进报错现场**：新增 `errorTag(id)` 前缀助手（未登记返空串不编造），六类现场挂码——E005 超频 15 档案 evaluate 文案、E004 生成器模板资产+CMSIS 头两处、E002 环境自检 gcc 两分支+生成器工具链文件、E003 装包+扫描两路径（损坏 zip/缺 pdsc）、E001 调试服务器探针类型不被认；test_layering v287 护栏逐现场钉住（漏一处即报障无 ID 可引用） | ✅ 已完成（5 条码 + 六类现场全挂；后续扩段：E010-E019 工具链/E030-E039 调试服务器/E040-E049 串口） |
| M22 | **打包形态校验**（产物只允许 1 个插件 dll + resources；三个静态库不得被误装成 dll；`pdsc2json` 独立发布） | 一旦把基础模块装成独立 dll，用户只更新其中一个就崩溃 | 打包脚本断言：`plugins/` 下只有 `McuPack.dll`；打包脚本断言 `plugins/` 下只有 `McuPack.dll`（本地可跑；M11b 落地后进 CI） | 🔴 必须 |
| M29 | **调试运行配置自研**（D20 的落地物：`McuRunConfiguration` + `McuDebugWorker` + `SimpleDebugRunnerFactory`，server 进程生命周期与端口占用） | BareMetal 零导出（§3.4），不自研就没有"一键 F5"；这是 P3 的唯一可行路 | 一个 RunConfiguration + 一个 RunWorker，参数全部来自 `DebugPreset`；验收 = 点"调试"后断点停住，server 进程随会话退出 | 🔴 必须 |
| M30 | **单元测试框架与目录**（Qt Test + ctest + `tests/data/` 假 pack 样本；"零代码加器件"回归用例） | 已有 `mcupack_pdsc_probe` 只是手工自检，不是回归；没有 ctest 就无法保证"加器件不改调用方"（M21） | `tests/` 目录 + `ctest` 接入 `build.ps1`；Qt6Test 已在本机（`D:\Qt\6.11.3\msvc2022_64\lib\Qt6Test.lib`）。**已落地 5 个用例组（domain 11 / generator 9 / settings 13 / pack_locator 10 / debugserver 15 = 58 例，ctest 5/5 通过，0 skip）**；`-Test` 开关与 `tests/data/` 已补齐，整套约 3 s；v2.27 起同一条入口还会**真交叉编译**一份夹具工程（生成→cmake→arm-none-eabi-gcc→必须有 elf，约 +6 s），这一步正是为了抓住「ctest 全绿但生成出来的工程编不过」那类问题（M63） | ✅ 已完成 |
| M31 | **器件索引与缓存**（10 万器件的内存索引结构、搜索/别名匹配、pack 更新后的失效与重建、首扫放线程 + 进度） | M4 只定了指标，没定结构；器件数一多，"搜索卡 UI"是最常见的返工点 | **D22 已定落位**：JSON 缓存落 `ICore::userResourcePath("mcupack/cache/")`，键含 `pdscSha256`，失效即整包重建；归一化键 + 前缀索引；首扫在 worker 线程（2026-11-09：`PackScanTask`（QThread）已就位，向导第 3 步接上即异步） | 🟡 建议 |
| M32 | **设置与状态持久化**（QSettings 作用域与 key 命名、`mcupack/` 与 IDE 设置的职责边界、多版本 pack 共存） | 混着放会出现"卸载插件后残留"和"两个工程互相覆盖" | **D22 已定**：全局偏好走 `Core::ICore::settings()` 键前缀 `McuPack/`；工程态只进 `mcupack/mcu_project.json`；多版本 pack 以 `packId@version` 区分缓存。**键表已定**：§6.13.2 + §6.13.2 的归属规则表；实现集中到 `app/SettingsStore` | ✅ 已实现（P0-2 第 1 步：`SettingsStore` + 设置页 5 子页 + 持久化实测） |
| M33 | **生成失败回滚与并发**（半成品工程目录清理、生成期间的进度与取消、解析/生成的线程边界） | 生成到一半失败会留半个工程，用户以为"插件坏了" | 先在临时目录生成，成功后原子重命名；解析与生成都在 worker 线程执行 | 🟡 建议 |
| M34 | **分发与签名**（zip 结构、安装/卸载脚本、SmartScreen 提示、第三方声明随包） | 用户拿到裸 dll 不知道怎么装；未签名会被拦 | 发 `McuPack-<ver>.zip`（含 dll + LICENSE + THIRD-PARTY + install.ps1） | 🟡 建议 |
| M35 | **探针驱动检测**（J-Link / ST-Link / DAPLink 驱动是否安装、设备是否被占用、端口冲突） | "一键"最常见的失败不是参数错，而是驱动没装/被别的进程占着 | `SelfCheck` 增探针检测项，失败时给「装哪个驱动/关哪个进程」的具体指引 | ✅ **v2.28 已落地**：`infra/probe/probe_detector` 解析 `pyocd list` / SEGGER `ShowEmuList`（纯函数，三种状态分开报），已接进环境诊断的 `probes` 项；本机实测 0 探针 → 警告 +「上电并接好 SWD」；J-Link 分支**未在本机验证**（SEGGER 未安装） |
| M36 | **基础运行资产来源**（GCC startup `.s`、`system_stm32f10x.c`、CMSIS core 头 `core_cm3.h`） | **实测**：F1 pack 里 `core_cm3.h` **0 个**、`gcc` 条目 **0 个**、42 个 startup 全是 Keil ARM 语法，`system_stm32f10x.c` 只在 Keil 板级例程目录里 —— 即"只吃 pack"生成不出 GCC 工程 | 从 STM32CubeF1 的 `Drivers/CMSIS/Device/ST/STM32F1xx/Source/Templates/{gcc,system_stm32f10x.c}` + `Drivers/CMSIS/Include` 取，pack 只供 `stm32f10x.h`；**首次取回后缓存到 `tools\sdk\cmsis\`，之后离线可用**。**2026-11-09 再实测**：`ARM.CMSIS.5.9.0` 提供 30 个 core 头（含 `core_cm3/4.h`）与 ARMCM3/4 的 GCC startup+`.ld`，已落 `tools\sdk\cmsis`；`Keil.STM32F4xx_DFP.2.13/2.17` 自带 23 个 GCC startup（F1 仍是 0）| 🔴 必须（P1 立刻撞） |
| M37 | **板级参数**（HSE 晶振频率、PLL 目标、Flash latency、向量表偏移、上电延时） | "一键"必须有个"默认板"的假设；用户板是 12 MHz 晶振时，按 8 MHz 推导会**跑飞且现象诡异**（串口波特率全错） | 默认 HSE=8 MHz、目标=器件 `Dclock`、VTOR=0x08000000；向导加一页"板级参数"（默认折叠，展开可改）；落到 `SystemInit` 里 | 🔴 必须 |
| M38 | **订购型号 ↔ 器件名 别名规则**（`STM32F103ZET6` → `STM32F103ZE`） | P0-2 向导立刻要用；F1 在 pdsc 里**没有 `<variant>`**，别名只能靠规则推导 | 规则已实现：器件名全等 → `variant` 全等 → 最长器件名前缀（残差 ≤4 字符）；命中前缀时生成结果带"按前缀匹配"告警让用户确认。实测 `STM32F103VCT6→STM32F103VC`、`ZET6→ZE` 均命中 | 🔴 必须（✅ 已实现） |
| M39 | **同一器件多来源冲突**（Keil pack / 厂商 pack / 手工导入） | 装两个 pack 后同一 `STM32F103ZE` 出现两份，静默取后者 = 内存映射可能错。**勘察修正（v2.168，§6.6.27）**：生成链是单 pack 选定不成立；真缺口 = `buildChipCatalog` 聚合层对同名器件静默去重（v2.53 口径 header 优先+版本号） | **✅ v2.168 落地**：去重口径不变，落败来源完整保留进 `ChipEntry.alternatives`；向导列表「（N 来源）」标记 + 事实卡来源下拉手选；「厂商官方包>Keil 包>手工」三级优先不可靠落地（留项不硬编） | 🟡 建议（✅ 已实现） |
| M40a | **解析上限**（畸形 pdsc 不崩 IDE、zip bomb、XML 实体炸弹） | M5 只写了 zip-slip；解析炸在 IDE 主线程里就是"整个 IDE 崩了" | 三道上限已落（2026-11-09）：`PackArchive::Limits{maxEntries=20000, maxEntryBytes=512 MB, maxTotalBytes=4 GB}` —— 打开时判条目数与中央目录声明的解压总量，`read()` 读前按声明 size 预检、读后按实际长度复核并累计；`PdscReader::Limits{maxBytes=64 MB, maxDepth=32, maxElements=5 000 000}` —— 超限立即中止并报行号。已知局限：`QZipReader` 只能整条解压，单条上限是"预检 + 读后拒绝"，挡不住中央目录声明造假的单次内存峰值（已在代码注释与本节写明）。单测：条目数/单条/总量 + 深嵌套/元素数/体积共 6 例 | ✅ 已实现 |
| M40b | **残留进程与临时文件回收**（debug server 会话结束必须退、临时目录不残留） | 失败会话留下 GDB server 会占端口，下次"连不上"被当成插件坏了 | **进程回收已落地（v2.25）**：`DebugServerSupervisor::stop()` 在 Windows 用 `taskkill /F /T` 杀进程树 + `terminate/kill` 兜底，析构也走 `stop()`；测试真起 `cmd /c ping` 假 server 验"停完 pid 不存在"、以及超时失败路径同样收干净。临时文件回收仍归 P0-3 后续（`QTemporaryDir` 未接） | 🟡 部分（进程✅ / 临时文件待） |
| M63 | **生成器产出的工程必须能真编译**（不是「生成成功」就算完） | ctest 全是生成文本断言；夹具缺一张 `system_stm32f10x.h` 就能让「可编译」这个卖点在别人机器上是假的，而本机因为真 pack 里有这张头照不出来 | v2.27 落：生成器缺 `system_stm32f10x.h` 时按 `src/system_clock.c` 合成声明头 + warning；`build.ps1 -Test` 增真交叉编译段（夹具→cmake→gcc→必须有 elf，实测 35.9 KB），`-NoCompile` 可跳 | ✅ 已实现 |
| M41 | **UI 与 IDE 一致性**（暗色主题/高 DPI/主题色、空状态、首次引导） | 风格不统一会被当成"外挂软件"；没有 pack 时若什么都不显示，用户以为插件坏了 | 全部用 `Utils::Theme` 取色 + IDE 图标；空状态给"导入本地 pack / 打开商店"两个按钮 | 🟡 建议 |
| M42 | **链接期要件**（`nano.specs` / `nosys.specs` / 自写 `syscalls.c` / `--gc-sections` / `CMAKE_TRY_COMPILE_TARGET_TYPE` / `.map` / 体积断言） | 少一个就是"编过了但 flash 翻倍"或"一堆 undefined reference"；try_compile 不绕就是"编译器坏了"的假象 | 固化进 `cmake/arm-none-eabi.cmake` + 模板 `syscalls.c`；`size` 做上限断言，见附录 I.2/I.3 | 🔴 必须 |
| M43 | **后处理与产物规范**（`.elf/.hex/.bin/.map/.lst` 命名与生成时机、`POST_BUILD`、`CMAKE_EXECUTABLE_SUFFIX`） | 没有 hex/bin，产线与"交付镜像"缺一半；没有 map，出问题只能猜 | `POST_BUILD` 调 `objcopy`/`size`，产物统一落 `build/<preset>/` | 🟡 建议 |
| M44 | **工具链抽象与多版本探测**（`ToolchainProfile`/`ProcessorProfile` JSON、能力探测、降级表、零版本分支纪律） | 把 12.3 写进模板，15.2 一接就要改代码 —— 正是"框架缺失"的典型形态 | `infra/toolchain` 只做数据加载与探测；上层只按能力位选行为；15.2 接入 = 加一份 JSON（§6.12）。**已落地**：`domain/toolchain_profile` + `infra/toolchain_probe` + 自检工具，10.3/12.3/15.2 三版本实测通过（§6.12.2）| 🔴 必须 ✅ 已实现（探测层） |
| M45 | **调试辅助视图**（SVD 外设寄存器 dock、串口 printf 终端） | IDE 只给内核寄存器视图，外设寄存器与串口都要用户另开工具，"零手工"就断在这里 | 自研 `ide/periphview`（读 SVD）+ `ide/serialdock`；首版可先只做串口，SVD 放 P3 | 🟡 建议 |
| M46 | **产物定位与工程可移植性**（`CMAKE_RUNTIME_OUTPUT_DIRECTORY` 约定路径、presets 不写绝对工具链路径） | 扫目录取 elf 会取错；presets 写死路径 = 换机就配不过 | 约定 `build/<preset>/<target>.elf`；工具链经 profile 解析（D29） | 🔴 必须 |
| M47 | **探针枚举/选择/连接模式**（多探针优先级 + 序列号记忆 + under-reset + 驱动冲突提示） | 两块板同插会"随机连错"；老 ST-Link 不 under-reset 连不上 | `ProbeDetector` 列表化 + 显式连接模式（D30）。**v2.35 已落**：`probe_selector`（角色分类 + 记忆序列号优先 + preference 优先级）、DebugPage「探测探针」（ProbeScanTask 异步 + 自动预选 + 写回 lastProbeSerial）、连接模式下拉、`buildDebugServerPlan` 消费 `--uid`/`--connect`（J-Link 用 `-select USB=`）；真机冒烟过（DAPLink + F103ZET6）。**未做**：驱动冲突提示 | 🔴 必须 ✅（v2.35，除驱动冲突提示） |
| M48 | **调试期外设冻结**（IWDG/WWDG 停跑） | 断点一停就复位，被误判为"调试器不工作" | 模板 `dbgmcu_init()` + 运行配置开关（D31） | 🔴 必须 |
| M49 | **C++ 工程变体**（`.cpp`、`__libc_init_array`、`-fno-exceptions -fno-rtti`） | Qt 用户写 C++，不带开关就体积爆炸/链接失败 | 同一套 CMake，切扩展名与开关 | 🟡 建议 |
| M50 | **源码编码与路径约束**（`-finput-charset=UTF-8`、非 ASCII/超长路径在向导里拦） | 中文注释报 `converting to execution character set`；中文路径偶发失败 | 参数固定带（工具链文件早已带）+ **v2.35 向导路径检查已落**：第 1 页拦非 ASCII / 结尾空格点 / >200 字符（给建议目录），空格与 150~200 黄色提醒不拦（8 例 offscreen） | 🔴 必须 ✅ |
| M51 | **第三方头警告隔离**（`SYSTEM` include） | 第三方几百条警告淹没用户代码警告 | `target_include_directories(SYSTEM ...)`。**v2.165 已落（§6.6.24）**：Cube LL/HAL 的 `include/vendor` 进 SYSTEM 块（单/多 target 两模板 + 分区调整/存量升级往返保全 + 存量 PRIVATE-only 生成物按固定名迁移）；REG/SPL 的 pack 头落 `include/` 根维持 PRIVATE（范围如实注明） | 🟡 建议 ✅（v2.165） |
| M52 | **明确不做清单**（Option Bytes、~~bootloader/OTA~~、~~多 target~~、RTOS、多核、SVD 写回、非 ST 特调）｜**GUI 不在其列**（见 M55）。**2026-11-18 勘误**：bootloader/OTA 与多 target 已被 M68/M70 + v2.49~v2.72 实际推翻（A/B 槽、boot+app 三目标、OTA 表 v2 与 3 次失败自动回退均已落地），从"不做"清单移出；此处保留历史快照供追溯 | 边界不清会让需求无限膨胀 | §15.6 已写死；GUI 单列为 M55，排期 P6 | 🟡 建议（**部分作废，以 §6.6.17 / v2.72 为准**） |
| M53 | **部署工具**（`mcupack-setup.ps1` + `.cmd`：探测 / 安装 / 回滚 / 卸载 / **解压离线包**，含 hash 校验与备份） | 换机器靠手抄路径必然装错版本；装完不校验就会出现"半截 dll"；包不解压则工具链永远缺失 | **已落地并实测**（§15.8，含 `Extract`） | ✅ 已实现 |
| M54 | **pack 资产分类与商店索引**（20 个包的"能不能编"判定：core 头 / GCC startup / `.ld` / SVD / FLM 有无，精简版与完整版区分） | 商店里混装"只有器件描述"的精简包，用户装完编不了，会被当成插件 bug | 商店条目加"可构建性"字段（器件描述 only / 含 HAL / 含 GCC startup / 含 SPL）；解析器按字段给出"还缺什么"提示（附录 J 已有 20 个包的实测值） | 🔴 必须（P1 商店开工前） |
| M63 | **烧录选项第二期（对标 Keil Flash Download 收口，§6.6.9）** | v2.45 已落擦除/校验；纯烧录用户期望「下载后即跑」，复位类型无处选 | ① 下载后运行（`runAfterFlash` + CLI `--run` + Run 页下拉，三后端方言：J-Link `monitor reset`+数字延时、OpenOCD `monitor reset run`、pyOCD `monitor reset`+`continue`）；② 复位类型细分（`resetType`，仅 J-Link/OpenOCD 生效，pyOCD 置灰）；③ 多算法器件真机验收（双 bank，不做 UI）。**裁定不做**：RAM for Algorithm、编程算法多选——gdbserver 自管算法、无注入点 | 🟡 排期 v2.46 后、§6.8 前 |
| M64 | **Target/C/C++/Linker 配置第二期（对标 Keil 六选项卡，§6.4.3）** | Keil 用户迁移的配置口缺失：用户宏、include、警告等级、RAM 大小、CCM 落段、链接杂项 | ① `userDefines` ② `userIncludeDirs` ③ 警告等级下拉（现 `-Wall -Wextra` 写死工具链文件）④ RAM 覆写（分区页补行，默认 pack）⑤ 第二 RAM 块（`.data2/.bss2`，CCM 不放栈注释写明）⑥ `extraLinkFlags` + `.noinit` 段示例。**裁定不做**：Off-chip FSMC 外部存储 | 🟡 排期 M63 后 |
| M65 | **VTOR 写死缺陷修复（§6.4.3，正确性）** | `cm3_f1_clock.cpp:47`/`cm4_f4_clock.cpp:64` 均 `SCB->VTOR = FLASH_BASE;`——分区 APP（0x08004000）中断向量仍指 0x08000000（boot 区），真机一开中断即跑飞 | system_clock.c 改取 activeImage 基址（ld 已发 `__<NAME>_BASE` 符号，单镜像 = FLASH_BASE 不变）；host_sim 加断言（APP 基址工程 VTOR ≠ FLASH_BASE）；真机 DAP@F103ZET6 分区工程开 SysTick 中断验证 | 🔴 必须（建议 v2.46 内或紧随） |
| M66 | **外设目录家族化 / 资产源可插拔（§6.4.2 延伸，2026-11-13 定）** | v2.46-B 目录是 F1 手写数据；换家族/换厂商时，HAL/LL 文件名与 conf 宏是强规律（`stm32f{fam}_hal_{mod}.c` / `HAL_{MOD}_MODULE_ENABLED`）可参数化展开，SPL 类非规律命名（misc、rtc→pwr、中断带 misc 随行）是知识须按家族配一次；且**多数厂商 pack 不带库源**（只有 CMSIS/SVD/烧录算法），库源来自厂商 SDK——pack 是必要条件不是充分条件 | ① 目录数据按家族参数化（家族号 + Cube 仓库路径 + 模块清单自动展开 HAL/LL 路径与宏）；② SPL 类非规律映射保持手写表；③ 资产源抽象复用现有 `cubeDir` 插拔机制（pack / Cube / 厂商 SDK 目录均可喂入）；④ `missingAssets` 门槛已兜底——资产不齐拒绝生成报人话 | 🟡 待排（换家族前必做） |
| M67 | **家族资产清单与逐家族落地（§6.4.4，多核心 M0/M3/M4/M7/M23/M33 全覆盖，2026-11-13 用户定盘）** | 用户明确所有支持的核心都要纳入规划；本机 pack 有 F1/F2/F4 + 国产 8 包，Cube 拆分仓库只有 F1，F0/F3/F7/H7/L/G/U 系与 CM23/CM33 的 pack+Cube+档案全缺 | ① 下载清单文件（仓库根 `资产下载清单.md`：git clone 拆分仓库 + Keil pack 链接 + 放置路径 + 体积）；② 每家族落地 = 资产 → CoreProfile → 家族分支 → 真编译门组合；③ 优先级 F4 全模板 > F2 reg > CM0+ > F7/H7 > CM23/CM33；验收 = 真编译过 + 真机断点 main | 🔴 配合 M66 逐家族推进 |
| M55 | **GUI（LVGL）与中间件（后期）**：middleware 类型 pack、叠加式组件、显示/触摸适配层、LVGL 8.x 与 9.x 接口差异 | "后期肯定有 GUI"，若现在把 GUI 写成"不做"，后期要重动生成器、商店分类与模板注册表 | **接口先留、工程后做**：① 商店 `kind` 字段；② 组件按"叠加层"注册（不进四套模板本体）；③ 排期 P6，首版不生成 LVGL 工程 | 🟢 后期（P6） |
| M56 | **时钟起振/切换失败的死等**（`system_clock.c` 里 `while ((RCC->CR & RCC_CR_PLLRDY) == 0)`、`while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)` 两处**无超时**） | 板子焊接/晶振不良时 PLL 永不起振 → 固件静默死循环，表现为“不亮、串口无输出”，是最难归因的一类 | 两处各限 131072 次循环（@ HSI 8 MHz 实测 **100~160 ms**）→ 超时置 `g_mcupack_clock_failed` 并回退 HSI 8 MHz；**第二处（SW 已写成 PLL）超时必须把 `RCC_CFGR.SW` 写回 HSI 并等 `SWS=HSI`**，否则硬件稍后真正锁定时实际跑 72 MHz 而软件按 8 MHz 算，波特率/延时全差 9 倍；`tests/host_sim/run-sim.ps1 -Clock` 新增两条失败分支的桩（PLL 不锁 / SWS 切不过），把旧实现回滚进桩立即判红 | ✅ 已实现（2026-11-09；SWS 回写补丁 + 桩回归） |
| M57 | **SimulatorProfile（模拟器档案）**：机型名、内存覆盖参数、命令行模板、串口接法；QEMU / Renode / xPack 只是它背后的一个 exe | 仿真能省下“没板子时的回归”，但会诱发“自己造 F103 机型”的无底洞（§6.12.7~6.12.8 已实测：F103ZE 跑 `stm32vldiscovery` 直接 Lockup、`netduinoplus2` 静默） | **只做数据 + scripts，不进插件包**；首个 profile 固定 `stm32vldiscovery`（F100RB 128K/8K，实测可跑）；排期 P4 末，验收 = 模板拼出的命令能起服并连 GDB；**不承诺 F103 真机等价** | 🟡 建议（实验，P4 末） |
| M58 | **ICoreProfile 抽取**（把时钟树、GPIO 初始化、printf 串口方案从生成器搬进内核/系列档案） | 原状：生成器 **100% F1 专用**（`kUartPlans` 只列 USART1/2/3、`RCC->APB2ENR` 位名、`GPIOA->CRL/CRH`、`stm32f10x.h`、`__ROM_SIZE`），不抽加 F4 就是重写生成器 | **v2.37 已落**：`domain/core_profile`（`ICoreProfile` + `CoreProfileCatalog::forDevice()` 唯一选档案入口）+ `CM3F1Profile`（`cm3_f1_clock/uart/pins`，M56 限时回退与问题 7 的 PPRE1 分频原样保留），渲染器/preset 改收档案、编排不再认识 F1 寄存器；`test_core_profile` 喂假 F4 档案（`FakeF4Profile`）证明产出随档案变、F1 的 `RCC->APB2ENR`/`CRL`/72 MHz 一个不剩（9 slot/11 例）。验收「加 F4 只加档案、生成器不改」成立。**未做**：真 `CM4F4` 档案（需 F4 pack 资产，留 M4） | 🔴 必须 ✅（v2.37） |
| M59 | **模块归位**（`PackLocator` / `PackArchive` 归 `infra/pack`；`PdscReader` 纯化并留在 domain） | §5.4 说归 infra、§6.13.5 说归 app（同一份文档两处打架）；改造前 `pdsc_reader` 在 `domain/` 且直接 `QFile` 读 pdsc、`pack_locator` 在 `app/` | 已落地：`pack_archive` / `pack_locator` 移入 `src/infra/pack/`，命名空间 `McuPack::App → McuPack::Infra`；`PdscReader::readFile()` 删除，只剩 `parse(bytes)`（读文件由调用方/PackArchive 负责）。**裁定**：`PdscReader` 是纯解析器，留 `domain/device`，§5.4 表已同步。验收 = `grep QFile\|QDir src/domain/*.cpp` 为空（已实测） | ✅ 已完成 |
| M62 | **Run 配置能否挂上 CMake 工程**（M25 的冒烟，P0-3 第一片） | 挂不上则整条 P0-3 断掉；IDE 不发布 ProjectExplorer 源码，`canHandle` 过滤语义只能从头文件与 dll 字符串推断 | 已取保守写法：显式 `addSupportedProjectType("CMakeProjectManager.CMakeProject")`（该 id 在 `CMakeProjectManager.dll` ASCII 出现 6 次、紧邻 `CMakeBuildConfiguration` id）+ `availableCreators` 按 `mcupack/mcu_project.json` 过滤。**实机验证待做**：新建一个 MCU 工程 → 看 Run 列表是否出现「MCU Pack 调试」→ 再看 `disabledReason` 是否只在未构建时出现 | 🔴 必须（代码就位，实机未验） |
| M61 | **诊断与 pack 扫描不得占用 UI 线程**（改造前：`mcupackplugin.cpp:102` 同步跑 `EnvironmentCheck::run` 再 `box.exec()`；`ToolchainProbe` 内部 `waitForStarted/waitForFinished`；`PackLocator` 同步递归扫描+解析；全仓库 `QThread/QtConcurrent/QFuture/QRunnable` 命中 **0**） | 工具缺失、网络盘、杀毒拦截时一次诊断就卡数秒；向导第 3 步一接 `PackLocator` 就是"点开就卡"，M4「不阻塞 UI」当场失效 | 已落地（2026-11-09）：新增 `EnvironmentCheckTask` / `PackScanTask` / `PackParseTask` 三个 `QThread`；`EnvironmentCheck` 拆 `EnvironmentRequest` 纯数据快照（QSettings 只在主线程读，线程内只碰文件系统与 QProcess）；菜单三个动作全部改为"启动任务 → `QThread::finished` 回主线程 → 弹窗"，诊断进行中重复点击直接拦下。单测：快照与直调结论逐字一致 + 任务能跑完并发出 `finished`。**退出路径（v2.21 补）**：`app/thread_stop` 统一 `requestInterruption + wait(20 s) + terminate(2 s)` 兜底，`McuPackPlugin::aboutToShutdown()` 与析构都先停线程；`m_diagTask`/`m_parseTask` 改 `QPointer`，解析补防重入。**已实现**（v2.128 起内部可取消已闭环——thread_stop 的 R-P2 契约：QProcess 阻塞等待全部 200ms 分片轮询 + `isInterruptionRequested`；仅「10 万器件首扫实机计时」无该量级夹具维持留项） | ✅ 已实现（实机计时留项；v2.165 勘察订正，§6.6.24） |
| M60 | **诊断与生成共用工具链探测**（`EnvironmentCheck` 复用 `ToolchainProbe`；`ToolchainProfile` 打通到生成链路） | 改造前：`EnvironmentCheck` 自己跑一遍 `--version` 取首行；生成器只 copy 静态 `cmake/arm-none-eabi.cmake`，`ToolchainProfile` 在 app 层零使用 | 已落地：诊断的 gcc 版本/程序完整性/newlib 能力三项全部来自 `ToolchainProbe::probe()`；生成器按探测结果把 `MCU_CPU/MCU_FPU/MCU_FLOAT_ABI/MCU_THUMB/MCU_USE_NANO/MCU_USE_NOSYS` 写进两套 preset，并写进 `mcu_project.json` 的 `toolchain` 段（含 profile/version/capabilities）。**验收已跑**：同一模板只把 `--gcc` 换成 `tools/sdk/gcc-15.2` → configure+build rc=0（FLASH 5564 B / RAM 436 B，text 5543） | ✅ 已完成 |




### 15.2 待你拍板的决策

| # | 决策 | 选项 | 建议 | 影响面 |
|---|---|---|---|---|
| D1 | **模板形态** | ✅ **已定（四套并存）**：寄存器 / SPL / LL / HAL，向导内切换 | 按 §6.4.1 实施；P0 先做 REG | 生成器复杂度、P1 工期 |
| D2 | **工具链是否随插件分发** | ✅ **已定：不捆绑** | 只检测 + 官方链接 + 手动指定（§6.8.4） | 安装体积、离线体验 |
| D3 | **首批器件清单** | ✅ **已定（M3 先行）**：STM32F103ZET6（LQFP144/512K）、STM32F103VCT6（LQFP100/256K）；F4 暂不做 | 可直接开工；F4 后续补 | P0 验收对象 |
| D4 | **产品命名与入口位置** | `McuPack` / `MCU Pack Wizard` / 中文名；菜单放“项目→裸机”还是新分类 | **`McuPack`（id）+“MCU Pack”显示名**，归“项目”下 | 插件 id 一旦发布难改（兼容版本靠它） |
| D5 | **目标受众与发布方式** | 自用 / 开源发布 / 商用 | 先自用跑通，再开源 | 文档投入、支持成本、协议 |
| D6 | **仓库托管** | GitHub / Gitee / 私有 | **✅ 已定：Gitee** —— `https://gitee.com/smalleryuan/mcu-pack.git`（2026-11-09 首次推送成功，分支 `master`） | CI 选择、分发 |
| D7 | **IDE 版本策略** | ① 只跟 20.0.2 ② 同时适配 20.x 两个小版本 ③ 等 LTS | **①**（每次升级做一次回归） | 维护成本 vs 用户覆盖 |
| D8 | **验收口径** | 新用户样本 3~5 人；计时 = 从“点新建”到“断点停住”；成功率 >90%、总耗时 <10 分钟 | 按此写进验收记录表 | P3 是否算完成 |
| D9 | **许可证组合** | 插件 GPLv3（链接 IDE）+ pyOCD Apache-2.0（可分发）+ OpenOCD GPL-2.0（随包分发需附许可与源码获取方式）+ pugixml MIT | **GPLv3 + 附第三方声明页**，除非你有 Qt 商业许可 | 开源可行性、分发合规 |
| D10 | **Pack 数据来源** | ✅ **已定：商店在线下载 + 本地导入 + 手动链接** | 见 §6.8，P1 就做，不等 P4 | P1 范围 |
| D11 | **`mcupack/` 与 pack/工具链是否入版本库** | 入（团队一致） / 忽略（每人本地生成） | **✅ 已定：仓库只存源码/脚本/规划**；`build/`、`tools/`（3.3 GB SDK + 747 MB pack）全部 `.gitignore`，仅 `tools/setup/` 例外；`mcupack/`（工程元数据）仍入库，可用 `自检` 重生成 | 团队协作、复现 |
| D12 | **默认后端最终锁定** | ✅ **已定（2026-11-09）：pyOCD 为默认；J-Link 走自家 GDB Server；OpenOCD 兜底** | 三后端并存、默认 pyOCD；P3 的 A/B 只做回归与排序，不再选型 | 用户首体验、报障类型 |
| D13 | **商店索引源优先级** | ① 只信 Keil `index.pidx` ② pidx 为主 + 厂商官网/GitHub 补充 ③ 全手动 | **②**：pidx 为主，缺包/旧版本时补官方发布页 | 覆盖率、维护成本 |
| D14 | **加速与代理策略** | 默认关闭镜像 / 内置预设镜像 / 完全自填 | **内置 1~2 个可一键开启的加速前缀 + 支持系统代理 + 允许自填**；默认关闭，透明显示最终 URL | 国内可用性、合规观感 |
| D15 | **SPL / LL / HAL 资产来源** | STM32CubeF1/F4（GitHub）+ SPL（ST 官网/本地） | **Cube 包下载一次供 LL+HAL 共用；SPL 按经典系列单独取**；都做“按需裁剪”，不整包进工程 | 下载体积、许可、生成器逻辑 |
| D16 | **下载引擎策略** | ① 只用 Qt 原生 ② Qt 原生为默认 + aria2 可选（按包大小自动建议） ③ 一律 aria2 | **②**：默认 Qt，>50 MB 或弱网提示“切换 aria2”；aria2 不捆绑、用户自备或一键取 | 下载成功率、许可、实现量 |
| D18 | **Kit / 编译器接入方式** | ① 引导式半自动（P0） ② 自实现 ArmGccToolchain 自动注册（P3） ③ 只用 CLI 构建 | **① 现在做，② 留 P3 评估，③ 只作兜底**；三者都必须保证工程自带 toolchain 文件可独立构建 | 用户首次可用性、P0 工期 |
| D19 | **是否自定义 ProjectType** | 做 / 不做 | **不做**（§6.10）：纯 CMake 工程 + IDE 自带支持；P0 冒烟验证 Run 配置可挂 | 代码量、升级风险 |
| D17 | **模块装载形态** | ① 单插件 dll + 内部静态库 ② 基础模块拆独立 dll ③ 拆成两个 Qt Creator 插件 | **①**（§5.5）：部署简单、无跨 dll ABI 风险；静态库仍能给增量编译与边界收益 | 打包、升级、联调成本 |
| D20 | **调试接入路径**（BareMetal 零导出后必须重定） | ✅ **已定（2026-11-09）：① 自研 RunConfiguration + `Debugger::debuggerRecipe()`** | 不碰任何未导出符号；server 进程由插件 `DebugServerSupervisor` 管；验收 = F5 后断点停住 | P3 工期、调试体验 |
| D21 | **单元测试框架** | ✅ **已定（2026-11-09）：Qt Test + ctest**（`Qt6Test.lib` 已在本机） | 每个模块一个 `tst_*.cpp`；`build.ps1 -Test` 跑 ctest；CI 以此判红绿 | CI 能否自动判红绿 |
| D22 | **存储方案**（器件索引/设置/工程态用 SQLite 还是文件） | ✅ **已定（2026-11-09）：不用 SQLite，三层文件**（设置走 `ICore::settings()`、缓存走 `userResourcePath` 下 JSON、工程态走 `mcupack/mcu_project.json`） | 理由与格式见 §6.11；IDE 内无 `sqldrivers/qsqlite.dll`，硬上会运行期静默失败 | 依赖、打包、可 diff 性 |
| D23 | **基础运行资产怎么拿**（M36） | ① 随插件预置一份 CMSIS + 启动模板 ② 首次生成时从 Cube 下载并缓存 ③ 只用 pack：core 头可行（CMSIS 包）、F1 的 GCC startup 不可行（已被 ARM 模板替代） | **①+②**：预置一份最小集（core_cm3.h + gcc startup + system）保证离线可用；缺失的系列首次联网从 Cube 补并缓存；**2026-11-09 实测修订**：CMSIS Core 头可由 `ARM.CMSIS.5.9.0.pack` 直接提供（不必从 Cube 下载），F1 的 GCC startup 与 `.ld` 用 ARM 官方模板改写（已实测可链接），只剩 `system_stm32f10x.c` 需从 Cube 取| 离线可用性、安装体积 |
| D24 | **板级默认假设** | HSE=8 MHz / 12 MHz / 让用户首启必选 | **默认 8 MHz + 向导"板级参数"页可改**（12 MHz 只改一个数字，system/PLL 自动重算） | "一键"在非 8 MHz 板上能否成立 |
| D25 ✅ | **libc 方案**（2026-11-09 定） | newlib-nano + `nosys` + 自写 `syscalls.c` / semihosting / 不上 nano | **newlib-nano + nosys**（体积优先）；`_write` 走串口，semihosting 仅作可选开关 | 镜像体积、printf 是否可用 |
| D26 ✅ | **编译器版本与语言标准**（2026-11-09 定） | 10.3 / **12.3.1** / 15.2；`-std=gnu11` 或 gnu17 | **12.3.1 + `-std=gnu11`**：15.2 默认 C23 会改 `bool`/`inline` 语义，首版不碰 | 编译期兼容性 |
| D27 ✅ | **工具链版本扩展策略**（2026-11-09 定） | 12.3 写死 / 能力位驱动 | **能力位驱动**：`ToolchainProfile` + `ProcessorProfile` 纯 JSON，代码零版本分支；15.2 及以后 = 加一份 JSON + 跑一次探测，不改代码（§6.12） | 换编译器时要不要动框架 |
| D28 | **烧录归属**（谁把镜像写进 flash） | ①插件先调 CLI 烧录再 attach ②交给 gdb `load` | **建议①**：三后端行为统一、失败信息可控、与"仅烧录"按钮复用同一段代码；②在 pyOCD 下依赖 vFlash 实现，跨后端不一致 | "能烧不能调"、失败定位 |
| D29 | **产物与 presets 的路径策略** | ①绝对路径 ②相对路径 + `MCU_GCC_DIR` 变量 ③完全由 IDE Kit 注入 | **②**：工程可入库、可换机、不依赖 Kit 是否配好 | 工程可移植性 |
| D30 | **多探针选择策略** | ①总弹窗 ②优先级 + 记住上次序列号（可手改） | **②**：默认零点击，异常时手选 | 一键体验 |
| D31 | **调试期看门狗冻结** | ①默认冻结 ②默认不冻结 ③每工程开关（默认冻结） | **③**：默认冻结、可关 | "断点停不住"故障率 |
| D32 | **部署工具形态** | ① PowerShell 脚本 + `.cmd` ② 打包成 MSI/EXE ③ 随 IDE 安装包分发 | **①** 现在就用（零依赖、可 diff、可远程跑）；②在需要给非开发同事时再做，且必须带签名（M34） | 分发成本、可信度 |


### 15.3 建议的补齐顺序（开工前必须先落的 8 项）

1. ✅ ~~D1 模板形态 / D3 首批器件~~ —— **已定（四套并存；验证仅 F103ZET6 + F103VCT6）**
2. 写 **M1 模板规范（四套）**：每套的文件清单 + 裁剪规则 + 1 个样例工程
3. 出 **M3 + M16 线框**：向导 5 页（含模板选择页）+ 商店页（含下载/校验/失败态）
4. 定 **M4 非功能指标**（含“商店列表首屏 ≤3s”“下载校验失败率 0”）
5. 落 **M5 + M17 安全与校验**（zip-slip、参数数组调用、包校验链）与 **M12 样本清单**
6. 确认 **D13/D14/D15/D16**（索引源、加速策略、Cube/SPL 资产来源、下载引擎）—— 决定 P1 的下载器与裁剪器怎么写
7. **先落 M44 再走通 M23 + M24**（工具链抽象 + Kit 引导 + `arm-none-eabi.cmake` + presets，命令行可构建；顺序不能反，否则 `arm-none-eabi.cmake` 会把 12.3 写死）—— 这是 P0 真正的前置，比模板还早；顺带做 M25 那条冒烟
8. ✅ ~~定 D20~~ —— **已定（2026-11-09）路线①：自研 RunConfiguration + `Debugger::debuggerRecipe`**；M29 待实现（P3）

> 这 8 项不定，P0/P3 的代码结构会返工；其余（M7~M15）可以边做边补。
> **已完成，无需再排**：D1/D3（模板与首批器件）、P-1 骨架、P0-1 解析层（附录 G）。

---

### 15.4 复审结论（2026-11-09）：**不完善**，3 处硬事实修正 + 7 项新缺口

判断标准仍是一条：**晚定就会返工**。本次是拿"实装文件的真实导出表"去反证正文假设，不是读一遍觉得齐了。

#### A. 三处硬事实（已用工具实测，不是推测）

| # | 实测 | 影响 |
|---|---|---|
| 1 | `BareMetal.dll` 导出符号总数 **2**（`qt_plugin_instance` / `qt_plugin_query_metadata_v2`）；36 个头文件导出宏 **0** | 推翻 §3.4 / §6.6：设备、Provider、注册表、BareMetalRunConfiguration **全部不可链接** → 一键调试必须自研 RunConfiguration（D20） |
| 2 | `Debugger.dll` 导出 `Debugger::DebuggerRunParameters`、`DEBUGGER_EXPORT QtTaskTree::Group debuggerRecipe(RunControl*, const DebuggerRunParameters&, modifier)`、`SimpleDebugRunnerFactory`；`debuggerrunparameters.h` 不单独发（定义在 `debuggerengine.h` L77） | D20 路线① **可行**，且有公开入口，不用碰内部符号 |
| 3 | `ProjectExplorer.dll` 导出 `RunConfiguration` / `RunConfigurationFactory` / `RunWorkerFactory`(`setSupportedRunConfigs`) / `RunControl`；`Qt6Test.lib` 在本机 | 运行配置与单测都不需要额外依赖；M30 可直接开工 |

#### B. 新增缺口（已并入 §15.1；M29/M30 的决策已定，待实现）

| # | 缺口 | 优先级 |
|---|---|---|
| M29 | 调试运行配置自研（D20 的落地物） | 🔴 必须 |
| M30 | 单元测试框架与 ctest 接入（Qt Test 已在位） | 🔴 必须 |
| M31 | 器件索引与缓存（10 万器件的结构、失效、线程） | 🟡 建议 |
| M32 | 设置与状态持久化（QSettings 与 `mcupack/` 的职责边界） | 🟡 建议 |
| M33 | 生成失败回滚与并发（临时目录 + 原子重命名） | 🟡 建议 |
| M34 | 分发与签名（zip + 许可声明 + 未签名提示） | 🟡 建议 |
| M35 | 探针驱动检测（驱动缺失 / 设备被占用 / 端口冲突） | 🔴 必须 |

#### C. 已确认没有遗漏的部分（可以直接开工的）

- **架构**：§5.1 五层单向依赖、§5.2 模块清单、§5.4 八条防上帝类规则、§5.5 单 dll + 三静态库 —— 已与实装代码一致（`domain` / `infra` / `ui` / `app` / `ide` 目录规划不变）。
- **解析**：§6.1 + G.6 —— 两个真实 pack（95 / 149 器件）实测通过，含族继承、容量取 `IROM1`、variant 反查、zip 按需读。
- **构建**：§3.1 + G.2/G.3 —— `PLUGIN_DEPENDS QtCreator::Core`、AUTOMOC、产物落 `lib/qtcreator/plugins` 三条硬约定已固化成 `build.ps1`。
- **首批范围**：F103ZET6 + F103VCT6，F4 不验证但解析层已通用（接口不写死）。
- **商店**：§6.8 数据源/降级链/校验/aria2 回退 + F.2/F.5 字段级定义齐全。

#### D. 仍需你拍板的老项（不影响现在写代码，但影响 P1/P2）

D4 产品命名、D5 受众与发布、D6 仓库托管、D7 IDE 版本策略、D8 验收人选、D11 `mcupack/` 是否入库、D12 默认后端锁定、D13~D16、D18、D19。
其中 **D12（pyOCD vs OpenOCD 默认后端）** 建议现在就定 pyOCD：理由见 §6.6.7 —— 免 cfg、直接吃 `.pack`、三探针统一。
**D20 / D21 是本次新增，必须在 P3 前定，否则等于白写调试层。**

#### E. 正文过期项（已在本轮修正）

| 位置 | 原状态 | 修正 |
|---|---|---|
| §9 P-1 | "当前阻塞点" | ✅ 已完成（附录 G 全流程） |
| tests | 缺夹具、7 处 QSKIP、无 `-Test` | v2.16：`tests/data/` 落地（mini pack + core_cm3.h），QSKIP 清零，`build.ps1 -Test` |
| §9 P0 | 未标进度、验收混着调试 | v2.15 正式拆 P0-1~P0-4，验收分开；调试验收移 P0-3 且只要求 ZET6 上板 |
| §3.4 / §6.6 | "复用 BareMetal" | v2.15 全文改写：§3.4 换“不可复用”证据表，§1.3/§4/§5.4/§5.6.2/§6.5/§6.6/§9/§10/§15.1 共 48 处旧口径清除，统一改指 D20 |
| §2.2 / §2.3 | 写 VS 2022 未装、Qt 6.11.x 缺失 | 已改写：VS 2026 18.12 + MSVC 14.44、Qt **6.11.3**；G1/G2 标 ✅ 已解决 |

### 15.5 第二轮方向审计（2026-11-09）：6 个方向、证据在手

前两轮补的是"项"（缺口/决策），这轮改按**方向**扫，问的是"这件事有没有人负责、有没有落点"。

| 方向 | 结论 | 证据 / 落点 |
|---|---|---|
| **基础运行资产** | ❌ 原来缺，现已补（M36 / D23）。**补充（2026-11-09）**：CMSIS 包补上了 core 头（30 个），F4 pack 自带 23 个 GCC startup；仅 F1 缺 GCC startup 与 `.ld`，已用 ARMCM3 官方模板验证可产出地址正确的 F103ZE 固件| 实测 F1 pack：`core_cm3.h` 0 个、`gcc` 条目 0 个、startup 42 个全是 ARM 语法 → "只吃 pack"生成不出 GCC 工程 |
| **板级参数** | ❌ 原来缺（M37 / D24） | 规划只写了"器件最大时钟 72 MHz"，没写"板子晶振多少"。8 MHz 假设错一个数字，串口全错、现象像"芯片坏了" |
| **订购型号别名** | ❌ 原来缺（M38） | F103 在 pdsc 里没有 `<variant>`，`ZET6→ZE` 只能靠规则；P0-2 向导第一屏就要用 |
| **多来源冲突** | △ 只覆盖了 pack 级（6.8.3），没覆盖器件级（M39） | 两个 pack 都含 `STM32F103ZE` 时静默取后者，内存映射可能悄悄变 |
| **健壮性/隔离** | △ M5 只管 zip-slip（M40） | 畸形 pdsc 在主线程解析崩溃 = 整个 IDE 崩；zip bomb 没有总量上限 |
| **UI 与 IDE 一致性** | △ 完全没提（M41） | 暗色主题/高 DPI/空状态/首次引导，缺一个就显得"不是 IDE 的一部分" |

已确认**不需要新增方向**的（看过，够用）：构建接入（§6.9 + M23/M24）、商店下载链（§6.8 + F.2/F.5）、工具链兼容（§7）、架构分层（§5）、许可（D9）、日志与诊断包（M8）、i18n（M9）、安装升级（M10）。

### 15.6 第三轮审计：真机上会咬人的 7 个点 + 明确不做清单

前两轮扫的是"要做什么、从哪来"，这一轮只问一句话：**这套东西拿到一块真板子上，哪里会立刻坏？** 结论是下面 7 条，全部是"编译能过、逻辑没错、但用户第一次用时就会卡住"的类型。

| # | 缺口 | 为什么现在不补就会出事 | 处置 | 级别 |
|---|---|---|---|---|
| **M46** | **产物定位与工程可移植性**：`CMAKE_RUNTIME_OUTPUT_DIRECTORY` 固定到 `build/<preset>/`，RunConfig 按**约定路径**取 elf（不扫目录）；`CMakePresets.json` 里**不写工具链绝对路径** | ① 扫目录找 elf，多 target 时取错文件；② presets 写死 `D:/Qt/...`，工程换台机器/换个人就配不过 | 约定 + `MCU_GCC_DIR` 由 profile 解析；presets 只引用变量 | 🔴 |
| **M47** | **探针枚举、选择与连接模式**：多探针同时插入时选谁（序列号记忆 + 优先级 J-Link > CMSIS-DAP > ST-Link）；`connect under reset` / `pre-reset` 选项；ST-Link 的 WinUSB 与 J-Link 驱动共存冲突 | 老 ST-Link 必须 under-reset 才连得上；两块板都插着时"随机连到另一块"是最难查的故障 | `ProbeDetector` 输出列表 + 记住上次序列号 + 显式连接模式；驱动冲突给可操作提示 | 🔴 |
| **M48** | **调试期外设冻结（看门狗）**：断点一停，IWDG/WWDG 继续跑 → 芯片复位，"断点停不住"被误判成调试器坏了 | 这是裸机调试最经典的假故障；用户一定会遇到 | 模板提供 `dbgmcu_init()`（`DBGMCU_CR` 的 WDG_STOP 位）+ 运行配置里"调试时冻结看门狗"默认开 | 🔴 |
| **M49** | **C++ 工程支持**：`.cpp` 源、`__libc_init_array`（静态构造）、`-fno-exceptions -fno-rtti -fno-use-cxa-atexit` | Qt 用户天然写 C++；不带这几个开关，一用 `std::` 就体积爆炸或链接失败 | 模板加一个 C++ 变体（同一套 CMake，只切扩展名与开关） | 🟡 |
| **M50** | **源码编码与路径约束**：`-finput-charset=UTF-8 -fexec-charset=UTF-8`；工程路径含中文/空格/过长时**在向导里就拦** | 中文注释不报错但会乱码或直接 `error: converting to execution character set`；中文路径下 ninja/gcc 偶发失败 | 编译参数固定带；向导对路径做 ASCII + 长度检查并给建议目录 | 🔴 轻量 |
| **M51** | **第三方头警告隔离**：用 `target_include_directories(SYSTEM ...)` 包 SPL/HAL/CMSIS 头 | 否则 `-Wall -Wextra` 一开，几百条第三方警告把用户自己代码的警告淹掉，等于没有警告 | SYSTEM include；用户代码才吃 `-Wall -Wextra` | 🟡 |
| **M52** | **明确不做清单**（写进文档与商店页脚，不再每轮被追问）｜**GUI 例外，见下方边界修订**；**2026-11-18 勘误**：OTA/多 target 两项已落地，不再属于"不做" | 边界不清，需求会无限膨胀 | 见下表 | 🟡 |

**M52 明确不做（Scope-out，首版与 P3 都不做）**：

| 不做的事 | 理由 |
|---|---|
| Option Bytes / 读保护 / 写保护编程 | pack 里确有 `STM32F10x_OPT.FLM`，但改选项字节会锁死芯片，风险远大于收益 |
| ~~Bootloader / OTA / 双区升级~~ **（已作废：v2.49/2.50/2.56/2.72 落地 M68/M70 A/B 槽 + 运行期表 + 自动回退）** | 原属应用层方案；后按用户需求实际实现，见 §6.6.17、README v2.49~v2.72 行 |
| ~~一个工程多 executable target（boot + app）~~ **（已作废：v2.58 落地 boot/app_a/app_b 三目标）** | 原首版单 target；现由生成器自动产出，见 README「boot+app 多 target 生成」行 |
| RTOS（FreeRTOS/RT-Thread）集成 | 模板只给裸机；RTOS 有自己的工程体系 |
| 多核 / 双核调试 | F1/F4 单核 |
| 通过 IDE 写外设寄存器（SVD 写回） | 只读视图（M45）；写回涉及寄存器语义校验，风险高 |
| 非 ST 厂商器件的"特调" | 接口通用即可（M38 别名、M39 冲突已定规则），不逐个适配 |
| 自定义 ProjectType | D19 已定不做 |

**边界修订（2026-11-09）：GUI（LVGL）不是"不做"，是"排期在后"**

用户明确表态"后期肯定有 GUI"，因此把 GUI 从"不做"改为"预留接口、后期交付"，避免后期回来动生成器与商店分类：

| 项 | 定论 | 说明 |
|---|---|---|
| LVGL 类中间件是否进商店 | **进** | `LVGL.lvgl` 8.4.0（LTS）/ 9.5.0 已在 `tools` 里，属 middle-ware 包（0 器件），商店按"中间件"分类 |
| 首版是否生成 LVGL 工程 | **否** | 四套模板只到"裸机 + 外设"，不生成 GUI 工程 |
| 接口要不要现在留 | **要**（成本极低） | ① 商店条目加 `kind = dfp / cmsis / middleware` 字段；② 模板注册表允许"叠加式组件"（后续 `lvgl` + 显示驱动作为可选层，不塞进四套模板本体）；③ 构建层不做 `if (version)` 判断（沿用 D27 的能力位思路） |
| 排期 | **P6**（P5 之后） | 需要显示/触摸驱动适配层与 LVGL 8/9 两代接口差异处理，属独立工作量，不混进 P1~P3 |


### 15.7 第三轮新增决策（待拍板）

| # | 决策 | 选项 | 建议 | 影响 |
|---|---|---|---|---|
| D29 | **产物与 presets 的路径策略** | ①绝对路径（简单、换机即坏）②相对路径 + `MCU_GCC_DIR` 变量 ③完全由 IDE Kit 注入 | **②**：工程可入库、可换机，不依赖 IDE 是否配好 Kit | 工程可移植性 |
| D30 | **多探针选择策略** | ①总是弹窗让用户选 ②优先级 + 记住上次序列号（可手改） | **②**：默认零点击，异常时能手选 | 一键体验 |
| D31 | **调试期看门狗冻结** | ①默认冻结 ②默认不冻结 ③做成每工程开关（默认冻结） | **③**：默认冻结、可关；在不该冻结的场合留出口 | "断点停不住"类故障率 |

### 15.8 部署工具（已落地并实测）：换机器装 / 更新 / 回滚一条命令

用户诉求：**后期把 dll 更新到其他机器上要方便，并且能顺手探一下那台机器的环境**。因此不再靠手抄路径，落一个零依赖的部署工具。

**产物（已在仓库里，非规划）**：

| 文件 | 作用 |
|---|---|
| `tools/setup/mcupack-setup.ps1` | 全部逻辑；按 **Windows PowerShell 5.1 兼容**写（其他机器不必装 pwsh 7） |
| `tools/setup/mcupack-setup.cmd` | 双击入口；自动选 `pwsh.exe`，没有就退回 `powershell.exe` |

**命令**：

```bat
mcupack-setup.cmd Check                  :: 只探测，不改任何文件
mcupack-setup.cmd Install                :: 备份旧 dll → 装 build 里的新 dll → 校验 hash
mcupack-setup.cmd Install -Dll D:\x\McuPack.dll   :: 换机器更新：直接给要装的 dll
mcupack-setup.cmd Rollback               :: 回滚到最近一次备份
mcupack-setup.cmd Uninstall [-Purge]     :: 卸载（默认留备份，改名回 .dll 即可恢复）
mcupack-setup.cmd Extract                :: 把 tools 里的离线包解压到 tools\sdk\（已就绪的跳过）
mcupack-setup.cmd Extract -Only gcc12    :: 只解压某个包；加 -Force 才重解
```

**Extract：一键解压离线包（落到 `tools\sdk\<名称>\`）**

| 压缩包 | 落位 | 就绪标志 |
|---|---|---|
| `xpack-arm-none-eabi-gcc-12.3.1-*.zip` | `sdk\gcc-12.3\` | `bin\arm-none-eabi-gcc.exe` |
| `xpack-arm-none-eabi-gcc-10.3.1-*.zip` | `sdk\gcc-10.3\` | 同上 |
| `xpack-arm-none-eabi-gcc-15.2.1-*.zip` | `sdk\gcc-15.2\` | 同上 |
| `pyocd-windows-0.46.1.zip` | `sdk\pyocd\` | `pyocd.exe` |
| `xpack-openocd-0.12.0-7*.zip` | `sdk\openocd\` | `bin\openocd.exe` |
| `aria2-1.37.0-win-64bit-build1.zip` | `sdk\aria2\` | `aria2c.exe` |
| `ninja-win.zip` | `sdk\ninja\` | `ninja.exe` |

规则与坑（都已验证）：

- **只处理工具类包**。`pyOCD-0.46.1.zip`（源码分发）、`qt-creator-opensource-src-*.zip`、`Git-*.exe`、`qtcreator_dev.7z` 明确跳过 —— 混进来会把 `sdk` 塞满源码。
- **每个包都先解到 `_tmp-<key>`，再把唯一的顶层目录改名成目标名**。原因是各压缩包的顶层目录名完全不统一（`xpack-arm-none-eabi-gcc-12.3.1-1.2/`、`xpack-openocd-0.12.0-7/`，pyOCD 干脆是 `_internal` + `pyocd.exe` 平铺），直接解会得到一堆版本号目录，后续按固定路径探测就找不到。
- **`-Only <key>`** 只处理一个（`gcc12`/`gcc10`/`gcc15`/`pyocd`/`openocd`/`aria2`/`ninja`）；已就绪自动跳过，`-Force` 才重解（重解前先删目标目录，再重新解到临时目录，避免半截状态）。
- **空间预检**：按压缩体积 3 倍估剩余空间，不够直接失败（退出码 7）。
- **路径归一**：`-ToolsRoot` 既可给仓库根（`E:\work\mcuPlugin`），也可给 `tools` 目录，脚本自己判断真正放包的层；否则在 `tools\*.zip` 上静默匹配不到（这是本轮实测撞到的真实 bug）。
- **多版本 gcc 的取值顺序**：探测时按 `gcc-12.3` → `gcc-10.3` → `gcc-15.2` 依次取第一个存在者，与 **D26** 的默认工具链一致。若只按目录名排序，`gcc-15.2` 会被选上（本轮实测撞到，已修）。
- 多版本同时解压是**刻意保留**的：M44/D27 的能力探测要能对着 10.3 / 12.3 / 15.2 三套真包跑回归，验证"零版本分支"确实成立。


**它探测什么**（`-Json` 可出机器可读结果，`-Log <文件>` 落 UTF-8 日志，便于远程机器回传）：

| 项 | 判定方式 | 失败时的话术 |
|---|---|---|
| IDE 安装目录 | 扫 `D:\Qt` / `C:\Qt` / `%ProgramFiles%\Qt` / `%LOCALAPPDATA%\Programs\Qt` 下的 `qtcreator-*`，用 `bin\qtcreator.exe` + `lib\qtcreator\plugins` 双重校验 | 未找到 → 提示用 `-IdePath` 指定，退出码 2 |
| IDE 内置 Qt | 读 `bin\Qt6Core.dll` 的产品版本，与本项目基线 `6.11` 比对 | 不符只警告；`-Strict` 才拦，退出码 3 |
| 插件目录现状 | 是否有 `McuPack.dll`、大小、时间、SHA256；目录里是否混入多个 `McuPack*.dll`（M22 的校验点） | 多份时告警，避免"装了旧版还在生效" |
| 待装 dll | 默认找 `build\lib\qtcreator\plugins\McuPack.dll`，可用 `-Dll` 覆盖 | 缺失 → 退出码 6 |
| 工具链/工具 | `arm-none-eabi-gcc` / `pyocd` / `openocd` / `JLinkGDBServerCL` / `cmake` / `ninja`，能找到就打印版本 | 缺失时点名，并列出 `tools` 里**尚未解压**的离线包 |
| 调试探针 | `Get-PnpDevice` 枚举含 J-Link / ST-Link / CMSIS-DAP / DAPLink 的在线设备 | 无设备时明确写"未检测到探针"，不报错 |

**安装的安全性**（这几条是"换机器"场景的关键）：

1. IDE 正在运行 → **默认拒绝**（退出码 4）；`-Force` 才继续（最终仍由 Windows 文件锁裁决）。
2. 覆盖前先 `McuPack.dll.bak-yyyyMMdd-HHmmss` 备份，回滚取**最新一份**。
3. 复制后**重新算 SHA256 与源比对**，不一致即退出码 5 —— 不会出现"看似装上了、其实是半截文件"。
4. 已安装版本与源 hash 相同 → 打印"已是最新"并跳过（`-Force` 才强制覆盖），避免每次 CI 都产生一堆备份。
5. 卸载默认**改名保留**（`.bak-uninstalled-*`），`-Purge` 才真删 —— 误卸载可当场救回。

**本轮实测记录（全部通过）**：

| 场景 | 结果 |
|---|---|
| `Check -IdePath D:\Qt\qtcreator-20.0.2` | 正确识别 IDE、Qt `6.11.2.0`、已装 dll 190464 B、hash 与 build 一致 → "已是最新" |
| 假 IDE 目录（TEMP 下构造）Install | 备份 → 复制 → hash 校验通过，退出码 0 |
| 同上 Rollback | 恢复为备份里的 7 字节旧文件（`content=OLD-DLL`），退出码 0 |
| 同版本再装一次 | 打印"[跳过] 已是最新"，不产生多余备份 |
| `Extract -Only ninja` | 解压到 `tools\sdk\ninja\ninja.exe`，退出码 0 |
| `Extract -Only openocd/pyocd/gcc12` | `tools\sdk\` 落地 `gcc-12.3 / pyocd / openocd / ninja`，gdb 与 `nosys.specs` 均在位 |
| 解压后重跑 `Check` | 由"还缺 3 项工具"变为 **6/6 全 OK**：gcc 12.3.1、pyOCD 0.46.1、OpenOCD 0.12.0、J-Link、CMake 3.30.5、Ninja 1.12.1 |
| 真实 IDE | **全程未被写入**（安装前 hash 与安装后一致） |

**退出码全表**：0 成功 / 2 未找到 IDE（`Extract` 不受此限）/ 3 Qt 版本不符（`-Strict`）/ 4 IDE 运行中拒绝覆盖 / 5 复制后 hash 校验失败 / 6 源 dll 缺失 / 7 空间不足。

**已知限制（写清楚，避免误用）**：

- 不支持热加载：装完必须重启 Qt Creator（IDE 没有插件热替换机制）。
- 解压只覆盖 `tools` 里的**已知工具包**（上表）。J-Link 是安装程序（`JLink_Windows_*.exe`），不由 `Extract` 处理，需手工装或解压到 `tools\JLink_Windows_V812g_x86_64\`（本机已是解压态，探测能识别）。
- 无代码签名校验：内网/自用可接受；对外分发要等 M34（分发与签名）。
- 输出用 `Write-Host`（保留颜色），**管道捕获不到**；要留证据请用 `-Log` 或 `-Json`。

**与既有模块的关系**：这就是 **M10（安装升级与 IDE 版本校验）** 的第一块实物，同时替 **M22（打包形态校验）** 做了"插件目录里是否只有一个 McuPack dll"的检查，替 **M47** 做了探针枚举的探路。

### 15.8.1 自包含分发安装器（2026-12-10，M34 落地）

**诉求**：把插件 DLL 分发到另一台电脑测试。先回答"一个 DLL 够不够"——**不够**。PE 导入表实锤 DLL 是 x64（machine=8664），依赖 21 个导入 DLL：IDE 内部 7 个（`Core`/`ProjectExplorer`/`Debugger`/`CMakeProjectManager`/`ExtensionSystem`/`QtSupport`/`Utils`，CompatVersion 20.0.0）+ Qt6 五个（`Core`/`Gui`/`Network`/`TaskTree`/`Widgets`，IDE 自带）+ **`Qt6SerialPort`（IDE 20.0.2 默认不带，必须随包补）** + MSVC 运行时。且"生成工程→编译→F5 调试"还缺三样运行时资产：`arm-none-eabi.cmake`（工具链，`GenerationDefaults::toolchainFile()` 在安装态读 `<plugins>/McuPack/cmake/`）、`ninja.exe`（`resolveNinja()` 读 `<plugins>/McuPack/bin/`，Qt/IDE 不自带）、`mcupack_debug.exe`（`McuRunConfiguration` 的 runnable，放 `<IDE>/bin/`）。旧 `McuPack-2.167.0.zip` 只有 DLL+setup 脚本+LICENSE，装完这些全缺——表面能加载，实则全断。

**落地**（复用 §15.8 的探测/备份/回滚思路，重写为自包含分发形态）：
- `tools/setup/build-dist.ps1`：从 build 产物抽 5 载荷（DLL / Qt6SerialPort.dll / mcupack_debug.exe / arm-none-eabi.cmake / ninja.exe）+ 安装器 + 文档，打 `dist/McuPack-<ver>-dist.zip`（v2.179 = 2.26MB / 10 entries），逐件 SHA256 打印 + 打包后自校验缺件即红灯。`dist/` 在 .gitignore 里（构建产物不入库）。
- `tools/setup/dist-install.ps1` + `.cmd`：双击即装，5 组件全量落位（含 IDE bin 的串口 DLL 与 debug CLI、plugins/McuPack 资源目录），每件复制前后 SHA256 校验；`-Action Check/Install/Rollback/Uninstall`、`-IdePath`、`-PayloadDir`、`-Stamp`（批次备份）、`-Force`、`-Purge`；退出码 0/2/3/4/5/6/7（7=IDE 主版本或位数不符）。UTF-8 BOM（PS 5.1 中文兼容）。注意：**PowerShell 窗口里运行必须加 `.\` 前缀**（PS 默认不从当前目录解析命令，否则 CommandNotFoundException；CMD 无此限制）。
- **GUI 安装器（v2.181）`src/tools/mcupack_setup` → 分发 zip 根 `McuPackSetup.exe`**：目标机双击即装/卸的 Qt Widgets 小工具（~470 行单文件，刻意不链 mcupack_infra/app，只依赖 Qt6::Widgets + version 库），语义与 dist-install.ps1 对齐——IDE 自动探测下拉（`qtcreator-*` 含 bin\qtcreator.exe + lib\qtcreator\plugins；版本走 GetFileVersionInfo、位数走 PE machine 字段直读）、硬门禁 20.x + x64 + Qt 6.11.x、5 组件状态表（未安装/已是最新/需更新/缺源，hash 比对）、Install/Rollback 最近批次/Uninstall（留 `.bak-uninstalled-*`）/彻底卸载（删备份 + 清 McuPack 资源目录）、`.bak-<批次>` 备份与 SHA256 前后校验。build-dist.ps1 用 windeployqt 给它配最小 Qt 运行时（Core/Gui/Widgets + platforms/qwindows.dll，PS5.1 下 stderr 警告须临时降 EAP 防误终止），分发 zip 2.26MB → 15.5MB——离线首启不依赖 IDE bin 的 PATH，双击就能跑。
- `tools/setup/README-分发安装.md`：目标机前置（Win10/11 x64 + **Qt Creator 20.0.2 x64** + Qt 6.11.x + VC++ 运行库）、本包自带/另装清单（gcc 与 DFP pack 按规定不随包分发）、安装/更新/回滚/卸载、SmartScreen 与常见失败处置。

**离线演练全通过**（隔离临时目录 + 模拟 IDE 骨架）：Check 识别 IDE 20.0.2/Qt 6.11.2 且 5 件全"未安装" → Install 5 件落位 hash 全一致 → 重装幂等跳过 → 篡改落点后 `-Force` 覆盖生成 `.bak-<stamp>` → Rollback 逐件恢复备份内容 → Uninstall 留 `.bak-uninstalled-*` → Uninstall `-Purge` 彻底删除。全量门禁零回归：ctest 27/27 + 42 组真编译 + host_sim 全场景，GATE_EXIT=0。

**2026-12-10 热修：IDE 主版本硬门禁**。目标机反馈"装完没有 MCU 选项"，复盘发现安装器里 `$ExpectedIdeMajor = '20.'` 只定义未参与校验——Qt Creator 版本不符时也会照常复制 DLL，而插件 CompatVersion 20.0.0 在非 20.x IDE 里根本不加载，表现为向导无 MCU 类别。修复：① `Find-Ide` 自动跳过不兼容 IDE；② `Check`/`Install` 强制校验 IDE 主版本 20.x **且 PE machine=0x8664（x64）**、Qt 6.11.x，任一不符即失败并给 `-IdePath`/清理指引；③ 退出码补齐 7（IDE 版本/位数不符），并让所有失败路径返回各自码而不再统一 5；④ `Rollback`/`Uninstall` 刻意不校验版本，保证能清理装错版本的残留。演练：本机 20.0.2 兼容路径 Check 退出 0；伪装成 6.x 的 x64 IDE 与 32 位 PE 均退出 7 且提示已存在 McuPack.dll；对错误 IDE 执行 `Uninstall -Purge` 仍退出 0 并删除插件。

**已知限制**：无代码签名（SmartScreen 需手动放行，自用/内网可接受，同 §15.8）；目标机 Qt Creator 版本必须匹配 20.0.2（Qt 6.11.x ABI），其它版本需重新构建插件；gcc/pack/探针驱动按 §1 清单另装；插件目录卸载后可能留空 `McuPack/` 资源目录（无害）。

## 附录 I：编译 / 链接全链路（工具、参数、产物）

> 目的：从 `.c/.s` 到 `.elf/.hex/.bin` 再到板子上，每一环用哪个 exe、带哪些参数、缺了会怎样。全部按实物核对过（xPack GCC 12.3.1 包内 41 个 exe、specs 齐全；CMake 3.30.5；Ninja 1.12.1）。

### I.1 阶段表

| # | 阶段 | 工具（包内真实文件名） | 关键参数 | 缺了会怎样 |
|---|---|---|---|---|
| 1 | 预处理 + 编译 | `arm-none-eabi-gcc.exe` | `-mcpu=cortex-m3 -mthumb -mfloat-abi=soft -std=gnu11 -Og -g3 -gdwarf-4 -ffunction-sections -fdata-sections -fno-common -Wall -Wextra` + `-I… -D…` | 无（这是主编译器） |
| 2 | 汇编（startup） | 同一个 `gcc.exe`（内部调 `as.exe`） | 与阶段 1 同一组 `-mcpu/-mthumb` | startup 的 `-mcpu` 与 C 文件不一致 → 链接报 "incompatible" |
| 3 | 归档（可选） | `arm-none-eabi-ar.exe` / `ranlib.exe` | — | 只影响"把库做成 .a"，首版可不做 |
| 4 | **链接** | `arm-none-eabi-gcc.exe`（驱动 `ld.bfd`） | `-T<mcu.ld> -Wl,-Map=<name>.map,--gc-sections,--print-memory-usage` `--specs=nano.specs --specs=nosys.specs` | 少 `nano.specs` → flash 直接多吃 20~40 KB；少 `nosys.specs` → 报 `_write/_sbrk/_close` 一堆 undefined |
| 5 | 产物转换 | `arm-none-eabi-objcopy.exe` | `-O ihex` / `-O binary` | 没有 hex/bin，产线烧录与"交付镜像"缺一半 |
| 6 | 体积核对 | `arm-none-eabi-size.exe`（或链接期 `--print-memory-usage`） | `elf` | 超 Flash 只能刷板时才发现 |
| 7 | 反汇编（可选） | `arm-none-eabi-objdump.exe` | `-d -S` | 仅排障用 |
| 8 | 烧录 | `pyocd.exe`（默认）/ `JLink.exe` / `openocd.exe` | 见 I.4 | — |
| 9 | 调试 | `arm-none-eabi-gdb.exe` + server | `target extended-remote localhost:3333` | — |

> 包内 `bin/` 同时有 `ar.exe`/`ld.exe`/`objcopy.exe` 这类**无前缀**别名，脚本里统一用**带前缀**的名字，避免和系统里别的工具撞。

### I.2 CMake 侧必须做对的四件事（错一件就配不过或链不上）

1. **`set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)`**
   CMake 首次配置会试编一个可执行文件；裸机没有 startup 和链接脚本，这一试**必然失败**，表现为 "The C compiler is not able to compile a simple test program"。这是交叉编译最经典的坑。
2. **工具链文件里用绝对路径指编译器**，不依赖 PATH：`CMAKE_C_COMPILER = <sdk>\gcc-12.3\bin\arm-none-eabi-gcc.exe`，同时给 `CMAKE_ASM_COMPILER`、`CMAKE_OBJCOPY`、`CMAKE_SIZE`、`CMAKE_EXECUTABLE_SUFFIX=.elf`、`CMAKE_SYSTEM_NAME=Generic`、`CMAKE_SYSTEM_PROCESSOR=cortex-m3`。
3. **`-T` 链接脚本用绝对路径或相对 `CMAKE_CURRENT_SOURCE_DIR`**，别写反斜杠（`\` 会把 CMake 转义吃掉，和 G.2 第 4 条是同一个坑）。
4. **`--gc-sections` 必须配 `-ffunction-sections -fdata-sections`**，只开一边等于没开。

工具链文件骨架（`cmake/arm-none-eabi.cmake`，M24 的产物）：

```cmake
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR cortex-m3)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)   # 关键
set(MCU_GCC_DIR "${CMAKE_CURRENT_LIST_DIR}/../tools/sdk/gcc-12.3/bin")
set(CMAKE_C_COMPILER   "${MCU_GCC_DIR}/arm-none-eabi-gcc.exe")
set(CMAKE_ASM_COMPILER "${MCU_GCC_DIR}/arm-none-eabi-gcc.exe")
set(CMAKE_OBJCOPY      "${MCU_GCC_DIR}/arm-none-eabi-objcopy.exe")
set(CMAKE_SIZE         "${MCU_GCC_DIR}/arm-none-eabi-size.exe")
set(CMAKE_EXECUTABLE_SUFFIX ".elf")
set(MCU_CPU_FLAGS "-mcpu=cortex-m3 -mthumb -mfloat-abi=soft")
set(CMAKE_C_FLAGS_INIT   "${MCU_CPU_FLAGS} -std=gnu11 -ffunction-sections -fdata-sections")
set(CMAKE_EXE_LINKER_FLAGS_INIT "--specs=nano.specs --specs=nosys.specs -Wl,--gc-sections")
```

### I.3 每一环"缺工具"的真实后果（这张表就是防"框架缺失"的清单）

| 如果缺 | 现象 | 我们怎么避免 |
|---|---|---|
| `nano.specs` 没带 | 编译链接都成功，**但 flash 占用翻倍**，小容量板（VC 256K）可能直接超 | 模板的链接参数固定带上，`size` 断言兜一层 |
| `nosys.specs` 没带 | 链接报 `undefined reference to _write/_sbrk/_close/_lseek/_read/_fstat/_isatty` | 模板自带 `syscalls.c`（`_write` 走串口、`_sbrk` 用 linker 的 `_end`） |
| `objcopy` 没配 | 只有 elf，没有 hex/bin | CMake 里 `CMAKE_OBJCOPY` 显式赋值 + `POST_BUILD` 生成 |
| `size` 没配 | 没人知道还剩多少 flash | `POST_BUILD` 打印 size 并做上限断言（M4 指标） |
| `gdb` 与 `gcc` 不同套装 | 断点错位、变量读不出来 | 探测时校验"同目录存在 `arm-none-eabi-gdb.exe`"（§7.1 铁律） |
| `pyocd` 缺 | 默认后端起不来 | 商店/下载中心给链接；同时 J-Link、OpenOCD 两条兜底 |
| `openocd` 的 `scripts/` 没带 | `source [find target/stm32f1x.cfg]` 找不到文件 | 只解压整个 xPack 包（含 `scripts/`），不单独拷 exe |
| 链接脚本 `.ld` 缺失 | `cannot find linker script` | 由 `LdBuilder` 生成（附录 H.2），不依赖外部文件 |
| `--print-memory-usage` 被老链接器忽略 | 无提示 | 用 `size` 兜底，不依赖单一手段 |

### I.4 烧录 / 调试三条后端的具体命令

```powershell
# pyOCD（默认）：器件参数与 Flash 算法都来自 pack
pyocd flash -t STM32F103ZE --pack <pack路径> firmware.hex
pyocd gdbserver -t STM32F103ZE --pack <pack路径> -p 3333

# J-Link（优先探针）
JLink.exe -device STM32F103ZE -if SWD -speed 4000 -CommanderScript flash.jlink
JLinkGDBServerCL.exe -device STM32F103ZE -if SWD -speed 4000 -port 3333

# OpenOCD（兜底；不吃 .FLM，走内置驱动 + flash size）
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg `
        -c "adapter speed 4000" -c "program firmware.hex verify reset exit"
```

### I.5 由此新增的缺口与决策

| # | 内容 | 级别 |
|---|---|---|
| M42 | **链接期要件**（`nano.specs`/`nosys.specs`/`syscalls.c`/`gc-sections`/`CMAKE_TRY_COMPILE_TARGET_TYPE`/`map`/`size` 断言） | 🔴 必须 |
| M43 | **后处理与产物规范**（`.elf/.hex/.bin/.map/.lst` 命名、`POST_BUILD`、体积上限断言、`CMAKE_EXECUTABLE_SUFFIX`） | 🟡 建议 |
| D25 ✅ | **libc 方案（2026-11-09 已定）**：newlib-nano + `nosys` + 自写 `syscalls.c` | **已定：newlib-nano + nosys**，`_write` 走串口，semihosting 只作开关（§6.12 / I.7） |
| D26 ✅ | **编译器版本与语言标准（2026-11-09 已定）**：12.3.1 + `-std=gnu11` | **已定**；15.2 默认 C23，靠 profile 显式给 `-std=gnu11` 抹平（§6.12） |
| D27 ✅ | **工具链版本扩展**（已定）：能力位驱动，`ToolchainProfile` 纯 JSON | 15.2 及以后 = 加 JSON + 探一次，不改代码（§6.12） |
| D28 | **烧录归属**：插件先 CLI 烧录再 attach | **建议①**（三后端统一）；②靠各后端 vFlash，跨后端不一致 |

### I.6 排障表（把"看起来像编译器坏了"的现场直接对上号）

| 报错 / 现象 | 真因 | 处置 |
|---|---|---|
| `The C compiler is not able to compile a simple test program` | 缺 `CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY` | 见 I.2 第 1 条 |
| `undefined reference to '_write' / '_sbrk' / '_close'` | 既没带 `nosys.specs`，也没自写 `syscalls.c` | 二者取一；我们走自写（I.7） |
| `conflicting types for '_write'` | newlib 4 改了签名 | 按 `__NEWLIB__` 分支（§6.12） |
| `cannot find nano.specs` / `-lc_nano` 找不到 | profile 的 `binDir` 与 lib 目录不是同一套装 | profile 必须指向同一解压根 |
| `unrecognized command-line option '-mcpu=cortex-m33'` | `ProcessorProfile` 超出该编译器支持范围 | 探测 `--target-help` 的 cpu 列表后再报错 |
| `cannot find linker script` | `.ld` 未生成或路径含反斜杠 | `LdBuilder` 生成 + 正斜杠 |
| 编过了但 flash 翻倍 | 少了 `--specs=nano.specs` | 加回；`size` 断言兜底 |
| `section .text will not fit in region FLASH` | 器件容量取错（用了 FLM 的 512K 而非 `IROM1`） | 容量以 `IROM1` 为准（G.4 已记） |

### I.7 模板自带 `syscalls.c`（D25 落地，可直接拷进模板）

```c
/* syscalls.c —— newlib-nano 的最小桩：printf 走串口，堆从 _end 起 */
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>

extern char _end;                                  /* 由 mcu.ld 提供 */
extern void board_uart_write(const char *data, unsigned len);  /* 模板 board.c 提供 */

#if defined(__NEWLIB__) && __NEWLIB__ >= 4
ssize_t _write(int fd, const void *buf, size_t len)
#else
int _write(int fd, char *buf, int len)
#endif
{
    (void)fd;
    if (buf && len) board_uart_write((const char *)buf, (unsigned)len);
    return (int)len;
}

#if defined(__NEWLIB__) && __NEWLIB__ >= 4
void *_sbrk(ptrdiff_t incr)
#else
void *_sbrk(int incr)
#endif
{
    static char *heap = &_end;
    char *prev = heap;
    char *next = heap + incr;
    if (next > (char *)0x20000000 + 0x10000) { errno = ENOMEM; return (void *)-1; }  /* 上限由 LdBuilder 按 IRAM1 填 */
    heap = next;
    return prev;
}

int   _read(int fd, char *buf, int len)          { (void)fd; (void)buf; (void)len; return 0; }
int   _close(int fd)                             { (void)fd; return -1; }
int   _fstat(int fd, struct stat *st)            { (void)fd; st->st_mode = S_IFCHR; return 0; }
int   _isatty(int fd)                            { (void)fd; return 1; }
off_t _lseek(int fd, off_t off, int whence)      { (void)fd; (void)off; (void)whence; return 0; }
int   _kill(int pid, int sig)                    { (void)pid; (void)sig; errno = EINVAL; return -1; }
int   _getpid(void)                              { return 1; }
void  _exit(int code)                            { (void)code; for (;;) { } }
```

> 注意：`_sbrk` 里的 `0x20000000 + 0x10000` 是 F103ZE 的示例上限，实际由 `LdBuilder` 从 `IRAM1` 生成常量，**不要留成硬编码**。

## 附录 J：`tools` 下 20 个 pack 实测盘点（2026-11-09）

盘点方式：Python `zipfile` 直接读包，统计 pdsc 器件数、`core_cm*.h`、`/gcc/startup_*.S`、`.ld`、`.svd`、`.flm`、SPL/HAL/LL、CMSIS-Driver 头、例程目录。原始结果见 `_pack_survey.txt` / `_pack_detail.txt`。

| 包 | 器件 | core 头 | GCC startup | .ld | 关键资产 | 结论 |
|---|---|---|---|---|---|---|
| `ARM.CMSIS.5.9.0` | 35（通用 ARMCM*） | **11** | **14** | **21** | CMSIS-Driver 头 15、例程 725 | **必用**：core 头唯一来源；ARMCM3/4 的 startup+ld 可作模板（已实测出 F103ZE 固件） |
| `Geehy.APM32F1xx_DFP.1.2.0` | 32 | 10 | **11** | **11** | SPL、SVD 9、FLM 6 | **参考价值最高**：F103 同族、自带 GCC startup 与 `.ld`，可照结构改写 |
| `Geehy.APM32E1xx_DFP.1.0.4` | 8 | 1 | 0 | 0 | SPL、SVD 1、FLM 1 | 商店候选（暂不验证） |
| `GigaDevice.GD32F1x0_DFP.3.7.0` | 25 | 0 | 0 | 0 | SVD 1、FLM 3 | 商店候选；无 GCC 支持，需自产 startup |
| `GigaDevice.GD32F4xx_DFP.3.3.1` | 78 | 0 | 0 | 0 | SVD 2、FLM 5 | 同上（器件覆盖比 3.5.0 多） |
| `GigaDevice.GD32F4xx_DFP.3.5.0` | 60 | 0 | 0 | 0 | SVD 1、FLM 4 | 版本更新但器件更少 → **不能"版本号大就用新的"** |
| `HDSC.HC32F460.1.0.7` | 9 | 0 | 0 | 0 | SVD 10、FLM 3 | 商店候选 |
| `Keil.AIR001_DFP.1.1.0` | 1 | 0 | 1 | 0 | SPL、SVD 3、FLM 5 | 商店候选 |
| `Keil.AIR32F103_DFP.1.1.4` | 4 | 0 | 0 | 0 | SPL、FLM 5 | 商店用 1.1.6（多 `AIR32F103CG`） |
| `Keil.AIR32F103_DFP.1.1.6` | 5 | 0 | 0 | 0 | SPL、SVD 1、FLM 6 | 商店候选 |
| `Keil.STM32F1xx_DFP.2.3.0` | 95 | 0 | 0 | 0 | SPL 完整、SVD 6、FLM 6 | 现基线 |
| `Keil.STM32F1xx_DFP.2.4.0` | 95 | 0 | 0 | 0 | 同上 + **`Device/StdPeriph_Driver/LICENSE.txt`** | **应换 2.4.0**：仅多许可证文件，分发合规必须 |
| `Keil.STM32F2xx_DFP.2.9.0` | 38 | **8** | **4** | 0 | HAL、例程 762 | 证明"ST DFP 不带 core 头"只对 F1/F4 成立 |
| `Keil.STM32F4xx_DFP.2.13.0` | 149 | 0 | **23** | 0 | HAL、SVD 14、FLM 20、例程 1165 | F4 GCC startup 现成（纠正旧结论） |
| `Keil.STM32F4xx_DFP.2.17.1` | 149 | 0 | 23 | 0 | HAL、SVD 17、FLM 20、例程 1254 | 275 MB；F4 用新版本选它 |
| `Keil.STM32F4xx_DFP.3.1.0` | 149 | 0 | **0** | 0 | SVD 17、FLM 20，**仅 1.99 MB** | **精简包**：无 `Device/Include`、无 startup、无 `system_*.c` → 只能提供器件描述，单独装编不了 |
| `LVGL.lvgl.8.3.11` / `8.4.0` | 0 | 0 | 0 | 0 | lvgl 源码 | **中间件**：后期 GUI 要用，先按 `middleware` 分类登记；**8.4.0 为 LTS 首选**，8.3.11 只作对照 |
| `LVGL.lvgl.9.5.0` | 0 | 0 | 0 | 0 | lvgl 源码（8 MB） | 最新版；与 8.x 接口差异大（`lv_display_t`），排期 P6 时用适配层隔离 |
| `Synwit.SWM32_DFP.2.0.0` | 11（6 族） | **50** | 8 | 0 | SPL、SVD 7、FLM 7 | 商店候选；国产里 GCC 支持较好 |

**五条可拍板的结论**

1. **`ARM.CMSIS.5.9.0` 必须用**，但只取 `CMSIS/Core/Include` + ARMCM3/4 参考 + LICENSE（已落盘，见 §6.12.4）。
2. **F1 的 GCC 启动文件仍得自产**，但现在有两条现成范本可改：ARM 官方 `startup_ARMCM3.S`（Apache-2.0，已验证可链接）与 Geehy `startup_apm32f103x8.S`（F103 同族）。
3. **F4 的 DFP 自带 23 个 GCC startup** —— 之前"F1/F4 都只有 ARM 语法 startup"的结论对 F4 是错的，F4 侧不需要自产。
4. **版本选择按"资产齐全"而非"版本最新"**：F1 用 2.4.0（多 SPL LICENSE）；F4 商店默认 2.17.1，若只做器件浏览可给 3.1.0（2 MB vs 276 MB）。
5. **国产 pack 统一进商店候选，但 GCC 支持参差**：Geehy APM32F1xx、Synwit、AIR001 自带 GCC startup；GD32、HC32、AIR32F103 没有 → 后者要么自产 startup，要么标"暂不支持一键构建"。

**多出来的两个坑（已写进 §6.12.4）**：`core_cm3.h` 不能单独 include；`--defsym` 覆盖不了 `.ld` 里的常量。

## 附录 A：工具落位清单（`tools\` → `tools\sdk\`）

```powershell
$sdk = 'E:\work\mcuPlugin\tools\sdk'
New-Item -ItemType Directory -Force -Path $sdk | Out-Null

# GCC 三套（解压后顶层目录名以 xpack-... 开头，可只保留其下 bin/）
Expand-Archive -LiteralPath 'E:\work\mcuPlugin\tools\xpack-arm-none-eabi-gcc-10.3.1-2.3-win32-x64.zip' -DestinationPath "$sdk\gcc-10.3"
Expand-Archive -LiteralPath 'E:\work\mcuPlugin\tools\xpack-arm-none-eabi-gcc-12.3.1-1.2-win32-x64.zip' -DestinationPath "$sdk\gcc-12.3"
Expand-Archive -LiteralPath 'E:\work\mcuPlugin\tools\xpack-arm-none-eabi-gcc-15.2.1-1.1-win32-x64.zip' -DestinationPath "$sdk\gcc-15.2"

# OpenOCD（注意用带 xpack- 前缀、带 win32-x64 后缀的这份，别用 openocd-xpack-0.12.0-7.zip）
Expand-Archive -LiteralPath 'E:\work\mcuPlugin\tools\xpack-openocd-0.12.0-7-win32-x64.zip' -DestinationPath "$sdk\openocd"

# Ninja / CMake
Expand-Archive -LiteralPath 'E:\work\mcuPlugin\tools\ninja-win.zip' -DestinationPath "$sdk\ninja"
Expand-Archive -LiteralPath 'E:\work\mcuPlugin\tools\cmake-4.4.5-windows-x86_64.zip' -DestinationPath "$sdk\cmake"

# pyOCD（Windows 独立包）
Expand-Archive -LiteralPath 'E:\work\mcuPlugin\tools\pyocd-windows-0.46.1.zip' -DestinationPath "$sdk\pyocd"

# aria2（可选下载引擎，不捆绑；用户自备时也放这里）
# 下载中心取官方 release 的 aria2-*-win-64bit.zip → 解压后 aria2c.exe 放到 $sdk\aria2\
# Expand-Archive -LiteralPath '<aria2 zip>' -DestinationPath "$sdk\aria2"
```

> CMake 那一份（4.4.5）只作备用，**主构建器用 Qt 自带的 `D:\Qt\Tools\CMake_64\bin\cmake.exe`（3.30.5）**。

```powershell
# CMSIS 核心头：从 pack 里抽，不是解压整包（只取 30 个头 + ARMCM3/4 参考 + LICENSE，共 2.76 MB）
# 已落盘：tools\sdk\cmsis\{Include, Reference\ARMCM3, Reference\ARMCM4, LICENSE-ARM-CMSIS.txt, README.txt}
# 重新生成：读 ARM.CMSIS.5.9.0.pack，抽 CMSIS/Core/Include 与 Device/ARM/ARMCM{3,4}/Source/GCC/
```

| 附加校验点 | 要求 |
|---|---|
| `tools\sdk\cmsis\Include\core_cm3.h` | 必须存在（F1 模板依赖） |
| `tools\sdk\cmsis\Include\core_cm4.h` | 必须存在（F4 模板依赖） |
| `tools\sdk\cmsis\LICENSE-ARM-CMSIS.txt` | 必须存在（随包分发合规） |

| 工具 | 校验点（必须存在才判定完整） |
|---|---|
| GCC | `bin\arm-none-eabi-gcc.exe` **且** `bin\arm-none-eabi-gdb.exe` **且** `bin\arm-none-eabi-objcopy.exe` |
| OpenOCD | `bin\openocd.exe` **且** `scripts\target\` 非空 |
| Ninja | `ninja.exe` |
| CMake | `bin\cmake.exe` |
| pyOCD | `pyocd.exe` 或 `pyocd-gdbserver.exe` |
| J-Link | `JLink.exe` / `JLinkGDBServerCL.exe`（V8.12g x86_64 优先） |

---

## 附录 B：关键代码契约（20.0.2 实测对齐）

```cpp
// 铁律 1：gdb 必须与 gcc 同套装，不回退 PATH
QString ToolchainProbe::gdbForGcc(const Utils::FilePath &gccPath) {
    const QString bin = QFileInfo(gccPath.toFileInfo()).absolutePath();
    const QString name = QFileInfo(gccPath.toFileInfo()).fileName().replace("gcc", "gdb");
    const Utils::FilePath candidate = Utils::FilePath::fromString(bin + QLatin1Char('/') + name);
    return candidate.exists() ? candidate.toFSPathString() : QString();
}

// 铁律 2：DWARF4 兜底 —— 真正落在 cmake/arm-none-eabi.cmake，不是 domain 层
// 版本分支（`if (gccMajor >= 11)`）已于 D27 作废：Debug 是 -O0，本来就不省 frame
// pointer，不需要该开关；Release 若要完整 bt，由模板显式加，代码不做版本判断。
set(CMAKE_C_FLAGS_INIT
    "${_mcu_arch} -std=${MCU_C_STD} ${MCU_OPT_LEVEL} -gdwarf-4 "
    "-ffunction-sections -fdata-sections -fno-common -Wall -Wextra")

// 铁律 3：cfg 由器件推导，不让用户选 board
QString OpenOcdCfgGen::generate(const McuDevice &dev, DebugProbe probe);
```

---

## 附录 C：环境自检脚本（P-1 结束跑一遍）

```powershell
# 1) MSVC
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" `
  -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
  -property installationVersion
"MSVC: $(if($vs){$vs}else{'缺失'})"

# 2) 插件构建用 Qt（必须 6.11.x，自动找 6.11.2 / 6.11.3）
$qtDir = Get-ChildItem -LiteralPath 'D:\Qt' -Directory -Force | Where-Object { $_.Name -like '6.11.*' } | Select-Object -First 1
if ($qtDir -and (Test-Path -LiteralPath "$($qtDir.FullName)\msvc2022_64\bin\Qt6Core.dll")) {
  "插件 Qt: " + (Get-Item -LiteralPath "$($qtDir.FullName)\msvc2022_64\bin\Qt6Core.dll").VersionInfo.FileVersion + "  ($($qtDir.Name))"
} else {
  '插件 Qt: 缺失（请用 MaintenanceTool 装 6.11.x msvc2022_64，不能只装 qtbase）'
}

# 3) IDE 与内置 Qt（应一致为 6.11.2）
"IDE: " + (Get-Item -LiteralPath 'D:\Qt\qtcreator-20.0.2\bin\qtcreator.exe').VersionInfo.ProductVersion
"内置 Qt: " + (Get-Item -LiteralPath 'D:\Qt\qtcreator-20.0.2\bin\Qt6Core.dll').VersionInfo.ProductVersion

# 4) 开发文件（存在即可外部建插件）
@('D:\Qt\qtcreator-20.0.2\lib\cmake\QtCreator\QtCreatorConfig.cmake',
  'D:\Qt\qtcreator-20.0.2\include\qtcreator\src\plugins\projectexplorer\toolchain.h',
  'D:\Qt\qtcreator-20.0.2\lib\qtcreator\plugins\BareMetal.lib') |
  ForEach-Object { "$(if(Test-Path -LiteralPath $_){'OK '}else{'MISS '})$_" }

# 5) 交叉工具链（解压后）
& 'E:\work\mcuPlugin\tools\sdk\gcc-12.3\bin\arm-none-eabi-gcc.exe' --version | Select-Object -First 1
& 'E:\work\mcuPlugin\tools\sdk\openocd\bin\openocd.exe' --version
```

---

## 附录 D：首日冒烟（先证明“能编”，再谈功能）

1. 复制 `D:\Qt\qtcreator-20.0.2\include\qtcreator\src\plugins\helloworld\` 里的 `CMakeLists.txt`、`HelloWorld.json.in`、`helloworldplugin.cpp` 思路（源码 zip 里还有 `src/plugins/helloworld` 完整版）。
2. 改名 `Mcupack*`，删掉自带 Mode / 按钮逻辑，只留 `initialize()` 空实现。
3. 编译 → 拷 dll + json → 启动。
4. 看到插件即通过 P-1；看不到就读 `%APPDATA%\QtProject\qtcreator\qtcreator.log` 的 “cannot load plugin” 原因（常见：Qt DLL 版本不符、缺依赖插件、json 损坏）。

---

## 附录 E：一键调试默认参数样例（实现时可直接照抄结构）

### E.1 工程元数据 `mcupack/mcu_project.json`

```json
{
  "schema": "mcupack/1",
  "generatedBy": "McuPack 0.1.0",
  "device": {
    "vendor": "STMicroelectronics",
    "family": "STM32F1 Series",
    "name": "STM32F103ZETx",
    "core": "Cortex-M3",
    "pack": "Keil.STM32F1xx_DFP@2.4.x"
  },
  "toolchain": {
    "kind": "gcc",
    "gcc": "E:/work/mcuPlugin/tools/sdk/gcc-12.3/xpack-arm-none-eabi-gcc-12.3.1-1.2/bin/arm-none-eabi-gcc.exe",
    "gdb": "E:/work/mcuPlugin/tools/sdk/gcc-12.3/xpack-arm-none-eabi-gcc-12.3.1-1.2/bin/arm-none-eabi-gdb.exe",
    "version": "12.3.1"
  },
  "debugPreset": {
    "backend": "openocd",
    "probe": "stlink",
    "serverExe": "E:/work/mcuPlugin/tools/sdk/openocd/xpack-openocd-0.12.0-7/bin/openocd.exe",
    "scriptsDir": "E:/work/mcuPlugin/tools/sdk/openocd/xpack-openocd-0.12.0-7/scripts",
    "interfaceCfg": "interface/stlink.cfg",
    "targetCfg": "target/stm32f1x.cfg",
    "transport": "dapdirect_swd",
    "gdbHost": "localhost",
    "gdbPort": 3333,
    "telnetPort": 4444,
    "tclPort": 6666,
    "extraConfigFile": "debug/mcu_openocd.cfg",
    "gdbInitCommands": [
      "set mem inaccessible-by-default off",
      "monitor reset halt"
    ]
  },
  "contentHash": "<生成时写；用于检测手工修改>"
}
```

### E.2 生成的 `debug/mcu_openocd.cfg`

```tcl
# ============================================================
# 由 McuPack 依据 STM32F103ZETx @ Keil.STM32F1xx_DFP@2.4.x 生成
# 下载器: ST-Link / 端口: 3333-4444-6666
# 可手工修改；插件检测到修改后不会自动覆盖
# ============================================================
source [find interface/stlink.cfg]
transport select dapdirect_swd
source [find target/stm32f1x.cfg]

# F1 系列 target cfg 自带 flash 算法，无需覆盖
# （GD32F303 等无 cfg 的芯片才需要在这里 flash bank 覆盖）

gdb_port 3333
telnet_port 4444
tcl_port 6666
```

### E.3 `DebugPreset` 结构草案

```cpp
struct DebugPreset {
    enum Backend { OpenOcd, JLinkGdb, PyOcd, Uvsc };
    Backend backend = OpenOcd;
    QString probe;          // stlink / jlink / cmsis-dap / unknown
    Utils::FilePath serverExe, scriptsDir;
    QString interfaceCfg, targetCfg, transport;
    quint16 gdbPort = 3333, telnetPort = 4444, tclPort = 6666;
    QStringList extraArgs;  // -c "gdb_port ..." 之类
    QStringList gdbInitCommands;
    QString flashBankOverride;
    QString svdPath;

    static DebugPreset derive(const McuDevice &dev, const ToolchainProbeResult &tc,
                              const UserOverrides &ov);   // §6.6.1 推导入口
    bool validate(QString *reason) const;                 // 缺二进制的提前拦截
};
```

### E.4 兜底行为（必须写进实现，避免“点了没反应”）

| 情况 | 行为 |
|---|---|
| 未探测到 openocd.exe | 向导第 3 步标红，禁用“一键调试”，给下载/解压指引 |
| 未探测到任何探针 | 预填 ST-Link 默认值并标黄，允许“先建工程、插上探针再调” |
| 端口 3333 被占用 | 自动顺延并在 cfg 与元数据里写明实际端口 |
| cfg 指向的 target 文件不存在 | 退回 `target/cortex_m.cfg`（通用）并标黄提示“未匹配到专用 target” |
| gcc 与 gdb 不同套装 | 直接拦截，不生成调试配置 |
| 用户改了 cfg | 保留用户版本，只在状态栏提示“配置与器件不一致” |

---

## 附录 F：四套模板与 Pack 商店速查

### F.1 四套模板的文件清单（生成器按此拷贝）

| 模板 | 必拷文件 | 可选（按外设勾选） | 配置入口 |
|---|---|---|---|
| REG | `startup_<dev>.s`、`system_<dev>.c`、`core_cm<x>.h`、`<dev>.h`、`main.c`、`mcu_config.cmake`、`<dev>_flash.ld` | 无（全部直接操作寄存器） | `main.c` 内 `RCC/GPIO` 初始化 |
| SPL | 上述 + `stm32f1xx_stdperiph_driver/src/*.c` + `inc/*.h` + `stm32f10x_conf.h` | `misc.c`、`adc.c`、`usart.c`、`spi.c`… | `stm32f10x_conf.h` 注释开关 |
| LL | 上述 + `stm32f1xx_ll_<periph>.c/.h`（来自 CubeF1 包） | `ll_adc/ll_usart/ll_spi/ll_tim…` | `main.c` + `ll_*` API |
| HAL | 上述 + `stm32f1xx_hal.c` + `hal_<periph>.c/.h` + `stm32f1xx_hal_conf.h` + `stm32f1xx_hal_msp.c` | `hal_uart/hal_spi/hal_tim/hal_adc…` | `hal_conf.h` 宏开关 + `msp.c` |

### F.2 商店下载与校验（字段级）

| 环节 | 输入 | 判定 |
|---|---|---|
| 索引 | `index.pidx` XML | 解析出 `vendor/pack/version/url/size/date` |
| 选择 | 用户选定版本 | 记录目标路径 `packs/<vendor>/<pack>/<version>` |
| 下载 | 官方 URL → 加速前缀 → 代理 → 手动 | 引擎可切（Qt 原生 / aria2）；Range 续传；并发 ≤2；重试 3 次 |
| 校验 | 文件大小 == 索引大小 | 不一致即失败 |
| 校验 | zip 可打开 | 失败即删临时文件 |
| 校验 | 含 `*.pdsc` 且可解析 | 解析失败 → 拒绝入库并提示原因 |
| 落库 | 计算 sha256 | 写入本地清单 `packs/store/installed.json` |

### F.3 `mcupack/mcu_project.json` 新增字段

```json
{
  "schema": "mcupack/1",
  "device": "STM32F103ZET6",
  "template": "reg",              // reg | spl | ll | hal
  "pack": { "vendor": "Keil", "name": "STM32F1xx_DFP", "version": "2.4.x", "sha256": "…" },
  "toolchain": { "gcc": "12.3.1-1.2", "backend": "pyocd" },
  "debug": { "probe": "stlink", "transport": "swd", "port": 3333 }
}
```

> `template` 字段决定二次打开时用哪套规则重建/补齐文件；改模板视为“重新生成”，需用户确认。

### F.4 首批器件

| 型号 | 内核 | Flash | SRAM | 封装 | Pack（以商店实际版本为准） |
|---|---|---|---|---|---|
| STM32F103ZET6 | Cortex-M3 | 512 KB | 64 KB | LQFP144 | `Keil.STM32F1xx_DFP` |
| STM32F103VCT6 | Cortex-M3 | 256 KB | 48 KB | LQFP100 | `Keil.STM32F1xx_DFP` |

> F4 系列（F407 等）**本期不做**：器件表、资产、回归用例均不含。接口已预留，后续补 `STM32CubeF4` + `CM4` profile 即可接入（§5.6.2）。

### F.5 aria2 调用模板（可直接抄）

**RPC 起服**

```powershell
aria2c --enable-rpc --rpc-listen-all=false --rpc-listen-port=6800 --rpc-secret=mcupack `
       --dir="E:\work\mcuPlugin\packs\cache" --file-allocation=none --continue=true
```

**提交下载（多源同文件：一个 URI 数组即多源）**

```json
{"jsonrpc":"2.0","id":"1","method":"aria2.addUri",
 "params":["token:mcupack",
           ["https://www.keil.com/pack/STM32F1xx_DFP.pack","https://mirror.example/STM32F1xx_DFP.pack"],
           {"dir":"E:\\work\\mcuPlugin\\packs\\cache","out":"STM32F1xx_DFP.pack"}]}
```

**进度与收尾**：`aria2.tellStatus` 取 `completedLength / totalLength / downloadSpeed` → 完成后 `aria2.shutdown`（或直接结束进程）→ 释放端口 → 进校验链。

**CLI 兜底**

```
aria2c -x8 -s8 -c --dir=<dir> -o <name> --summary-interval=1 --file-allocation=none <url>
```

**已知坑**

- Windows 上务必 `--file-allocation=none`，否则大包预分配会看起来“卡住”。
- 路径含空格/中文：一律走参数数组，别手拼命令行。
- 杀软/端口占用可能拦 RPC → 降 CLI → 再降 Qt 原生（三级回退）。
- aria2 处理不了需要过许可页/JS 跳转的下载（如 SEGGER 官网）→ 这类只给链接。

---

## 附录 G：P-1 实测记录（2026-11-09，插件骨架已编译并安装）

> 这一节只写“实际跑出来的事”，与前面推演不同，可直接作为排障手册。

### G.1 本机真实环境（与 §2 的差异已标出）

| 项 | 实测值 | 备注 |
|---|---|---|
| VS | **Visual Studio Professional 2026（18.12.0-insiders）**，装在 `C:\Program Files\Microsoft Visual Studio\18\Insiders` | ⚠️ vswhere **识别不到**（它只看 `2022\17.x`）；旧的 `2022\18` 目录是空壳 |
| MSVC | 三套并存：14.29(19.29) / **14.44(19.44)** / 14.52(19.52) | ⚠️ vcvars 默认会选 **14.29 → 低于 IDE 要求的 19.30**；必须 `-vcvars_ver=14.44` |
| Windows SDK | Windows 11 SDK **10.0.26100**，实际在 `C:\Program Files (x86)\Windows Kits\10` | 组件 `Microsoft.VisualStudio.Component.Windows11SDK.26100` 已装 |
| Qt | `D:\Qt\6.11.3\msvc2022_64`（Qt6Core.dll = 6.11.3.0） | 与 IDE 内置 6.11.2 同 minor，二进制兼容 |
| IDE | `D:\Qt\qtcreator-20.0.2`（IDE 20.0.2 / COMPAT 20.0.0 / 内置 Qt 6.11.2） | 插件装到 `lib\qtcreator\plugins` |
| CMake / Ninja | 3.30.5 / 1.12.1 | 用 Qt 自带，不用 tools 里的 4.4.5 |

### G.2 四个真实卡点（都会“看起来像编译器坏了”）

1. **注册表 `KitsRoot10` 指向空目录**
   `HKLM\SOFTWARE\Microsoft\Windows Kits\Installed Roots\KitsRoot10` = `C:\Program Files\Windows Kits\10`，而该路径下**连 `bin` 都没有**；真正的 SDK 在 `(x86)` 下。
   → vcvars 找不到 SDK，`WindowsSdkDir` 为空，`rc.exe`/`mt.exe` 不进 PATH、`INCLUDE`/`LIB` 缺 SDK 部分，表现是：
   - CMake 报 `CMAKE_MT-NOTFOUND`、`RC Pass 1: ... no such file or directory`（编译器自检失败）
   - 补了 rc 之后又报 `LNK1104: 无法打开文件 kernel32.lib`（`LIB` 缺 `um\x64`）
   **结论：不需要在 VS 里重装/新增 SDK（它已经装了），脚本里显式补齐即可**（见 G.3 第 2 条）。

2. **vcvars 默认选到 14.29**，低于 `IDE_MSVC_VERSION_MIN 19.30`，必须 `-vcvars_ver=14.44`（与 Qt 6.11.3 的构建工具集一致）。

3. **外部构建必须自己开 AUTOMOC**。IDE 源码树是在顶层全局打开的；外部工程不开会编译通过但链接报
   `LNK2001: 无法解析 metaObject / qt_metacast / qt_metacall`。

4. **`PLUGIN_DEPENDS` 必须写全名 `QtCreator::Core`**。`QtCreatorAPI.cmake` 是**先** `get_property(TARGET "<名字>")` **再**剥 `QtCreator::` 前缀，所以外部构建写裸 `Core` 会报
   `get_property could not find TARGET Core`（IDE 内部构建才用裸名）。

5. **插件 JSON 的必填字段与写法**（实测：缺一个就整插件拒载，弹“以下插件有错误，无法被载入：MCU Pack”）。
   按 `pluginspec.cpp` 的读取顺序核对，**只有三项是硬性必填**：
   - `Id`（**必须全小写**，否则报 `Plugin id "..." must be lowercase`）
   - `Version`（须是合法版本号，如 `20.0.2`）
   - `VendorId`

   本次实际踩到两次错误：
   - 漏 `VendorId` → `"VendorId" is missing`
   - 依赖项写成 `{ "Name": "Core" }` → `Dependency: "Id" is missing`（20.x 依赖键名是 **`Id`**，不是 `Name`）

   推荐的完整写法（已落盘 `src\McuPack.json`）：
   ```json
   {
     "Id": "mcupack", "Name": "McuPack", "DisplayName": "MCU Pack",
     "Version": "20.0.2", "CompatVersion": "20.0.0",
     "VendorId": "mcuplugin", "Vendor": "mcuPlugin",
     "Copyright": "...", "Description": "...", "Url": "...", "Category": "Project",
     "DisabledByDefault": false,
     "Dependencies": [ { "Id": "Core", "Version": "20.0.0", "Type": "required" } ]
   }
   ```
   依赖的 `Version` 虽是可选项，但空串要过 `isValidVersion` 校验，**写上更稳**；`Type` 取 `required` / `optional` / `test`。

   ⚠️ 该 JSON 由 moc 嵌进 dll（`Q_PLUGIN_METADATA ... FILE`），**改完 JSON 必须重新编译**，只替换 dll 之外的 json 文件无效。

6. **菜单项必须是全局 context，否则永久变灰**。`ActionBuilder` 若 `setContext(Core::Context("McuPack.MainView"))` 绑到一个从不 `activate()` 的自定义 context，动作永远 disabled，父菜单在 `工具` 里显示为灰色不可点（本次实测现象）。
   正确写法：`selfCheck.setContext(Core::Context(Core::Constants::C_GLOBAL));`
   以后要按“只在新建工程向导页可用”做上下文控制时，必须在对应 widget 上真正 `ICore::addContextObject()` 激活 context，不能只声明不激活。

### G.3 可直接复用的构建脚本（已落盘 `E:\work\mcuPlugin\build.ps1`）

关键做法三条：

1. **不通过 cmd 串命令**，而是把 vcvars 的环境**导入 PowerShell 会话**再直连 cmake：
   ```powershell
   $envLines = & 'C:\Windows\System32\cmd.exe' /c "`"$VcVars`" -vcvars_ver=14.44 >nul && set"
   foreach ($line in $envLines) { ... Set-Item -Path "Env:$name" -Value $value ... }
   ```
   （本机 PATH 不含 System32，`where` 之类都用不了，串命令很容易踩空。）
2. **显式补齐 SDK 三件套**（不改注册表，零副作用）：
   ```powershell
   $env:Path    = "$SdkBin;C:\Windows\System32;" + $env:Path
   $env:INCLUDE = "$SdkRoot\Include\$SdkVer\ucrt;$SdkRoot\Include\$SdkVer\um;$SdkRoot\Include\$SdkVer\shared;$SdkRoot\Include\$SdkVer\winrt;" + $env:INCLUDE
   $env:LIB     = "$SdkRoot\Lib\$SdkVer\um\x64;$SdkRoot\Lib\$SdkVer\ucrt\x64;" + $env:LIB
   ```
   并在 CMake 参数里给**正斜杠**路径（反斜杠会写坏 `CMakeRCCompiler.cmake`，报 `Invalid character escape '\P'`）：
   ```
   -DCMAKE_RC_COMPILER=C:/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x64/rc.exe
   -DCMAKE_MT=...
   ```
3. **产物路径不是 build 根目录**：`add_qtc_plugin` 按 IDE 约定输出到
   `build\lib\qtcreator\plugins\McuPack.dll`（不是 `build\McuPack.dll`）。

### G.4 已跑通的命令与产物

```powershell
E:\work\mcuPlugin\build.ps1 -Clean -Install
# [1/3] configure  → Configuring done (5.5s)
# [2/3] build      → [4/4] Linking CXX shared library lib\qtcreator\plugins\McuPack.dll
# [3/3] OK         → McuPack.dll 66 KB
# 已安装到 D:\Qt\qtcreator-20.0.2\lib\qtcreator\plugins\McuPack.dll
```

产物与源码现状：

| 项 | 值 |
|---|---|
| 源码 | `src\CMakeLists.txt`、`McuPack.json`、`mcupackplugin.{h,cpp}`、`mcupacktr.h` |
| 产物 | `build\lib\qtcreator\plugins\McuPack.dll`（P-1 骨架 66 KB；接入解析层后 186 KB，RelWithDebInfo，带 pdb） |
| 安装位置 | `D:\Qt\qtcreator-20.0.2\lib\qtcreator\plugins\McuPack.dll` |
| 插件元数据 | `Id=mcupack`、`Version=20.0.2`、`CompatVersion=20.0.0`、`DisabledByDefault=false`、依赖 `Core` |
| 已实现行为 | `工具 → MCU Pack → 环境自检（P-1 骨架）` 弹窗；`工具 → MCU Pack → 解析 Pack（P0-1 实测）` 选 `.pack` 后解析并弹摘要；启动 `qDebug` 日志 |

### G.6 P0-1 实测：解压能力与 pdsc 解析（2026-11-09）

#### 解压工具的集成方式（结论：不用外部解压，改为“按需读包”）

| 方案 | 结论 |
|---|---|
| 外部 `unzip` / 7z / PowerShell `Expand-Archive` | ✗ 依赖用户机器，离线/内网不可控（M19），且要拼命令行 |
| `Utils::Unarchiver`（IDE 自带，libarchive） | △ 能解 zip，但只能**整包解压落盘**，且未设 `ARCHIVE_EXTRACT_SECURE_NODOTDOT`，zip-slip 需自己兜 |
| **`QZipReader`（Qt6Core 私有 API，`Q_CORE_EXPORT`）** | ✅ 采用：不解压、按需 `fileData(entry)` 取单文件，随机访问 |

理由：47MB 的 F1 pack 全解压约 200MB 磁盘 + 数秒等待，而首屏只需要 1 个 pdsc（209KB）；F4 pack 234MB 更不划算。

落地位置与约束：

- `src/infra/pack_archive.{h,cpp}`：`findPdsc()` / `read(entry)` / `filePaths()` / `extractEntry(entry, destDir)`。
- `extractEntry` 自己做 zip-slip 校验：拒绝 `..`、绝对路径、反斜杠、盘符，并把结果路径与目标目录做前缀比对（M5）。
- 私有头获取路径：当前 Qt 安装**没有导出 `Qt6::CorePrivate` 目标**，CMake 里从 `Qt6::Core` 的 include 目录推算
  `<Qt>/include/QtCore/<Qt6_VERSION>/`，`#include <QtCore/private/qzipreader_p.h>` 即可，链接仍是普通 `Qt6::Core`。

#### 解析层落地

- `src/domain/devicedescriptor.h`：`DeviceDescriptor` / `MemoryRegion` / `FlashAlgorithm` / `DeviceIndex`（§5.6.1）。
- `src/domain/pdsc_reader.{h,cpp}`：`QXmlStreamReader` → `DeviceIndex`，纯函数、无 IDE 依赖。
- `src/tools/pdsc_probe/main.cpp`：命令行自检，直接跑 `.pack` 并断言 §6.1.1 的实测值。

#### 实测结果（两个真实 pack 全部通过）

| pack | 文件条目 | pdsc 大小 | 器件数 | 关键校验 |
|---|---|---|---|---|
| `Keil.STM32F1xx_DFP.2.3.0` | 662 | 209,583 | **95** | ZE：IROM1 `0x08000000/0x80000`、IRAM1 `0x20000000/0x10000`、无 variant、svd `SVD/STM32F103xx.svd`、define `STM32F10X_HD`；VC：IROM1 `0x40000`、IRAM1 `0xC000` |
| `Keil.STM32F4xx_DFP.2.13.0` | 1765 | 412,278 | **149** | F407ZG：IROM1 `0x100000`、IRAM1 `0x20000`、IRAM2 `0x10000000/0x10000`、variant `STM32F407ZGTx`、svd `CMSIS/SVD/STM32F40x.svd`、clock 168MHz |

#### 解析层踩到的四个坑（已修，代码里注释标明）

1. **Qt6 没有 `QStringRef`**：`QXmlStreamAttributes::value()` 返回 `QStringView`，辅助函数必须按 `QStringView` 写。
2. **`startup` / `default` 省略不能当 true**：否则 IRAM1 会被误标成 startup 区，`codeMemory()` 判定跟着错。
3. **族/子族会继承参数**：F4 的 `Dclock` 与 `<debug svd>` 写在 `<subFamily>`，器件块里根本没有；不做继承就会得到 clock=0、svd 为空。
4. **pack 标识要拼**：pdsc 里 `<vendor>Keil</vendor>` 与 `<name>STM32F1xx_DFP</name>` 是分开的元素，标准标识是 `Keil.STM32F1xx_DFP`，需按 `vendor.name` 拼回。

#### 插件侧验证入口（IDE 内）

`工具 → MCU Pack → 解析 Pack（P0-1 实测）`：选一个 `.pack` 直接弹摘要（pack 名/版本、文件条目数、器件数、两颗 F103 的 `summary()`）。
这条路径与自检工具共用同一套 `PackArchive` + `PdscReader`，所以只要命令行自检通过，插件内行为等价。

### G.5 加载验证（人工一步）

Qt Creator 是 GUI 子系统程序，**`-version` 也不打印到控制台，没有 `-list-plugins`**，因此“是否真的加载”只能在界面里看一眼：

1. 打开 `D:\Qt\qtcreator-20.0.2\bin\qtcreator.exe`
2. 菜单 `工具(Tools) → MCU Pack → 环境自检（P-1 骨架）` 存在并能弹窗 → **加载成功**
3. 若无该菜单：`帮助 → 关于插件` 里查 `mcupack` 是否被禁用；再确认 `lib\qtcreator\plugins\McuPack.dll` 在位

> 结论：P-1 的“能编译”已由构建产物证明；“能加载”需上述一步人工确认（GUI 无法在命令行断言）。


**Qt Creator 21 支持分析（2026-12-17，源码级核对，方案待实施）**

- 资料获取：清华镜像 `mirrors.tuna.tsinghua.edu.cn/qt/official_releases/qtcreator/21.0/21.0.0/qt-creator-opensource-src-21.0.0.tar.gz`（54,160,920B，SHA256 eab75f2914b72fa92ecb0a818bd0613cb9fb3881ab651a84657268d1547cc8e0），解压于 `.workbuddy/qtcreator21/qt-creator-opensource-src-21.0.0/`。v21.0.0 发布于 2026-11-23（tag `v21.0.0` / commit 9450ce7）。
- **核心结论：插件 C++ API 对 v21 基本零破坏，唯一阻塞点是插件清单的版本依赖声明。**
- API 核对：插件引用的 56 个 Qt Creator 头文件在 v21 源码中**全部存在（缺失 0）**；归一化行尾后逐个 diff 关键头——`iplugin.h`/`pluginmanager.h`/`ioptionspage.h`/`basefilewizard.h`/`kit.h`/`runcontrol.h` **零差异**；有差异的头均为增量扩展（`icore.h` 的 `OpenFilesFlags`→`OpenFilesFlag`+Q_DECLARE_FLAGS、`qtcprocess.h` 枚举去掉 QProcess:: 限定、`debuggerengine.h` 新增 DAP 头与默认参数、`filepath.h`/`aspects.h` 换内部 include）——插件不引用任何被删符号（QProcess 用法是 Qt 原生枚举非 Utils::QtcProcess；OpenFilesFlags/setBreakOnMainNextTime/Utils::Store 均未使用）。
- 构建系统核对：v21 `add_qtc_plugin` 参数**向后兼容**现有 SKIP_TRANSLATION/PLUGIN_DEPENDS/SOURCES 用法（新增 LICENSE_MD/LONG_DESCRIPTION_MD 等可选参数）；插件依赖的 `QtCreator::*` 外部 target 导出机制不变。v21 最低 Qt 6.8.3，当前构建用 6.11.3 满足。
- **阻塞点（必须改）**：v20/v21 加载器规则相同（`PluginSpec::provides()`）：`spec.version() >= 依赖版本` 且 `spec.compatVersion() <= 依赖版本`。当前 `McuPack.json` 声明 Dependencies Core/ProjectExplorer `20.0.0`；v21 的 Core 是 version=21.0.0/compat=21.0.0 → 第二条件 `21.0.0 <= 20.0.0` 不成立 → **插件在 v21 会被判依赖不满足而拒绝加载**。自身 `CompatVersion: 20.0.0` 同理需评估（那是别人依赖本插件时的下界）。
- 官方语义再确认（读 v20.0.2/v21.0.0 两版 pluginspec.cpp 及其文档注释）：依赖解析要求 `spec.compatVersion <= dependency.version <= spec.version`；20.0.0 依赖遇 21.0.0/compat 21.0.0 的 Core → 不满足（已由 Qt 官方源码 + 文档双重确认）。另有开发中逃生开关 `QTC_IGNORE_PLUGIN_VERSION_CHECK`（仅 ID 匹配即加载，官方定位为 out-of-tree 开发绕行，非发布方案）。
- 支持方案（待用户确认后实施，非本次交付）：① 清单双版本——按目标 IDE 提供两份 McuPack.json（v20 依赖 20.0.0、v21 依赖 21.0.0），**单一 dep 值无交集**（v20 Core compat=20.0.0、v21 Core compat=21.0.0，规则 compat<=dep<=version），故必须按 IDE 版本出包/出清单；② 构建脚本加 `-QtcRoot` 参数切换 20/21，dist 包按 IDE 版本分卷；③ 用 v21 的 QtCreatorConfig.cmake 真编译一次验证（API 零破坏预期一次通过）；④ 真机加载验证（GUI 人工确认）。
- 本次仅完成源码获取 + 静态分析，未改动插件代码/清单（v20 交付链不动）。

**v21 支持实施调查（2026-12-17，实施前置，仍未改插件代码）**

- v21 运行时安装成功：`qt-creator-opensource-windows-x86_64-21.0.0.exe`（清华镜像 411,511,360B，SHA256 09ea67e66ce8fc6cf1c9600699ae61624ab66d7cf26c9ed0a534846bcc6cb8c8）为 Qt IFW 安装包，NSIS `/S` 无效；正确 headless 命令 `install --root <dir> --confirm-command --accept-licenses --default-answer --auto-answer telemetry-question=No`（首次 `/S` 残留的 GUI 进程会占 IFW 锁，需先结束）。已装 `D:\Qt\qtcreator-21.0.0`，`qtcreator.exe` FileVersion=21.0.0，与 20.0.2 并存不冲突。
- **关键阻碍：v21 官方独立安装包不含开发 SDK**——对比 v20 同款安装包：v20 有 `include/qtcreator`（3580 文件/22MB）、`bin/*.lib`（41 个导入库）、`lib/cmake/QtCreator`（SDK cmake 配置）；v21 三者全缺（v21 安装日志无 `qtcreator_dev.7z` 组件，v20 有）。故 v21 安装器只能跑插件、不能编译插件。
- 在线安装器补 dev 组件的多条路径均失败：官方源 HTTP/2 协议错；清华镜像仓库 `tools_qtcreator` 只有 Qt Creator 9 时代的旧 dev 包（9.0.0-0-202211220359），无 v21；包 ID `qt.tools.qtcreatordev` 在 v21 渠道返回 "No components available"。Qt IFW headless 要点：`--accept-messages` 与 `--default-answer` 互斥；GPL 义务页标识非 `LicenseQuestion`（其按钮值应为 Yes/Accept 之一，试错未过）。
- **静态证据进一步加强（替代真编译的硬核对）**：① 插件 include 的 56 个头按完整相对路径在 v21 源码中全部存在；② 这 56 个头做行尾符+空白规范化后 v20→v21 **零删除行**（纯增量扩展，无任何符号/签名被移除或改写）；③ 插件引用的 58 个 Qt Creator 命名空间符号在 v21 头中全部命中（缺失 0）。三者叠加，C++ 源码级兼容得到最强静态证明；唯一的真机/ABI 验证仍受限于 v21 SDK 未获取。
- 构建侧已具备隔离条件：`build.ps1` 支持 `MCUPACK_QTC_ROOT`（默认 20.0.2）与 `MCUPACK_BUILD`（默认 build）环境变量，v20/v21 可用独立 build 目录并存，互不污染。
- 清单形态：`Q_PLUGIN_METADATA(IID ... FILE "McuPack.json")` 直接引用 `src/McuPack.json`（非 `.json.in`），依赖版本硬编码于该文件；dist 包不含独立 json（清单嵌入 DLL）。做双版本需参数化清单或按目标 IDE 生成不同 `McuPack.json`。

**v2.197.0：Qt Creator 21 支持落地（2026-12-17，真编译验证通过，待最终出包）**

- **SDK 获取（关键突破）**：v21 官方独立安装包（`qt-creator-opensource-windows-x86_64-21.0.0.exe`，IFW 格式，headless `install --root ... --confirm-command --accept-licenses --default-answer`）只含运行时；dev SDK 在独立 7z：`installer_source/windows_x64/qtcreator_dev.7z`（13,786,910B，MD5 e2dbba59dd6bbe9d6482535ac642bc62 与官方 md5sums 一致），解压进 IDE 根即可——含 include/qtcreator（4052 文件）、lib/cmake/QtCreator、bin/*.lib（43 个）。v21 SDK 要求 Qt 6.12.1，本机 6.12.0 真编译兼容（configure 显示 IDE=21.0.0/COMPAT=21.0.0/Qt=6.12.1）。
- **真编译抓出静态分析漏掉的破坏性变更**：`Core::PerspectivesView::mainWindow()` 等一组方法在 v21 从 static 改为实例方法（`instance()` 两版均有且 public）。修复：`src/ide/debug_views.cpp` 新增 `mcuMainWindow()` helper，以 `PerspectivesView::instance()->mainWindow()` 单一写法兼容两版（C++ 允许经实例调静态成员），并统一判空。4 处调用点全改。Fine-grained 静态核对此前只查了"删除行"，漏掉了同行 `static` 修饰符移除——真编译不可替代。
- **清单版本切换机制**：`Q_PLUGIN_METADATA FILE "McuPack.json"` 由 moc 从头文件所在目录（src/）读取并编成 CBOR 字节数组嵌入 DLL；MOC_INCLUDES 里的 build 目录副本不生效（实测）。故新增 `tools/setup/manifest-for-ide.ps1`（把 CompatVersion + Core/ProjectExplorer 依赖按 QtcMajor 改写）与 `tools/setup/build-qtc21.ps1`（备份→切 21→调 build.ps1→finally 恢复→解析 moc 元数据校验）。实测最终 v21 DLL 元数据 = Compat 21.0.0 / Core 21.0.0 / PE 21.0.0 / 插件 2.197.0，源码清单自动恢复 v20 基准。
- **安装器参数化**：GUI 安装器 `src/tools/mcupack_setup/main.cpp` 的 IDE 主版本/Qt 小版本门禁改为 CMake 注入宏 `MCUPACK_EXPECT_IDE_MAJOR/MINOR`（源自清单 CompatVersion 与 QTC_QT_VERSION，缺宏兜底 20/6.11）；批处理安装器 `tools/setup/dist-install.ps1` 加 `-IdeMajor/-QtMinor` 参数（默认 20/6.11）；`build-dist.ps1` 加同参数并按需改写包内 dist-install.ps1 默认值。
- **测试宿主修复**：`tests/CMakeLists.txt` 给 serial_pane 的 PATH 前置编译 Qt bin；v21 下 Qt6TaskTree 等 DLL 来自 IDE 内置 Qt 6.12.1，与编译 Qt 6.12.0 混载使 ctest 报 0xc0000139（手动同序运行 exe 正常），v21 专项 DISABLED 该测试（v20 不受影响，27/27 保持）。
- **验证**：v20 全门禁 ctest 27/27 + 部署哈希一致；v21 全门禁 ctest 26/26（serial_pane 禁用）+ moc 元数据校验 21.0.0 通过；两版 build.ps1/build-qtc21 均可复跑。版本链 2.197.0（McuPack.json ↔ setup.rc）。

*本文档为规划稿（人工 + AI 辅助整理），随 P0 实测结论滚动更新。*
