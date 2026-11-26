// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.113（M2 收官）：CLI 参数解析层，从 main.cpp 逐字搬（仅去 static）。
// out()/usage() 经 debug_probe_internal.h 声明指向 main.cpp 的全局定义。

#include "debug_probe_internal.h"

int parseArguments(const QStringList &args, ProbeOptions *o)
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
    QString& connectMode = o->connectMode;
    int& speedKhz = o->speedKhz;
    bool& attachOnly = o->attachOnly;
    bool& dryRun = o->dryRun;
    QString& flashImage = o->flashImage;
    QString& flashAddressText = o->flashAddressText;
    QString& readMemoryText = o->readMemoryText;
    QString& readOut = o->readOut;
    int& readLength = o->readLength;
    bool& decodeFault = o->decodeFault;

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
        } else if (a == QLatin1String("--connect")) {
            // v2.117：auto/under-reset/pre-reset（别名与非法值由 infra normalizeConnectMode 收口）
            connectMode = next();
        } else if (a == QLatin1String("--speed")) {
            // v2.115 M3：SWD 时钟 kHz；0/非法 → 0（后端默认），大值由 infra 钳位
            speedKhz = next().toInt();
        } else if (a == QLatin1String("--attach")) {
            // v2.120（M3 attach CLI 链）：仅连接已运行目标。与 startMode=attach
            // 一一对应；prepareGdbOptions 会短路 load/复位/擦除/verify。
            attachOnly = true;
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
        } else if (a == QLatin1String("--decode-fault")) {
            // v2.116 M3：读 SCB 故障寄存器区（0xE000ED28,20B）并解码成人话报告
            decodeFault = true;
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

