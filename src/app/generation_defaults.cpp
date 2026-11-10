// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "generation_defaults.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

namespace McuPack::App {

namespace {

bool looksLikeRepo(const QString &dir)
{
    return QFileInfo(QDir(dir).filePath(QStringLiteral("cmake/arm-none-eabi.cmake"))).isFile();
}

QString walkUp(QString dir, int maxDepth)
{
    QDir d(dir);
    for (int i = 0; i < maxDepth; ++i) {
        if (looksLikeRepo(d.absolutePath()))
            return d.absolutePath();
        if (!d.cdUp())
            break;
    }
    return {};
}

} // namespace

QString GenerationDefaults::repositoryRoot()
{
    // 1) 显式环境变量（CI / 单测 / 开发机）
    const QString env = qEnvironmentVariable("MCUPACK_REPO");
    if (!env.isEmpty() && looksLikeRepo(env))
        return QDir(env).absolutePath();

    // 2) 可执行文件上溯：开发期 build/src/xxx.exe → 仓库根；发布后 IDE/bin → 找不到属正常
    if (QCoreApplication::instance()) {
        const QString fromApp = walkUp(QCoreApplication::applicationDirPath(), 6);
        if (!fromApp.isEmpty())
            return fromApp;
    }

    return {};
}

QString GenerationDefaults::toolchainFile()
{
    const QString root = repositoryRoot();
    if (root.isEmpty())
        return {};
    return QDir(root).filePath(QStringLiteral("cmake/arm-none-eabi.cmake"));
}

} // namespace McuPack::App
