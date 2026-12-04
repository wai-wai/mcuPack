// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.153：停 main 会话的 continue 竞态兜底重试会话（从 main.cpp 的
// runGdbFlashSession 搬出本文件以守住 files 800 行 / functions 120 行双基线，
// debug_probe_fault TU 先例）。判据三件套在 infra 纯函数
// debugStopMainNeedsContinueRetry 里（离线可断言），本 TU 只负责兜底动作：
// 跳过 load 重连重试一次——server 还活着，调用方不得提前 sup.stop()。

#include "debug_probe_internal.h"

#include <QDateTime>
#include <QProcess>
#include <QTextStream>

#include "error_codes.h"
#include "debugserver/debug_server_supervisor.h"

using McuPack::Infra::buildGdbArguments;
using McuPack::Infra::decodeProcessOutput;

bool waitGdbSessionWindow(QProcess &gdb, int baseWindowMs, bool loadImage,
                          QByteArray *raw)
{
    const int windowMs = baseWindowMs
                         + (loadImage ? kGdbLoadSessionBudgetMs : 0);
    const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + windowMs;
    qint64 loadDoneAtMs = -1;
    while (true) {
        if (gdb.state() == QProcess::NotRunning)
            return true;   // 自然退出，无须 kill
        if (QDateTime::currentMSecsSinceEpoch() >= deadline)
            return false;
        gdb.waitForReadyRead(200);
        raw->append(gdb.readAllStandardOutput());
        if (loadImage && loadDoneAtMs < 0) {
            // load 收尾标志（evaluateFlashRun 同款小写匹配；decode 走统一管线，
            // 每轮全量解码只为匹配一个关键词，load 输出不足 10KB，代价可忽略）
            const QString decoded = decodeProcessOutput(*raw);
            if (decoded.contains(QStringLiteral("transfer rate"),
                                 Qt::CaseInsensitive))
                loadDoneAtMs = QDateTime::currentMSecsSinceEpoch();
        }
        if (loadDoneAtMs >= 0
            && QDateTime::currentMSecsSinceEpoch() - loadDoneAtMs >= 2000)
            return false;   // load 完成 + 2s 余量，复位运行命令已发出，提前收口
    }
}

QString runBreakMainContinueRetry(QProcess &gdb,
                                  McuPack::Infra::GdbSessionOptions gdbOptions,
                                  int timeoutSec)
{
    out() << "[gdb] load 后首 continue 被吞（PC 落 SRAM 竞态），跳过 load 重连重试"
          << Qt::endl;
    gdbOptions.loadImage = false;   // flash 已写入，重烧白等十几秒
    gdb.setArguments(buildGdbArguments(gdbOptions));
    gdb.start();
    if (!gdb.waitForStarted(5000)) {
        out() << "[gdb] 重试会话起不来：" << gdb.errorString() << Qt::endl;
        return {};
    }
    const int retryTimeoutMs = qMax(5, timeoutSec) * 1000;
    const bool retryFinished = gdb.waitForFinished(retryTimeoutMs);
    if (!retryFinished) {
        gdb.kill();
        gdb.waitForFinished(2000);
    }
    const QString retryOut = decodeProcessOutput(gdb.readAllStandardOutput());
    for (const QString &line : retryOut.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty())
            out() << "[gdb] " << line << Qt::endl;
    }
    if (!retryFinished) {
        out() << "[gdb] " << McuPack::Domain::errorTag(QStringLiteral("MCU-E062"))
              << retryTimeoutMs << " ms 内没结束（重试会话未收尾）" << Qt::endl;
    }
    return retryOut;
}
