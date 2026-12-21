// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段五 T5.1：AC6/armlink 工具链文件渲染纯函数（domain 层，不碰 IO/IDE）。
//
// Gcc 的 cmake/arm-none-eabi.cmake 是仓库静态文件、逐字节不改；本模块只在
// 非 Gcc 方言被调用，产出一份功能对等的 armclang 版工具链文件文本，生成器
// 把它写到生成工程内的同一路径 cmake/arm-none-eabi.cmake（preset 不必改路径）。
//
// 消费 preset 注入的 cache 变量：
//   MCU_AC6_DIR          armclang 工具链根目录（其下 bin/armclang.exe 与 include/）
//   MCU_DIALECT          ac6 / iar（本函数只产 AC6；IAR 属 T5.2）
//   MCU_C_FLAGS          armclang C 编译开关串（来自 compiler_dialect::flagsFor）
//   MCU_CXX_FLAGS        C++ 编译开关串
//   MCU_LINK_FLAGS       armlink 链接开关串
//   MCU_SYSTEM_PROCESSOR CMAKE_SYSTEM_PROCESSOR（AC6 需 cortex-m4）
//   MCU_CPU              arch 用（--cpu 已含在 MCU_C_FLAGS，这里只做信息展示）
//   MCU_LD_SCRIPT        scatter 文件绝对路径（armlink --scatter）
//
// 铁律（对齐 GCC 版工具链文件的四条）：
//   1. CMAKE_SYSTEM_NAME=Generic + TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY；
//   2. 工具路径绝对路径 + 正斜杠；
//   3. scatter 路径正斜杠，由 MCU_LD_SCRIPT 注入，armlink --scatter；
//   4. fromelf 产 hex/bin（armclang 无 objcopy）。

#pragma once

#include <QString>
#include <QStringList>

namespace McuPack::Domain {

class ArmToolchainFile
{
public:
    // 生成 AC6 版工具链文件文本（CRLF）。纯函数，可离线断言。
    static QString renderAc6();

    // 阶段五 T5.2：生成 IAR/EWARM 版工具链文件文本（CRLF）。纯函数。
    // 消费 preset 注入的 MCU_IAR_DIR / MCU_C_FLAGS / MCU_LINK_FLAGS / MCU_LD_SCRIPT。
    static QString renderIar();

    // AC6/armclang 走 cmsis_compiler.h 的 __ARMCC_VERSION 分支，需要这两头。
    // IAR（__ICCARM__）走 cmsis_iccarm.h。Gcc 返回空列表（零回归）。
    static QStringList extraCmsisHeaders(bool ac6);
    // 阶段五 T5.2：IAR 方言需要补拷的 CMSIS 编译器头（cmsis_iccarm.h）。
    static QStringList extraCmsisHeadersIar();
};

} // namespace McuPack::Domain
