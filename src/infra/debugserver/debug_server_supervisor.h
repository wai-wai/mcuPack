// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// P0-3 第二片：GDB server 进程的拉起与回收（M40b 的责任田）。
//
// 为什么单独一层：Run 配置只该关心"给我一条能连的 gdb 通道"，进程怎么起、端口被谁占了、
// 退出时子进程有没有剩，都是这一层的事。放在 infra 而不是 ide，是因为它一个 IDE 类型
// 都不认识 —— 能直接拿假进程做单测。

#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

class QTimer;

namespace McuPack::Infra {

enum class DebugBackend {
    PyOcd,   // D12 默认：直接吃 .pack，不用我们维护 target 配置
    JLink,   // 自家 JLinkGDBServerCL
    OpenOcd, // 兜底
};

QString debugBackendName(DebugBackend backend);          // "pyocd" / "jlink" / "openocd"
DebugBackend debugBackendFromName(const QString &name);  // 认不出 → PyOcd（默认后端）

// gdb 连上后的复位停住命令，**各后端方言不同**：
// pyOCD/OpenOCD 是 OpenOCD 方言 "monitor reset halt"；J-Link 的 monitor reset
// 后面只认数字延时，"halt" 会被拒（"Expected an decimal digit"）——复位被静默
// 丢弃后目标保持原状态，main 断点等不到，F5 表现为"停在任意旧位置、单步挂死"。
QString debugMonitorResetCommand(DebugBackend backend);

// 全芯片擦除（eraseMode=chip）的 gdb monitor 命令，**按后端方言**：
// J-Link 是 "monitor flash erase"；OpenOCD 是 "<driver> mass_erase 0"（驱动名按器件
// 家族推，认不出/不支持的家族返回空，调用方回退区域擦除并提示）；
// pyOCD 的 gdbserver 没有 erase monitor 命令 → 返回空，改走 buildPyocdEraseArguments
// 的独立预擦除进程（pyocd erase --chip）。
QStringList debugGdbEraseChipCommands(DebugBackend backend, const QString &deviceName);

// 全芯片擦除的 pyOCD 预擦除命令行参数（可执行文件用 resolveDebugServerExecutable
// 拿 pyocd.exe）。仅当 backend==PyOcd 时非空。
QStringList buildPyocdEraseArguments(const QString &targetName, const QString &packPath,
                                     const QString &probeUid);

// OpenOCD 器件家族 → target cfg（相对 openocd scripts 目录，如 "target/stm32f1x.cfg"）。
// 认不出的家族返回空（plan 直接报错，不拼一条必失败的命令行）。
QString openocdTargetConfig(const QString &deviceName);

// OpenOCD 探针类型 → interface cfg：cmsis-dap（默认）/ stlink / jlink。
// 认不出的类型返回空。
QString openocdInterfaceConfig(const QString &probeKind);

// 后端可执行文件名（探测与"是否装了"共用这一套，别在 UI 与探测里各写一份）
QStringList debugServerExecutableNames(DebugBackend backend);

// 后端可执行文件的**位置**解析：显式目录 → <toolRoot>/sdk/<tool>/ → PATH。
// 诊断、向导 P5、mcupack_debug 必须共用这一份，否则会出现"诊断说 pyOCD 未找到、
// 探针枚举却真跑通了它"（工具根已填、pyocd 在 sdk/pyocd 下但不在 PATH）。找不到返回空。
QString resolveDebugServerExecutable(DebugBackend backend, const QString &explicitDir,
                                     const QString &toolRoot);

// ── v2.56 M70-③：OTA 第一期——探针烧镜像到指定地址（§6.4.5 尾定盘）──────────────
// bin 一律按槽基址落位（地址由调用方给，不信任 bin 内地址）；各后端单进程直写：
//   pyOCD  → pyocd flash --address（不动 gdbserver）
//   OpenOCD→ 单进程脚本 init/reset halt/flash write_image erase/verify_image/shutdown
//   J-Link → commander（JLink.exe，不是 GDB server）-CommandFile：loadfile/verifybin

QStringList buildPyocdFlashArguments(const QString &targetName, const QString &packPath,
                                     const QString &probeUid, const QString &binPath,
                                     quint32 address);

// ── A6：烧录命令里的路径字面量（评审 A6：含空格即失败）─────────────────────────
// OpenOCD 的 -c 参数是一条 Tcl 命令，路径必须包成花括号字面量（空格不切词、
// $/[ 不展开）；Tcl 花括号字面量表达不了裸 { }，出现即报错不静默烧错。
// J-Link Commander 脚本的 loadfile/verifybin 用双引号包路径；内嵌引号报错。
QString tclBracedLiteral(const QString &value, QString *error);
QString jlinkQuotedLiteral(const QString &value, QString *error);

// error 非空时返回空列表（器件家族/探针类型认不出，不拼一条必失败的命令行）
QStringList buildOpenocdFlashArguments(const QString &deviceName, const QString &probeKind,
                                       const QString &probeUid, const QString &binPath,
                                       quint32 address, QString *error = nullptr);

// J-Link commander 脚本行（调用方落成临时命令文件再交给 buildJlinkCommanderArguments）
// error 非空时返回空列表（路径含引号/花括号等无法安全落进脚本）
QStringList buildJlinkFlashCommands(const QString &binPath, quint32 address,
                                    QString *error = nullptr);
// v2.115（M3 适配器速率）：speedKhz=0 时沿用历史 -speed 4000；非 0 时过
// clampSpeedKhz 后写 -speed <n>。默认参数保证老调用点（无速率口）行为逐字节不变。
QStringList buildJlinkCommanderArguments(const QString &deviceName, const QString &commandFile,
                                         int speedKhz = 0);

// J-Link commander 可执行文件名（JLinkGDBServerCL 的兄弟：JLink.exe / JLinkExe）
QStringList jlinkCommanderExecutableNames();
// 与 resolveDebugServerExecutable 同口径：显式目录 → <toolRoot>/sdk/jlink → SEGGER 根 → PATH
QString resolveJlinkCommanderExecutable(const QString &explicitDir, const QString &toolRoot);

struct DebugServerPlan
{
    DebugBackend backend = DebugBackend::PyOcd;
    QString executable;      // 绝对路径；空 = 没找到
    QStringList arguments;
    int gdbPort = 3333;
    QString targetName;      // pyocd --target / jlink -device
    QString packPath;        // pyocd --pack（可空：pack 已装进用户缓存时）
    QString probeUid;        // 原样保留：端口顺延重拼命令行时不能把 uid 弄丢（D30）
    QString connectMode;     // 同上（M47）
    QString probeKind;       // 同上（OpenOCD interface cfg 选型，P3）
    bool freezeWatchdog = true;
    int readyTimeoutMs = 15000;
    // 端口顺延重拼时要保真的适配器速率（buildDebugServerPlan 回填的钳位值）。
    // 不存这一份的话，重建 DebugServerRequest 时 speedKhz 无处可取，用户为长线
    // 降速设的值会被静默丢弃（v2.197 四条链路复查发现）。
    int speedKhz = 0;
    // 命令行不是 buildDebugServerPlan 拼的（例如 QEMU 的 -gdb tcp::PORT）：
    // 端口被占时不能靠重拼来换端口，只能让调用方换一个 --port。
    bool customCommandLine = false;

