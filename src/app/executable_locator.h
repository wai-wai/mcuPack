// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 产物路径的唯一来源。
//
// 背景（v2.27 审计第 6 条）：`cmake/arm-none-eabi.cmake` 里那句
// `set(CMAKE_EXECUTABLE_SUFFIX ".elf")` 是被 CMake 在 project() 之后清掉的死代码，
// 实际产物是无后缀的 `<projectName>`；而 Run 配置硬拼 `buildDir/projectName`
// 之所以"能用"，纯粹是因为后缀恰好没生效 —— 一旦后缀修对，配置会永久报"还没构建产物"。
//
// 所以这里定死一件事：**产物路径不猜**。
//   ① 首选 CMake 插件给的 BuildTargetInfo::targetFilePath（它是唯一知道真实后缀的人）；
//   ② 拿不到时才按构建目录 + 目标名退化，且 `.elf` 与无后缀**都试**，
//      让"生成器改了后缀"与"用户手上是旧工程"两种情况都能用；
//   ③ 都不在就返回"期望路径"，让 UI 报出一条能照着做的信息（先 Build 一次）。

#pragma once

#include <QString>

namespace McuPack::App {

struct ExecutableLocation
{
    QString path;                 // 选中的路径；没找到时是"期望路径"
    QString source;               // buildTargetInfo / elfSuffix / noSuffix / expected
    bool exists = false;          // path 指向的文件是否真的在

    bool found() const { return exists; }
    QString describe() const;
};

// buildDir 与 projectName 来自构建配置与 mcu_project.json；
// targetFilePath 为空表示"CMake 插件还没给出"（未 configure / 非 CMake 工程）。
ExecutableLocation locateExecutable(const QString &buildDir,
                                    const QString &projectName,
                                    const QString &targetFilePath = QString());

} // namespace McuPack::App
