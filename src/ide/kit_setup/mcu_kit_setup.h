// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M62：向导生成后自动配置 MCU Kit。Qt Creator 默认只有 Desktop(MSVC) 套件，对 arm
// 裸机 CMake 工程"没有合适套件"，Configure Project 灰着、工程树只剩 CMakeLists.txt。
// 这里用 ProjectExplorer/CMake/Debugger 的公开导出 API 注册 arm-none-eabi 工具链 +
// 调试器并建一个 MCU Kit，再在工程打开后 addTargetForKit 自动配置，省掉手动选 Kit。

#pragma once

#include <utils/filepath.h>

namespace ProjectExplorer {
class Kit;
}

namespace McuPack::Internal {

class McuKitSetup
{
public:
    // gdb 选择：优先带 Python 的 arm-none-eabi-gdb-py3.exe（QtC 的 GDB 引擎硬性要求
    // Python 脚本支持；xPack 的 arm-none-eabi-gdb.exe 是不带 Python 的构建）。
    // 没有现成 py3 版本时退回普通 gdb——CLI 链路不挑，IDE 链路会报"不支持 Python"。
    static QString resolveArmGdb(const QString &gccDir);

    // 建/复用一个 arm-none-eabi MCU Kit（C/C++ 工具链 + CMake + Ninja 生成器 + arm gdb）。
    // 生成器显式写进 kit（GeneratorInfo）；adoptPresetBuildConfigurations 建构建配置时
    // 会把它合入初始参数，ninja.exe 经 preset 的 CMAKE_MAKE_PROGRAM（绝对路径）到达 cmake。
    // 解析不到 gcc / cmake 时返回 nullptr（不建半截 Kit）。
    static ProjectExplorer::Kit *ensureArmKit(const QString &gccRoot, const QString &gdbExe,
                                              const QString &ninjaExe = {});

    // F5 起飞前的自愈：kit 的 Debugger aspect 若没指向 gdbExe（老 kit 挂着不带
    // Python 的 gdb.exe → QtC 拒绝启动），就地重注册并保存。
    static void healDebuggerAspect(ProjectExplorer::Kit *kit, const QString &gdbExe);

    // 工程成为 current 后给它加一个 kit 的 target（触发自动配置）；只加一次。
    // activateEdit：接管完成后切回编辑模式（向导新工程的路径用 true，免得停在
    // Projects 配置页；打开旧工程的修复路径不切）。
    // Kit 生命周期：入口只取 kit->id()，轮询链全程按 id 重解析（R-P2：QtC 20 的
    // Kit 非 QObject 无 destroyed 信号，链上持裸 Kit* 有悬空风险）。
    static void attachWhenOpened(const Utils::FilePath &projectFile, ProjectExplorer::Kit *kit,
                                 bool activateEdit = false);

    // 打开工程时的主动修复：mcupack 工程若挂在我们 kit 上但活动构建配置没有构建步骤
    // （v2.39 之前自建 BC 的缺陷，StepsCount=0 → 点"构建"零反应），重新按 preset 接管。
    // 健康工程与用户改动过的配置一律不碰。
    static void installOpenAdoptHook();
};

} // namespace McuPack::Internal