// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// P0-3 第二片 b：把 DebugServerSupervisor 接到一条真正能跑的命令上。
//
// 这是 Run 配置 runnable() 的落点：起 server → gdb attach → break main → continue。
// 口径照 §6.6.2：P0-3 不碰 IDE 内部类，所以调试链路先用 CLI 走通，
// "源码级断点 UI" 留给 P3（Debugger::debuggerRecipe()）。
//
//   mcupack_debug --elf <elf> --gdb <arm-none-eabi-gdb> --target STM32F103ZET6
//                 [--backend pyocd|jlink|openocd] [--pack <pack>] [--port 3333]
//                 [--uid <sn>]                            // 钉死探针（D30）；pyOCD 没给会自动扫
//                 [--server <exe> --server-args "a;b;c"]   // 自定义 server（QEMU 冒烟用这个）
//                 [--no-monitor] [--no-load] [--verify] [--erase sector|chip]
//                 [--speed <kHz>]          // v2.115 M3：SWD 时钟，0=后端默认
//                 [--connect MODE]         // v2.117：auto|under-reset|pre-reset（仅 pyOCD）
//                 [--timeout 30] [--dry-run]
//
// --erase chip：全芯片擦除（Keil "Erase Full Chip" 对标）。pyOCD 走独立预擦除进程
// （pyocd erase --chip）；J-Link/OpenOCD 走 gdb monitor 命令（flash erase / mass_erase）。
// --verify：load 后追加 compare-sections（Keil Verify Code Download 对标）。
//
// v2.56 M70-③（OTA 第一期，§6.4.5 尾定盘）新增两个独立模式，与烧录调试主流程互斥：
//   --flash-image <bin> --address 0xADDR
//       探针进程直写指定地址并 verify（不起 gdb server）——烧 App 镜像到备用槽、
//       烧 40 字节运行期表记录到参数区槽位共用这一条路；bin 一律按槽基址落位。
//       pyOCD/pyocd flash、OpenOCD/单进程脚本、J-Link/commander（JLink.exe）三方言。
//   --read-memory 0xADDR --length N --out <file>
//       起 server + gdb batch `dump binary memory` 读一段内存（读运行期表用；
//       三后端统一走 gdb 读，不各自造读方言）。需要 --gdb，不支持 --server。
//
// v2.116（M3 Fault 解码）新增独立模式：
//   --decode-fault
//       起 server + gdb 读 SCB 故障寄存器区（0xE000ED28 起 20B），按 ARMv7-M
//       CFSR/HFSR/MMFAR/BFAR 位域解码成人话（M3/M4/M7 全支持；M0/M0+ 只有前
//       12B，MMFAR/BFAR 不存在，读到 12B 也能出部分诊断）。需要 --gdb/--target。
//       纯解析在 domain/fault_decoder.h，CLI 只负责取数——测试可离线断言真值表。
//
// pyOCD 带 --uid 的另一个理由：无 uid 的 pyocd 子命令会打印探针表，0.46 冻结版在
// GBK 控制台打尾部 ✔/✖ 时 UnicodeEncodeError 崩掉（退出码 1）。带 uid 就不打印表，
// 彻底绕开。所以没给 --uid 时先用 ProbeDetector 扫一遍，把 uid 钉进所有 pyocd 命令。
//
// 退出码：0 命中 main（主流程）/ 模式成功；2 server 起不来；3 gdb 超时；
//         4 没命中断点；5 参数错误

#include "error_codes.h"
#include "debug_probe_internal.h"
#include "debugserver/debug_server_supervisor.h"
#include "probe/probe_detector.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTcpSocket>
#include <QTemporaryFile>
#include <QTextStream>
#include <QThread>
#include <QTimer>

using namespace McuPack::Infra;

namespace {

QStringList splitBySemicolon(const QString &s)
{
    QStringList parts;
    for (const QString &p : s.split(QLatin1Char(';'), Qt::SkipEmptyParts))
        parts << p.trimmed();
    return parts;
}

// 连上就立刻断开：QEMU 的 gdbstub 一次只服务一个连接，我们只是"探一下门在不在"。
bool portAcceptsConnections(int port, int waitMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < waitMs) {
        QTcpSocket probe;
        probe.connectToHost(QStringLiteral("127.0.0.1"), static_cast<quint16>(port));
        if (probe.waitForConnected(200)) {
            probe.abort();
            QThread::msleep(120);   // 让 server 把上一个连接放掉，gdb 随后才好连
            return true;
        }
        QThread::msleep(150);
    }
    return false;
}

// "0x08040000" / "08040000" → 地址；认不出返回 false
bool parseAddressHex(const QString &text, quint32 *address)
{
    QString t = text.trimmed().toLower();
    if (t.startsWith(QLatin1String("0x")))
        t.remove(0, 2);
    if (t.isEmpty())
        return false;
    bool ok = false;
    const quint64 v = t.toULongLong(&ok, 16);
    if (!ok || v == 0 || v > 0xFFFFFFFFull)
        return false;
    *address = static_cast<quint32>(v);
    return true;
}

