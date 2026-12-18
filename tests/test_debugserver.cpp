// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "test_debugserver.h"

#include "debugserver/debug_server_supervisor.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QProcess>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>

using McuPack::Infra::DebugBackend;
using McuPack::Infra::DebugServerPlan;
using McuPack::Infra::DebugServerRequest;
using McuPack::Infra::DebugServerSupervisor;
using McuPack::Infra::buildDebugServerPlan;
using McuPack::Infra::debugBackendFromName;
using McuPack::Infra::debugBackendName;
using McuPack::Infra::buildGdbArguments;
using McuPack::Infra::buildPyocdEraseArguments;
using McuPack::Infra::debugGdbEraseChipCommands;
using McuPack::Infra::debugMonitorResetCommand;
using McuPack::Infra::GdbSessionOptions;
using McuPack::Infra::normalizeConnectMode;
using McuPack::Infra::parseListeningPort;
using McuPack::Infra::pickFreeTcpPort;
using McuPack::Infra::rebuildPlanForChangedPort;
using McuPack::Infra::resolveDebugServerExecutable;
using McuPack::Infra::buildJlinkCommanderArguments;
using McuPack::Infra::buildJlinkFlashCommands;
using McuPack::Infra::buildOpenocdFlashArguments;
using McuPack::Infra::buildPyocdFlashArguments;
using McuPack::Infra::jlinkCommanderExecutableNames;
using McuPack::Infra::resolveJlinkCommanderExecutable;

namespace {

QString systemExe(const QString &name)
{
    return QStringLiteral("C:/Windows/System32/") + name;
}

DebugServerRequest serverReq(DebugBackend backend, const QString &exe, const QString &target,
                             const QString &pack, int port, bool freeze)
{
    DebugServerRequest req;
    req.backend = backend;
    req.executable = exe;
    req.targetName = target;
    req.packPath = pack;
    req.gdbPort = port;
    req.freezeWatchdog = freeze;
    return req;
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
    const DebugServerPlan p = buildDebugServerPlan(serverReq(
        DebugBackend::PyOcd, QStringLiteral("D:/tools/pyocd/pyocd.exe"),
        QStringLiteral("STM32F103ZET6"), QStringLiteral("E:/packs/Keil.STM32F1xx_DFP.pack"),
        3333, true));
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
    const DebugServerPlan p = buildDebugServerPlan(serverReq(
        DebugBackend::JLink, QStringLiteral("D:/SEGGER/JLinkGDBServerCL.exe"),
        QStringLiteral("STM32F103ZE"), QString(), 3400, false));
    QVERIFY(p.isValid());
    const QString args = p.arguments.join(QLatin1Char(' '));
    QVERIFY(args.contains(QStringLiteral("-device STM32F103ZE")));
    QVERIFY(args.contains(QStringLiteral("-if SWD")));
    QVERIFY(args.contains(QStringLiteral("-port 3400")));
    QVERIFY(!args.contains(QStringLiteral("--target")));   // 别把 pyocd 的写法混进来
}

void TestDebugServer::openOcdPlanMapsInterfaceTargetAndGdbPort()
{
    // P3：默认探针 = cmsis-dap；target cfg 按家族映射；gdb_port 显式钉死，
    // tcl/telnet 端口必须关（否则它们的 listening 行会抢先把就绪信号发了）
    const DebugServerPlan p = buildDebugServerPlan(serverReq(
        DebugBackend::OpenOcd, QStringLiteral("D:/openocd/bin/openocd.exe"),
        QStringLiteral("STM32F103ZE"), QString(), 3333, true));
    QVERIFY(p.isValid());
    const QString args = p.arguments.join(QLatin1Char(' '));
    QVERIFY(args.contains(QStringLiteral("-f interface/cmsis-dap.cfg")));
    QVERIFY(args.contains(QStringLiteral("-f target/stm32f1x.cfg")));
    QVERIFY(args.contains(QStringLiteral("gdb_port 3333")));
    QVERIFY(args.contains(QStringLiteral("telnet_port disabled")));
    QVERIFY(args.contains(QStringLiteral("tcl_port disabled")));
    // v2.164（§6.6.23 真机排障）：gdb-detach 事件钩子必须钉上——OpenOCD 对 halt 态
    // 目标 detach 保持 halt（QtC 停止会话 = interrupt+detach，真机 COM8 零字节），
    // 钩子把三后端 detach=resume 语义统一
    QVERIFY(args.contains(QStringLiteral(
        "foreach t [target names] { $t configure -event gdb-detach { resume } }")));

    // 探针类型/序列号进命令行（jlink 探针挂 openocd 的场景）
    DebugServerRequest jl = serverReq(DebugBackend::OpenOcd,
                                      QStringLiteral("D:/openocd/bin/openocd.exe"),
                                      QStringLiteral("STM32F407VG"), QString(), 3400, true);
    jl.probeKind = QStringLiteral("J-Link");
    jl.probeUid = QStringLiteral("59701234");
    const DebugServerPlan pj = buildDebugServerPlan(jl);
    QVERIFY(pj.isValid());
    const QString jargs = pj.arguments.join(QLatin1Char(' '));
    QVERIFY(jargs.contains(QStringLiteral("-f interface/jlink.cfg")));
    QVERIFY(jargs.contains(QStringLiteral("adapter serial {59701234}"))); // v2.109 H2：uid 过 tclBracedLiteral
    QVERIFY(jargs.contains(QStringLiteral("-f target/stm32f4x.cfg")));

    // 认不出的探针类型 / 映射表外的器件：宁可报错也不拼必失败的命令行
    DebugServerRequest badKind = jl;
    badKind.probeKind = QStringLiteral("hot-plug");
    const DebugServerPlan pk = buildDebugServerPlan(badKind);
    QVERIFY(!pk.isValid());
    QVERIFY(pk.error.contains(QStringLiteral("探针类型")));
    QVERIFY(pk.arguments.isEmpty());

    const DebugServerPlan badDevice = buildDebugServerPlan(serverReq(
        DebugBackend::OpenOcd, QStringLiteral("D:/openocd/bin/openocd.exe"),
        QStringLiteral("GD32F103"), QString(), 3333, true));
    QVERIFY(!badDevice.isValid());
    QVERIFY(badDevice.error.contains(QStringLiteral("GD32F103")));
    QVERIFY(badDevice.arguments.isEmpty());

    // 家族映射表（含 L0/L1 的无 x 特例）
    using McuPack::Infra::openocdTargetConfig;
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32F103ZE")), QStringLiteral("target/stm32f1x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32F030K6")), QStringLiteral("target/stm32f0x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32F746ZG")), QStringLiteral("target/stm32f7x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32G071RB")), QStringLiteral("target/stm32g0x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32G474RE")), QStringLiteral("target/stm32g4x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32H743ZI")), QStringLiteral("target/stm32h7x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32L053R8")), QStringLiteral("target/stm32l0.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32L151CB")), QStringLiteral("target/stm32l1.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32L476RG")), QStringLiteral("target/stm32l4x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32U575RI")), QStringLiteral("target/stm32u5x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32C011F4")), QStringLiteral("target/stm32c0x.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32WB55RG")), QStringLiteral("target/stm32wbx.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("STM32WL55JC")), QStringLiteral("target/stm32wlx.cfg"));
    QCOMPARE(openocdTargetConfig(QStringLiteral("GD32F103")), QString());
    QCOMPARE(openocdTargetConfig(QString()), QString());

    using McuPack::Infra::openocdInterfaceConfig;
    QCOMPARE(openocdInterfaceConfig(QString()), QStringLiteral("interface/cmsis-dap.cfg"));
    QCOMPARE(openocdInterfaceConfig(QStringLiteral("STLINK")), QStringLiteral("interface/stlink.cfg"));
    QCOMPARE(openocdInterfaceConfig(QStringLiteral("st-link")), QStringLiteral("interface/stlink.cfg"));
    QCOMPARE(openocdInterfaceConfig(QStringLiteral("jlink")), QStringLiteral("interface/jlink.cfg"));
    QCOMPARE(openocdInterfaceConfig(QStringLiteral("hot-plug")), QString());
}

void TestDebugServer::missingExecutableExplainsWhy()
{
    const DebugServerPlan p = buildDebugServerPlan(serverReq(
        DebugBackend::PyOcd, QString(), QStringLiteral("STM32F103ZET6"), QString(), 3333, true));
    QVERIFY(!p.isValid());
    QVERIFY(!p.error.isEmpty());
    QVERIFY(p.error.contains(QStringLiteral("pyocd.exe")));

    const DebugServerPlan noTarget = buildDebugServerPlan(serverReq(
        DebugBackend::PyOcd, QStringLiteral("pyocd.exe"), QString(), QString(), 3333, true));
    QVERIFY(!noTarget.isValid());
    QVERIFY(noTarget.error.contains(QStringLiteral("器件名")));
}

