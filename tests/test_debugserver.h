// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// P0-3 第二片的可脱机部分：GDB server 命令行拼装 + 端口顺延 + 进程回收（M40b）。
// 假 server 用 cmd.exe 扮：真进程、真输出、真需要被杀 —— 不用装 pyOCD 也能验回收路径。

#pragma once

#include <QObject>

class TestDebugServer : public QObject
{
    Q_OBJECT

private slots:
    void pyOcdPlanCarriesTargetPortAndPack();
    void jlinkPlanUsesItsOwnFlagShape();
    void openOcdPlanMapsInterfaceTargetAndGdbPort();
    void missingExecutableExplainsWhy();
    void probeUidAndConnectModeReachTheCommandLine();
    void portBumpsWhenPreferredIsTaken();
    // v2.197（四条链路复查）：端口顺延重建 plan 时，speedKhz/readyTimeoutMs 不得漂移
    void portBumpRebuildPreservesSpeedAndReadyTimeout();
    void backendNamesRoundTrip();
    void resolverFindsToolRootSdkAndPrefersExplicitDir();

    // v2.27：这一组盯的是"顺延之后，gdb 连的还是不是那个端口"
    void gdbArgumentsUseThePortServerActuallyListens();
    void gdbArgumentsHonourNoLoadAndNoMonitor();
    void monitorResetCommandMatchesServerDialect();
    void chipEraseCommandsMatchBackendDialect();
    void gdbArgumentsEraseBeforeLoadAndVerifyAfter();
    void resetTypeAndRunAfterFlashDialects();
    void halfLineIsNotTreatedAsALine();
    void listeningPortIgnoresUnrelatedNumbers();

    void supervisorReportsReadyThenReaps();
    // A5（v2.146）：stop() 非阻塞后的三条新语义——显式收敛点、析构兜底
    void supervisorWaitForReapedCollects();
    void supervisorDestructorReapsOnDestruction();
    void supervisorFailsWhenServerStaysSilent();
    void stopIsIdempotent();

    // B1-1（v2.148）：F5 与 CLI 共享命令段逐字节等价 + 两端默认输出零变化
    void b1SharedSegmentsByteEqualAcrossF5AndCli();

    // v2.56 M70-③：OTA 烧镜像到指定地址的方言拼装
    void flashImageDialectsPerBackend();
    void jlinkCommanderResolverPrefersExplicitDir();

    // v2.67（评审 A2 / P0）：--run 的成败判据不再依赖 gdb 进程退出
    void flashRunVerdictUsesGdbOutputNotProcessExit();

    // v2.153：停 main 会话的 continue 竞态兜底判据（纯函数离线断言）
    void stopMainContinueRetryHeuristic();

    // v2.68（评审 A3 / P1）：F5 连接命令序列真接线 + 逐字节回归基线
    void f5ConnectCommandsHonourProjectSettings();

    // v2.163（§6.6.14 留项收口）：F5 复位运行——前缀尾部不发复位停住，方言由调用方尾追
    void f5RunAfterFlashOmitsResetHalt();

    // v2.164（§6.6.23）：OpenOCD F5 复位运行放开——CLI 方言防漂移 + F5 复位停住口径
    void openocdRunAfterFlashDialects();

    // v2.115（M3 适配器速率）：三后端方言 + 零值基线 + 钳位
    void speedKhzReachesEachBackendDialect();

    // v2.120（M3 attach CLI 链）：gdb 会话的 attachOnly 截断 + 默认零行为变化
    void attachOnlyGdbArgumentsTruncate();

    // v2.69（评审 A4 / P1）：日志解码与字节层行缓冲
    void serverLogDecodesUtf8AndFallsBack();
    void byteLineBufferKeepsMultibyteIntact();

    // v2.70（评审 A7 / P1）：gdb Python 路径字面量对特殊字符免疫
    void pythonPathLiteralIsInjectionSafe();
    // v2.70（A4 同类残留）：CLI 外部进程 stdout 逐行解码
    void processOutputDecodesMixedEncodings();
};
