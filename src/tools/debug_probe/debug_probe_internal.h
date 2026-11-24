// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.113（M2 收官）：mcupack_debug CLI 的跨 TU 共享声明。ProbeOptions 与
// parseArguments 从 main.cpp 逐字搬到 debug_probe_args.cpp（纯参数层，128 行
// 拖主文件过 800 files 基线）；out()/usage() 从匿名 namespace 提到全局作用域
// 供两 TU 共用（函数体逐字，调用点零改——匿名 namespace 内未限定查找会向外
// 找到全局同名函数）。挂码全留主文件，v291 计数断言不受影响。

#pragma once

#include <QString>
#include <QStringList>
#include <QTextStream>

QTextStream &out();
void usage();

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
    int speedKhz = 0;                            // v2.115 M3：0=后端默认
    bool dryRun = false;
    // v2.56 M70-③：OTA 两个独立模式（与主流程互斥）
    QString flashImage;
    QString flashAddressText;
    QString readMemoryText;
    QString readOut;
    int readLength = 0;
};

int parseArguments(const QStringList &args, ProbeOptions *o);
