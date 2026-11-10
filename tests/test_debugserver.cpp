// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "test_debugserver.h"

#include "debugserver/debug_server_supervisor.h"

#include <QHostAddress>
#include <QProcess>
#include <QSignalSpy>
#include <QTcpServer>
#include <QtTest>

using McuPack::Infra::DebugBackend;
using McuPack::Infra::DebugServerPlan;
using McuPack::Infra::DebugServerSupervisor;
using McuPack::Infra::buildDebugServerPlan;
using McuPack::Infra::debugBackendFromName;
using McuPack::Infra::debugBackendName;
using McuPack::Infra::buildGdbArguments;
using McuPack::Infra::GdbSessionOptions;
using McuPack::Infra::parseListeningPort;
using McuPack::Infra::pickFreeTcpPort;
using McuPack::Infra::splitCompleteLines;

namespace {

QString systemExe(const QString &name)
{
    return QStringLiteral("C:/Windows/System32/") + name;
}

// 假 GDB server：真进程、真 stdout、需要被真杀掉
DebugServerPlan fakeServerPlan(const QString &cmdLine, int readyMs = 15000)
{
    DebugServerPlan plan;
    plan.executable = systemExe(QStringLiteral("cmd.exe"));
    plan.arguments = {QStringLiteral("/c"), cmdLine};
    plan.gdbPort = 3333;
    plan.readyTimeoutMs = readyMs;
    return plan;
}

bool processExists(qint64 pid)
{
    if (pid <= 0)
        return false;
    QProcess tl;
    tl.start(systemExe(QStringLiteral("tasklist.exe")),
             {QStringLiteral("/FI"), QStringLiteral("PID eq %1").arg(pid), QStringLiteral("/NH")});
    if (!tl.waitForFinished(5000))
        return true;   // 查不动就别断言"已经没了"
    const QString out = QString::fromLocal8Bit(tl.readAllStandardOutput());
    return out.contains(QString::number(pid));
}

} // namespace

void TestDebugServer::pyOcdPlanCarriesTargetPortAndPack()
{
    const DebugServerPlan p = buildDebugServerPlan(DebugBackend::PyOcd,
                                                   QStringLiteral("D:/tools/pyocd/pyocd.exe"),
                                                   QStringLiteral("STM32F103ZET6"),
                                                   QStringLiteral("E:/packs/Keil.STM32F1xx_DFP.pack"),
                                                   3333, true);
    QVERIFY(p.isValid());
    const QString args = p.arguments.join(QLatin1Char(' '));
    QVERIFY(args.startsWith(QStringLiteral("gdbserver")));
    QVERIFY(args.contains(QStringLiteral("--target STM32F103ZET6")));
    QVERIFY(args.contains(QStringLiteral("-p 3333")));
    QVERIFY(args.contains(QStringLiteral("--pack E:/packs/Keil.STM32F1xx_DFP.pack")));
    // 冻结看门狗这一版没接线：必须留在 notes 里，别让人以为已经生效
    QVERIFY(!p.notes.isEmpty());
}

void TestDebugServer::jlinkPlanUsesItsOwnFlagShape()
{
    const DebugServerPlan p = buildDebugServerPlan(DebugBackend::JLink,
                                                   QStringLiteral("D:/SEGGER/JLinkGDBServerCL.exe"),
                                                   QStringLiteral("STM32F103ZE"),
                                                   QString(), 3400, false);
    QVERIFY(p.isValid());
    const QString args = p.arguments.join(QLatin1Char(' '));
    QVERIFY(args.contains(QStringLiteral("-device STM32F103ZE")));
    QVERIFY(args.contains(QStringLiteral("-if SWD")));
    QVERIFY(args.contains(QStringLiteral("-port 3400")));
    QVERIFY(!args.contains(QStringLiteral("--target")));   // 别把 pyocd 的写法混进来
}

void TestDebugServer::openOcdIsNotSilentlyFake()
{
    const DebugServerPlan p = buildDebugServerPlan(DebugBackend::OpenOcd,
                                                   QStringLiteral("D:/openocd/openocd.exe"),
                                                   QStringLiteral("STM32F103ZE"),
                                                   QString(), 3333, true);
    QVERIFY(!p.isValid());
    QVERIFY(p.error.contains(QStringLiteral("OpenOCD")));
    QVERIFY(p.arguments.isEmpty());   // 宁可不拼，也别拼一条只会报错的命令
}

