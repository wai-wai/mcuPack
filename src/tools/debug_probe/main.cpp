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
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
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

void usage()
{
    out() << "mcupack_debug --elf <elf> --gdb <gdb> --target <device>\n"
          << "  [--backend pyocd|jlink|openocd] [--pack <pack>] [--port 3333]\n"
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
        // 没给 --server：先看 gdb 同目录（同套装原则，§7.1 铁律 1），再走 PATH
        QString serverPath;
        const QString gdbDir = QFileInfo(gdbPath).absolutePath();
        for (const QString &name : debugServerExecutableNames(backend)) {
            const QString beside = gdbDir + QLatin1Char('/') + name;
            if (QFileInfo::exists(beside)) {
                serverPath = beside;
                break;
            }
            const QString inPath = QStandardPaths::findExecutable(name);
            if (!inPath.isEmpty()) {
                serverPath = inPath;
                break;
            }
        }
        plan = buildDebugServerPlan(backend, serverPath, targetName, packPath, port, true);
    }
    if (!plan.isValid()) {
        out() << "参数不成立：" << plan.error << Qt::endl;
        return 5;
    }

    QStringList gdbCommands;
    gdbCommands << QStringLiteral("set confirm off")
                << QStringLiteral("set pagination off")
                << QStringLiteral("target extended-remote localhost:%1").arg(port);
    if (!noMonitor)
        gdbCommands << QStringLiteral("monitor reset halt");
    if (!noLoad)
        gdbCommands << QStringLiteral("load");
    gdbCommands << QStringLiteral("break main")
                << QStringLiteral("continue")
                << QStringLiteral("info registers pc")
                << QStringLiteral("bt");

    if (dryRun) {
        out() << "[server] " << plan.executable << ' ' << plan.arguments.join(QLatin1Char(' ')) << Qt::endl;
        out() << "[gdb] " << gdbPath;
        for (const QString &c : gdbCommands)
            out() << " -ex \"" << c << '"';
        out() << ' ' << elfPath << Qt::endl;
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
        // QEMU 之类不会打印 "listening on port"：不做文本匹配，按 warmup 视为就绪。
        // 这里不猜"它已经好了"——先明确写出假设，端口对不上时 gdb 会当场报错。
        QThread::msleep(static_cast<unsigned long>(qMax(200, warmupMs)));
        readyPort = plan.gdbPort;
        out() << "[server] 自定义命令行：按 warmup " << qMax(200, warmupMs)
              << " ms 视为就绪（不做 listening 文本匹配）" << Qt::endl;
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
    QStringList gdbArgs{QStringLiteral("-batch"), QStringLiteral("-nx")};
    for (const QString &c : gdbCommands)
        gdbArgs << QStringLiteral("-ex") << c;
    gdbArgs << elfPath;
    gdb.setArguments(gdbArgs);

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
