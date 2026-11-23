// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.110 (M2)：窗口位置记忆日志（D9）。从 peripherals_panel.cpp 逐字搬出，
// 公开 API 声明仍在 peripherals_panel.h（诊断包/menu_actions 共用同一路径）。
// D9 护栏断言随之搬到本文件。

#include "peripherals_panel.h"

#include <coreplugin/icore.h>

#include <QDateTime>
#include <QFile>
#include <QFileInfo>

namespace McuPack::Ide {

QString windowLogPath()
{
    return Core::ICore::userResourcePath()
        .stringAppended(QStringLiteral("/mcupack_windows.log"))
        .toFSPathString();
}

void appendWindowLog(const QString &line)
{
    // D9：旧实现用函数级 static QFile 长期持写句柄——诊断导出因共享冲突
    // 读不到该日志（打开失败被静默跳过 → 诊断包永远缺这份日志）、双开 QtC
    // 第二实例写不进、文件无限增长没有轮转。改为每次 open-append-close：
    // 无常驻句柄，导出 / 第二实例 / 外部查看随时可读；写入前按 1 MiB 轮转
    // 一代（.1），日志体量有上限。
    const QString path = windowLogPath();
    constexpr qint64 kWindowLogMaxBytes = 1LL << 20;
    if (QFileInfo::exists(path)
        && QFileInfo(path).size() > kWindowLogMaxBytes) {
        const QString rotated = path + QStringLiteral(".1");
        QFile::remove(rotated);
        QFile::rename(path, rotated);
    }
    QFile logFile(path);
    if (!logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;   // 目录不可写等：静默放弃（日志是尽力而为，不打扰用户）
    logFile.write(QStringLiteral("[%1] %2\n")
                      .arg(QDateTime::currentDateTime().toString(
                               QStringLiteral("MM-dd hh:mm:ss")),
                           line)
                      .toUtf8());
}

} // namespace McuPack::Ide
