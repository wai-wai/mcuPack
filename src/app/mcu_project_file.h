// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// mcupack/mcu_project.json 的读取端（P0-3 的 RunConfiguration 与调试面板吃这份数据）。
// 与生成器的写入端成对：写是 ProjectGenerator，读在这里，两边字段名必须一一对上——
// 所以 test_generator 里有一条"生成 → 再读回来"的闭环用例，改名漏改会立刻红。

#pragma once

#include <QString>

namespace McuPack::App {

struct McuProjectDebug
{
    QString backend = QStringLiteral("pyocd");
    QString probeSerial;     // 空 = 自动选（D30）
    QString connectMode;     // 空/auto = 正常；under-reset / pre-reset（M47）
    QString probeKind;       // OpenOCD interface 选型：cmsis-dap/stlink/jlink，空 = cmsis-dap
    int portBase = 3333;
    bool freezeWatchdog = true;
    bool flashVerify = true;
    QString eraseMode = QStringLiteral("sector");  // sector（默认，按扇区）/ chip（全芯片擦除）
    int timeoutSec = 30;
};

struct McuProject
{
    QString projectName;
    QString deviceName;
    QString devicePack;      // "Keil.STM32F1xx_DFP@2.4.0"
    QString devicePackPath;  // pack 绝对路径（pyOCD 需要 --pack 才认 F1 目标）
    QString cpu;
    QString coreHeader;
    QString svdPath;
    QString templateId;      // reg / spl / ll / hal

    QString gccDir;
    QString cStd;
    QString optLevelDebug;
    QString optLevelRelease;
    QString ldScript;        // "ld/stm32f103ze.ld"

    quint32 stackSize = 0;
    quint32 heapSize = 0;
    quint32 hseHz = 0;
    int interruptCount = 0;

    QString printfUart;
    QString ledPort;
    int ledPin = -1;
    bool ledActiveLow = false;

    McuProjectDebug debug;

    bool valid = false;
    QString error;

    // 不存在 / 读不开 / 不是 mcupack/1 → valid=false 且 error 有人话
    static McuProject read(const QString &path);
    static McuProject parse(const QByteArray &json);
};

} // namespace McuPack::App
