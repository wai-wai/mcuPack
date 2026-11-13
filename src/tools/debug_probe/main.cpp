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
//                 [--server <exe> --server-args "a;b;c"]   // 自定义 server（QEMU 冒烟用这个）
//                 [--no-monitor] [--no-load] [--timeout 30] [--dry-run]
//
// 退出码：0 命中 main / 2 server 起不来 / 3 gdb 超时 / 4 没命中断点 / 5 参数错误

#include "debugserver/debug_server_supervisor.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QProcess>
#include <QTcpSocket>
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
          << "  [--pack <pack>] [--port 3333]\n"
          << "  [--server <exe> --server-args \"a;b;c\"] [--no-monitor] [--no-load]\n"
          << "  [--timeout 30] [--dry-run]\n"
          << Qt::endl;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    QString elfPath;
    QString gdbPath;
    QString targetName;
    QString packPath;
    QString serverExe;
    QString serverArgs;
    QString backendName = QStringLiteral("pyocd");
    QString probeKind;
    int port = 3333;
    int timeoutSec = 30;
    int warmupMs = 800;
    bool noMonitor = false;
    bool noLoad = false;
    bool dryRun = false;

    const QStringList args = app.arguments().mid(1);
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
        } else if (a == QLatin1String("--dry-run")) {
            dryRun = true;
        } else if (a == QLatin1String("--help") || a == QLatin1String("-h")) {
            usage();
            return 0;
        } else {
            out() << "未知参数：" << a << Qt::endl;
            usage();
            return 5;
        }
    }

    if (elfPath.isEmpty() || gdbPath.isEmpty()) {
        out() << "--elf 与 --gdb 都是必填" << Qt::endl;
        usage();
        return 5;
    }
    if (!QFileInfo::exists(elfPath)) {
        out() << "elf 不存在：" << elfPath << Qt::endl;
        return 5;
    }
    if (!QFileInfo::exists(gdbPath)) {
        out() << "gdb 不存在：" << gdbPath << Qt::endl;
        return 5;
    }

    const DebugBackend backend = debugBackendFromName(backendName);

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
        // gcc 在 <toolRoot>/sdk/gcc-x.y/bin，上溯三级到 toolRoot
        const QString toolRoot = QDir(gdbDir + QStringLiteral("/../../..")).absolutePath();
        const QString serverPath = resolveDebugServerExecutable(backend, gdbDir, toolRoot);
        DebugServerRequest req;
        req.backend = backend;
        req.executable = serverPath;
        req.targetName = targetName;
        req.packPath = packPath;
        req.gdbPort = port;
        req.freezeWatchdog = true;
        req.probeKind = probeKind;
        plan = buildDebugServerPlan(req);
    }
    if (!plan.isValid()) {
        out() << "参数不成立：" << plan.error << Qt::endl;
        return 5;
    }

    // 注意：这里只能用"希望端口"做 dry-run；真正跑的时候必须换成 server 实际 listen 的端口，
    // 见下面 readyPort（v2.27 修的就是这条：原来 port 从头到尾没被 ready 覆盖过）。
    GdbSessionOptions gdbOptions;
    gdbOptions.elfPath = elfPath;
    gdbOptions.gdbPort = port;
    gdbOptions.useExtendedRemote = true;
    gdbOptions.monitorCommand = noMonitor ? QString() : debugMonitorResetCommand(backend);
    gdbOptions.loadImage = !noLoad;

    if (dryRun) {
        out() << "[server] " << plan.executable << ' ' << plan.arguments.join(QLatin1Char(' ')) << Qt::endl;
        out() << "[gdb] " << gdbPath << ' ' << buildGdbArguments(gdbOptions).join(QLatin1Char(' ')) << Qt::endl;
        return 0;
    }

    DebugServerSupervisor sup;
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

    out() << "[server] " << plan.executable << ' ' << plan.arguments.join(QLatin1Char(' ')) << Qt::endl;
    if (!sup.start(plan)) {
        out() << "[server] 起不来：" << sup.lastError() << Qt::endl;
        return 2;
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
        out() << "[server] 没等到 listening：" << (serverError.isEmpty() ? QStringLiteral("超时") : serverError)
              << Qt::endl;
        for (const QString &line : sup.recentLog())
            out() << "  | " << line << Qt::endl;
        sup.stop();
        return 2;
    }
    out() << "[server] ready on " << readyPort << Qt::endl;

    QProcess gdb;
    gdb.setProcessChannelMode(QProcess::MergedChannels);
    gdb.setProgram(gdbPath);
    gdbOptions.gdbPort = readyPort;   // ← 顺延后的真实端口，别再拿用户填的那个
    gdb.setArguments(buildGdbArguments(gdbOptions));

    const int timeoutMs = qMax(5, timeoutSec) * 1000;
    gdb.start();
    if (!gdb.waitForStarted(5000)) {
        out() << "[gdb] 起不来：" << gdb.errorString() << Qt::endl;
        sup.stop();
        return 2;
    }
    const bool finished = gdb.waitForFinished(timeoutMs);
    const QString gdbOut = QString::fromLocal8Bit(gdb.readAllStandardOutput());
    for (const QString &line : gdbOut.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            out() << "[gdb] " << line << Qt::endl;
    }
    if (!finished) {
        gdb.kill();
        gdb.waitForFinished(2000);
        out() << "[gdb] " << timeoutMs << " ms 内没结束（continue 没命中断点？）" << Qt::endl;
        sup.stop();
        return 3;
    }

    sup.stop();

    // 命中判据：gdb 在断点处会打印 "Breakpoint 1, main () at ..."
    const bool hit = gdbOut.contains(QStringLiteral("Breakpoint 1, "))
                     || gdbOut.contains(QStringLiteral("Breakpoint 1, main"));
    if (!hit) {
        out() << "[result] 没看到断点命中（退出码 " << gdb.exitCode() << "）" << Qt::endl;
        return 4;
    }
    out() << "[result] 命中断点 main，server 已回收" << Qt::endl;
    return 0;
}