// gcc 在 <toolRoot>/sdk/gcc-x.y/bin，gdb 在同级 bin：上溯三级到 toolRoot
QString toolRootForGdb(const QString &gdbPath)
{
    if (gdbPath.isEmpty())
        return QString();
    return QDir(QFileInfo(gdbPath).absolutePath() + QStringLiteral("/../../..")).absolutePath();
}

// 跑一条探针进程并把输出按行透出（OTA 烧镜像 / pyOCD 预擦除共用口径）
int runProbeProcess(const QString &exe, const QStringList &args, int timeoutMs)
{
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments(args);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.setProcessEnvironment(debugServerProcessEnvironment());
    proc.start();
    if (!proc.waitForStarted(5000)) {
        out() << "[probe] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E061"))
              << "起不来：" << proc.errorString() << Qt::endl;
        return 2;
    }
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(2000);
        out() << "[probe] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E061"))
              << (timeoutMs / 1000) << " 秒内没结束（探针没连上/器件选错？）" << Qt::endl;
        return 2;
    }
    for (const QString &line : decodeProcessOutput(proc.readAllStandardOutput())
                                  .split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            out() << "[probe] " << line << Qt::endl;
    }
    if (proc.exitCode() != 0) {
        out() << "[probe] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E060"))
              << "退出码 " << proc.exitCode() << "，烧写失败" << Qt::endl;
        return 2;
    }
    return 0;
}

// v2.56 M70-③：OTA 烧镜像到指定地址（不起 gdb server，探针进程单发单收）
int runFlashImageMode(DebugBackend backend, const QString &targetName, const QString &packPath,
                      const QString &probeKind, const QString &uidOption, const QString &gdbPath,
                      const QString &binPath, quint32 address, int timeoutSec, int speedKhz)
{
    const QString toolRoot = toolRootForGdb(gdbPath);
    const QString gdbDir = gdbPath.isEmpty() ? QString()
                                             : QFileInfo(gdbPath).absolutePath();
    QString uid = uidOption;
    if (backend == DebugBackend::PyOcd) {
        // 与 gdbserver 主路径同一套通用探针匹配（uid 漂移自适应/多探针唯一化/假条目过滤）
        const ProbeUidResolution res = resolvePyOcdProbeUid(uid, toolRoot);
        if (!res.note.isEmpty())
            out() << "[probe] " << res.note << Qt::endl;
        if (res.uid.isEmpty() && !res.passThrough)
            return 2;
        uid = res.uid;
        if (!uid.isEmpty())
            out() << "[probe] pyOCD uid: " << uid << Qt::endl;
    }

    QString exe;
    QStringList probeArgs;
    if (backend == DebugBackend::JLink) {
        // commander 不是 GDB server：JLink.exe 走 -CommandFile 脚本
        exe = resolveJlinkCommanderExecutable(gdbDir, toolRoot);
        if (exe.isEmpty()) {
            out() << "没找到 J-Link commander（" << jlinkCommanderExecutableNames().join('/')
                  << "）——用 --gdb 指到同套装目录，或把它放进 PATH" << Qt::endl;
            return 2;
        }
        QTemporaryFile cmdFile(QDir::temp().filePath(QStringLiteral("mcupack_ota_XXXXXX.jlink")));
        if (!cmdFile.open()) {
            out() << "写 commander 临时脚本失败：" << cmdFile.errorString() << Qt::endl;
            return 2;
        }
        // QTemporaryFile 在本分支作用域内存活，进程结束（脚本已被读完）才析构删除
        const QString cmdPath = QFileInfo(cmdFile).absoluteFilePath();
        QString cmdError;
        const QStringList jlinkCmds = buildJlinkFlashCommands(
            QDir::toNativeSeparators(binPath), address, &cmdError);
        if (jlinkCmds.isEmpty()) {
            out() << "路径无法安全写进 commander 脚本：" << cmdError << Qt::endl;
            return 5;
        }
        cmdFile.write(jlinkCmds.join(QLatin1Char('\n')).toLatin1());
        cmdFile.close();
        probeArgs = buildJlinkCommanderArguments(targetName, cmdPath, speedKhz);
        out() << "[ota] " << exe << ' ' << probeArgs.join(QLatin1Char(' ')) << Qt::endl;
        out() << "[ota] commander 脚本: " << cmdPath << Qt::endl;
        const int rc = runProbeProcess(exe, probeArgs, qMax(120000, timeoutSec * 4000));
        if (rc != 0)
            return rc;
    } else {
        exe = resolveDebugServerExecutable(backend, gdbDir, toolRoot);
        if (exe.isEmpty()) {
            out() << "没找到调试后端可执行文件（"
                  << debugServerExecutableNames(backend).join('/') << "）" << Qt::endl;
            return 2;
        }
        if (backend == DebugBackend::PyOcd) {
            probeArgs = buildPyocdFlashArguments(targetName, packPath, uid, binPath, address);
        } else {
            QString err;
            probeArgs = buildOpenocdFlashArguments(targetName, probeKind, uid, binPath, address,
                                                   &err);
            if (probeArgs.isEmpty()) {
                out() << "参数不成立：" << err << Qt::endl;
                return 5;
            }
        }
        out() << "[ota] " << exe << ' ' << probeArgs.join(QLatin1Char(' ')) << Qt::endl;
        const int rc = runProbeProcess(exe, probeArgs, qMax(120000, timeoutSec * 4000));
        if (rc != 0)
            return rc;
    }
    out() << "[ota] 镜像/记录已烧入并校验通过："
          << QStringLiteral("0x%1").arg(address, 8, 16, QLatin1Char('0')) << Qt::endl;
    return 0;
}

