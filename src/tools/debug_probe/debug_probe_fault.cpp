// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.116（M3 Fault 解码）：CLI 的 gdb dump + SCB 解码 TU。
// 从 main.cpp 逐字搬出"给定 readyPort 后读 SCB 20B → 解码 → 打印报告"这一段
//（~80 行，main.cpp 因此从 856 回落到 files 基线内）。waitServerReady 留在
// main.cpp（匿名 namespace，多模式共用），通过参数传入 readyPort；sup.stop()
// 的时机与搬迁前逐字一致（三个失败分支 + 成功分支各一次）。
// out()/decodeProcessOutput() 分别来自 debug_probe_internal.h / infra 头。

#include "debug_probe_internal.h"
#include "fault_decoder.h"
#include "debugserver/debug_server_supervisor.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryFile>

using McuPack::Infra::decodeProcessOutput;

int dumpAndDecodeFault(McuPack::Infra::DebugServerSupervisor &sup,
                       const QString &gdbPath, int readyPort, int timeoutSec)
{
    QTemporaryFile dump(QDir::temp().filePath(QStringLiteral("mcupack_fault_XXXXXX.bin")));
    if (!dump.open()) {
        out() << "建故障寄存器转储临时文件失败：" << dump.errorString() << Qt::endl;
        sup.stop();
        return 2;
    }
    const QString dumpPath = QFileInfo(dump).absoluteFilePath();
    dump.close();

    const QStringList gdbArgs{
        QStringLiteral("-batch"), QStringLiteral("-nx"),
        QStringLiteral("-ex"), QStringLiteral("set confirm off"),
        QStringLiteral("-ex"), QStringLiteral("set pagination off"),
        // v2.117 真机：SCB(0xE000ED28) 不在 pyOCD 默认 memory map 里，
        // 不开这条 gdb 会 "Cannot access memory"（F5 连接序列 v2.114 早有此条）。
        QStringLiteral("-ex"), QStringLiteral("set mem inaccessible-by-default off"),
        QStringLiteral("-ex"),
        QStringLiteral("target extended-remote localhost:%1").arg(readyPort),
        QStringLiteral("-ex"),
        QStringLiteral("dump binary memory %1 0x%2 0x%3")
            .arg(QDir::toNativeSeparators(dumpPath))
            .arg(McuPack::Domain::kScbFaultBase, 8, 16, QLatin1Char('0'))
            .arg(quint64(McuPack::Domain::kScbFaultBase) + McuPack::Domain::kScbFaultBlockBytes,
                 8, 16, QLatin1Char('0'))};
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

    if (!dump.open()) {
        out() << "[fault] 重开转储文件失败：" << dump.errorString() << Qt::endl;
        return 2;
    }
    const QByteArray bytes = dump.readAll();
    dump.close();
    // M0/M0+ 没有 MMFAR/BFAR：gdb dump 到 0xE000ED3C 可能失败或只给 12 字节，
    // 两者都按部分解码处理（CFSR/HFSR/DFSR 仍有效）。
    if (gdb.exitCode() != 0 || bytes.size() < 12) {
        out() << "[fault] 读 SCB 区失败（退出码 " << gdb.exitCode()
              << "，读出 " << bytes.size() << " / 至少需 12 字节）" << Qt::endl;
        return 2;
    }
    if (bytes.size() < McuPack::Domain::kScbFaultBlockBytes)
        out() << "[fault] 只读到 " << bytes.size()
              << " 字节（M0/M0+ 无 MMFAR/BFAR），按部分寄存器解码" << Qt::endl;
    McuPack::Domain::FaultRegisters regs;
    if (!McuPack::Domain::decodeScbFaultBlock(bytes, &regs)) {
        out() << "[fault] SCB 块解码失败" << Qt::endl;
        return 2;
    }
    const McuPack::Domain::FaultReport rep = McuPack::Domain::decodeFaultRegisters(regs);
    out() << "[fault] CFSR=0x" << QString::number(regs.cfsr, 16)
          << " HFSR=0x" << QString::number(regs.hfsr, 16)
          << " DFSR=0x" << QString::number(regs.dfsr, 16) << Qt::endl;
    out() << "[fault] " << rep.summary << Qt::endl;
    for (const McuPack::Domain::FaultFinding &x : rep.findings) {
        out() << "  [" << x.code << "] " << x.title << Qt::endl;
        out() << "      " << x.detail << Qt::endl;
        if (x.hasAddress)
            out() << "      地址 0x" << QString::number(x.address, 16) << Qt::endl;
    }
    return 0;
}
