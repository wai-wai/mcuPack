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
// pyOCD 带 --uid 的另一个理由：无 uid 的 pyocd 子命令会打印探针表，0.46 冻结版在
// GBK 控制台打尾部 ✔/✖ 时 UnicodeEncodeError 崩掉（退出码 1）。带 uid 就不打印表，
// 彻底绕开。所以没给 --uid 时先用 ProbeDetector 扫一遍，把 uid 钉进所有 pyocd 命令。
//
// 退出码：0 命中 main（主流程）/ 模式成功；2 server 起不来；3 gdb 超时；
//         4 没命中断点；5 参数错误

#include "error_codes.h"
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

QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}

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

void usage()
{
    out() << "mcupack_debug --elf <elf> --gdb <gdb> --target <device>\n"
          << "  [--backend pyocd|jlink|openocd] [--probe-kind cmsis-dap|stlink|jlink]\n"
          << "  [--pack <pack>] [--port 3333] [--uid <sn>]\n"
          << "  [--server <exe> --server-args \"a;b;c\"] [--no-monitor] [--no-load]\n"
          << "  [--verify] [--erase sector|chip] [--run] [--reset-type auto|hw|sysresetreq|core|vectreset]\n"
          << "  [--timeout 30] [--dry-run]\n"
          << "OTA（v2.56，与主流程互斥）：\n"
          << "  --flash-image <bin> --address 0xADDR      探针直写指定地址并 verify\n"
          << "  --read-memory 0xADDR --length N --out F   server+gdb 读一段内存\n"
          << Qt::endl;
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
                      const QString &binPath, quint32 address, int timeoutSec)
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
        probeArgs = buildJlinkCommanderArguments(targetName, cmdPath);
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

struct ProbeOptions
{
    QString elfPath;
    QString gdbPath;
    QString targetName;
    QString packPath;
    QString serverExe;
    QString serverArgs;
    QString backendName = QStringLiteral("pyocd");
    QString probeKind;
    QString uidOption;
    int port = 3333;
    int timeoutSec = 30;
    int warmupMs = 800;
    bool noMonitor = false;
    bool noLoad = false;
    bool verify = false;
    bool eraseChip = false;
    bool runAfterFlash = false;            // v2.48 M63-①
    QString resetType = QStringLiteral("auto");   // v2.48 M63-②
    bool dryRun = false;
    // v2.56 M70-③：OTA 两个独立模式（与主流程互斥）
    QString flashImage;
    QString flashAddressText;
    QString readMemoryText;
    QString readOut;
    int readLength = 0;
};