// ---------------------------------------------------------------- M2 main 分相（v2.106）
// main 原来 492 行。按自然分相拆：parseArguments（参数解析）/ runFlashImageEntry
//（OTA 烧镜像分诊）/ buildServerPlan（server 计划构建）/ waitServerReady（等就绪，
// 原 lambda 提升）/ runReadMemoryFlow（读内存流）/ prepareGdbOptions（gdb 选项 +
// 全芯片擦除）/ runGdbFlashSession（gdb 会话与判据）。正文逐字保持原实现。

static int runFlashImageEntry(const ProbeOptions &o, DebugBackend backend)
{
    const QString &flashImage = o.flashImage;
    const QString &flashAddressText = o.flashAddressText;
    const QString &targetName = o.targetName;
    const QString &gdbPath = o.gdbPath;
    const QString &packPath = o.packPath;
    const QString &probeKind = o.probeKind;
    const QString &uidOption = o.uidOption;
    const int timeoutSec = o.timeoutSec;
    const int speedKhz = o.speedKhz;

    quint32 address = 0;
    if (!parseAddressHex(flashAddressText, &address)) {
        out() << "--flash-image 必须配一个合法的 --address 0xADDR（槽基址），收到："
              << flashAddressText << Qt::endl;
        return 5;
    }
    if (targetName.isEmpty()) {
        out() << "--target 必填（器件名，mcu_project.json 的 device.name）" << Qt::endl;
        return 5;
    }
    if (!QFileInfo::exists(flashImage)) {
        out() << "镜像不存在：" << flashImage << Qt::endl;
        return 5;
    }
    if (!gdbPath.isEmpty() && !QFileInfo::exists(gdbPath)) {
        out() << "gdb 不存在：" << gdbPath << Qt::endl;
        return 5;
    }
    return runFlashImageMode(backend, targetName, packPath, probeKind, uidOption, gdbPath,
                             flashImage, address, timeoutSec, speedKhz);
}


static int buildServerPlan(const ProbeOptions &o, DebugBackend backend, DebugServerPlan *planOut)
{
    const QString &serverExe = o.serverExe;
    const QString &serverArgs = o.serverArgs;
    const QString &gdbPath = o.gdbPath;
    const QString &uidOption = o.uidOption;
    const QString &targetName = o.targetName;
    const QString &packPath = o.packPath;
    const QString &probeKind = o.probeKind;
    const QString &connectMode = o.connectMode;
    const int port = o.port;
    const int timeoutSec = o.timeoutSec;
    const int speedKhz = o.speedKhz;

    DebugServerPlan plan;

    if (!serverExe.isEmpty()) {
        // 自定义 server（QEMU 冒烟）：命令行原样传，不让 buildDebugServerPlan 插手
        plan.backend = backend;
        plan.executable = serverExe;
        plan.arguments = splitBySemicolon(serverArgs);
        plan.gdbPort = port;
        plan.customCommandLine = true;
        plan.readyTimeoutMs = qMax(3000, timeoutSec * 1000 / 2);
    } else {
        // 没给 --server：gdb 同目录优先（同套装原则，§7.1 铁律 1），再 <toolRoot>/sdk/<tool>，
        // 最后 PATH —— 与诊断/探针共用 resolveDebugServerExecutable，别再各写一份（v2.37）。
        const QString gdbDir = QFileInfo(gdbPath).absolutePath();
        const QString toolRoot = toolRootForGdb(gdbPath);

        // pyOCD 通用探针匹配（2026-11-21）：uid 漂移自适应 + 多探针唯一化 +
        // 假条目过滤（见 Infra::resolvePyOcdProbeUid）。配置 uid 解析不出唯一
        // 结论时直接退出，不让 pyocd 拿着匹配不上的 uid 永远挂着等。
        // 无 uid 时扫一遍探针把 uid 钉死的老行为保留在 resolver 里
        //（GBK 探针表崩溃的根因绕开依旧成立：带 uid 的命令不打印探针表）。
        QString uid = uidOption;
        if (backend == DebugBackend::PyOcd) {
            const ProbeUidResolution res = resolvePyOcdProbeUid(uid, toolRoot);
            if (!res.note.isEmpty())
                out() << "[probe] " << res.note << Qt::endl;
            if (res.uid.isEmpty() && !res.passThrough)
                return 2;
            uid = res.uid;
            if (!uid.isEmpty() && uid != uidOption)
                out() << "[probe] 实际使用探针 uid: " << uid << Qt::endl;
        }

        DebugServerRequest req;
        req.backend = backend;
        req.executable = resolveDebugServerExecutable(backend, gdbDir, toolRoot);
        req.targetName = targetName;
        req.packPath = packPath;
        req.gdbPort = port;
        req.freezeWatchdog = true;
        req.probeKind = probeKind;
        req.probeUid = uid;
        req.speedKhz = speedKhz;
        req.connectMode = connectMode;
        plan = buildDebugServerPlan(req);
    }
    // v2.153：ready 窗口随 --timeout 缩放并兜到 15s——真机：200kHz 探针初始化 14s+
    // 报 E033；readyTimeoutMs 原先只在自定义 server 分支设置（--timeout 影响不到）。
    plan.readyTimeoutMs = qMax(15000, timeoutSec * 1000 / 2);
    *planOut = plan;
    return 0;
}


