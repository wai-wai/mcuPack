// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.5：app 层的“建议值推导”——设置页值 + 运行环境 → 生成器需要的路径。
// UI 不许自己拼路径，向导与将来的命令行走同一份推导。
//
// D29 的现状：仓库里 cmake/arm-none-eabi.cmake 只有开发期可见；发布后要随插件资源分发
// （P4 待办）。在那之前用“环境变量 → 可执行文件上溯 → tools 根上溯”三级找，找不到就
// 让生成器按 warning 处理（工程仍可生成，只是不能交叉编译）。

#pragma once

#include <QString>

namespace McuPack::App {

class GenerationDefaults
{
public:
    // 仓库根（能找到 cmake/arm-none-eabi.cmake 的目录）；找不到返回空
    static QString repositoryRoot();
    static QString toolchainFile();     // repositoryRoot() + /cmake/arm-none-eabi.cmake
};

} // namespace McuPack::App