void TestDebugServer::missingExecutableExplainsWhy()
{
    const DebugServerPlan p = buildDebugServerPlan(DebugBackend::PyOcd, QString(),
                                                   QStringLiteral("STM32F103ZET6"), QString(),
                                                   3333, true);
    QVERIFY(!p.isValid());
    QVERIFY(!p.error.isEmpty());
    QVERIFY(p.error.contains(QStringLiteral("pyocd.exe")));

    const DebugServerPlan noTarget = buildDebugServerPlan(DebugBackend::PyOcd,
                                                          QStringLiteral("pyocd.exe"), QString(),
                                                          QString(), 3333, true);
    QVERIFY(!noTarget.isValid());
    QVERIFY(noTarget.error.contains(QStringLiteral("器件名")));
}

void TestDebugServer::portBumpsWhenPreferredIsTaken()
{
    QTcpServer holder;
    QVERIFY2(holder.listen(QHostAddress(QHostAddress::LocalHost), 3477),
             "3477 应该能绑上；绑不上说明本机端口环境异常");
    QCOMPARE(pickFreeTcpPort(3477), 3478);
    holder.close();
    QCOMPARE(pickFreeTcpPort(3477), 3477);
}

void TestDebugServer::backendNamesRoundTrip()
{
    QCOMPARE(debugBackendName(DebugBackend::PyOcd), QStringLiteral("pyocd"));
    QCOMPARE(debugBackendName(DebugBackend::JLink), QStringLiteral("jlink"));
    QCOMPARE(debugBackendName(DebugBackend::OpenOcd), QStringLiteral("openocd"));
    QCOMPARE(debugBackendFromName(QStringLiteral("J-Link")), DebugBackend::JLink);
    QCOMPARE(debugBackendFromName(QStringLiteral("openocd")), DebugBackend::OpenOcd);
    // 拼错不该把调试关掉：落回默认后端
    QCOMPARE(debugBackendFromName(QStringLiteral("pyocd?")), DebugBackend::PyOcd);
}

void TestDebugServer::supervisorReportsReadyThenReaps()
{
    DebugServerSupervisor sup;
    QSignalSpy readySpy(&sup, &DebugServerSupervisor::ready);
    QSignalSpy failedSpy(&sup, &DebugServerSupervisor::failed);
    QSignalSpy stoppedSpy(&sup, &DebugServerSupervisor::stopped);

    // 先报 listening，再保活 25 个 ping 周期（约 25 s），保证 stop() 时它还活着
    QVERIFY(sup.start(fakeServerPlan(
        QStringLiteral("echo listening on port 3333 & ping -n 25 127.0.0.1 >nul"), 8000)));

    if (!readySpy.wait(8000)) {
        const QString why = sup.lastError().isEmpty() ? QStringLiteral("(no error)") : sup.lastError();
        qWarning() << "log:" << sup.recentLog();
        QFAIL(qPrintable(QStringLiteral("ready 没等到：%1").arg(why)));
    }
    QCOMPARE(readySpy.first().first().toInt(), 3333);
    QVERIFY(sup.isRunning());

    const qint64 pid = sup.processId();
    QVERIFY(pid > 0);
    QVERIFY(processExists(pid));

    sup.stop();
    QCOMPARE(stoppedSpy.count(), 1);
    QVERIFY(!sup.isRunning());
    QCOMPARE(failedSpy.count(), 0);   // 主动停不该报失败
    // M40b：壳子（cmd）与它拉起的 ping 都得没了
    QVERIFY2(!processExists(pid), "stop() 之后进程还在：M40b 的回收没做成");
}

void TestDebugServer::supervisorFailsWhenServerStaysSilent()
{
    DebugServerSupervisor sup;
    QSignalSpy readySpy(&sup, &DebugServerSupervisor::ready);
    QSignalSpy failedSpy(&sup, &DebugServerSupervisor::failed);

    // 只 ping，不打印任何 listening 行
    QVERIFY(sup.start(fakeServerPlan(QStringLiteral("ping -n 25 127.0.0.1 >nul"), 700)));
    QVERIFY(failedSpy.wait(6000));
    QCOMPARE(readySpy.count(), 0);
    QVERIFY(sup.lastError().contains(QStringLiteral("listening")));
    QVERIFY(!sup.isRunning());         // 失败路径也得把进程收干净
}