// server 起来并等到 listening（读内存模式与烧录调试主流程共用，v2.56 收拢）。
// 返回 readyPort（0 = 没等到，原因经 err 带出）；sup 的 stop 由析构兜底。
static int waitServerReady(DebugServerSupervisor &sup, const DebugServerPlan &plan,
                           int warmupMs, QString *err)
{
    QString serverError;
    int readyPort = 0;
    QEventLoop loop;
    QObject::connect(&sup, &DebugServerSupervisor::ready, &loop, [&](int p) {
        readyPort = p;
        loop.quit();
    });
    QObject::connect(&sup, &DebugServerSupervisor::failed, &loop, [&](const QString &r) {
        serverError = r;
        loop.quit();
    });
    QTimer::singleShot(plan.readyTimeoutMs + 2000, &loop, &QEventLoop::quit);

    out() << "[server] " << plan.executable << ' ' << plan.arguments.join(QLatin1Char(' '))
          << Qt::endl;
    if (!sup.start(plan)) {
        out() << "[server] 起不来：" << sup.lastError() << Qt::endl;
        if (err)
            *err = sup.lastError();
        return 0;
    }
    if (plan.customCommandLine) {
        // QEMU 之类不打印 "listening on port"，所以改成真的去连一次：
        // 连上才算 ready。进程中途死了就连不上，会走下面的失败分支 ——
        // 原来这里是无条件 sleep 完就报 ready，进程崩了照样"就绪"（v2.27 修掉）。
        // 窗口不能只有 warmup：QEMU 这类进程从 exec 到 listen 常要 1~2 s。
        // 探测是"真去连一次"，所以给足窗口也不会假装就绪 —— 连不上就诚实报失败。
        // 下限 10 s：JLinkGDBServerCL 从启动到开端口实测要 5~8 s（USB 初始化慢），
        // 3 s 下限会让 jlink 后端一律误报"端口连不上"。
        const int probeMs = qMax(10000, warmupMs);
        out() << "[server] 自定义命令行：端口探测（最多 " << probeMs << " ms）" << Qt::endl;
        if (!portAcceptsConnections(plan.gdbPort, probeMs)) {
            serverError = QStringLiteral("自定义 server 的端口 %1 在 %2 ms 内连不上")
                              .arg(plan.gdbPort)
                              .arg(probeMs);
            readyPort = 0;
        } else {
            readyPort = plan.gdbPort;
        }
    } else {
        loop.exec();
    }
    if (readyPort <= 0) {
        // v2.91 M28：server 未就绪复用已登记的 MCU-E033（调试服务器未能就绪）
        out() << "[server] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E033"))
              << "没等到 listening："
              << (serverError.isEmpty() ? QStringLiteral("超时") : serverError) << Qt::endl;
        for (const QString &line : sup.recentLog())
            out() << "  | " << line << Qt::endl;
        if (err)
            *err = serverError;
        return 0;
    }
    out() << "[server] ready on " << readyPort << Qt::endl;
    return readyPort;
}


