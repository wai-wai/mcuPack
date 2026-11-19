// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "generation_defaults.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace McuPack::App {

namespace {

// 取这个空函数的地址 → 反查它所在的模块（插件 dll）的安装路径。
// 借宿主进程里的自己定位资源目录，比猜 IDE 安装布局可靠。
void resourceAnchor() {}

#ifdef Q_OS_WIN

QString moduleFilePath()
{
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
                                | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&resourceAnchor), &mod)
        || mod == nullptr) {
        return {};
    }
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(mod, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return {};
    return QString::fromWCharArray(path, int(n));
}

#endif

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

QString GenerationDefaults::installedResourceRoot()
{
#ifdef Q_OS_WIN
    const QString modulePath = moduleFilePath();
#else
    Dl_info info{};
    if (dladdr(reinterpret_cast<void *>(&resourceAnchor), &info) == 0 || info.dli_fname == nullptr)
        return {};
    const QString modulePath = QString::fromLocal8Bit(info.dli_fname);
#endif
    if (modulePath.isEmpty())
        return {};
    const QDir pluginDir = QFileInfo(modulePath).absoluteDir();
    // 安装布局（build.ps1 -Install）：<IDE>/lib/qtcreator/plugins/McuPack/cmake/…
    const QString root = pluginDir.filePath(QStringLiteral("McuPack"));
    if (looksLikeRepo(root))
        return root;
    return {};
}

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
    // 1) 安装态：插件自己的资源目录（审核问题 9）。发布后仓库不在机器上，
    //    工具链文件必须跟着插件走——-Install 会把它拷进 <plugins>/McuPack/cmake/。
    const QString installed = installedResourceRoot();
    if (!installed.isEmpty())
        return QDir(installed).filePath(QStringLiteral("cmake/arm-none-eabi.cmake"));

    // 2) 仓库根（开发机 / CI）
    const QString root = repositoryRoot();
    if (root.isEmpty())
        return {};
    return QDir(root).filePath(QStringLiteral("cmake/arm-none-eabi.cmake"));
}

QString GenerationDefaults::resolveNinja(const QString &toolsRoot)
{
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("ninja"));
    if (!onPath.isEmpty())
        return onPath;
    // ninja 不随 Qt/IDE 分发：开发机是我们自己放进工具根的；安装态由 -Install 拷进
    // 插件资源 <plugins>/McuPack/bin/（Qt 自带的那份在 IDE 安装树里，不能依赖）。
    // D53：兜底候选同时给 Windows（.exe）与非 Windows（无后缀）两种形态——
    // Windows 上 .exe 命中优先，非 Windows 上 PATH 找不到时无后缀形态兜底，
    // 不再因候选全是 *.exe 而全落空。
    QStringList candidates;
    if (!toolsRoot.isEmpty())
        candidates << QDir(toolsRoot).filePath(QStringLiteral("ninja.exe"))
                   << QDir(toolsRoot).filePath(QStringLiteral("ninja"))
                   << QDir(toolsRoot).filePath(QStringLiteral("ninja-win/ninja.exe"))
                   << QDir(toolsRoot).filePath(QStringLiteral("ninja-win/ninja"));
    const QString bundledDir = installedResourceRoot();
    if (!bundledDir.isEmpty())
        candidates << QDir(bundledDir).filePath(QStringLiteral("bin/ninja.exe"))
                   << QDir(bundledDir).filePath(QStringLiteral("bin/ninja"));
    for (const QString &candidate : candidates) {
        if (QFileInfo(candidate).isFile())
            return candidate;
    }
    return {};
}

} // namespace McuPack::App