void TestDebugServer::probeUidAndConnectModeReachTheCommandLine()
{
    // M47：多探针时靠 uid 钉死哪一块；老 ST-Link 靠 under-reset 才连得上
    DebugServerRequest req = serverReq(DebugBackend::PyOcd,
                                       QStringLiteral("D:/tools/pyocd/pyocd.exe"),
                                       QStringLiteral("STM32F103ZET6"), QString(), 3333, true);
    req.probeUid = QStringLiteral("070000011A5A5CC6...");
    req.connectMode = QStringLiteral("under-reset");
    const DebugServerPlan p = buildDebugServerPlan(req);
    QVERIFY(p.isValid());
    const QString args = p.arguments.join(QLatin1Char(' '));
    QVERIFY(args.contains(QStringLiteral("--uid 070000011A5A5CC6...")));
    QVERIFY(args.contains(QStringLiteral("--connect under-reset")));

    // 端口顺延重拼时 uid/连接模式不能被弄丢
    QVERIFY(p.probeUid == req.probeUid);
    QCOMPARE(p.connectMode, QStringLiteral("under-reset"));

    // pre-reset 也认；大小写与下划线变体归一化
    QCOMPARE(normalizeConnectMode(QStringLiteral("Pre_Reset")), QStringLiteral("pre-reset"));
    QCOMPARE(normalizeConnectMode(QStringLiteral("AUTO")), QString());
    QCOMPARE(normalizeConnectMode(QStringLiteral("hot-plug")), QString());   // 认不出 → 宁缺勿错

    // J-Link 用 -select USB=<sn>；连接模式没有等价参数，必须留 note 不许静默吞掉
    DebugServerRequest jl = serverReq(DebugBackend::JLink,
                                      QStringLiteral("D:/SEGGER/JLinkGDBServerCL.exe"),
                                      QStringLiteral("STM32F103ZE"), QString(), 3333, false);
    jl.probeUid = QStringLiteral("59701234");
    jl.connectMode = QStringLiteral("under-reset");
    const DebugServerPlan pj = buildDebugServerPlan(jl);
    QVERIFY(pj.isValid());
    const QString jargs = pj.arguments.join(QLatin1Char(' '));
    QVERIFY(jargs.contains(QStringLiteral("-select USB=59701234")));
    QVERIFY2(pj.notes.join(QLatin1Char(' ')).contains(QStringLiteral("under-reset")),
             "J-Link 的连接模式只能进 notes，静默吞掉会让用户以为生效了");

    // 认不出的连接模式：不加参数也不报错（宁缺勿错），但 plan 里不留脏值
    DebugServerRequest bad = req;
    bad.connectMode = QStringLiteral("hot-plug");
    const DebugServerPlan pb = buildDebugServerPlan(bad);
    QVERIFY(pb.isValid());
    QVERIFY(!pb.arguments.join(QLatin1Char(' ')).contains(QStringLiteral("--connect")));
    QCOMPARE(pb.connectMode, QString());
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

void TestDebugServer::portBumpRebuildPreservesSpeedAndReadyTimeout()
{
    // v2.197 回归：CLI 烧录路径的自定义 SWD 速率与就绪超时，在端口顺延重拼后必须
    // 原样保留。旧实现的 rebuild 逐字段拷贝漏了 speedKhz、且 request 根本没有
    // readyTimeoutMs 字段，导致默认端口被占时两者静默回落默认（最难查的那类
    // "配置没生效"）。这里直接对抽出的纯函数断言，离线可跑。
    DebugServerRequest req = serverReq(DebugBackend::PyOcd,
                                       QStringLiteral("D:/tools/pyocd/pyocd.exe"),
                                       QStringLiteral("STM32F103ZET6"), QString(), 3333, true);
    req.speedKhz = 1800;   // 长线降速（clamp 后仍 1800）
    req.probeUid = QStringLiteral("070000011A5A5CC6");
    req.connectMode = QStringLiteral("under-reset");
    DebugServerPlan plan = buildDebugServerPlan(req);
    QVERIFY(plan.isValid());
    plan.readyTimeoutMs = 42000;   // 模拟 CLI --timeout 84 → max(15000, 84000/2)
    QCOMPARE(plan.speedKhz, 1800);

    const DebugServerPlan rebuilt = rebuildPlanForChangedPort(plan, 3334);

    // ① 速率：plan 字段保真，且命令行里三种方言之一（pyOCD）带上了降速参数
    QCOMPARE(rebuilt.speedKhz, 1800);
    QVERIFY(rebuilt.arguments.join(QLatin1Char(' ')).contains(
        QStringLiteral("--frequency 1800000")));
    // ② 就绪超时不被砍回默认 15000
    QCOMPARE(rebuilt.readyTimeoutMs, 42000);
    // ③ 顺延本身生效：端口换了、uid/连接模式没丢（旧契约不回退）
    QCOMPARE(rebuilt.gdbPort, 3334);
    QCOMPARE(rebuilt.probeUid, req.probeUid);
    QCOMPARE(rebuilt.connectMode, QStringLiteral("under-reset"));
    QVERIFY(rebuilt.notes.join(QLatin1Char(' ')).contains(QStringLiteral("顺延到 3334")));

    // ④ J-Link 方言：丢速率时会静默回落 -speed 4000（最隐蔽），重建后必须仍是 1800
    DebugServerRequest jlReq = serverReq(DebugBackend::JLink,
                                         QStringLiteral("D:/SEGGER/JLinkGDBServerCL.exe"),
                                         QStringLiteral("STM32F103ZE"), QString(), 3333, true);
    jlReq.speedKhz = 1800;
    const DebugServerPlan jr = rebuildPlanForChangedPort(buildDebugServerPlan(jlReq), 3334);
    QCOMPARE(jr.speedKhz, 1800);
    QVERIFY(jr.arguments.join(QLatin1Char(' ')).contains(QStringLiteral("-speed 1800")));

    // ⑤ 越界速率在 plan 层已钳位，重建不得把它放大回去；负值/0 保持"不覆盖"
    DebugServerRequest clamped = req;
    clamped.speedKhz = 99999;
    const DebugServerPlan cp = buildDebugServerPlan(clamped);
    QCOMPARE(cp.speedKhz, 12000);
    const DebugServerPlan cr = rebuildPlanForChangedPort(cp, 3335);
    QCOMPARE(cr.speedKhz, 12000);
    QVERIFY(cr.arguments.join(QLatin1Char(' ')).contains(QStringLiteral("--frequency 12000000")));

    DebugServerRequest zero = req;
    zero.speedKhz = 0;
    const DebugServerPlan zp = buildDebugServerPlan(zero);
    const DebugServerPlan zr = rebuildPlanForChangedPort(zp, 3336);
    QCOMPARE(zr.speedKhz, 0);
    QVERIFY(!zr.arguments.join(QLatin1Char(' ')).contains(QStringLiteral("--frequency")));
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

void TestDebugServer::resolverFindsToolRootSdkAndPrefersExplicitDir()
{
    // v2.37 回归：填了工具根、设置目录留空时，诊断/向导/调试都得找到
    // <toolRoot>/sdk/pyocd/pyocd.exe。旧代码四处各查各的，只有探针找得到，
    // 于是诊断误报"未找到"、B2 真被挡。解析只看存在性，空文件就够扮 pyocd。
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString toolRoot = root.path();

    auto makeExe = [](const QString &dir, const QString &name) {
        QDir().mkpath(dir);
        QFile f(dir + QLatin1Char('/') + name);
        return f.open(QIODevice::WriteOnly);
    };

    const QString sdkPyocd = toolRoot + QStringLiteral("/sdk/pyocd");
    QVERIFY(makeExe(sdkPyocd, QStringLiteral("pyocd.exe")));
    const QString expected = sdkPyocd + QStringLiteral("/pyocd.exe");

    // ① 设置目录留空：靠工具根 sdk 找到（截图里误报红字的正是这个场景）
    QCOMPARE(resolveDebugServerExecutable(DebugBackend::PyOcd, QString(), toolRoot), expected);

    // ② 显式目录优先于工具根：两处都有时取设置目录那份
    const QString explicitDir = toolRoot + QStringLiteral("/settings-pyocd");
    QVERIFY(makeExe(explicitDir, QStringLiteral("pyocd.exe")));
    QCOMPARE(resolveDebugServerExecutable(DebugBackend::PyOcd, explicitDir, toolRoot),
             explicitDir + QStringLiteral("/pyocd.exe"));

    // ③ 显式目录填了但里面没有 exe：回落到工具根 sdk，而不是直接判死
    const QString emptyDir = toolRoot + QStringLiteral("/empty");
    QVERIFY(QDir().mkpath(emptyDir));
    QCOMPARE(resolveDebugServerExecutable(DebugBackend::PyOcd, emptyDir, toolRoot), expected);

    // ④ 工具根下没有 sdk/pyocd：不许凭空捏一个临时目录里的路径。
    //   真在 PATH 里就返回 PATH 那份，否则为空——两者都不该指向本临时目录。
    QTemporaryDir bare;
    QVERIFY(bare.isValid());
    const QString hit = resolveDebugServerExecutable(DebugBackend::PyOcd, QString(), bare.path());
    QVERIFY2(!hit.startsWith(bare.path()), qPrintable(hit));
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

    // A5（v2.146）：stop() 必须立即返回（非阻塞契约），回收由定时器状态机在
    // 事件循环里推进；stopped() 时机后移到回收完成——"stopped = 进程已死"
    // 的语义保持不变，只是不再同步发出。
    QElapsedTimer stopClock;
    stopClock.start();
    sup.stop();
    QVERIFY2(stopClock.elapsed() < 100,
             qPrintable(QStringLiteral("stop() 阻塞了 %1 ms——A5 非阻塞契约被破坏")
                            .arg(stopClock.elapsed())));
    QVERIFY2(stoppedSpy.wait(10000), "回收完成前 stopped() 没发出（>10 s）");
    QCOMPARE(stoppedSpy.count(), 1);
    QVERIFY(!sup.isRunning());
    QCOMPARE(failedSpy.count(), 0);   // 主动停不该报失败
    // M40b：壳子（cmd）与它拉起的 ping 都得没了
    QVERIFY2(!processExists(pid), "stopped() 发出后进程还在：回收状态机没做成");
}

// A5（v2.146）：waitForReaped 是 CLI 退出前的显式收敛点——不依赖 stopped
// 信号的观察视角，返回 true 即可确认整棵子进程树已死。
void TestDebugServer::supervisorWaitForReapedCollects()
{
    DebugServerSupervisor sup;
    QSignalSpy stoppedSpy(&sup, &DebugServerSupervisor::stopped);
    QVERIFY(sup.start(fakeServerPlan(
        QStringLiteral("echo listening on port 3333 & ping -n 25 127.0.0.1 >nul"), 8000)));
    QVERIFY(sup.isRunning());
    const qint64 pid = sup.processId();
    QVERIFY(pid > 0);

    sup.stop();
    QVERIFY(sup.waitForReaped(10000));
    QCOMPARE(stoppedSpy.count(), 1);
    QVERIFY2(!processExists(pid), "waitForReaped 返回 true 后进程还在");
}

// A5（v2.146）：析构兜底——stop() 后不 waitForReaped、不等信号，直接出作用域。
// 事件循环没了，定时器状态机推进不了，析构必须自己同步收干净，否则孤儿
// GDB server 会占死探针和端口（F9-1 注释里点名的那类事故）。
void TestDebugServer::supervisorDestructorReapsOnDestruction()
{
    qint64 pid = 0;
    {
        DebugServerSupervisor sup;
        QVERIFY(sup.start(fakeServerPlan(
            QStringLiteral("echo listening on port 3333 & ping -n 25 127.0.0.1 >nul"), 8000)));
        QVERIFY(sup.isRunning());
        pid = sup.processId();
        QVERIFY(pid > 0);
        sup.stop();
        QVERIFY(!sup.isRunning());
        // 故意不 waitForReaped——析构兜底必须接住
    }
    QVERIFY2(!processExists(pid), "析构兜底没把进程收干净");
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
    options.monitorCommand.clear();
    options.loadImage = false;

    const QString joined = buildGdbArguments(options).join(QLatin1Char(' '));
    QVERIFY2(!joined.contains(QStringLiteral("monitor reset halt")), qPrintable(joined));
    QVERIFY2(!joined.contains(QStringLiteral("load")), qPrintable(joined));
    QVERIFY(joined.contains(QStringLiteral("break main")));
}

void TestDebugServer::monitorResetCommandMatchesServerDialect()
{
    // J-Link 的 monitor reset 只认数字延时，"halt" 会被拒（复位静默丢失，
    // main 断点等不到）；OpenOCD 方言只属于 pyOCD/OpenOCD。
    QCOMPARE(debugMonitorResetCommand(DebugBackend::JLink),
             QStringLiteral("monitor reset 0"));
    QCOMPARE(debugMonitorResetCommand(DebugBackend::PyOcd),
             QStringLiteral("monitor reset halt"));

    // CLI 会话选项按后端带命令：J-Link 不能再拼出 "monitor reset halt"
    GdbSessionOptions jl;
    jl.monitorCommand = debugMonitorResetCommand(DebugBackend::JLink);
    const QString jargs = buildGdbArguments(jl).join(QLatin1Char(' '));
    QVERIFY2(jargs.contains(QStringLiteral("monitor reset 0")), qPrintable(jargs));
    QVERIFY2(!jargs.contains(QStringLiteral("reset halt")), qPrintable(jargs));
}

void TestDebugServer::chipEraseCommandsMatchBackendDialect()
{
    // 全芯片擦除（eraseMode=chip）按后端方言：J-Link monitor flash erase（V8.12g
    // 真机实测：monitor erase 已被移除，monitor help 列出的是 "flash erase"）；
    // OpenOCD 驱动 mass_erase（F1/F4 都要认得出）；pyOCD 的 gdbserver 没有 erase
    // 命令 → 空，由 CLI/F5 链路改跑 pyocd erase --chip 预擦除进程。
    const QStringList jlinkErase = debugGdbEraseChipCommands(DebugBackend::JLink,
                                                             QStringLiteral("STM32F407ZGT6"));
    QCOMPARE(jlinkErase, QStringList{QStringLiteral("monitor flash erase")});
    const QStringList f1Erase = debugGdbEraseChipCommands(DebugBackend::OpenOcd,
                                                          QStringLiteral("STM32F103ZET6"));
    QCOMPARE(f1Erase.size(), 2);
    QCOMPARE(f1Erase.at(0), QStringLiteral("monitor reset halt"));
    QCOMPARE(f1Erase.at(1), QStringLiteral("monitor stm32f1x mass_erase 0"));
    const QStringList f4Erase = debugGdbEraseChipCommands(DebugBackend::OpenOcd,
                                                          QStringLiteral("STM32F417VG"));
    QCOMPARE(f4Erase.size(), 2);
    QCOMPARE(f4Erase.at(1), QStringLiteral("monitor stm32f4x mass_erase 0"));
    QVERIFY(debugGdbEraseChipCommands(DebugBackend::OpenOcd, QStringLiteral("GRX500AB")).isEmpty());
    QVERIFY(debugGdbEraseChipCommands(DebugBackend::PyOcd, QStringLiteral("STM32F103ZET6")).isEmpty());

    // pyOCD 预擦除命令行：pack/uid 有就带，没有就不带
    const QStringList fullArgs = buildPyocdEraseArguments(
        QStringLiteral("stm32f103ze"),
        QStringLiteral("E:/tools/Keil.STM32F1xx_DFP.2.4.0.pack"), QStringLiteral("07A5"));
    QCOMPARE(fullArgs.size(), 8);
    QCOMPARE(fullArgs.at(0), QStringLiteral("erase"));
    QCOMPARE(fullArgs.at(1), QStringLiteral("--chip"));
    QCOMPARE(fullArgs.at(2), QStringLiteral("--target"));
    QCOMPARE(fullArgs.at(3), QStringLiteral("stm32f103ze"));
    QCOMPARE(fullArgs.at(4), QStringLiteral("--pack"));
    QCOMPARE(fullArgs.at(6), QStringLiteral("--uid"));
    QVERIFY(buildPyocdEraseArguments(QStringLiteral("stm32f407ze"), QString(), QString())
                .contains(QStringLiteral("--target")));
}

void TestDebugServer::gdbArgumentsEraseBeforeLoadAndVerifyAfter()
{
    // 顺序硬约束：全芯片擦除必须在 load 之前（先抹平再写）；校验在 load 之后。
    GdbSessionOptions options;
    options.elfPath = QStringLiteral("C:/build/stm32f103ze");
    options.gdbPort = 3333;
    options.monitorCommand = QStringLiteral("monitor reset halt");
    options.eraseCommands = QStringList{QStringLiteral("monitor reset halt"),
                                        QStringLiteral("monitor stm32f1x mass_erase 0")};
    options.verifySections = true;

    const QStringList args = buildGdbArguments(options);
    const int erasePos = args.indexOf(QStringLiteral("monitor stm32f1x mass_erase 0"));
    const int loadPos = args.indexOf(QStringLiteral("load"));
    const int verifyPos = args.indexOf(QStringLiteral("compare-sections"));
    QVERIFY(erasePos > 0);
    QVERIFY(loadPos > erasePos);
    QVERIFY(verifyPos > loadPos);
    QVERIFY(args.contains(QStringLiteral("break main")));   // 主流程不丢

    // 默认值不带擦除/校验：老工程零行为变化
    GdbSessionOptions plain;
    plain.elfPath = options.elfPath;
    const QString plainJoined = buildGdbArguments(plain).join(QLatin1Char(' '));
    QVERIFY2(!plainJoined.contains(QStringLiteral("mass_erase")), qPrintable(plainJoined));
    QVERIFY2(!plainJoined.contains(QStringLiteral("compare-sections")), qPrintable(plainJoined));
}

// v2.48 M63-①②：复位类型方言 + 烧完复位运行的命令序列与顺序
void TestDebugServer::resetTypeAndRunAfterFlashDialects()
{
    using McuPack::Infra::debugResetRunCommands;
    using McuPack::Infra::debugResetTypeCommands;

    // M63-②：auto/空 = 不配置
    QVERIFY(debugResetTypeCommands(McuPack::Infra::DebugBackend::JLink, QStringLiteral("auto")).isEmpty());
    QVERIFY(debugResetTypeCommands(McuPack::Infra::DebugBackend::JLink, QString()).isEmpty());
    // J-Link：软复位 RSetType 0、复位引脚 RSetType 2、vectreset 无等价
    QCOMPARE(debugResetTypeCommands(McuPack::Infra::DebugBackend::JLink,
                                    QStringLiteral("sysresetreq"))
                 .join(QLatin1Char(' ')),
             QStringLiteral("monitor RSetType 0"));
    QCOMPARE(debugResetTypeCommands(McuPack::Infra::DebugBackend::JLink, QStringLiteral("hw"))
                 .join(QLatin1Char(' ')),
             QStringLiteral("monitor RSetType 2"));
    QVERIFY(debugResetTypeCommands(McuPack::Infra::DebugBackend::JLink,
                                   QStringLiteral("vectreset"))
                .isEmpty());
    // OpenOCD：reset_config 三档
    QCOMPARE(debugResetTypeCommands(McuPack::Infra::DebugBackend::OpenOcd,
                                    QStringLiteral("sysresetreq"))
                 .join(QLatin1Char(' ')),
             QStringLiteral("monitor reset_config sysresetreq"));
    QCOMPARE(debugResetTypeCommands(McuPack::Infra::DebugBackend::OpenOcd,
                                    QStringLiteral("vectreset"))
                 .join(QLatin1Char(' ')),
             QStringLiteral("monitor reset_config vectreset"));
    QCOMPARE(debugResetTypeCommands(McuPack::Infra::DebugBackend::OpenOcd, QStringLiteral("hw"))
                 .join(QLatin1Char(' ')),
             QStringLiteral("monitor reset_config srst_only"));
    // pyOCD 无等价 → UI 置灰的依据
    QVERIFY(debugResetTypeCommands(McuPack::Infra::DebugBackend::PyOcd, QStringLiteral("hw"))
               .isEmpty());

    // M63-①：烧完复位运行的方言
    QCOMPARE(debugResetRunCommands(McuPack::Infra::DebugBackend::JLink)
                 .join(QLatin1Char(' ')),
             QStringLiteral("monitor reset 0 continue"));   // J-Link 只认数字延时（v2.40）
    QCOMPARE(debugResetRunCommands(McuPack::Infra::DebugBackend::OpenOcd)
                 .join(QLatin1Char(' ')),
             QStringLiteral("monitor reset run"));
    QCOMPARE(debugResetRunCommands(McuPack::Infra::DebugBackend::PyOcd).join(QLatin1Char(' ')),
             QStringLiteral("monitor reset continue"));

    // 命令顺序：load → verify → 复位运行（无 break main）；不复位时 break main 还在
    GdbSessionOptions run;
    run.elfPath = QStringLiteral("C:/build/f407ve");
    run.gdbPort = 3333;
    run.verifySections = true;
    run.runAfterFlash = true;
    run.resetRunCommands = debugResetRunCommands(McuPack::Infra::DebugBackend::JLink);
    const QStringList args = buildGdbArguments(run);
    const int loadPos = args.indexOf(QStringLiteral("load"));
    const int verifyPos = args.indexOf(QStringLiteral("compare-sections"));
    const int resetPos = args.indexOf(QStringLiteral("monitor reset 0"));
    const int continuePos = args.lastIndexOf(QStringLiteral("continue"));
    QVERIFY(loadPos > 0);
    QVERIFY(verifyPos > loadPos);
    QVERIFY(resetPos > verifyPos);
    QVERIFY(continuePos > resetPos);
    QVERIFY(!args.contains(QStringLiteral("break main")));
    QVERIFY(!args.contains(QStringLiteral("bt")));

    // 复位类型命令进 preCommands：连接后、monitor reset 之前
    GdbSessionOptions typed;
    typed.elfPath = run.elfPath;
    typed.gdbPort = 3333;
    typed.monitorCommand = QStringLiteral("monitor reset halt");
    typed.preCommands = debugResetTypeCommands(McuPack::Infra::DebugBackend::JLink,
                                               QStringLiteral("hw"));
    const QStringList targs = buildGdbArguments(typed);
    const int prePos = targs.indexOf(QStringLiteral("monitor RSetType 2"));
    const int resetHaltPos = targs.indexOf(QStringLiteral("monitor reset halt"));
    QVERIFY(prePos > 0);
    QVERIFY(resetHaltPos > prePos);
}

void TestDebugServer::halfLineIsNotTreatedAsALine()
{
    // v2.109：QString 版 splitCompleteLines 已删（v2.69 起生产走字节层
    // splitCompleteByteLines，其行缓冲/尾帽语义由 byteLayerSplitsOnNewlines 直测）。
    // 本槽保留 D40 的 capPendingOutputBytes 纯函数断言。
    QByteArray pending("head" + QByteArray(16, 'x') + "tail");
    McuPack::Infra::capPendingOutputBytes(pending, 1000);
    QCOMPARE(pending, QByteArray("head" + QByteArray(16, 'x') + "tail"));  // 未超限不动
    pending = QByteArray(5000, 'a') + QByteArray("LAST");
    McuPack::Infra::capPendingOutputBytes(pending, 8);
    QCOMPARE(pending, QByteArray("aaaaLAST"));   // 保留尾部 8 字节（4 个 a + LAST）
    QCOMPARE(pending.size(), 8);
    pending = QByteArray("short");
    McuPack::Infra::capPendingOutputBytes(pending, 0);   // 非正上限忽略
    QCOMPARE(pending, QByteArray("short"));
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

// ── v2.56 M70-③：OTA 烧镜像方言（§6.4.5 尾定盘）─────────────────────────────────

void TestDebugServer::flashImageDialectsPerBackend()
{
    const QString bin = QStringLiteral("E:/proj/build/stm32f103ze_app.bin");
    const quint32 addr = 0x08040000u;

    // pyOCD：pyocd flash --target --pack --uid -a <bin>（实测：地址是 -a，没有 --address）
    const QStringList pyocd = buildPyocdFlashArguments(
        QStringLiteral("STM32F103ZE"), QStringLiteral("E:/packs/f1.pack"),
        QStringLiteral("A1B2C3"), bin, addr);
    QCOMPARE(pyocd, (QStringList{QStringLiteral("flash"), QStringLiteral("--target"),
                                  QStringLiteral("STM32F103ZE"), QStringLiteral("--pack"),
                                  QStringLiteral("E:/packs/f1.pack"), QStringLiteral("--uid"),
                                  QStringLiteral("A1B2C3"), QStringLiteral("-a"),
                                  QStringLiteral("0x08040000"), bin}));
    // 无 pack / 无 uid 时对应参数整对缺席（不是空串占位）
    const QStringList bare = buildPyocdFlashArguments(
        QStringLiteral("STM32F103ZE"), QString(), QString(), bin, addr);
    QVERIFY(!bare.contains(QStringLiteral("--pack")));
    QVERIFY(!bare.contains(QStringLiteral("--uid")));
    QVERIFY(bare.last() == bin);

    // OpenOCD：单进程脚本 init/reset halt/flash write_image erase/verify_image/shutdown
    QString error;
    const QStringList ocd = buildOpenocdFlashArguments(
        QStringLiteral("STM32F103ZE"), QStringLiteral("cmsis-dap"), QString(), bin, addr, &error);
    QVERIFY(ocd.contains(QStringLiteral("-f")));
    QVERIFY(ocd.contains(QStringLiteral("target/stm32f1x.cfg")));
    QVERIFY(ocd.contains(QStringLiteral("flash write_image erase {E:/proj/build/stm32f103ze_app.bin} 0x08040000")));
    QVERIFY(ocd.contains(QStringLiteral("verify_image {E:/proj/build/stm32f103ze_app.bin} 0x08040000")));
    QVERIFY(ocd.last() == QStringLiteral("shutdown"));
    QVERIFY(error.isEmpty());
    // 带探针序列号 → adapter serial 进 -c；认不出的器件 → 空表 + 人话
    const QStringList ocdUid = buildOpenocdFlashArguments(
        QStringLiteral("STM32F103ZE"), QStringLiteral("cmsis-dap"),
        QStringLiteral("SN123"), bin, addr, &error);
    QVERIFY(ocdUid.contains(QStringLiteral("adapter serial {SN123}")));
    QString error2;
    QVERIFY(buildOpenocdFlashArguments(QStringLiteral("STM32XXX"), QStringLiteral("cmsis-dap"),
                                              QString(), bin, addr, &error2).isEmpty());
    QVERIFY(!error2.isEmpty());
    QString error3;
    QVERIFY(buildOpenocdFlashArguments(QStringLiteral("STM32F103ZE"), QStringLiteral("what-probe"),
                                              QString(), bin, addr, &error3).isEmpty());
    QVERIFY(!error3.isEmpty());

    // A6：含空格/中文的路径不切词（Tcl 花括号 / commander 双引号）；花括号/引号
    // 无法安全落脚本 → 报错拒拼，不静默烧错地址
    const QString spacedBin = QStringLiteral("E:/My Projects/stm32 app.bin");
    QString error4;
    const QStringList ocdSpaced = buildOpenocdFlashArguments(
        QStringLiteral("STM32F103ZE"), QStringLiteral("cmsis-dap"), QString(),
        spacedBin, addr, &error4);
    QVERIFY(ocdSpaced.contains(
        QStringLiteral("flash write_image erase {E:/My Projects/stm32 app.bin} 0x08040000")));
    QVERIFY(error4.isEmpty());
    QString error5;
    QVERIFY(buildOpenocdFlashArguments(QStringLiteral("STM32F103ZE"), QStringLiteral("cmsis-dap"),
                                              QString(), QStringLiteral("E:/a}b.bin"),
                                              addr, &error5).isEmpty());
    QVERIFY(error5.contains(QStringLiteral("{ }")));
    const QStringList jlinkSpaced = buildJlinkFlashCommands(spacedBin, addr);
    QCOMPARE(jlinkSpaced[0], QStringLiteral("loadfile \"E:/My Projects/stm32 app.bin\",0x08040000"));
    QString jlinkError;
    QVERIFY(buildJlinkFlashCommands(QStringLiteral("E:/a\"b.bin"), addr, &jlinkError).isEmpty());
    QVERIFY(!jlinkError.isEmpty());

    // J-Link commander：脚本三行 + 命令行 -device/-if/-speed/-autoconnect/-CommandFile
    const QStringList cmds = buildJlinkFlashCommands(bin, addr);
    QCOMPARE(cmds.size(), 3);
    QCOMPARE(cmds[0], QStringLiteral("loadfile \"E:/proj/build/stm32f103ze_app.bin\",0x08040000"));
    QCOMPARE(cmds[1], QStringLiteral("verifybin \"E:/proj/build/stm32f103ze_app.bin\",0x08040000"));
    QCOMPARE(cmds[2], QStringLiteral("exit"));
    const QStringList jargs = buildJlinkCommanderArguments(QStringLiteral("STM32F103ZE"),
                                                                  QStringLiteral("C:/temp/x.jlink"));
    QVERIFY(jargs.contains(QStringLiteral("-device")));
    QVERIFY(jargs.contains(QStringLiteral("STM32F103ZE")));
    QVERIFY(jargs.contains(QStringLiteral("-CommandFile")));
    QVERIFY(jargs.contains(QStringLiteral("C:/temp/x.jlink")));
}

void TestDebugServer::jlinkCommanderResolverPrefersExplicitDir()
{
    // 显式目录里有 JLink.exe → 直接用它；目录里没有 → 回落到 SEGGER 根/PATH（这台机器
    // 上可能真装着 J-Link，所以这里只断言"非空即显式命中"这一半）
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString exe = dir.filePath(QStringLiteral("JLink.exe"));
    QFile(exe).open(QIODevice::WriteOnly);
    QCOMPARE(resolveJlinkCommanderExecutable(dir.path(), QString()), exe);
    // 名单就两个名字（Windows/Linux 各一），别让 GDB server 的名单混进来
    QVERIFY(jlinkCommanderExecutableNames().contains(QStringLiteral("JLink.exe")));
    QVERIFY(jlinkCommanderExecutableNames().contains(QStringLiteral("JLinkExe")));
    QCOMPARE(jlinkCommanderExecutableNames().size(), 2);
}

void TestDebugServer::flashRunVerdictUsesGdbOutputNotProcessExit()
{
    using McuPack::Infra::evaluateFlashRun;
    using McuPack::Infra::flashRunGdbWaitMs;
    using McuPack::Infra::FlashRunVerdict;

    // 一份 J-Link --run 的典型输出：连上 → load 落段 → 复位运行 → continue 卡住。
    // 进程不会自己退出，但烧录已经是成功的（A2 修的就是"拿退出当判据"）。
    const QString ok = QStringLiteral(
        "Remote debugging using localhost:3333\n"
        "monitor reset 0\n"
        "Loading section .text, size 0x1a2c lma 0x8000000\n"
        "Loading section .data, size 0x10 lma 0x8001a2c\n"
        "Start address 0x8000100, load size 6812\n"
        "Transfer rate: 24 KB/sec, 120 bytes/write.\n");
    QVERIFY2(evaluateFlashRun(ok, true).verdict == FlashRunVerdict::Succeeded,
             "load 证据齐全的 --run 输出必须判成功");

    // --no-load：只复位运行，不要求 Loading section
    const QString attachOnly = QStringLiteral("Remote debugging using localhost:3333\n");
    QVERIFY2(evaluateFlashRun(attachOnly, false).verdict == FlashRunVerdict::Succeeded,
             "--no-load 时只要连上就算成功");

    // v2.122：真机 attach 的 gdb 13.2 -batch -nx 输出只有 PC 行 + detach 行，
    // 不打 "Remote debugging using" banner；detach 行的 "Remote target" 须作等价连接证据
    const QString realAttach = QStringLiteral(
        "0x08000224 in ?? ()\n"
        "[Inferior 1 (Remote target) detached]\n");
    QVERIFY2(evaluateFlashRun(realAttach, false).verdict == FlashRunVerdict::Succeeded,
             "真机 attach 的 detach 行（Remote target）须判为连接证据");
    QVERIFY2(evaluateFlashRun(realAttach, true).verdict == FlashRunVerdict::NoEvidence,
             "detach 行虽是连接证据，但要求 load 时仍须落段证据");

    // verify 不一致：即便前面 Loading section 齐全也要判失败（失败行优先于成功证据）
    const QString mismatch = ok
        + QStringLiteral("Section .text, range 0x8000000..0x8001a2c: MIS-MATCH!\n");
    QVERIFY2(evaluateFlashRun(mismatch, true).verdict == FlashRunVerdict::Failed,
             "compare-sections 的 MIS-MATCH 必须一票否决");
    QVERIFY(evaluateFlashRun(mismatch, true).reason.contains(QStringLiteral("mis-match")));

    // 明确的连接/写 flash 失败
    QVERIFY2(evaluateFlashRun(ok + QStringLiteral("Remote connection closed\n"), true).verdict
                 == FlashRunVerdict::Failed,
             "连接断开不能算烧录成功");
    QVERIFY2(evaluateFlashRun(ok + QStringLiteral("Error writing to flash\n"), true).verdict
                 == FlashRunVerdict::Failed,
             "写 flash 报错不能算烧录成功");

    // 证据不足：空输出、或连上了却没下载任何段 —— 一律不假装成功
    QVERIFY2(evaluateFlashRun(QString(), true).verdict == FlashRunVerdict::NoEvidence,
             "空输出不能判成功");
    QVERIFY2(evaluateFlashRun(attachOnly, true).verdict == FlashRunVerdict::NoEvidence,
             "要求 load 却看不到落段证据，不能判成功");
    QVERIFY(evaluateFlashRun(attachOnly, true).reason.contains(QStringLiteral("Loading section")));

    // 关键词必须收窄：源码调试信息缺失的 warning 常带 No such file or directory，
    // 不能把这种正常噪音误判成烧录失败（这正是"复用宽泛 error"会咬人的场景）。
    const QString withWarning = ok
        + QStringLiteral("warning: main.c: No such file or directory.\n");
    QVERIFY2(evaluateFlashRun(withWarning, true).verdict == FlashRunVerdict::Succeeded,
             "源码路径 warning 不得误伤烧录判据");

    // v2.153：--run 被 kill 收口的真机输出（pyOCD + gdb 10.3）——无 banner、
    // 无 detach 行，只有 load 段证据。load 本身蕴含连接成功，必须判成功。
    const QString killedRun = QStringLiteral(
        "delay (n=551146) at main.c:69\n"
        "Loading section .text, size 0x1b6f lma 0x8000000\n"
        "Start address 0x080002c8, load size 7159\n"
        "Transfer rate: 548 bytes/sec, 1022 bytes/write.\n");
    QVERIFY2(evaluateFlashRun(killedRun, true).verdict == FlashRunVerdict::Succeeded,
             "kill 收口的 --run 输出（只有 load 证据）必须判成功");

    // 反例：连上但没 load（--no-load 被 kill）→ 仍要连接证据（banner/detach）
    QVERIFY2(evaluateFlashRun(QStringLiteral("0x08000224 in ?? ()\n"), false).verdict
                 == FlashRunVerdict::NoEvidence,
             "被 kill 的 --no-load 会话无连接证据，不能假装成功");

    // v2.159（§6.6.18）：连接证据补 server 交互回显。真机（pyOCD attach 运行中
    // 目标）gdb 10.3 -batch 不打 banner，被 kill 收口也没 detach 行，输出只有
    // PC 行 + monitor 回显 "Resetting target with halt"——回应只有连上 server
    // 才打得出，必须算连接证据（loadImage=false 路径）。
    const QString pyocdAttachEcho = QStringLiteral(
        "0x08000224 in ?? ()\n"
        "Resetting target with halt\n");
    QVERIFY2(evaluateFlashRun(pyocdAttachEcho, false).verdict == FlashRunVerdict::Succeeded,
             "monitor 回显（Resetting target）须判为连接证据——--no-load/attach 被 kill 的会话不再误报 E063");

    // §6.6.17 第 2 条的原始真机序列（attach 运行中目标）：PC 行 + 复位回显 +
    // load 段。loadImage=true 时走 load 证据前置分支，同样必须成功。
    const QString pyocdAttachLoad = pyocdAttachEcho
        + QStringLiteral("Loading section .text, size 0x1b6f lma 0x8000000\n"
                         "Transfer rate: 548 bytes/sec, 1022 bytes/write.\n");
    QVERIFY2(evaluateFlashRun(pyocdAttachLoad, true).verdict == FlashRunVerdict::Succeeded,
             "pyOCD attach 运行中目标的真机输出序列（复位回显 + load 段）必须判成功");

    // 等待窗口：默认 30 s 不再白等，区间内照 --timeout，下限 3 s
    QCOMPARE(flashRunGdbWaitMs(30), 8000);
    QCOMPARE(flashRunGdbWaitMs(5), 5000);
    QCOMPARE(flashRunGdbWaitMs(1), 3000);
    QCOMPARE(flashRunGdbWaitMs(0), 3000);
}

// v2.153：continue 竞态兜底判据（纯函数 debugStopMainNeedsContinueRetry）。
// 真机样例（Air32 CMSIS-DAP + pyOCD gdbserver + F103ZE）：load 后首 continue 被
// 陈旧停止事件吞掉，gdb 收到信号停、PC 落 SRAM（符号误解析到数据表），断点永不命中。
void TestDebugServer::stopMainContinueRetryHeuristic()
{
    using McuPack::Infra::debugStopMainNeedsContinueRetry;

    // 正例：真机竞态指纹——连接+load 证据齐全、无失败标记、断点没中、PC 落 SRAM
    const QString swallowed = QStringLiteral(
        "0x20000004 in APBAHBPrescTable ()\n"
        "Resetting target with halt\n"
        "Successfully halted device on reset\n"
        "Loading section .text, size 0x1b6f lma 0x8000000\n"
        "Start address 0x080002c8, load size 7159\n"
        "Breakpoint 1 at 0x8000240: main.c:76\n"
        "0x20000004 in APBAHBPrescTable ()\n"
        "pc             0x20000004          0x20000004 <APBAHBPrescTable>\n"
        "#0  0x20000004 in APBAHBPrescTable ()\n"
        "[Inferior 1 (Remote target) detached]\n");
    QVERIFY2(debugStopMainNeedsContinueRetry(swallowed, true),
             "竞态指纹（PC 落 SRAM + load 证据 + 无命中）必须触发重试");

    // 反例 1：断点正常命中 → 不重试（注意 "Breakpoint 1 at" 不算命中）
    QVERIFY2(!debugStopMainNeedsContinueRetry(QStringLiteral(
                 "Loading section .text, size 0x1b6f lma 0x8000000\n"
                 "Breakpoint 1 at 0x8000240\n"
                 "Breakpoint 1, main () at main.c:76\n"
                 "pc             0x08000240          0x08000240 <main+4>\n"
                 "[Inferior 1 (Remote target) detached]\n"),
             true),
             "断点命中不兜底；\"Breakpoint 1 at\"（打断点）不是命中证据");

    // 反例 2：loadImage=true 且没有 load 证据（空片/连接失败会话）→ 不重试
    //（重试救不了空片）
    QVERIFY2(!debugStopMainNeedsContinueRetry(QStringLiteral(
                 "0x20000004 in ?? ()\n"
                 "pc             0x20000004          0x20000004\n"
                 "[Inferior 1 (Remote target) detached]\n"),
             true),
             "PC 落 SRAM 但无 load 证据 → 是空片/连接问题，不是 continue 竞态");

    // 反例 2b（v2.155）：同一输出在 no-load 会话（loadImage=false）下必须重试——
    // --no-load 本来就没有 load 证据，只查连接 + 无失败标记
    QVERIFY2(debugStopMainNeedsContinueRetry(QStringLiteral(
                 "0x20000004 in ?? ()\n"
                 "pc             0x20000004          0x20000004\n"
                 "[Inferior 1 (Remote target) detached]\n"),
             false),
             "no-load 会话的 SRAM 竞态同样要兜底（v2.155 真机复现）");

    // 反例 3：含失败标记（烧写失败）→ 不重试（重试救不了坏 flash）
    QVERIFY2(!debugStopMainNeedsContinueRetry(QStringLiteral(
                 "Loading section .text, size 0x1b6f lma 0x8000000\n"
                 "Error writing to flash\n"
                 "pc             0x20000004          0x20000004\n"
                 "[Inferior 1 (Remote target) detached]\n"),
             true),
             "烧写失败不能触发 continue 兜底");

    // 反例 4：PC 在 Flash（跑飞但不在 SRAM）→ 不重试（不是这个竞态的指纹）
    QVERIFY2(!debugStopMainNeedsContinueRetry(QStringLiteral(
                 "Loading section .text, size 0x1b6f lma 0x8000000\n"
                 "pc             0x08000abc          0x08000abc\n"
                 "[Inferior 1 (Remote target) detached]\n"),
             true),
             "PC 落 Flash 不是 SRAM 竞态，兜底不适用");
}

// v2.68（评审 A3 / P1）：F5 连接命令序列以前硬编码在 factory.cpp，工程的
// timeoutSec / 复位类型 / 擦除 / 校验只进 CLI，F5 一律 set remotetimeout 30。
// 先钉「默认参数逐字节等价」的回归基线（真机验证过的时序不能悄悄变），
// 再逐项证明「改设置 → F5 输出真的变」。
void TestDebugServer::f5ConnectCommandsHonourProjectSettings()
{
    using McuPack::Infra::F5ConnectOptions;
    using McuPack::Infra::buildF5ConnectCommands;
    using McuPack::Infra::clampRemoteTimeout;

    const QString baseline =
        buildF5ConnectCommands(F5ConnectOptions{}).join(QLatin1Char('\n'));
    QCOMPARE(baseline, QStringLiteral(
                           "set remotetimeout 30\n"
                           "set mem inaccessible-by-default off\n"
                           "load\n"
                           "compare-sections\n"
                           "monitor reset halt"));

    // A3 核心：timeoutSec 真接线，而且只动那一行
    F5ConnectOptions timed;
    timed.timeoutSec = 90;
    const QStringList timedCmds = buildF5ConnectCommands(timed);
    QCOMPARE(timedCmds.first(), QStringLiteral("set remotetimeout 90"));
    const QStringList baseCmds = buildF5ConnectCommands(F5ConnectOptions{});
    QCOMPARE(timedCmds.size(), baseCmds.size());
    for (int i = 1; i < timedCmds.size(); ++i)
        QCOMPARE(timedCmds.at(i), baseCmds.at(i));

    // 钳位边界：0 / 负数回落默认，超大封顶，合法值照收
    QCOMPARE(clampRemoteTimeout(30), 30);
    QCOMPARE(clampRemoteTimeout(0), 30);
    QCOMPARE(clampRemoteTimeout(-5), 30);
    QCOMPARE(clampRemoteTimeout(1), 1);
    QCOMPARE(clampRemoteTimeout(99999), 600);
    F5ConnectOptions illegal;
    illegal.timeoutSec = 0;
    QCOMPARE(buildF5ConnectCommands(illegal).first(),
             QStringLiteral("set remotetimeout 30"));

    // 组合：J-Link + 硬件复位 + 全片擦除 + 关校验，顺序不能乱
    F5ConnectOptions j;
    j.backend = DebugBackend::JLink;
    j.resetType = QStringLiteral("hw");
    j.eraseMode = QStringLiteral("chip");
    j.deviceName = QStringLiteral("STM32F103ZE");
    j.flashVerify = false;
    j.timeoutSec = 5;
    const QStringList cmds = buildF5ConnectCommands(j);
    QCOMPARE(cmds.first(), QStringLiteral("set remotetimeout 5"));
    QVERIFY(cmds.contains(QStringLiteral("monitor RSetType 2")));
    QVERIFY(cmds.contains(QStringLiteral("monitor flash erase")));
    QVERIFY(!cmds.contains(QStringLiteral("compare-sections")));
    QCOMPARE(cmds.last(), QStringLiteral("monitor reset 0"));
    QVERIFY(cmds.indexOf(QStringLiteral("load"))
            > cmds.indexOf(QStringLiteral("monitor flash erase")));
    QVERIFY(cmds.indexOf(QStringLiteral("load"))
            < cmds.indexOf(QStringLiteral("monitor reset 0")));

    // 老工程可能把擦除模式写成大写，比较必须大小写不敏感
    F5ConnectOptions upper;
    upper.eraseMode = QStringLiteral("CHIP");
    upper.backend = DebugBackend::JLink;
    QVERIFY(buildF5ConnectCommands(upper).contains(QStringLiteral("monitor flash erase")));

    // v2.114（M3 attach）：仅连接模式只发两条连接前置——load/校验/复位/
    // 擦除一律不发（这些命令会改变目标状态，与 attach 语义冲突）。
    // 用"所有会改状态的开关都打开"的配置测，证明 attach 分支无条件截断。
    F5ConnectOptions att;
    att.attachOnly = true;
    att.backend = DebugBackend::JLink;
    att.resetType = QStringLiteral("hw");
    att.eraseMode = QStringLiteral("chip");
    att.deviceName = QStringLiteral("STM32F103ZE");
    att.flashVerify = true;
    const QStringList attCmds = buildF5ConnectCommands(att);
    QCOMPARE(attCmds, QStringList({QStringLiteral("set remotetimeout 30"),
                                   QStringLiteral("set mem inaccessible-by-default off")}));
    QVERIFY(!attCmds.contains(QStringLiteral("load")));
    QVERIFY(!attCmds.contains(QStringLiteral("compare-sections")));
    QVERIFY(!attCmds.contains(QStringLiteral("monitor RSetType 2")));
    QVERIFY(!attCmds.contains(QStringLiteral("monitor flash erase")));
    // attach 仍尊重超时设置（只截状态变更命令，不截连接前置）
    att.timeoutSec = 90;
    QCOMPARE(buildF5ConnectCommands(att).first(), QStringLiteral("set remotetimeout 90"));
    // 默认 false 时基线逐字节不变（真机验证过的时序不能悄悄变）
    QCOMPARE(buildF5ConnectCommands(F5ConnectOptions{}).join(QLatin1Char('\n')), baseline);
}

// v2.163（§6.6.14 留项收口）：F5 复位运行真接线的前缀侧契约——
// runAfterFlash=true 时序列尾部不发「复位停住」（monitor reset halt），前缀到
// load/verify 为止；方言序列 debugResetRunCommands(backend) 由调用方在软启动/
// DWT/看门注入全部完成之后尾追（continue 必须是整批命令的最后一条，否则运行中
// 的 gdb 内存写会打断目标）。attach 与 run 同时置位时 attach 优先（无条件截断）。
void TestDebugServer::f5RunAfterFlashOmitsResetHalt()
{
    using McuPack::Infra::F5ConnectOptions;
    using McuPack::Infra::buildF5ConnectCommands;
    using McuPack::Infra::debugResetRunCommands;

    // runAfterFlash=true：尾部无复位停住，前缀末条是校验（方言留给调用方尾追）
    F5ConnectOptions run;
    run.runAfterFlash = true;
    const QStringList runCmds = buildF5ConnectCommands(run);
    QVERIFY2(!runCmds.contains(QStringLiteral("monitor reset halt")),
             qPrintable(runCmds.join(QLatin1Char('\n'))));
    QCOMPARE(runCmds.last(), QStringLiteral("compare-sections"));
    // load/verify 仍在（复位运行照常烧录校验）
    QVERIFY(runCmds.contains(QStringLiteral("load")));

    // 调用方尾追的方言三后端逐字（与 CLI --run 同一份 debugResetRunCommands）
    QCOMPARE(debugResetRunCommands(DebugBackend::JLink)
                 .join(QLatin1Char(' ')),
             QStringLiteral("monitor reset 0 continue"));
    QCOMPARE(debugResetRunCommands(DebugBackend::PyOcd).join(QLatin1Char(' ')),
             QStringLiteral("monitor reset continue"));

    // attach 与 run 同时置位：attach 优先，只出两条连接前置（不改目标状态）
    F5ConnectOptions att = run;
    att.attachOnly = true;
    const QStringList attCmds = buildF5ConnectCommands(att);
    QCOMPARE(attCmds.size(), 2);
    QVERIFY(!attCmds.contains(QStringLiteral("load")));
    QVERIFY(!attCmds.contains(QStringLiteral("monitor reset")));

    // 默认 false：逐字节回归基线（真机验证过的 load / 复位停住时序不能悄悄变）
    QCOMPARE(buildF5ConnectCommands(F5ConnectOptions{}).join(QLatin1Char('\n')),
             QStringLiteral("set remotetimeout 30\n"
                            "set mem inaccessible-by-default off\n"
                            "load\n"
                            "compare-sections\n"
                            "monitor reset halt"));
}

// v2.164（§6.6.23）：OpenOCD F5 复位运行放开。两份方言各归各的入口：
// CLI --run 用 debugResetRunCommands（monitor reset run，真机已验不许漂移）；
// F5 尾追 debugMonitorResetCommand（monitor reset halt，续跑归引擎 -exec-continue，
// 防「目标先跑、引擎再 continue」失配——v2.163 教训Ⅱ同型）。
void TestDebugServer::openocdRunAfterFlashDialects()
{
    using McuPack::Infra::F5ConnectOptions;
    using McuPack::Infra::buildF5ConnectCommands;
    using McuPack::Infra::debugMonitorResetCommand;
    using McuPack::Infra::debugResetRunCommands;

    // CLI 方言逐字基线（2026-12-06 真机探针 EXIT=0 + COM8 tick 连续的那条序列）
    QCOMPARE(debugResetRunCommands(DebugBackend::OpenOcd).join(QLatin1Char(' ')),
             QStringLiteral("monitor reset run"));
    // F5 复位段 = 复位停住（与 pyOCD 同型：引擎统一收口续跑）
    QCOMPARE(debugMonitorResetCommand(DebugBackend::OpenOcd),
             QStringLiteral("monitor reset halt"));

    // F5 连接前缀对 OpenOCD 同样适用：runAfterFlash=true 时尾部无复位停住，
    // 复位段由 recipe 尾追（前缀后端无关，回归护栏防「顺手」改坏三后端共用串）
    F5ConnectOptions run;
    run.runAfterFlash = true;
    const QStringList runCmds = buildF5ConnectCommands(run);
    QVERIFY2(!runCmds.contains(QStringLiteral("monitor reset halt")),
             qPrintable(runCmds.join(QLatin1Char('\n'))));
    QCOMPARE(runCmds.last(), QStringLiteral("compare-sections"));
}

// v2.120（M3 attach CLI 链）：gdb 会话 attachOnly 截断。
// 与 F5 的 buildF5ConnectCommands attach 分支对称——所有会改变目标状态的开关
// 全开时仍能证明无条件截断；默认 false 时逐字节不变（真机验证过的时序不漂移）。
void TestDebugServer::attachOnlyGdbArgumentsTruncate()
{
    GdbSessionOptions att;
    att.elfPath = QStringLiteral("C:/build/stm32f103ze");
    att.gdbPort = 3333;
    att.attachOnly = true;
    // 所有状态变更开关全开：证明 attach 分支无条件截断，不靠调用方先清干净
    att.monitorCommand = QStringLiteral("monitor reset halt");
    att.loadImage = true;
    att.verifySections = true;
    att.preCommands = {QStringLiteral("monitor RSetType 2")};
    att.eraseCommands = {QStringLiteral("monitor flash erase")};
    att.runAfterFlash = true;
    att.resetRunCommands = {QStringLiteral("monitor reset 0"), QStringLiteral("continue")};

    const QString joined = buildGdbArguments(att).join(QLatin1Char(' '));
    // 连接前置必须保留（读寄存器/断点要用）
    QVERIFY2(joined.contains(QStringLiteral("-ex target extended-remote localhost:3333")),
             qPrintable(joined));
    QVERIFY2(joined.contains(QStringLiteral("-ex set mem inaccessible-by-default off")),
             qPrintable(joined));
    // 会改变目标状态的一律不发
    QVERIFY2(!joined.contains(QStringLiteral("monitor reset")), qPrintable(joined));
    QVERIFY2(!joined.contains(QStringLiteral("compare-sections")), qPrintable(joined));
    QVERIFY2(!joined.contains(QStringLiteral("monitor RSetType")), qPrintable(joined));
    QVERIFY2(!joined.contains(QStringLiteral("monitor flash erase")), qPrintable(joined));
    QVERIFY2(!joined.contains(QStringLiteral("break main")), qPrintable(joined));
    QVERIFY2(!joined.contains(QStringLiteral("continue")), qPrintable(joined));
    // elf 仍要给 gdb 取符号表（attach 要能看函数名/打断点）
    QVERIFY2(joined.contains(QStringLiteral("C:/build/stm32f103ze")), qPrintable(joined));

    // 默认 false：与非 attach 基线逐字节一致（跑一遍关键命令确认未被截断误伤）
    GdbSessionOptions normal;
    normal.elfPath = QStringLiteral("C:/build/stm32f103ze");
    normal.gdbPort = 3333;
    const QString normalJoined = buildGdbArguments(normal).join(QLatin1Char(' '));
    QVERIFY2(normalJoined.contains(QStringLiteral("break main")), qPrintable(normalJoined));
    QVERIFY2(normalJoined.contains(QStringLiteral("load")), qPrintable(normalJoined));
}

// B1-1（v2.148）：F5 与 CLI 共享命令段逐字节等价。
// B1 复核（规划文档 §五）：方言命令（复位类型/擦除）与判据早已共享，残量是
// 两端各拼一遍"段顺序"。本用例钉三件事：
//   ① 共享纯函数的段内容 = 既有方言函数的组合（三后端逐一对）；
//   ② F5 与 CLI 消费同一份共享段 → 段内容逐字节等价；
//   ③ 不对称面钉住：F5 独有 remotetimeout；CLI 独有 confirm/pagination/remote；
//      monitor reset 位置 B1-2（v2.150）起两端统一为 load 后——改时序就是改这里。
void TestDebugServer::b1SharedSegmentsByteEqualAcrossF5AndCli()
{
    using McuPack::Infra::buildF5ConnectCommands;
    using McuPack::Infra::debugGdbEraseChipCommands;
    using McuPack::Infra::debugLoadVerifyGdbCommands;
    using McuPack::Infra::debugMonitorResetCommand;
    using McuPack::Infra::debugPreLoadGdbCommands;
    using McuPack::Infra::debugResetTypeCommands;
    using McuPack::Infra::F5ConnectOptions;

    const DebugBackend backends[] = {DebugBackend::PyOcd, DebugBackend::JLink,
                                     DebugBackend::OpenOcd};
    const QString resetType = QStringLiteral("hw");
    const QString deviceName = QStringLiteral("STM32F103ZE");

    for (const DebugBackend backend : backends) {
        // ① 段内容 = 方言函数组合（eraseChip 开关两态）
        const QStringList preLoad =
            debugPreLoadGdbCommands(backend, resetType, true, deviceName);
        QCOMPARE(preLoad, debugResetTypeCommands(backend, resetType)
                              + debugGdbEraseChipCommands(backend, deviceName));
        QCOMPARE(debugPreLoadGdbCommands(backend, resetType, false, deviceName),
                 debugResetTypeCommands(backend, resetType));

        const QStringList loadVerify = debugLoadVerifyGdbCommands(true, true);
        QCOMPARE(loadVerify, QStringList({QStringLiteral("load"),
                                          QStringLiteral("compare-sections")}));
        QCOMPARE(debugLoadVerifyGdbCommands(true, false),
                 QStringList{QStringLiteral("load")});
        QCOMPARE(debugLoadVerifyGdbCommands(false, true),
                 QStringList{QStringLiteral("compare-sections")});
        QCOMPARE(debugLoadVerifyGdbCommands(false, false), QStringList());

        // ② F5：连接前置 2 条 + 共享 load 前段 + 共享 load/verify 段 + monitor reset
        F5ConnectOptions f5;
        f5.backend = backend;
        f5.resetType = resetType;
        f5.eraseMode = QStringLiteral("chip");
        f5.deviceName = deviceName;
        f5.flashVerify = true;
        const QStringList f5Cmds = buildF5ConnectCommands(f5);
        QCOMPARE(f5Cmds.mid(2), preLoad + loadVerify
                                    + QStringList{debugMonitorResetCommand(backend)});

        // ② CLI：同源字段拼出的 gdb -ex 序列，共享段与 F5 逐字节一致
        GdbSessionOptions cli;
        cli.elfPath = QStringLiteral("C:/build/probe");
        cli.gdbPort = 3333;
        cli.monitorCommand = debugMonitorResetCommand(backend);
        cli.preCommands = debugResetTypeCommands(backend, resetType);
        cli.eraseCommands = debugGdbEraseChipCommands(backend, deviceName);
        cli.loadImage = true;
        cli.verifySections = true;
        const QStringList cliArgs = buildGdbArguments(cli);
        QStringList cliGdbCmds;
        for (int i = 0; i < cliArgs.size(); ++i) {
            if (cliArgs.at(i) == QStringLiteral("-ex") && i + 1 < cliArgs.size())
                cliGdbCmds << cliArgs.at(i + 1);
        }
        const QString monitor = debugMonitorResetCommand(backend);
        // 结构：4 条连接前置 + 复位类型 + 擦除 + load/verify 段 + monitor + break main 尾
        // （B1-2：monitor reset 已统一挪到 load 后，两端同序）
        const int rtSize = cli.preCommands.size();
        const int eraseSize = cli.eraseCommands.size();
        QVERIFY2(cliGdbCmds.size() == 4 + rtSize + eraseSize + loadVerify.size() + 1 + 4,
                 qPrintable(cliGdbCmds.join(QLatin1Char(' | '))));
        QCOMPARE(cliGdbCmds.mid(4, rtSize), debugResetTypeCommands(backend, resetType));
        QCOMPARE(cliGdbCmds.mid(4 + rtSize, eraseSize),
                 debugGdbEraseChipCommands(backend, deviceName));
        QCOMPARE(cliGdbCmds.mid(4 + rtSize + eraseSize, loadVerify.size()), loadVerify);
        QCOMPARE(cliGdbCmds.at(4 + rtSize + eraseSize + loadVerify.size()), monitor);

        // ③ 已知不对称按现状钉住（B1-2 的改动面）
        // F5 独有 remotetimeout；CLI 不发（batch 会话历史口径）
        QVERIFY(f5Cmds.first().startsWith(QStringLiteral("set remotetimeout")));
        for (const QString &c : cliGdbCmds)
            QVERIFY2(!c.startsWith(QStringLiteral("set remotetimeout")),
                     qPrintable(c));
        // monitor reset 位置：B1-2 统一后两端都在 load 后（真机验证过的 F5 时序）。
        // 两端都须用 lastIndexOf——OpenOCD 全片擦除段自带一条 monitor reset halt
        // （擦除段内容），indexOf 会命中它；专用复位在 compare-sections 之后
        QVERIFY2(cliGdbCmds.indexOf(QStringLiteral("compare-sections"))
                     < cliGdbCmds.lastIndexOf(monitor),
                 qPrintable(monitor));
        QVERIFY2(f5Cmds.lastIndexOf(monitor) > f5Cmds.indexOf(QStringLiteral("load")),
                 qPrintable(monitor));
    }
}

// v2.115（M3 适配器速率）：三后端方言拼装 + 零值基线 + 钳位。
// 关键回归：speedKhz=0 时三后端命令行与 v2.114 逐字节一致（J-Link 仍 4000）。
void TestDebugServer::speedKhzReachesEachBackendDialect()
{
    using McuPack::Infra::clampSpeedKhz;

    // 钳位：0/负数 → 0（不覆盖）；正数钳到 [1,12000]
    QCOMPARE(clampSpeedKhz(0), 0);
    QCOMPARE(clampSpeedKhz(-5), 0);
    QCOMPARE(clampSpeedKhz(1), 1);
    QCOMPARE(clampSpeedKhz(4000), 4000);
    QCOMPARE(clampSpeedKhz(12000), 12000);
    QCOMPARE(clampSpeedKhz(12001), 12000);
    QCOMPARE(clampSpeedKhz(999999), 12000);

    // 零值基线：默认 req（speedKhz=0）三后端都不带新参数
    DebugServerRequest py = serverReq(DebugBackend::PyOcd,
        QStringLiteral("D:/tools/pyocd/pyocd.exe"), QStringLiteral("STM32F103ZET6"),
        QString(), 3333, true);
    QVERIFY(!buildDebugServerPlan(py).arguments.contains(QStringLiteral("--frequency")));
    DebugServerRequest jl = serverReq(DebugBackend::JLink,
        QStringLiteral("D:/SEGGER/JLinkGDBServerCL.exe"), QStringLiteral("STM32F103ZE"),
        QString(), 3400, false);
    const QStringList jlBase = buildDebugServerPlan(jl).arguments;
    QCOMPARE(jlBase.at(jlBase.indexOf(QStringLiteral("-speed")) + 1), QStringLiteral("4000"));
    DebugServerRequest oc = serverReq(DebugBackend::OpenOcd,
        QStringLiteral("D:/openocd/openocd.exe"), QStringLiteral("STM32F103ZET6"),
        QString(), 3333, true);
    oc.probeKind = QStringLiteral("stlink");
    QVERIFY(!buildDebugServerPlan(oc).arguments.contains(QStringLiteral("adapter speed")));

    // pyOCD：--frequency <n>。v2.155（真机修正）：pyOCD --frequency 单位是 Hz，
    // J-Link/OpenOCD 才是 kHz——pyOCD 方言下发前须 ×1000（填 2000 想要 2 MHz）
    py.speedKhz = 2000;
    const QStringList pyArgs = buildDebugServerPlan(py).arguments;
    QCOMPARE(pyArgs.at(pyArgs.indexOf(QStringLiteral("--frequency")) + 1),
             QStringLiteral("2000000"));

    // J-Link：-speed <n>（4000 保留位置，值改为显式配置）
    jl.speedKhz = 1800;
    const QStringList jlArgs = buildDebugServerPlan(jl).arguments;
    QCOMPARE(jlArgs.at(jlArgs.indexOf(QStringLiteral("-speed")) + 1), QStringLiteral("1800"));

    // OpenOCD：-c "adapter speed <n>"，且位置在 target cfg 之前
    oc.speedKhz = 1500;
    const QStringList ocArgs = buildDebugServerPlan(oc).arguments;
    QVERIFY(ocArgs.contains(QStringLiteral("adapter speed 1500")));
    const int speedPos = ocArgs.indexOf(QStringLiteral("adapter speed 1500"));
    const int targetPos = ocArgs.indexOf(QStringLiteral("target/stm32f1x.cfg"));
    QVERIFY(speedPos > 0 && targetPos > 0 && speedPos < targetPos);

    // 越界值被钳到 12000（不是直接透传荒谬值；pyOCD 侧换算成 12000000 Hz）
    py.speedKhz = 999999;
    const QStringList pyBig = buildDebugServerPlan(py).arguments;
    QCOMPARE(pyBig.at(pyBig.indexOf(QStringLiteral("--frequency")) + 1),
             QStringLiteral("12000000"));

    // J-Link Commander：默认仍 4000，非 0 走配置
    const QStringList cmdBase = buildJlinkCommanderArguments(
        QStringLiteral("STM32F103ZE"), QStringLiteral("C:/temp/x.jlink"));
    QCOMPARE(cmdBase.at(cmdBase.indexOf(QStringLiteral("-speed")) + 1), QStringLiteral("4000"));
    const QStringList cmdFast = buildJlinkCommanderArguments(
        QStringLiteral("STM32F103ZE"), QStringLiteral("C:/temp/x.jlink"), 3600);
    QCOMPARE(cmdFast.at(cmdFast.indexOf(QStringLiteral("-speed")) + 1), QStringLiteral("3600"));
}

// v2.69（评审 A4 / P1）：PYTHONIOENCODING 已钉 utf-8，旧实现却按本地代码页解码；
// 而 QProcess 按块投递会把一个汉字切成两半。抽成纯函数后两项都能离线钉死。
void TestDebugServer::serverLogDecodesUtf8AndFallsBack()
{
    using McuPack::Infra::DecodedServerLine;
    using McuPack::Infra::decodeServerLine;

    // 合法 UTF-8（含中文路径）→ 原样，走 UTF-8
    const QByteArray utf8 =
        QStringLiteral("[pyocd] 打开工程 E:/工程/固件.elf").toUtf8();
    const DecodedServerLine a = decodeServerLine(utf8);
    QVERIFY(a.usedUtf8);
    QCOMPARE(a.text, QString::fromUtf8(utf8));

    // 纯 ASCII 是 UTF-8 的子集，不能误判成回退
    const DecodedServerLine b =
        decodeServerLine(QByteArray("GDB server listening on port 3333"));
    QVERIFY(b.usedUtf8);
    QCOMPARE(b.text, QStringLiteral("GDB server listening on port 3333"));

    // GBK 的「中文」= D6 D0 CE C4：不是合法 UTF-8 → 回退本地代码页，且不留替换字符
    const QByteArray gbk = QByteArray::fromHex("D6D0CEC4");
    const DecodedServerLine c = decodeServerLine(gbk);
    QVERIFY(!c.usedUtf8);
    QCOMPARE(c.text, QString::fromLocal8Bit(gbk));
    QVERIFY(!c.text.contains(QChar(0xFFFD)));

    // BOM 是合法 UTF-8 标志：fromUtf8 会消费它，实现须显式剥离后再做往返校验，
    // 否则会把合法行误判成非法、错回退到 GBK（本轮门禁真实抓到过）
    const DecodedServerLine d =
        decodeServerLine(QByteArray::fromHex("EFBBBF") + QByteArray("ok"));
    QVERIFY(d.usedUtf8);
    QCOMPARE(d.text, QStringLiteral("ok"));
}

void TestDebugServer::byteLineBufferKeepsMultibyteIntact()
{
    using McuPack::Infra::decodeServerLine;
    using McuPack::Infra::splitCompleteByteLines;

    // 把一个 UTF-8 汉字（3 字节）从中间劈开，模拟 QProcess 的两次投递
    const QByteArray full =
        QStringLiteral("GDB server 中文 listening on port 3333\r\n").toUtf8();
    const int cutAt = full.indexOf("\xE4\xB8\xAD") + 2;   // 「中」的前两字节
    QVERIFY(cutAt > 2);

    QByteArray buffer = full.left(cutAt);
    QCOMPARE(splitCompleteByteLines(buffer).size(), 0);
    QCOMPARE(buffer, full.left(cutAt));   // 尾巴必须留着，不能提前解码

    buffer += full.mid(cutAt);
    const QList<QByteArray> lines = splitCompleteByteLines(buffer);
    QCOMPARE(lines.size(), 1);
    QVERIFY(buffer.isEmpty());
    QVERIFY(!lines.first().endsWith('\r'));   // CRLF 要剥掉
    const auto decoded = decodeServerLine(lines.first());
    QVERIFY(decoded.usedUtf8);
    QVERIFY(decoded.text.contains(QStringLiteral("中文")));
    QCOMPARE(McuPack::Infra::parseListeningPort(decoded.text), 3333);

    // 一次到达多行 + 末尾半行：只吐完整行，尾巴留到下一块
    QByteArray multi("first\nsecond\r\nthird");
    const QList<QByteArray> got = splitCompleteByteLines(multi);
    QCOMPARE(got.size(), 2);
    QCOMPARE(got.at(0), QByteArray("first"));
    QCOMPARE(got.at(1), QByteArray("second"));
    QCOMPARE(multi, QByteArray("third"));
}

// v2.70 评审 A7：路径里出现引号 / 反斜杠 / 换行 / 中文 / emoji 时，
// gdb 的 python 单命令不能断句，而且必须能无损还原成原路径。
void TestDebugServer::pythonPathLiteralIsInjectionSafe()
{
    const QStringList nasty = {
        QStringLiteral("C:/Users/O'Brien/mcupack/bp_watch.py"),
        QStringLiteral("D:/项目 目录/mcupack/bp_watch.py"),
        QString::fromUtf8("C:/a'b\"c\\d/e.py"),
        QString::fromUtf8("C:/line\nbreak.py"),
        QString::fromUtf8("C:/中文/🙂/bp_watch.py"),
        QStringLiteral("\\\\server\\share\\bp_watch.py"),
    };
    for (const QString &path : nasty) {
        const QString literal = McuPack::Infra::pythonPathLiteral(path);
        const QString command = McuPack::Infra::buildGdbPythonScriptCommand(path);
        QVERIFY2(!command.contains(QLatin1Char('\n')), "commandsAfterConnect 必须单行");
        QVERIFY2(!command.contains(QLatin1Char('\r')), "不得夹 CR");
        QVERIFY(command.startsWith(QStringLiteral("python exec(open(")));
        QVERIFY(command.endsWith(QStringLiteral(", encoding='utf-8').read())")));

        // 唯一的用户数据就是十六进制：字面量里不该出现任何其它字符。
        const int begin = literal.indexOf(QLatin1Char('\'')) + 1;
        const int end = literal.indexOf(QLatin1Char('\''), begin);
        QVERIFY(begin > 0 && end > begin);
        const QByteArray hex = literal.mid(begin, end - begin).toLatin1();
        for (char c : hex) {
            const bool isHex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            QVERIFY2(isHex, "十六进制字面量里混进了非 [0-9a-f] 字符");
        }
        QCOMPARE(QByteArray::fromHex(hex), path.toUtf8());
    }

    // 明确防回归：路径原文绝不能出现在命令里（有人改回 %1 内插就会红）
    const QString apr = QStringLiteral("C:/Users/O'Brien/mcupack/bp_watch.py");
    const QString cmd = McuPack::Infra::buildGdbPythonScriptCommand(apr);
    QVERIFY(!cmd.contains(QStringLiteral("O'Brien")));
    QVERIFY(!cmd.contains(QStringLiteral("bp_watch.py")));
    QVERIFY(cmd.contains(QStringLiteral("bytes.fromhex('")));
}

// v2.70 A4 同类残留：probe / gdb / pyocd erase 的 stdout 一次性整块读，
// 逐行判编码（同一份输出里 UTF-8 行与 GBK 行可能并存），尾巴不丢。
void TestDebugServer::processOutputDecodesMixedEncodings()
{
    const QByteArray gbkWord = QByteArray::fromHex("d6d0cec4");   // "中文" 的 GBK
    QByteArray bytes;
    bytes += QString::fromUtf8("[ok] 中文路径").toUtf8() + "\r\n";
    bytes += QByteArray("[warn] ") + gbkWord + "\n";
    bytes += QByteArray("Loading section .text\n");
    bytes += QString::fromUtf8("tail 无换行").toUtf8();   // 末尾无换行

    const QStringList lines =
        McuPack::Infra::decodeProcessOutput(bytes).split(QLatin1Char('\n'));
    QCOMPARE(lines.size(), 4);
    QCOMPARE(lines.at(0), QString::fromUtf8("[ok] 中文路径"));
    QCOMPARE(lines.at(1), QStringLiteral("[warn] ") + QString::fromLocal8Bit(gbkWord));
    QCOMPARE(lines.at(2), QStringLiteral("Loading section .text"));
    QCOMPARE(lines.at(3), QString::fromUtf8("tail 无换行"));

    QVERIFY(McuPack::Infra::decodeProcessOutput(QByteArray()).isEmpty());
    // 绝大多数 gdb / Commander 输出是纯 ASCII：行为必须与旧实现逐字节一致
    QCOMPARE(McuPack::Infra::decodeProcessOutput(QByteArray("Remote debugging using :3333\n")),
             QStringLiteral("Remote debugging using :3333"));
}

QTEST_GUILESS_MAIN(TestDebugServer)
#include "test_debugserver.moc"