void TestDebugServer::gdbArgumentsUseThePortServerActuallyListens()
{
    // 这条是 v2.27 的回归锚：端口被占到 3491、顺延到 3492 之后，
    // gdb 的命令行里必须出现 3492。旧代码拿的是用户填的 3491，gdb 会连到别人的进程上去。
    GdbSessionOptions options;
    options.elfPath = QStringLiteral("C:/build/stm32f103ze");
    options.gdbPort = 3492;

    const QStringList args = buildGdbArguments(options);
    const QString joined = args.join(QLatin1Char(' '));
    QVERIFY2(joined.contains(QStringLiteral("target extended-remote localhost:3492")),
             qPrintable(joined));
    QVERIFY2(!joined.contains(QStringLiteral("localhost:3491")), qPrintable(joined));
    QVERIFY(args.contains(QStringLiteral("break main")));
    QVERIFY(args.contains(QStringLiteral("bt")));
    QCOMPARE(args.last(), options.elfPath);   // 可执行文件在最后，gdb 才认
}

void TestDebugServer::gdbArgumentsHonourNoLoadAndNoMonitor()
{
    GdbSessionOptions options;
    options.elfPath = QStringLiteral("C:/build/stm32f103ze");
    options.gdbPort = 3333;
    options.monitorResetHalt = false;
    options.loadImage = false;

    const QString joined = buildGdbArguments(options).join(QLatin1Char(' '));
    QVERIFY2(!joined.contains(QStringLiteral("monitor reset halt")), qPrintable(joined));
    QVERIFY2(!joined.contains(QStringLiteral("load")), qPrintable(joined));
    QVERIFY(joined.contains(QStringLiteral("break main")));
}

void TestDebugServer::halfLineIsNotTreatedAsALine()
{
    // QProcess 按管道块投递："listening on port 3333" 完全可能被切成两次到达。
    // 缺行缓冲时两半都匹配不上，表现是"明明在 listen 却等满 15 s 超时"。
    QString buffer = QStringLiteral("GDB server listening on po");
    QCOMPARE(splitCompleteLines(buffer).size(), 0);          // 半行不算一行
    QCOMPARE(buffer, QStringLiteral("GDB server listening on po"));   // 尾巴要留着

    buffer += QStringLiteral("rt 3333\r\n");
    const QStringList lines = splitCompleteLines(buffer);
    QCOMPARE(lines.size(), 1);
    QCOMPARE(lines.first(), QStringLiteral("GDB server listening on port 3333"));
    QVERIFY(buffer.isEmpty());
    QCOMPARE(parseListeningPort(lines.first()), 3333);
}

void TestDebugServer::listeningPortIgnoresUnrelatedNumbers()
{
    // 日志里别的数字不能当端口：器件 UID、PID、波特率都出现过。
    QCOMPARE(parseListeningPort(QStringLiteral("Connecting to probe UID 1234567890")), 0);
    QCOMPARE(parseListeningPort(QStringLiteral("[mcupack] boot at 12000000 Hz")), 0);
    QCOMPARE(parseListeningPort(QStringLiteral("GDB server listening on port 3333")), 3333);
    QCOMPARE(parseListeningPort(QStringLiteral("Listening on TCP/IP port 3492")), 3492);
    // 超范围的数字不当端口
    QCOMPARE(parseListeningPort(QStringLiteral("listening on port 99999")), 0);
}

void TestDebugServer::stopIsIdempotent()
{
    DebugServerSupervisor sup;
    QSignalSpy stoppedSpy(&sup, &DebugServerSupervisor::stopped);
    sup.stop();          // 没起过
    sup.stop();
    QCOMPARE(stoppedSpy.count(), 0);   // 没有进程就不该发 stopped
    QVERIFY(!sup.isRunning());
}

QTEST_GUILESS_MAIN(TestDebugServer)
#include "test_debugserver.moc"