static int runReadMemoryFlow(DebugServerSupervisor &sup, const DebugServerPlan &plan,
                             const ProbeOptions &o)
{
    const QString &gdbPath = o.gdbPath;
    const QString &readMemoryText = o.readMemoryText;
    const QString &readOut = o.readOut;
    const int readLength = o.readLength;
    const int timeoutSec = o.timeoutSec;

    QString serverError;
    const int readyPort = waitServerReady(sup, plan, o.warmupMs, &serverError);
    if (readyPort <= 0)
        return 2;
    // gdb batch：连接后 dump binary memory 落文件，退出码 + 文件尺寸双关把守
    quint32 address = 0;
    if (!parseAddressHex(readMemoryText, &address)) {
        out() << "--read-memory 不是合法地址：" << readMemoryText << Qt::endl;
        sup.stop();
        return 5;
    }
    const QStringList gdbArgs{
        QStringLiteral("-batch"), QStringLiteral("-nx"),
        QStringLiteral("-ex"), QStringLiteral("set confirm off"),
        QStringLiteral("-ex"), QStringLiteral("set pagination off"),
        // v2.117 真机：读 SCB/外设区时 pyOCD 默认 memory map 外地址会被 gdb 拒绝
        QStringLiteral("-ex"), QStringLiteral("set mem inaccessible-by-default off"),
        QStringLiteral("-ex"),
        QStringLiteral("target extended-remote localhost:%1").arg(readyPort),
        QStringLiteral("-ex"),
        QStringLiteral("dump binary memory %1 0x%2 0x%3")
            .arg(QDir::toNativeSeparators(readOut))
            .arg(address, 8, 16, QLatin1Char('0'))
            .arg(quint64(address) + quint64(readLength), 8, 16, QLatin1Char('0'))};
    QProcess gdb;
    gdb.setProcessChannelMode(QProcess::MergedChannels);
    gdb.setProgram(gdbPath);
    gdb.setArguments(gdbArgs);
    const int timeoutMs = qMax(5, timeoutSec) * 1000;
    gdb.start();
    if (!gdb.waitForStarted(5000)) {
        out() << "[gdb] 起不来：" << gdb.errorString() << Qt::endl;
        sup.stop();
        return 2;
    }
    const bool finished = gdb.waitForFinished(timeoutMs);
    const QString gdbOut = decodeProcessOutput(gdb.readAllStandardOutput());
    for (const QString &line : gdbOut.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            out() << "[gdb] " << line << Qt::endl;
    }
    if (!finished) {
        gdb.kill();
        gdb.waitForFinished(2000);
        out() << "[gdb] " << timeoutMs << " ms 内没结束（目标没连上？）" << Qt::endl;
        sup.stop();
        return 3;
    }
    sup.stop();
    const QFileInfo dumped(readOut);
    if (gdb.exitCode() != 0 || !dumped.exists()
        || dumped.size() != quint64(readLength)) {
        out() << "[read] 读内存失败（退出码 " << gdb.exitCode() << "，落盘 "
              << (dumped.exists() ? QString::number(dumped.size()) : QStringLiteral("无"))
              << " / 期望 " << readLength << " 字节）" << Qt::endl;
        return 2;
    }
    out() << "[read] 已读出 " << readLength << " 字节 → " << readOut << Qt::endl;
    return 0;
}

// v2.116（M3 Fault 解码）：等 server ready 后转给 debug_probe_fault TU 做
// gdb dump + SCB 解码（那段 ~80 行搬出本文件以守住 800 行 files 基线）。
static int runDecodeFaultFlow(DebugServerSupervisor &sup, const DebugServerPlan &plan,
                              const ProbeOptions &o)
{
    QString serverError;
    const int readyPort = waitServerReady(sup, plan, o.warmupMs, &serverError);
    if (readyPort <= 0)
        return 2;
    return dumpAndDecodeFault(sup, o.gdbPath, readyPort, o.timeoutSec);
}