    QStringList notes;       // 人话：缺实现、看门狗未接线、端口被顺延
    QString error;           // 非空 = 不能起

    bool isValid() const { return error.isEmpty() && !executable.isEmpty(); }
};

// 连接模式（M47）：空 / "auto" = 正常连接；pyOCD 另支持 under-reset / pre-reset。
// 归一化后只可能是空 / under-reset / pre-reset；认不出的值返回空（宁可少一个参数，
// 也不把用户手滑的字符串直接塞给后端）。
QString normalizeConnectMode(const QString &mode);

// buildDebugServerPlan 的入参。位置参数到第 6 个就开始认不动了（M47 加 uid/连接模式
// 时改成结构体）：调用方按字段名给值，端口顺延重拼时也只改 gdbPort 一个字段。
struct DebugServerRequest
{
    DebugBackend backend = DebugBackend::PyOcd;
    QString executable;      // 绝对路径；空 = 没找到
    QString targetName;      // pyocd --target / jlink -device
    QString packPath;        // pyocd --pack（可空）
    int gdbPort = 3333;
    bool freezeWatchdog = true;
    QString probeUid;        // D30：多探针时钉死哪一块（空 = 让后端自己挑）
    QString connectMode;     // 空/auto/under-reset/pre-reset（M47）
    // OpenOCD 的 interface cfg 选型：cmsis-dap / stlink / jlink；空 = cmsis-dap（P3）
    QString probeKind;
    // v2.115（M3 适配器速率）：SWD 时钟 kHz。0 = 不覆盖（后端默认 / J-Link 4000）；
    // 非 0 经 clampSpeedKhz 钳到 [1,12000] 后按方言拼进命令行。
    int speedKhz = 0;
};

// 纯函数：命令行怎么拼。三个后端的参数形态完全不同，别让 Run 配置各写一遍。
// error 非空时调用方应把理由原样显示，而不是起一个必失败的进程。
DebugServerPlan buildDebugServerPlan(const DebugServerRequest &request);

// 端口顺延重拼（§6.6.1 的 3333 → 3334/3335）：把 plan 换成监听 actualPort 的新 plan。
// 重拼时 speedKhz / readyTimeoutMs 必须原样保真——它们不都在 DebugServerRequest 里，
// 逐字段拷贝最容易漏。抽成纯函数以便离线断言"顺延后配置没被静默改掉"（v2.197 复查）。
DebugServerPlan rebuildPlanForChangedPort(const DebugServerPlan &plan, int actualPort);

// 端口占用：bind 试探成功即空闲；冲突顺延（§6.6.1 的 3333 → 3334/3335）
int pickFreeTcpPort(int preferredPort, int maxTries = 10);

// gdbserver 子进程的统一环境：pyOCD 0.46 在 GBK 控制台打印 '❌' 会直接崩
//（'gbk' codec can't encode，P5 修探针扫描时踩过同一个坑），这里把
// PYTHONIOENCODING 钉成 utf-8，CLI 与 IDE 两侧共用这一份。
QProcessEnvironment debugServerProcessEnvironment();

// gdb 侧的命令行：必须用 server **实际** listen 的端口（ready 带出来的那个），
// 不是用户填的"希望值" —— 顺延之后两者就不是一个数了。
// 这一条单独抽出来，就是为了能有一个用例盯住它（v2.27）。
struct GdbSessionOptions
{
    QString elfPath;
    int gdbPort = 3333;
    bool useExtendedRemote = true;
    // 复位停住命令按 server 后端方言给（debugMonitorResetCommand）；空 = 不发。
    // B1-2（v2.150）：在 load/verify **之后**发——与 F5 的 load 后复位时序统一
    //（真机验证过的时序，CLI 原来在 load 前，v2.150 起两端同序）
    QString monitorCommand = QStringLiteral("monitor reset halt");
    // 全芯片擦除的 monitor 命令（debugGdbEraseChipCommands），在 load 之前发；空 = 跳过
    QStringList eraseCommands;
    bool loadImage = true;
    // 烧录后校验：load 完追加 gdb "compare-sections"（Keil Verify Code Download 对标）
    bool verifySections = false;
    // v2.48 M63-②：复位类型配置命令（连接后、复位/擦除前发；debugResetTypeCommands）
    QStringList preCommands;
    // v2.48 M63-①：烧完复位运行（Keil "Reset and Run" 对标）——跳过 break main/bt，
    // load/verify 之后发 debugResetRunCommands(backend) 的方言序列。
    bool runAfterFlash = false;
    // runAfterFlash 的方言命令由调用方按后端给（debugResetRunCommands），空 = 不发
    QStringList resetRunCommands;
    // v2.120（M3 attach CLI 链）：仅连接已运行目标——load/复位/擦除/verify/
    // break main/continue 全不发（改变目标状态，与 attach 语义冲突）。与 F5 的
    // F5ConnectOptions::attachOnly 同名同语义；默认 false 保持零行为变化。
    // 连接前置（confirm/pagination/mem/remote）仍保留，elfPath 仍传给 gdb 取符号。
    bool attachOnly = false;
};

// M63-②：复位类型 → 后端方言命令（连接后、复位/擦除前发；pyOCD 无等价返回空，UI 置灰）。
//   auto/未知    → 空（不配置，走后端默认）
//   hw           → J-Link `monitor RSetType 2`（复位引脚）/ OpenOCD `reset_config srst_only`
//   sysresetreq  → J-Link `monitor RSetType 0`（软复位）/ OpenOCD `reset_config sysresetreq`
//   core         → 同 sysresetreq（Cortex-M 的 core 复位经 SYSRESETREQ 实现）
//   vectreset    → OpenOCD `reset_config vectreset` / J-Link 无等价（返回空）
QStringList debugResetTypeCommands(DebugBackend backend, const QString &resetType);

// ── B1-1（v2.148）：F5 与 CLI 共享的命令段 ──────────────────────────────────
// B1 复核结论（规划文档 §五）：方言命令（复位类型/全片擦除）与判据早已共享，
// 残量是两端各拼一遍"段顺序"。先把天然可共享的两段抽成命名纯函数，两端消费
// 同一份；B1-2 统一 monitor reset 位置时只需挪一行，不再碰两份拼装。
//
// load 前段：复位类型 → 全片擦除（eraseChip=false 跳过擦除）。F5 顺序消费；
// CLI 因 monitorCommand 插在两者之间（B1-2 待统一），暂按字段分列，段内容同源。
QStringList debugPreLoadGdbCommands(DebugBackend backend, const QString &resetType,
                                    bool eraseChip, const QString &deviceName);

// load/verify 段：load → compare-sections（verifySections=false 跳过校验）。
// F5（flashVerify）与 CLI（verifySections）消费同一份。
QStringList debugLoadVerifyGdbCommands(bool loadImage, bool verifySections);

// v2.68（评审 A3 / P1）：F5 调试会话「连上 server 之后」的命令序列前缀。
// 以前这段硬编码在 ide/mcurunconfigurationfactory.cpp：工程的 timeoutSec 改了只进
// CLI 的 --timeout，F5 永远 `set remotetimeout 30`（评审 A3 的"假开关"）。
// 抽成纯函数后：① 接线可离线断言；② 默认参数下输出必须与旧串逐字节一致——
// 真机验证过的 load / 复位时序不能因为重构悄悄变（回归基线在 test_debugserver）。
struct F5ConnectOptions
{
    int timeoutSec = 30;
    DebugBackend backend = DebugBackend::PyOcd;
    QString resetType = QStringLiteral("auto");
    QString eraseMode = QStringLiteral("sector");
    QString deviceName;
    bool flashVerify = true;
    // v2.114（M3 attach）：true = 仅连接已运行目标，不烧录/不擦除/不复位。
    // 命令序列只保留连接前置（remotetimeout + mem inaccessible），由调用方
    // 另行决定 breakOnMain 与软启动是否跳过。默认 false = 历史烧录调试行为。
    bool attachOnly = false;
    // v2.163（§6.6.14 留项收口）：true = 复位运行（纯烧录，Keil "Reset and Run"
    // 对标）——序列尾部不发「复位停住」（monitor reset halt）；复位运行方言
    // debugResetRunCommands(backend) 由调用方在软启动/DWT/看门注入**全部完成
    // 之后**追加（continue 必须是整批命令的最后一条，否则运行中的 gdb 内存写
    // 会打断目标）。默认 false = 历史复位停住行为，输出逐字节不变。
    bool runAfterFlash = false;
};

// gdb 的 `set remotetimeout` 单位是秒：0 / 负数会让每条 RSP 包立刻超时，
// 超大值等于取消保护。非法值回落默认 30，合法值钳到 [1, 600]。
int clampRemoteTimeout(int timeoutSec);

// v2.115（M3 适配器速率）：SWD 时钟 kHz。0 = 不覆盖（返回 0，调用方沿用后端
// 默认）；负数回落 0；正数钳到 [1, 12000]（覆盖 J-Link 常用 4000 与长线降速场景，
// 挡住手滑多打一位的荒谬值）。纯函数，可离线断言。
int clampSpeedKhz(int speedKhz);

QStringList buildF5ConnectCommands(const F5ConnectOptions &options);

// M63-①：烧录后复位运行的命令序列（load/verify 之后发）。方言（均实证或按 v2.40/2.45
// 的 monitor 命令纪律推导，真机验收见规划文档 §6.6.9）：
//   J-Link  → monitor reset 0 + continue（monitor reset 只认数字延时）
//   OpenOCD → monitor reset run（一条命令复位并跑起来）
//   PyOcd   → monitor reset + continue
QStringList debugResetRunCommands(DebugBackend backend);

QStringList buildGdbArguments(const GdbSessionOptions &options);

// v2.67（评审 A2 / P0）：复位运行（--run，Keil "Reset and Run" 对标）的成败判据。
// gdb -batch 把 `continue` 发出去之后目标持续运行、进程**不会自己退出**，所以
// 「waitForFinished 成功」根本不是判据（旧实现因此必然超时 return 3，成功分支是死代码）。
// 改成看 gdb 输出里的证据：连上 server + load 落段 + 无失败行。
enum class FlashRunVerdict
{
    Succeeded,   // 证据齐全且无失败行
    Failed,      // 输出里有明确失败（load 失败 / verify MIS-MATCH / 连接断开…）
    NoEvidence   // 连不上 / elf 没加载 / 输出为空：不假装成功
};

struct FlashRunEvidence
{
    FlashRunVerdict verdict = FlashRunVerdict::NoEvidence;
    QString reason;   // 人话，直接进 [result] 行
};

// 纯函数，可离线断言：不碰进程、不碰后端方言。loadImage=false（--no-load）时不要求
// load 落段证据；verify 的失败面由 "MIS-MATCH" 统一挡掉，成功是静默的无需正面证据。
FlashRunEvidence evaluateFlashRun(const QString &gdbOutput, bool loadImage);

// v2.153：停 main 会话的 continue 竞态兜底判据（纯函数，可离线断言）。
// 真机复现（Air32 CMSIS-DAP + pyOCD gdbserver，F103ZE）：load 之后的首个 continue
// 偶发被"陈旧停止事件"吞掉——gdb 立即收到一次信号停，PC 落 SRAM（0x2000xxxx，
// 符号误解析到数据表），固件根本没跑起来，break main 自然永远等不到。竞态在
// 500kHz/4MHz 都出现过，同序列重跑又自愈 → 纯竞态，只能兜底不能根治。
// 重试判据三件套同时成立才成立：
//   ① 会话证据齐全（连接 + load 落段、无失败标记——复用 evaluateFlashRun(out,true)）；
//   ② 没有断点命中（"Breakpoint 1, "带逗号；"Breakpoint 1 at"是打断点本身，不算命中）；
//   ③ PC 落 SRAM（info registers pc 打出 0x2xxxxxxx）。
// 兜底动作由调用方执行：跳过 load 重连重试一次（复位后 continue 历史成功率 100%）。
bool debugStopMainNeedsContinueRetry(const QString &gdbOutput, bool loadImage);

// 复位运行时 gdb 注定不会退出，别让用户白等满 --timeout（默认 30 s）。
// 这个窗口只用于「攒够 load/verify 输出」，之后按 evaluateFlashRun 收口。
// 下限 3 s（慢速 SWD 的 load 也要几秒），上限 8 s；--timeout 落在区间内就照它。
int flashRunGdbWaitMs(int timeoutSec);

// 从一整行日志里抽 listening 端口；抽不到（或抽到 0 / >65535 这种不可能的值）返回 0。
// 抽成自由函数是为了能直接拿"日志里出现别的数字"的样例去测。
int parseListeningPort(const QString &line);

// v2.69（评审 A4 / P1）：调试服务器输出改成字节层缓冲 + 严格 UTF-8 解码。
// 旧实现 `m_outBuffer += QString::fromLocal8Bit(readAllStandardOutput())` 有两个病：
// ① server 侧 PYTHONIOENCODING 已钉 utf-8，却按 zh-CN 的 GBK 解码 → 中文路径/错误行乱码；
// ② QProcess 按块投递，一个 UTF-8 汉字可能被切成两半，简单换 fromUtf8 只会把
//    "全乱码"变成"偶发乱码"。所以先在字节层攒到完整行，再整行解码。
struct DecodedServerLine
{
    QString text;
    bool usedUtf8 = true;   // false = 非法 UTF-8，已回退本地代码页
};

// 按 '\n' 切出完整行（剥 '\r'），没切完的尾巴留在 buffer 等下一块。
QList<QByteArray> splitCompleteByteLines(QByteArray &buffer);

// D40：无换行输出流会把未完成行的尾巴无限攒在 buffer 里（v2.69 字节化时丢了
// 旧 QString 版的 8KB 截断帽）。超过上限时只保留尾部 maxBytes 字节（保留最新
// 上下文，丢掉最早的无用前缀）。纯函数，可离线断言。
void capPendingOutputBytes(QByteArray &buffer, qsizetype maxBytes);

// 严格 UTF-8 往返校验；非法序列回退 QString::fromLocal8Bit（J-Link / OpenOCD
// 可能仍按本地代码页输出）。纯函数，可离线断言。
DecodedServerLine decodeServerLine(const QByteArray &lineBytes);

// v2.70（A4 同类残留）：CLI 里 probe / gdb / pyocd erase 的 stdout 仍是
// `QString::fromLocal8Bit(readAllStandardOutput())`——整块按本地代码页解，UTF-8
// 中文行会乱码。一次性读完的输出没有"跨块切断"风险，但仍要逐行判编码：
// 同一份输出里可能一行是 UTF-8（PYTHONIOENCODING）、另一行是 GBK（Windows 工具）。
QString decodeProcessOutput(const QByteArray &bytes);

// v2.70（评审 A7 / P1）：gdb `commandsAfterConnect` 按 \n 逐行执行，Python 必须单行。
// 旧写法 `python exec(open(r'%1', encoding='utf-8').read())` 把脚本路径直接内插：
// 用户名含单引号（O'Brien）、路径含反斜杠 / 双引号 / 换行时整行断句，watcher
// 静默失效（表现为"运行中加断点不生效"且没有任何提示）。不手写转义表——
// raw / unicode / surrogate / 控制字符的组合太多，任何补丁都留边角；改成把路径
// 编成纯 ASCII 十六进制，让 Python 自己还原，字面量里只剩 [0-9a-f]。
QString pythonPathLiteral(const QString &path);
QString buildGdbPythonScriptCommand(const QString &scriptPath);

class DebugServerSupervisor : public QObject
{
    Q_OBJECT

public:
    explicit DebugServerSupervisor(QObject *parent = nullptr);
    // 不留进程：未 stop 的活进程走同步有界回收；异步回收进行中同样兜底同步收尾。
    // 事件循环不在了，定时器状态机推进不了，析构里必须自己收（A5，v2.146）。
    ~DebugServerSupervisor() override;

