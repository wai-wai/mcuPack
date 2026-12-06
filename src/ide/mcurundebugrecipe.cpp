// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// B1-3（v2.149，R2-4）：F5 调试 recipe 拆减 helper 的实现。逻辑自
// mcurunconfigurationfactory.cpp 逐字搬迁、仅参数化，零行为变化；
// 声明与职责分段注释见 mcurundebugrecipe.h。

#include "mcurundebugrecipe.h"

#include "mcurunconfiguration.h"
#include "kit_setup/mcu_kit_setup.h"
#include "mcupacktr.h"
#include "peripherals_panel.h"
#include "probe/probe_detector.h"
#include "svd_cache.h"

#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/buildtargetinfo.h>
#include <projectexplorer/project.h>
#include <projectexplorer/target.h>
#include <utils/environment.h>
#include <utils/filepath.h>
#include <utils/qtcprocess.h>

#include <QDir>
#include <QFileInfo>
#include <QTimer>

// mcurunconfigurationfactory.cpp 的同 namespace 自由函数（软启动 / bp 看门
// 脚本的实现与职责页在那里）；跨 TU 链接。
namespace McuPack::Internal {
QString softStartCommands(const QString &projectDir, const QString &buildKey);
QString ensureBreakpointArmScript(const QString &projectDir);
}