static int parseArguments(const QStringList &args, ProbeOptions *o)
{
    QString& elfPath = o->elfPath;
    QString& gdbPath = o->gdbPath;
    QString& targetName = o->targetName;
    QString& packPath = o->packPath;
    QString& serverExe = o->serverExe;
    QString& serverArgs = o->serverArgs;
    QString& backendName = o->backendName;
    QString& probeKind = o->probeKind;
    QString& uidOption = o->uidOption;
    int& port = o->port;
    int& timeoutSec = o->timeoutSec;
    int& warmupMs = o->warmupMs;
    bool& noMonitor = o->noMonitor;
    bool& noLoad = o->noLoad;
    bool& verify = o->verify;
    bool& eraseChip = o->eraseChip;
    bool& runAfterFlash = o->runAfterFlash;
    QString& resetType = o->resetType;
    bool& dryRun = o->dryRun;
    QString& flashImage = o->flashImage;
    QString& flashAddressText = o->flashAddressText;
    QString& readMemoryText = o->readMemoryText;
    QString& readOut = o->readOut;
    int& readLength = o->readLength;

    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        const auto next = [&]() -> QString { return (i + 1 < args.size()) ? args.at(++i) : QString(); };
        if (a == QLatin1String("--elf")) {
            elfPath = next();
        } else if (a == QLatin1String("--gdb")) {
            gdbPath = next();
        } else if (a == QLatin1String("--target")) {
            targetName = next();
        } else if (a == QLatin1String("--pack")) {
            packPath = next();
        } else if (a == QLatin1String("--backend")) {
            backendName = next();
        } else if (a == QLatin1String("--probe-kind")) {
            probeKind = next();   // OpenOCD 的 interface 选型：cmsis-dap / stlink / jlink
        } else if (a == QLatin1String("--uid")) {
            uidOption = next();   // D30：多探针钉死哪一块；pyOCD 空着会自动扫
        } else if (a == QLatin1String("--port")) {
            port = next().toInt();
        } else if (a == QLatin1String("--timeout")) {
            timeoutSec = next().toInt();
        } else if (a == QLatin1String("--warmup")) {
            warmupMs = next().toInt();
        } else if (a == QLatin1String("--server")) {
            serverExe = next();
        } else if (a == QLatin1String("--server-args")) {
            serverArgs = next();
        } else if (a == QLatin1String("--no-monitor")) {
            noMonitor = true;
        } else if (a == QLatin1String("--no-load")) {
            noLoad = true;
        } else if (a == QLatin1String("--verify")) {
            verify = true;
        } else if (a == QLatin1String("--run")) {
            // v2.48 M63-①：烧完复位运行（Keil "Reset and Run" 对标），不停 main 断点
            runAfterFlash = true;
        } else if (a == QLatin1String("--reset-type")) {
            // v2.48 M63-②：auto/hw/sysresetreq/core/vectreset（pyOCD 无等价，忽略并提示）
            resetType = next();
        } else if (a == QLatin1String("--erase")) {
            const QString mode = next();
            if (mode.compare(QLatin1String("chip"), Qt::CaseInsensitive) == 0)
                eraseChip = true;
            else if (mode.compare(QLatin1String("sector"), Qt::CaseInsensitive) == 0)
                eraseChip = false;
            else {
                out() << "--erase 只认 sector / chip：" << mode << Qt::endl;
                return 5;
            }
        } else if (a == QLatin1String("--dry-run")) {
            dryRun = true;
        } else if (a == QLatin1String("--flash-image")) {
            flashImage = next();
        } else if (a == QLatin1String("--address")) {
            flashAddressText = next();
        } else if (a == QLatin1String("--read-memory")) {
            readMemoryText = next();
        } else if (a == QLatin1String("--length")) {
            readLength = next().toInt();
        } else if (a == QLatin1String("--out")) {
            readOut = next();
        } else if (a == QLatin1String("--help") || a == QLatin1String("-h")) {
            usage();
            return 0;
        } else {
            out() << "未知参数：" << a << Qt::endl;
            usage();
            return 5;
        }
    }

    return 0;
}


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
                             flashImage, address, timeoutSec);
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
    const int port = o.port;
    const int timeoutSec = o.timeoutSec;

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
        plan = buildDebugServerPlan(req);
    }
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
    const int port = o.port;

    GdbSessionOptions gdbOptions;
    gdbOptions.elfPath = elfPath;
    gdbOptions.gdbPort = port;
    gdbOptions.useExtendedRemote = true;
    gdbOptions.monitorCommand = noMonitor ? QString() : debugMonitorResetCommand(backend);
    gdbOptions.loadImage = !noLoad;
    gdbOptions.verifySections = verify;
    // v2.48 M63-①②：复位类型配置 + 烧完复位运行
    gdbOptions.preCommands = debugResetTypeCommands(backend, resetType);
    gdbOptions.runAfterFlash = runAfterFlash;
    gdbOptions.resetRunCommands = runAfterFlash ? debugResetRunCommands(backend) : QStringList();
    if (runAfterFlash)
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
    if (eraseChip && backend == DebugBackend::PyOcd) {
        if (plan.customCommandLine) {
            out() << "[erase] 自定义 server 场景没有 pyOCD 可执行文件，全芯片擦除已跳过" << Qt::endl;
        } else {
            // plan.executable 就是 pyocd.exe：gdbserver 是它的子命令，erase 也是
            pyocdEraseArgs = buildPyocdEraseArguments(targetName, packPath, plan.probeUid);
        }
    } else if (eraseChip) {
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
    const int timeoutSec = o.timeoutSec;

    QProcess gdb;
    gdb.setProcessChannelMode(QProcess::MergedChannels);
    gdb.setProgram(gdbPath);
    gdbOptions.gdbPort = readyPort;   // ← 顺延后的真实端口，别再拿用户填的那个
    gdb.setArguments(buildGdbArguments(gdbOptions));

    // v2.67（评审 A2 / P0）：--run 时 gdb -batch 的 `continue` 不会返回，等满
    // --timeout（默认 30 s）是白等；旧实现把超时一律判成失败 → return 3，
    // 下面的成功分支成了死代码。改用短窗口攒输出，成败只认 load/verify 证据。
    const int timeoutMs = runAfterFlash ? flashRunGdbWaitMs(timeoutSec)
                                        : qMax(5, timeoutSec) * 1000;
    gdb.start();
    if (!gdb.waitForStarted(5000)) {
        out() << "[gdb] 起不来：" << gdb.errorString() << Qt::endl;
        sup.stop();
        return 2;
    }
    const bool finished = gdb.waitForFinished(timeoutMs);
    if (!finished) {
        // 复位运行时这是预期（目标在跑，gdb 停在 continue）；先收掉进程再读，
        // 否则 kill 之前到达的最后一批 stdout 会丢，判据会误落成 NoEvidence。
        gdb.kill();
        gdb.waitForFinished(2000);
    }
    const QString gdbOut = decodeProcessOutput(gdb.readAllStandardOutput());
    for (const QString &line : gdbOut.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            out() << "[gdb] " << line << Qt::endl;
    }
    if (!finished && !runAfterFlash) {
        out() << "[gdb] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E062"))
              << timeoutMs << " ms 内没结束（continue 没命中断点？）" << Qt::endl;
        sup.stop();
        return 3;
    }

    sup.stop();

    // 命中判据：gdb 在断点处会打印 "Breakpoint 1, main () at ..."
    const bool hit = gdbOut.contains(QStringLiteral("Breakpoint 1, "))
                     || gdbOut.contains(QStringLiteral("Breakpoint 1, main"));
    if (runAfterFlash) {
        // A2：不靠"gdb 正常退出"判成败（continue 后它根本不会退），只看输出证据。
        const FlashRunEvidence evidence = evaluateFlashRun(gdbOut, gdbOptions.loadImage);
        if (evidence.verdict != FlashRunVerdict::Succeeded) {
            // v2.91 M28：Failed（输出含失败标记）挂 E060，NoEvidence（证据不足）
            // 挂 E063——两种判定语义不同，不能混同一个码
            out() << "[result] "
                  << (evidence.verdict == FlashRunVerdict::Failed
                          ? McuPack::Domain::errorTag(QStringLiteral("MCU-E060"))
                          : McuPack::Domain::errorTag(QStringLiteral("MCU-E063")))
                  << "复位运行未完成：" << evidence.reason << Qt::endl;
            return evidence.verdict == FlashRunVerdict::Failed ? 2 : 3;
        }
        out() << "[result] 烧录完成，已复位运行（load/verify 证据齐全），server 已回收"
              << Qt::endl;
        return 0;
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
    if (flashMode && readMode) {
        out() << "--flash-image 与 --read-memory 不能同时使用" << Qt::endl;
        return 5;
    }
    const DebugBackend backend = debugBackendFromName(opts.backendName);
    if (flashMode)
        return runFlashImageEntry(opts, backend);

    if (opts.gdbPath.isEmpty()) {
        out() << "--gdb 必填" << Qt::endl;
        usage();
        return 5;
    }
    if (!QFileInfo::exists(opts.gdbPath)) {
        out() << "gdb 不存在：" << opts.gdbPath << Qt::endl;
        return 5;
    }
    if (readMode) {
        if (opts.readOut.isEmpty() || opts.readLength <= 0) {
            out() << "--read-memory 必须配 --out <file> 与 --length <字节数>" << Qt::endl;
            return 5;
        }
        if (!opts.serverExe.isEmpty()) {
            out() << "--read-memory 不支持 --server（读运行期表走常规三后端）" << Qt::endl;
            return 5;
        }
        if (opts.targetName.isEmpty()) {
            out() << "--target 必填（器件名，mcu_project.json 的 device.name）" << Qt::endl;
            return 5;
        }
    } else {
        if (opts.elfPath.isEmpty()) {
            out() << "--elf 必填（--read-memory 模式不需要）" << Qt::endl;
            usage();
            return 5;
        }
        if (!QFileInfo::exists(opts.elfPath)) {
            out() << "elf 不存在：" << opts.elfPath << Qt::endl;
            return 5;
        }
    }

    DebugServerPlan plan;
    const int planRc = buildServerPlan(opts, backend, &plan);
    if (planRc != 0)
        return planRc;
    if (!plan.isValid()) {
        out() << "参数不成立：" << plan.error << Qt::endl;
        return 5;
    }

    DebugServerSupervisor sup;
    if (readMode)
        return runReadMemoryFlow(sup, plan, opts);

    // 注意：这里只能用"希望端口"做 dry-run；真正跑的时候必须换成 server 实际 listen 的端口，
    // 见 waitServerReady 返回的 readyPort（v2.27 修的就是这条：原来 port 从头到尾没被
    // ready 覆盖过）。
    GdbSessionOptions gdbOptions;
    const int prep = prepareGdbOptions(opts, backend, plan, &gdbOptions);
    if (prep != 0)
        return prep;

    if (opts.dryRun) {
        out() << "[server] " << plan.executable << ' ' << plan.arguments.join(QLatin1Char(' ')) << Qt::endl;
        if (!gdbOptions.eraseCommands.isEmpty())
            out() << "[erase] " << gdbOptions.eraseCommands.join(QLatin1Char(' ')) << Qt::endl;
        out() << "[gdb] " << opts.gdbPath << ' ' << buildGdbArguments(gdbOptions).join(QLatin1Char(' '))
              << Qt::endl;
        return 0;
    }

    QString serverError;
    const int readyPort = waitServerReady(sup, plan, opts.warmupMs, &serverError);
    if (readyPort <= 0)
        return 2;
    return runGdbFlashSession(sup, opts, gdbOptions, readyPort);
}