static int prepareGdbOptions(const ProbeOptions &o, DebugBackend backend,
                            const DebugServerPlan &plan, GdbSessionOptions *result)
{
    const QString &elfPath = o.elfPath;
    const QString &backendName = o.backendName;
    const QString &resetType = o.resetType;
    const QString &targetName = o.targetName;
    const QString &packPath = o.packPath;
    const bool noMonitor = o.noMonitor;
    const bool noLoad = o.noLoad;
    const bool verify = o.verify;
    const bool runAfterFlash = o.runAfterFlash;
    const bool eraseChip = o.eraseChip;
    const bool attachOnly = o.attachOnly;
    const int port = o.port;

    GdbSessionOptions gdbOptions;
    gdbOptions.elfPath = elfPath;
    gdbOptions.gdbPort = port;
    gdbOptions.useExtendedRemote = true;
    gdbOptions.attachOnly = attachOnly;
    // v2.120（M3 attach CLI 链）：attach 不动目标——load/复位/擦除/verify 一律不发。
    // infra 的 buildGdbArguments 已有 attachOnly 截断（与 F5 对称），这里再短路
    // 一层，避免 pyocd erase 那条**进程级**命令绕过 gdb 截断真擦了目标。
    if (attachOnly) {
        out() << "[attach] 仅连接已运行目标：不下载/不复位/不擦除/不停 main" << Qt::endl;
        gdbOptions.monitorCommand.clear();
        gdbOptions.loadImage = false;
        gdbOptions.verifySections = false;
    } else {
        gdbOptions.monitorCommand = noMonitor ? QString() : debugMonitorResetCommand(backend);
        gdbOptions.loadImage = !noLoad;
        gdbOptions.verifySections = verify;
    }
    // v2.48 M63-①②：复位类型配置 + 烧完复位运行
    // v2.120：attach 时复位类型命令（monitor RSetType / reset_config）也属改变目标，
    // 一并清空；runAfterFlash 互斥（startMode=attach 时已归一，这里再兜底）。
    gdbOptions.preCommands = attachOnly ? QStringList() : debugResetTypeCommands(backend, resetType);
    gdbOptions.runAfterFlash = attachOnly ? false : runAfterFlash;
    gdbOptions.resetRunCommands = gdbOptions.runAfterFlash ? debugResetRunCommands(backend) : QStringList();
    if (gdbOptions.runAfterFlash)  // v2.121：用归一值，attach 下不再误报复位运行
        out() << "[run] 烧录完成后复位运行（不停 main 断点）" << Qt::endl;
    if (!gdbOptions.preCommands.isEmpty())
        out() << "[reset-type] " << resetType << " -> "
              << gdbOptions.preCommands.join(QLatin1Char(' ')) << Qt::endl;
    else if (!resetType.isEmpty() && resetType != QLatin1String("auto"))
        out() << "[reset-type] 后端 " << backendName
              << " 无复位类型等价，已忽略（仅 J-Link/OpenOCD 生效）" << Qt::endl;

    // 全芯片擦除（eraseMode=chip，Keil "Erase Full Chip" 对标）：pyOCD 的 gdbserver
    // 没有 erase monitor 命令 → 起 gdbserver 之前先跑一个 pyocd erase --chip 进程；
    // J-Link/OpenOCD 在 gdb 会话里发 monitor 方言命令（见 debugGdbEraseChipCommands）。
    QStringList eraseCommands;
    QStringList pyocdEraseArgs;
    // v2.120：attach 时整段跳过（!attachOnly 守卫）——pyocd erase 是进程级命令，
    // 不在 gdb 的 attachOnly 截断范围内，不拦会真擦了正在运行的目标。
    if (!attachOnly && eraseChip && backend == DebugBackend::PyOcd) {
        if (plan.customCommandLine) {
            out() << "[erase] 自定义 server 场景没有 pyOCD 可执行文件，全芯片擦除已跳过" << Qt::endl;
        } else {
            // plan.executable 就是 pyocd.exe：gdbserver 是它的子命令，erase 也是
            pyocdEraseArgs = buildPyocdEraseArguments(targetName, packPath, plan.probeUid);
        }
    } else if (!attachOnly && eraseChip) {
        eraseCommands = debugGdbEraseChipCommands(backend, targetName);
        if (eraseCommands.isEmpty())
            out() << "[erase] 器件 " << targetName << " 认不出 flash 驱动，回退区域擦除" << Qt::endl;
    }
    gdbOptions.eraseCommands = eraseCommands;

    if (!pyocdEraseArgs.isEmpty()) {
        out() << "[erase] " << plan.executable << ' ' << pyocdEraseArgs.join(QLatin1Char(' '))
              << Qt::endl;
        QProcess eraseProc;
        eraseProc.setProgram(plan.executable);
        eraseProc.setArguments(pyocdEraseArgs);
        eraseProc.setProcessChannelMode(QProcess::MergedChannels);
        eraseProc.setProcessEnvironment(debugServerProcessEnvironment());
        eraseProc.start();
        // 512K flash 的整片擦除在慢速 SWD 下可能要几十秒，给足窗口
        if (!eraseProc.waitForStarted(5000)) {
            out() << "[erase] 起不来：" << eraseProc.errorString() << Qt::endl;
            return 2;
        }
        if (!eraseProc.waitForFinished(120000)) {
            eraseProc.kill();
            eraseProc.waitForFinished(2000);
            out() << "[erase] 120 秒内没结束（探针没连上/器件选错？）" << Qt::endl;
            return 2;
        }
        for (const QString &line : decodeProcessOutput(eraseProc.readAllStandardOutput())
                                      .split(QLatin1Char('\n'))) {
            if (!line.trimmed().isEmpty())
                out() << "[erase] " << line << Qt::endl;
        }
        if (eraseProc.exitCode() != 0) {
            out() << "[erase] pyocd erase --chip 失败（退出码 " << eraseProc.exitCode() << "）"
                  << Qt::endl;
            return 2;
        }
        out() << "[erase] 全芯片擦除完成" << Qt::endl;
    }
    *result = gdbOptions;
    return 0;
}