namespace McuPack::Internal {

using QtTaskTree::ExecutableItem;

F5DebugLaunch makeF5DebugLaunch(ProjectExplorer::RunControl *rc, const App::McuProject &data,
                                McuRunConfiguration *mcuRc)
{
    F5DebugLaunch out;
    // 产物路径与 debugCommandLine() 同一套口径：BuildTargetInfo 优先，退化按名字找。
    // 退化名：boot/app_b 直接用 buildKey（=产物基名）；主应用 buildKey=app_a
    // 但产物名=工程名（A1，BuildTargetInfo 命中时用不到退化名）
    const QString bk = mcuRc->buildKey();
    const QString exeName = (bk.isEmpty() || bk == QLatin1String("app_a")) ? data.projectName : bk;
    const ProjectExplorer::BuildConfiguration *bc = mcuRc->buildConfiguration();
    out.exe = App::locateExecutable(
        bc ? bc->buildDirectory().toFSPathString() : QString(),
        exeName,
        mcuRc->buildTargetInfo().targetFilePath.toFSPathString());
    if (!out.exe.found()) {
        out.error = out.exe.describe();
        return out;
    }

    out.gdb = data.gccDir.isEmpty() ? QString() : McuKitSetup::resolveArmGdb(data.gccDir);
    if (out.gdb.isEmpty() || !QFileInfo::exists(out.gdb)) {
        out.error = McuPack::Tr::tr("调试：找不到 arm-none-eabi-gdb（工具链目录 %1）")
                        .arg(data.gccDir);
        return out;
    }

    Infra::DebugServerRequest &request = out.request;
    request.backend = Infra::debugBackendFromName(data.debug.backend);
    request.targetName = data.deviceName;
    request.packPath = data.devicePackPath;
    // 端口冲突顺延（3333 → 3334/…）：remoteChannel 必须用顺延后的实际值
    request.gdbPort = Infra::pickFreeTcpPort(data.debug.portBase);
    request.freezeWatchdog = data.debug.freezeWatchdog;
    request.probeUid = data.debug.probeSerial;
    request.connectMode = data.debug.connectMode;
    request.probeKind = data.debug.probeKind;
    request.speedKhz = data.debug.speedKhz;   // v2.115（M3 适配器速率）
    // server 位置解析与 mcupack_debug CLI 同一口径：gdb 同目录 → <toolRoot>/sdk/<tool>
    // → SEGGER 安装根 → PATH（buildDebugServerPlan 不做解析， executable 空直接报错）
    const QString gdbBinDir = data.gccDir + QStringLiteral("/bin");
    const QString toolRoot = QDir(gdbBinDir + QStringLiteral("/../../..")).absolutePath();
    request.executable = Infra::resolveDebugServerExecutable(request.backend, gdbBinDir, toolRoot);
    // 通用探针匹配（2026-11-21）：pyOCD 探针序列号会漂移（Air32 CMSIS-DAP 重插
    // USB 后 uid 变一位），旧配置还可能指着 pylink/V8.12g 枚举出的 uid "0" 假条目
    // 或已换走的探针。四级匹配（精确/前缀/唯一探针自动切换/公共前缀唯一化）见
    // Infra::resolvePyOcdProbeUid；解析不出唯一结论直接报错不起飞——pyocd 拿着
    // 匹配不上的 uid 会永远挂着等，那才是用户眼里的"调试卡死"。
    if (request.backend == Infra::DebugBackend::PyOcd) {
        const Infra::ProbeUidResolution probeRes =
            Infra::resolvePyOcdProbeUid(request.probeUid, toolRoot);
        if (!probeRes.note.isEmpty())
            rc->postMessage(probeRes.note, Utils::LogMessageFormat);
        if (probeRes.uid.isEmpty() && !probeRes.passThrough) {
            out.error = probeRes.note;
            return out;
        }
        request.probeUid = probeRes.uid;
    }
    out.plan = Infra::buildDebugServerPlan(request);
    if (!out.plan.isValid())
        out.error = out.plan.error;
    return out;
}

// pyOCD 全芯片擦除的 uid 兜底：向导没存 probeSerial（老工程）时先扫一遍探针。
// 扫不出唯一结论返回空并提示（回退区域擦除，不拦 F5）。
// 无 uid 的 pyocd erase 会打印探针表，冻结版 0.46 在 GBK 控制台打尾部 ✖ 直接崩
// —— 带 uid 才稳。
QString resolvePyocdEraseUid(ProjectExplorer::RunControl *rc,
                             const Infra::DebugServerRequest &request,
                             const Infra::DebugServerPlan &plan)
{
    QString eraseUid = request.probeUid;
    if (!eraseUid.isEmpty())
        return eraseUid;
    // pyocd.exe 在 <toolRoot>/sdk/pyocd/，上溯两级到 toolRoot
    const QString pyocdToolRoot =
        QFileInfo(plan.executable).absolutePath() + QStringLiteral("/../..");
    // D30：本段在 F5 调用栈（UI 线程）上同步跑，原来 scanAll() 连 J-Link
    // 一起扫——这里只需要 pyOCD 的 uid，两个后端各 20s 超时 = 最坏冻 UI
    // 40s。改为只扫 pyOCD 一个后端，且超时收到 8s（pyocd list 正常
    // 1-3s；20s 默认留给设置页的显式诊断按钮）。探测失败保持原回退：
    // 无 uid 的区域擦除 + postMessage 提示，不拦 F5。
    QList<Infra::ProbeBackend> pyocdOnly;
    for (Infra::ProbeBackend b : Infra::ProbeDetector::defaultBackends(pyocdToolRoot)) {
        if (b.kind != Infra::ProbeKind::PyOcd)
            continue;   // D30：J-Link 与本兜底无关，扫它是纯阻塞浪费
        b.timeoutMs = 8000;
        pyocdOnly.append(b);
    }
    if (!pyocdOnly.isEmpty()) {
        const Infra::ProbeDetector detector(pyocdOnly);
        const Infra::ProbeScanResult scan = detector.scan(pyocdOnly.first());
        if (scan.ok) {
            for (const Infra::ProbeInfo &p : scan.probes) {
                if (p.kind == Infra::ProbeKind::PyOcd && !p.uniqueId.isEmpty()) {
                    eraseUid = p.uniqueId;
                    break;
                }
            }
        }
    }
    if (eraseUid.isEmpty())
        rc->postMessage(McuPack::Tr::tr(
                            "未找到 pyOCD 探针序列号，全芯片擦除回退为区域擦除"),
                        Utils::LogMessageFormat);
    return eraseUid;
}

// 连接后命令串：infra 前缀（超时/复位类型/擦除/load/verify/复位停住）+ 软启动
// （SP/PC 拨向量表）+ DWT 运行测量三条 + pyOCD 断点看门脚本。attach 只发连接前置。
// v2.163：runMode=true（复位运行，§6.6.14 留项收口）时——前缀尾部不发「复位停住」
//（connectOpts.runAfterFlash），软启动跳过（与 CLI --run 同语义，经 boot 正常跳转），
// 全部注入完成后尾追 debugResetRunCommands(backend) 方言序列——continue 必须是
// 整批命令的最后一条，否则运行中的 gdb 内存写会打断目标。
QString buildAfterConnectCommands(ProjectExplorer::RunControl *rc, McuRunConfiguration *mcuRc,
                                  const App::McuProject &data, Infra::DebugBackend backend,
                                  bool attachOnly, bool runMode, const QString &exePath,
                                  const QString &bk)
{
    // v2.68（评审 A3）：前缀交给 infra 纯函数拼——工程的超时 / 复位类型 / 擦除 /
    // 校验全部接线；默认参数下逐字节等价于 v2.67 的硬编码串（回归基线见
    // test_debugserver::f5ConnectCommandsHonourProjectSettings）。join 后末尾不带
    // 换行，与旧串一致：下面的软启动 / DWT 段会自己补 '\n'。
    //
    // F5 语义 = 调试当前构建（对齐 Keil/CubeIDE）：先把 elf 烧进 flash（gdb load，
    // flash 算法由 server 提供），再按后端方言复位停住（J-Link 的 monitor reset
    // 只认数字延时，"halt" 会被拒 → 目标不复位 → main 断点等不到、停在任意旧位置）。
    // 真机验证过时序：QtC 先插断点后跑本串命令，load 后 gdb 会重插断点，main 照停。
    // 之后的 DWT 三条是运行时间测量（Cortex-M3 内核外设，不在 SVD 里）：
    // TRCENA → 清零 → CYCCNTENA，纯 gdb 内存写、各后端通用。continue 后计数器从 0
    // 起走，两次停点的差值 / SystemCoreClock = 实测耗时（真机验证 CYCCNT 正常走）。
    // "mem inaccessible-by-default off" 必须在任意外设访问前跑：pyOCD 提供给 gdb
    // 的内存映射只有 Flash/RAM（PDSC 不声明外设总线区），gdb 拿到映射后默认拒读
    // 未列出地址（真机复现 "Cannot access memory at 0x40020000"，连 SCB 都拒），
    // 外设观察面板/独立窗口因此永远 "—"。关闭后读请求直达 gdbserver，真机解锁。
    Infra::F5ConnectOptions connectOpts;
    connectOpts.timeoutSec = data.debug.timeoutSec;
    connectOpts.backend = backend;
    connectOpts.resetType = data.debug.resetType;
    connectOpts.eraseMode = data.debug.eraseMode;
    connectOpts.deviceName = data.deviceName;
    connectOpts.flashVerify = data.debug.flashVerify;
    connectOpts.attachOnly = attachOnly;   // v2.114 M3：仅连接时不发 load/复位/擦除
    connectOpts.runAfterFlash = runMode;   // v2.163：复位运行时前缀尾部不发复位停住
    QString afterConnect =
        Infra::buildF5ConnectCommands(connectOpts).join(QLatin1Char('\n'));
    // v2.59：分区工程调试 app 镜像 → 复位停住后软启动进 app（SP/PC 拨向量表），
    // 绕开板上 boot 的旧参数表；ld 按 RC 调试目标选（boot 不软启动），见
    // softStartCommands 注释。v2.114：attach 不改目标状态，软启动跳过。
    // v2.163：复位运行跳过——与 CLI --run 同语义（复位后经 boot 正常跳转，
    // 全速跑，不拨 SP/PC）。
    const QString softStart = attachOnly || runMode
                                  ? QString()
                                  : softStartCommands(
                                        rc->target() && rc->target()->project()
                                            ? rc->target()->project()->projectDirectory().toFSPathString()
                                            : QString(),
                                        mcuRc->buildKey());
    // 诊断一行：postMessage 必须等 RunControl 起来才有听众——创建期发的整行
    // 会被丢弃（真机实测输出窗看不到），延迟 3 秒等会话起完再发；会话中途
    // 结束时 rc 已析构，singleShot 以 rc 为接收者自动失效。
    const QString diagLine =
        McuPack::Tr::tr("调试目标 buildKey=%1，镜像=%2，软启动=%3")
            .arg(bk.isEmpty() ? Tr::tr("<空>") : bk, exePath,
                 attachOnly ? McuPack::Tr::tr("跳过（仅连接）")
                 : runMode  ? McuPack::Tr::tr("跳过（复位运行）")
                 : softStart.isEmpty() ? McuPack::Tr::tr("不注入（复位直达）")
                                       : McuPack::Tr::tr("注入 SP/PC"));
    QTimer::singleShot(3000, rc, [rc, diagLine] { rc->postMessage(diagLine, Utils::LogMessageFormat); });
    if (!softStart.isEmpty())
        afterConnect += QLatin1Char('\n') + softStart;
    // v2.114：attach 目标已在运行，DWT 计数器初始化（写 0xE000EDFC/1004/1000）
    // 会改动目标状态，与"仅连接"语义冲突——跳过。
    if (!attachOnly)
        afterConnect += QStringLiteral("\nset {unsigned int}0xE000EDFC = 0x01000000"
                             "\nset {unsigned int}0xE0001004 = 0"
                             "\nset {unsigned int}0xE0001000 = 1");
    // pyOCD 运行中下断点不生效的修复：给 gdb 注入看门脚本（commandsAfterConnect
    // 按 \n 逐行执行，Python 必须单行）。只对 pyOCD 注入——J-Link/OpenOCD 在
    // RSP 层直接写 FPB 比较器，运行中 Z1 立即生效。脚本落盘失败只发提示，
    // 不挡调试主线（行为退化为修复前的 pyOCD：断点等下次暂停才生效）。
    if (!attachOnly && backend == Infra::DebugBackend::PyOcd) {
        const QString projectDir =
            rc->target() && rc->target()->project()
                ? rc->target()->project()->projectDirectory().toFSPathString()
                : QString();
        const QString bpWatchPath = ensureBreakpointArmScript(projectDir);
        // v2.70 评审 A7：路径不再内插进 Python 字面量（O'Brien / 反斜杠 / 换行会断句），
        // 走 infra 的十六进制字面量；顺带补存在性校验，落盘后文件被外部删掉也要有提示。
        if (!bpWatchPath.isEmpty() && QFileInfo::exists(bpWatchPath)) {
            // 必须显式 encoding='utf-8'：脚本含中文注释，Windows 默认 GBK
            // 打开直接 UnicodeDecodeError，watcher 静默失效（真机踩过）
            afterConnect += QLatin1Char('\n')
                            + Infra::buildGdbPythonScriptCommand(bpWatchPath);
        } else {
            rc->postMessage(McuPack::Tr::tr("断点即时生效脚本（pyOCD 运行中下断点）落盘或存在性校验失败，"
                                            "运行中新增断点要等下次暂停才会武装"),
                            Utils::LogMessageFormat);
        }
    }
    // v2.163：复位运行——软启动/DWT/看门注入全部完成后只发方言的「复位」段
    //（monitor reset [0]），**不发 console continue**：console 续跑会让 QtC 引擎与
    // gdb 运行态失配（引擎以为停着，读寄存器又去打断目标，真机 40s 无响应弹窗）；
    // 续跑交给 rp.setContinueAfterAttach(true)，由引擎以 MI -exec-continue 收口，
    // 运行态由引擎自己记账。
    // v2.164（§6.6.23）：OpenOCD 的方言是单条 monitor reset run（无 continue 段可剥），
    // 直接尾追目标先跑、引擎再 continue 失配——改尾追复位停住（monitor reset halt），
    // 续跑同样归引擎，与 pyOCD 同型；CLI --run 方言一字不动（真机已验）。
    if (runMode) {
        if (backend == Infra::DebugBackend::OpenOcd) {
            afterConnect += QLatin1Char('\n') + Infra::debugMonitorResetCommand(backend);
        } else {
            QStringList resetOnly;
            for (const QString &cmd : Infra::debugResetRunCommands(backend))
                if (cmd != QLatin1String("continue"))
                    resetOnly << cmd;
            afterConnect += QLatin1Char('\n') + resetOnly.join(QLatin1Char('\n'));
        }
    }
    return afterConnect;
}

// 外设寄存器视图（Keil Peripherals 对标）：SVD 从 pack 抽到工程缓存后交给
// Debugger 引擎（gdb Python 解析，会话启动时读文件，所以必须先落盘）。
// 拿不到只发警告——外设树缺位不影响断点/单步这条主线。
void setupPeripheralViews(ProjectExplorer::RunControl *rc, const App::McuProject &data,
                          Debugger::DebuggerRunParameters &rp)
{
    if (data.svdPath.isEmpty())
        return;
    // F13-2（v2.145）：与软启动/bp_watch 段同口径判空——target/project 在
    // 会话中途可能为空，裸解引用即崩溃；拿不到目录只提示跳过，不挡调试主线。
    QString svdError;
    const QString projectDir =
        rc->target() && rc->target()->project()
            ? rc->target()->project()->projectDirectory().toFSPathString()
            : QString();
    if (projectDir.isEmpty()) {
        rc->postMessage(McuPack::Tr::tr("外设寄存器视图不可用（不影响调试）："
                                        "拿不到工程目录"),
                        Utils::LogMessageFormat);
        return;
    }
    const QString svd = App::extractSvdToCache(data.devicePackPath, data.svdPath,
                                               projectDir, &svdError);
    if (!svd.isEmpty()) {
        // 原始 SVD 即"按外设分组"（GPIOA/GPIOB/…各一组，derivedFrom 组由 QtC
        // 解析器整表继承父外设并换基址），每组寄存器少，停点刷新不卡
        rp.setPeripheralDescriptionFile(Utils::FilePath::fromString(svd));
        rc->postMessage(McuPack::Tr::tr("外设寄存器视图：SVD 已就绪（%1）。"
                                        "工具条「外设」开关可显隐浮动外设面板；"
                                        "内置 Peripheral Registers 面板仍可"
                                        "右键 → View Groups 选择外设").arg(svd),
                        Utils::LogMessageFormat);
        if (!Ide::createPeripheralsPanel(rc, svd))
            rc->postMessage(McuPack::Tr::tr("浮动外设面板解析 SVD 失败，"
                                            "内置 Peripheral Registers 不受影响"),
                            Utils::LogMessageFormat);
    } else if (!svdError.isEmpty()) {
        rc->postMessage(McuPack::Tr::tr("外设寄存器视图不可用（不影响调试）：%1")
                            .arg(svdError),
                        Utils::LogMessageFormat);
    }
}

// gdbserver 进程任务本体：就绪判定与 DebugServerSupervisor 同一个函数（输出
// 出现 "listening <port>"）；超时兜底照 BareMetal，没等到就绪提示也放行。
ExecutableItem f5ServerKickerTask(ProjectExplorer::RunControl *rc, const Infra::DebugServerPlan &plan,
                                  const QtTaskTree::QStoredBarrier &ready)
{
    return rc->processTaskWithModifier([rc, plan, ready](Utils::Process &process) {
        process.setCommand(Utils::CommandLine{Utils::FilePath::fromString(plan.executable),
                                              plan.arguments});
        // pyOCD 在 GBK 控制台打印 '❌' 会崩（P5 的坑）：server 子进程统一钉 UTF-8
        Utils::Environment env = Utils::Environment::systemEnvironment();
        env.set(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
        process.setEnvironment(env);
        QtTaskTree::QBarrier *barrier = ready.activeStorage();
        // 就绪判定与 DebugServerSupervisor 同一个函数：输出出现 "listening <port>"。
        // 整块 buffer 上匹配而不是逐行：MultiLine 模式下提示仍可能被切成两块。
        const auto onText = [barrier, buffer = std::make_shared<QString>()](
                                const QString &chunk) {
            *buffer += chunk;
            if (Infra::parseListeningPort(*buffer) > 0)
                barrier->advance();
            if (buffer->size() > 4096)
                buffer->remove(0, buffer->size() - 256);
        };
        process.setTextChannelMode(Utils::Channel::Output, Utils::TextChannelMode::MultiLine);
        process.setTextChannelMode(Utils::Channel::Error, Utils::TextChannelMode::MultiLine);
        QObject::connect(&process, &Utils::Process::textOnStandardOutput, barrier, onText);
        QObject::connect(&process, &Utils::Process::textOnStandardError, barrier, onText);
        // 超时兜底照 BareMetal：没等到就绪提示也放行。J-Link 起 server 要 5~8 秒，
        // 各后端提示文案的差异交给这个兜底，不为每个后端维护一份提示词表。
        QObject::connect(&process, &Utils::Process::started, barrier,
                         [rc, barrier, timeoutMs = plan.readyTimeoutMs] {
            QTimer::singleShot(timeoutMs, barrier, [rc, barrier, timeoutMs] {
                if (barrier->isRunning()) {
                    rc->postMessage(McuPack::Tr::tr("调试服务器 %1 秒内未报告就绪，仍继续启动调试器。")
                                        .arg(timeoutMs / 1000),
                                    Utils::ErrorMessageFormat);
                    barrier->advance();
                }
            });
        });
    });
}

// pyOCD 全芯片擦除的预擦除进程任务：gdbserver 没有 erase monitor 命令，在 server
// 起来之前独立跑一次 pyocd erase --chip。失败即停：flash 内容未知，继续只会
// 烧进去一份自己都不知道落在哪的镜像。
ExecutableItem f5PyocdEraseTask(ProjectExplorer::RunControl *rc, const QString &exe,
                                const QStringList &args)
{
    return rc->processTaskWithModifier([rc, exe, args](Utils::Process &process) {
        rc->postMessage(McuPack::Tr::tr("全芯片擦除（pyocd erase --chip）进行中…"),
                        Utils::LogMessageFormat);
        process.setCommand(Utils::CommandLine{Utils::FilePath::fromString(exe), args});
        // pyOCD 在 GBK 控制台打印 '❌' 会崩：与 gdbserver 子进程同一纪律，钉 UTF-8
        Utils::Environment env = Utils::Environment::systemEnvironment();
        env.set(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
        process.setEnvironment(env);
    });
}

} // namespace McuPack::Internal