    // 返回 true = "已经开始等它 listen"，不代表已经 ready；ready/failed 走信号。
    // 只同步等进程起来（3 s），不阻塞等 listen，避免把 GUI 卡住（M4/M61 的同一条纪律）。
    bool start(const DebugServerPlan &plan);

    // ── A5（v2.146）真异步化 ──────────────────────────────────────────────
    // stop() 立即返回（不阻塞调用线程）：进程回收由内部定时器状态机推进
    //（terminate → 800 ms 仍在 → taskkill /T → 1 s 仍在 → kill → 1 s 仍在 →
    // 放弃并记日志），回收完成后才 emit stopped()——"stopped = 进程已死"
    // 的外部语义与同步版完全一致，只是发出时机后移到回收完成。
    // finishFailure() 保持同步有界回收不变（F9-1 契约：failed 发出时已收干净）。
    void stop();

    // 阻塞等待异步回收完成（内部跑事件循环，给回收定时器推进的机会）。
    // true = 已回收；false = 超时放弃（进程可能仍在——与同步版最坏路径同口径）。
    // CLI 退出前的显式收敛点："退出前必须确认子进程没了"的老约束集中在此；
    // 不调也安全——析构兜底同步回收，绝不漏孤儿。
    bool waitForReaped(int timeoutMs = 10000);