static int runGdbFlashSession(DebugServerSupervisor &sup, const ProbeOptions &o,
                              GdbSessionOptions gdbOptions, int readyPort)
{
    const QString &gdbPath = o.gdbPath;
    const bool runAfterFlash = o.runAfterFlash;
    const bool attachOnly = gdbOptions.attachOnly;   // v2.120
    const int timeoutSec = o.timeoutSec;

    QProcess gdb;
    gdb.setProcessChannelMode(QProcess::MergedChannels);
    gdb.setProgram(gdbPath);
    gdbOptions.gdbPort = readyPort;   // ← 顺延后的真实端口，别再拿用户填的那个
    gdb.setArguments(buildGdbArguments(gdbOptions));

    // v2.67（评审 A2 / P0）：--run 时 gdb -batch 的 `continue` 不会返回，等满
    // --timeout（默认 30 s）是白等；旧实现把超时一律判成失败 → return 3，
    // 下面的成功分支成了死代码。改用短窗口攒输出，成败只认 load/verify 证据。
    // v2.153：--run 走 waitGdbSessionWindow（load 完成 +2s 提前收口，窗口含
    // kGdbLoadSessionBudgetMs 烧录预算）；停 main 会话 gdb 自会退出，plain
    // waitForFinished + load 预算即可（500kHz 下 load 112 秒的教训见 internal.h）。
    const int baseWindowMs = runAfterFlash ? flashRunGdbWaitMs(timeoutSec)
                                           : qMax(5, timeoutSec) * 1000;
    gdb.start();
    if (!gdb.waitForStarted(5000)) {
        out() << "[gdb] 起不来：" << gdb.errorString() << Qt::endl;
        sup.stop();
        return 2;
    }
    QByteArray gdbRaw;
    const bool finished = runAfterFlash
        ? waitGdbSessionWindow(gdb, baseWindowMs, gdbOptions.loadImage, &gdbRaw)
        : gdb.waitForFinished(baseWindowMs
                              + (gdbOptions.loadImage ? kGdbLoadSessionBudgetMs : 0));
    if (!finished) {
        // 复位运行时这是预期（目标在跑，gdb 停在 continue）；先收掉进程再读，
        // 否则 kill 之前到达的最后一批 stdout 会丢，判据会误落成 NoEvidence。
        gdb.kill();
        gdb.waitForFinished(2000);
    }
    gdbRaw.append(gdb.readAllStandardOutput());
    const QString gdbOut = decodeProcessOutput(gdbRaw);
    for (const QString &line : gdbOut.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            out() << "[gdb] " << line << Qt::endl;
    }
    if (!finished && !runAfterFlash && !attachOnly) {
        out() << "[gdb] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E062"))
              << baseWindowMs + (gdbOptions.loadImage ? kGdbLoadSessionBudgetMs : 0)
              << " ms 内没结束（gdb 会话未收尾？）" << Qt::endl;
        sup.stop();
        return 3;
    }

    // v2.153：continue 竞态兜底。真机复现：load 之后的首个 continue 偶发被
    // pyOCD gdbserver 的陈旧停止事件吞掉（gdb 收到一次信号停、PC 落 SRAM、
    // 固件没跑起来），同序列重跑又自愈 → 纯竞态。会话干净收尾 + 无断点命中 +
    // PC 落 SRAM 三件套成立时，跳过 load 重连重试一次。判据在 infra 纯函数
    // debugStopMainNeedsContinueRetry（离线可断言），兜底动作在
    // debug_probe_flashsession TU（files/functions 双基线，搬迁先例 v2.113/v2.116）。
    QString combinedOut = gdbOut;
    if (!runAfterFlash && !attachOnly && finished
        && debugStopMainNeedsContinueRetry(gdbOut, gdbOptions.loadImage)) {
        combinedOut += QLatin1Char('\n')
                       + runBreakMainContinueRetry(gdb, gdbOptions, timeoutSec);
    }

    sup.stop();

    // v2.120（M3 attach CLI 链）：attach 与 runAfterFlash 共用 evaluateFlashRun
    // 证据判据（attach 的 loadImage=false，正好只查连接+失败标记、不要 load 证据），
    // 只是成功文案不同——attach 不发 break main/continue，不能用"断点命中"判成败。
    // 命中判据：gdb 在断点处会打印 "Breakpoint 1, main () at ..."
    // v2.153：判据改吃合并输出（首会话 + 可能的重试会话）。
    const bool hit = combinedOut.contains(QStringLiteral("Breakpoint 1, "))
                     || combinedOut.contains(QStringLiteral("Breakpoint 1, main"));
    if (runAfterFlash || attachOnly) {
        // A2：不靠"gdb 正常退出"判成败，只看输出证据（attach/ru n共用）。
        const FlashRunEvidence evidence = evaluateFlashRun(gdbOut, gdbOptions.loadImage);
        if (evidence.verdict != FlashRunVerdict::Succeeded) {
            // v2.91 M28：Failed（输出含失败标记）挂 E060，NoEvidence（证据不足）
            // 挂 E063——两种判定语义不同，不能混同一个码
            out() << "[result] "
                  << (evidence.verdict == FlashRunVerdict::Failed
                          ? McuPack::Domain::errorTag(QStringLiteral("MCU-E060"))
                          : McuPack::Domain::errorTag(QStringLiteral("MCU-E063")))
                  << (attachOnly ? "仅连接未完成：" : "复位运行未完成：")
                  << evidence.reason << Qt::endl;
            return evidence.verdict == FlashRunVerdict::Failed ? 2 : 3;
        }
        out() << (attachOnly ? "[result] 已连接到运行中的目标（未下载/未复位/未停 main），server 已回收"
                             : "[result] 烧录完成，已复位运行（load/verify 证据齐全），server 已回收")
              << Qt::endl;
        return 0;
    }
    // v2.153：--verify 失败拦在断点命中之前（真机：MIS-MATCHED 被静默吞掉，形同虚设）。
    if (!runAfterFlash && !attachOnly && gdbOptions.verifySections && combinedOut.contains(QStringLiteral("mis-match"), Qt::CaseInsensitive)) {
        out() << "[result] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E060"))
              << "compare-sections 校验不一致（可降 --speed 或检查接线后重试）" << Qt::endl;
        return 2;
    }
    if (!hit) {
        out() << "[result] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E062"))
              << "没看到断点命中（退出码 " << gdb.exitCode() << "）" << Qt::endl;
        return 4;
    }
    out() << "[result] 命中断点 main，server 已回收" << Qt::endl;
    return 0;
}

} // namespace

