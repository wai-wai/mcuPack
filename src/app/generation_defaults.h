// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.5：app 层的“建议值推导”——设置页值 + 运行环境 → 生成器需要的路径。
// UI 不许自己拼路径，向导与将来的命令行走同一份推导。
//
// 工具链文件的三级来源（审核问题 9）：安装态插件资源目录（<plugins>/McuPack/cmake/，
// 随 build.ps1 -Install 分发）→ 仓库根（MCUPACK_REPO / 可执行文件上溯）。都找不到
// 时返回空，生成器按“必需资产缺失”拒绝生成（审核问题 8 起不再只给 warning）。

#pragma once

#include <QString>

namespace McuPack::App {

class GenerationDefaults
{
public:
    // 安装态的插件资源根（<plugins>/McuPack，里面有 cmake/arm-none-eabi.cmake）；未安装返回空
    static QString installedResourceRoot();
    // 仓库根（能找到 cmake/arm-none-eabi.cmake 的目录）；找不到返回空
    static QString repositoryRoot();
    static QString toolchainFile();     // installedResourceRoot() 或 repositoryRoot() 下的 cmake 文件
    // ninja 解析：PATH → <toolsRoot>/ninja.exe → <toolsRoot>/ninja-win/ninja.exe →
    // 安装态 <plugins>/McuPack/bin/ninja.exe（-Install 随插件分发；Qt/IDE 不自带 ninja）。
    // 空 = 都找不到（preset 不写 CMAKE_MAKE_PROGRAM，靠 PATH 撞运气）
    static QString resolveNinja(const QString &toolsRoot);
};

} // namespace McuPack::App
