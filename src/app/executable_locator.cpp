// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "executable_locator.h"

#include "mcupacktr.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace McuPack::App {

namespace {

QString joined(const QString &dir, const QString &name)
{
    if (dir.isEmpty())
        return name;
    return QDir(dir).filePath(name);
}

} // namespace

QString ExecutableLocation::describe() const
{
    if (exists) {
        if (source == QLatin1String("buildTargetInfo"))
            return Tr::tr("构建目标产物：%1").arg(path);
        return Tr::tr("构建产物：%1").arg(path);
    }
    return Tr::tr("还没构建产物（%1）；先 Build 一次").arg(path);
}

ExecutableLocation locateExecutable(const QString &buildDir, const QString &projectName,
                                    const QString &targetFilePath)
{
    // ① CMake 插件是唯一知道真实后缀的人。它给的路径也不一定存在（没构建过），
    //    所以"给了但不存在"要继续往下退化，不能直接返回。
    if (!targetFilePath.isEmpty() && QFileInfo(targetFilePath).isFile())
        return {targetFilePath, QStringLiteral("buildTargetInfo"), true};

    if (projectName.isEmpty())
        return {};

    const QString base = joined(buildDir, projectName);

    // ② `.elf` 优先：生成器 v2.29 起给 target 设了 SUFFIX，新工程都带后缀；
    //    旧工程（SUFFIX 没生效时生成的）是无后缀，所以两种都试。
    const QString withElf = base + QStringLiteral(".elf");
    if (QFileInfo(withElf).isFile())
        return {withElf, QStringLiteral("elfSuffix"), true};

    if (QFileInfo(base).isFile())
        return {base, QStringLiteral("noSuffix"), true};

    // ③ 都没构建：报"期望路径"（按新规则就是 .elf），让用户知道 Build 之后会出现什么
    return {withElf, QStringLiteral("expected"), false};
}

// v2.56：mcupack_debug 的位置解析，Run 配置（mcurunconfiguration）与 OTA 对话框共用
QString locateDebugTool()
{
    const QString fromEnv = QProcessEnvironment::systemEnvironment()
                                .value(QStringLiteral("MCUPACK_DEBUG_TOOL"));
    if (!fromEnv.isEmpty() && QFileInfo::exists(fromEnv))
        return fromEnv;

    const QString beside = QCoreApplication::applicationDirPath()
                           + QStringLiteral("/mcupack_debug.exe");
    if (QFileInfo::exists(beside))
        return beside;

    return QStandardPaths::findExecutable(QStringLiteral("mcupack_debug"));
}

QString resolveArmGdbExecutable(const QString &gccDir)
{
    // 优先带 Python 的构建（M40d）；xPack 的 gdb.exe 不带 Python，IDE 链路会报不支持
    const QString py3 = joined(gccDir, QStringLiteral("bin/arm-none-eabi-gdb-py3.exe"));
    if (QFileInfo::exists(py3))
        return py3;
    return joined(gccDir, QStringLiteral("bin/arm-none-eabi-gdb.exe"));
}

} // namespace McuPack::App