// v2.113：out()/usage() 提到全局供 args TU 共用（函数体逐字）
QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}

void usage()
{
    out() << "mcupack_debug --elf <elf> --gdb <gdb> --target <device>\n"
          << "  [--backend pyocd|jlink|openocd] [--probe-kind cmsis-dap|stlink|jlink]\n"
          << "  [--pack <pack>] [--port 3333] [--uid <sn>]\n"
          << "  [--server <exe> --server-args \"a;b;c\"] [--no-monitor] [--no-load]\n"
          << "  [--verify] [--erase sector|chip] [--run] [--reset-type auto|hw|sysresetreq|core|vectreset]\n"
          << "  [--speed <kHz>] [--connect auto|under-reset|pre-reset] [--timeout 30] [--dry-run]\n"
          << "      --speed 0=后端默认(1..12000)  --connect 空/auto=后端默认（仅 pyOCD 生效）\n"
          << "      --attach  仅连接已运行目标：不下载/不复位/不擦除/不停 main（对应 startMode=attach）\n"
          << "OTA（v2.56，与主流程互斥）：\n"
          << "  --flash-image <bin> --address 0xADDR      探针直写指定地址并 verify\n"
          << "  --read-memory 0xADDR --length N --out F   server+gdb 读一段内存\n"
          << "  --decode-fault                            读 SCB 0xE000ED28 20B 解码 HardFault\n"
          << Qt::endl;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    ProbeOptions opts;
    const QStringList args = app.arguments().mid(1);
    const int parsed = parseArguments(args, &opts);
    if (parsed != 0)
        return parsed;

    // ── v2.56 M70-③：OTA 模式分诊（与烧录调试主流程互斥）────────────────────────
    const bool flashMode = !opts.flashImage.isEmpty();
    const bool readMode = !opts.readMemoryText.isEmpty();
    const bool faultMode = opts.decodeFault;   // v2.116 M3
    if ((flashMode ? 1 : 0) + (readMode ? 1 : 0) + (faultMode ? 1 : 0) > 1) {
        out() << "--flash-image / --read-memory / --decode-fault 不能同时使用" << Qt::endl;
        return 5;
    }
    const DebugBackend backend = debugBackendFromName(opts.backendName);
    if (flashMode)
        return runFlashImageEntry(opts, backend);

    // 模式完备性校验（gdb 存在性 + 各模式必填项）：v2.146（A5）抽到
    // debug_probe_args.cpp——main.cpp 贴着 800 行 files 基线，统一出口收敛
    // 触发"新增超限必须先拆再合"（函数体逐字搬迁，口径零变化）。
    const int validated = validateModeOptions(opts);
    if (validated != 0)
        return validated;

    DebugServerPlan plan;
    const int planRc = buildServerPlan(opts, backend, &plan);
    if (planRc != 0)
        return planRc;
    if (!plan.isValid()) {
        out() << "参数不成立：" << plan.error << Qt::endl;
        return 5;
    }

    DebugServerSupervisor sup;
    int rc = 0;
    if (faultMode) {
        rc = runDecodeFaultFlow(sup, plan, opts);
    } else if (readMode) {
        rc = runReadMemoryFlow(sup, plan, opts);
    } else {
        // 注意：这里只能用"希望端口"做 dry-run；真正跑的时候必须换成 server 实际 listen 的端口，
        // 见 waitServerReady 返回的 readyPort（v2.27 修的就是这条：原来 port 从头到尾没被
        // ready 覆盖过）。
        GdbSessionOptions gdbOptions;
        const int prep = prepareGdbOptions(opts, backend, plan, &gdbOptions);
        if (prep != 0) {
            rc = prep;
        } else if (opts.dryRun) {
            out() << "[server] " << plan.executable << ' ' << plan.arguments.join(QLatin1Char(' ')) << Qt::endl;
            if (!gdbOptions.eraseCommands.isEmpty())
                out() << "[erase] " << gdbOptions.eraseCommands.join(QLatin1Char(' ')) << Qt::endl;
            out() << "[gdb] " << opts.gdbPath << ' ' << buildGdbArguments(gdbOptions).join(QLatin1Char(' '))
                  << Qt::endl;
            rc = 0;
        } else {
            QString serverError;
            const int readyPort = waitServerReady(sup, plan, opts.warmupMs, &serverError);
            rc = readyPort <= 0 ? 2 : runGdbFlashSession(sup, opts, gdbOptions, readyPort);
        }
    }
    // A5（v2.146）：stop() 已非阻塞，各分支的 sup.stop() 只是把进程挂进异步
    // 回收状态机。退出前显式收敛：waitForReaped 内部跑事件循环推进定时器，
    // 确认整棵子进程树死透再返回退出码（原先由同步 stop()/析构隐式保证）。
    sup.waitForReaped(10000);
    return rc;
}