    bool isRunning() const;
    int gdbPort() const { return m_gdbPort; }
    qint64 processId() const;
    QString lastError() const { return m_lastError; }
    QStringList recentLog() const { return m_log; }

signals:
    void ready(int gdbPort);          // server 已经在 listen，可以连
    void failed(const QString &reason);
    void stopped();

private:
    void pumpOutput();
    void appendLog(const QString &line);
    void handleReadyLine(const QString &line);
    void finishFailure(const QString &reason);

    // A5：异步回收状态机。m_reapProc 挂着待收进程（已摘信号），m_reapStage
    // 标记当前等待段；stopped() 只在 finishReap() 里发，一次机会。
    void beginReap(QProcess *proc);
    void advanceReap();
    void finishReap();

    QProcess *m_process = nullptr;
    QTimer *m_readyTimer = nullptr;
    QProcess *m_reapProc = nullptr;
    QTimer *m_reapTimer = nullptr;
    int m_reapStage = 0;      // 0 = terminate 后等待；1 = taskkill 后等待；2 = kill 后等待
    bool m_reaping = false;
    int m_gdbPort = 0;
    int m_readyTimeoutMs = 15000;
    QString m_lastError;
    QStringList m_log;
    QByteArray m_outBytes;    // 上一次没切完的半行（字节层，防 UTF-8 字符被切断）
    bool m_loggedDecoderFallback = false;   // 解码器回退只提示一次，别刷屏
    bool m_readyEmitted = false;
    bool m_stopping = false;
};

} // namespace McuPack::Infra
