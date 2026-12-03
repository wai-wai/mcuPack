// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// adjust_partitions / build_upgrade_artifacts 两个用例共用的 CMakeLists 块扫描
// 与文件读取辅助。v2.109 D2-L：此前 readTextFile/blockLines 在两边逐字复制
// （hasSingleLineBlock 只有一边有），改一处漏一处就是解析口径分叉。

#pragma once

#include "mcupacktr.h"

#include <QDir>
#include <QFile>
#include <QStringList>

namespace McuPack::App {

inline QString readTextFile(const QString &path, QString *error)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = Tr::tr("读 %1 失败：%2").arg(QDir::toNativeSeparators(path),
                                                 in.errorString());
        return {};
    }
    return QString::fromUtf8(in.readAll());
}

// 生成器输出的是多行块；这里只认这种形状，单行手写块解析不出来就报人话，
// 不猜、不把后面的语句误当成源清单。
inline QStringList blockLines(const QString &text, const QString &marker)
{
    QStringList result;
    const QStringList lines = text.split(QLatin1Char('\n'));
    int start = -1;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        // F11-1：注释掉的配置行不算块起点。用 contains 会把 `# target_xxx(...)`
        // 当真块，块体循环又跳过 `#` 行、把后面的真实命令头收进 defines/include，
        // 重写出的 CMakeLists 语法错。行首匹配同时避免误命中 `xxx(${PROJECT_NAME}`。
        if (trimmed.startsWith(QLatin1Char('#')) || !trimmed.startsWith(marker))
            continue;
        if (trimmed.contains(QLatin1Char(')')))
            return result;   // 单行形式，交给调用方报错
        start = int(i) + 1;
        break;
    }
    if (start < 0)
        return result;
    for (qsizetype i = start; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.startsWith(QLatin1Char(')')))
            break;
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        result << line;
    }
    return result;
}

// D5：blockLines 遇到"marker 与 ')' 同行"的单行手写形式会返回空串，调用方若以
// 空串判"没有该块"就会静默丢掉 defines/include 目录（器件宏/头目录消失且不提示）。
// 这里单独探测单行形式，让 defines/include 也能按 add_executable 同口径 fail-safe。
inline bool hasSingleLineBlock(const QString &text, const QString &marker)
{
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1Char('#')))   // F11-1：注释行不算真配置
            continue;
        if (trimmed.startsWith(marker) && trimmed.contains(QLatin1Char(')')))
            return true;
    }
    return false;
}

} // namespace McuPack::App
