// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 测试共用的仓库根定位（v2.109 D2-L：此前 5 个测试文件各自复制一份，
// 口径不一——有的以 tests/data/packs 为锚逐级上溯，有的写死 ../..）。
// 优先 MCUPACK_REPO 环境变量；否则从可执行文件目录以 tests/data 夹具为锚
// 逐级上溯；都落空返回空路径——夹具存在性断言会给出清晰报错（D48：不写死盘符）。

#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QString>

inline QString mcupackRepoRoot()
{
    const QString env = qEnvironmentVariable("MCUPACK_REPO");
    if (!env.isEmpty())
        return QDir::fromNativeSeparators(env);
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("tests/data/packs/mini-f1.pack"))))
            return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    return {};
}
