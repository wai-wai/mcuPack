// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "arm_toolchain_file.h"

#include <QStringList>

namespace McuPack::Domain {

QString ArmToolchainFile::renderAc6()
{
    // 逐行构造，避免大段原始字符串里的转义与缩进漂移；CRLF 与 GCC 版一致。
    const QStringList out{
        QStringLiteral("# ------------------------------------------------------------------------------"),
        QStringLiteral("# arm-none-eabi.cmake —— AC6/armlink 工具链文件（McuPack T5.1 生成）"),
        QStringLiteral("#"),
        QStringLiteral("# 由 McuPack 依据 toolchainProfileId=ac6 生成，请勿手改。"),
        QStringLiteral("# Gcc 工程用的是仓库静态版；本文件只在非 Gcc 方言写到同一路径。"),
        QStringLiteral("# ------------------------------------------------------------------------------"),
        QStringLiteral(""),
        QStringLiteral("cmake_minimum_required(VERSION 3.20)"),
        QStringLiteral(""),
        QStringLiteral("# ---- 工具链根目录：armclang 安装根（其下 bin/ 与 include/）----"),
        QStringLiteral("if (NOT MCU_AC6_DIR)"),
        QStringLiteral("    if (DEFINED ENV{MCU_AC6_DIR})"),
        QStringLiteral("        set(MCU_AC6_DIR \"$ENV{MCU_AC6_DIR}\")"),
        QStringLiteral("    else ()"),
        QStringLiteral("        message(FATAL_ERROR"),
        QStringLiteral("            \"未指定 armclang 工具链目录 MCU_AC6_DIR。\\n\""),
        QStringLiteral("            \"请加 -DMCU_AC6_DIR=<路径>，或设置环境变量 MCU_AC6_DIR。\\n\""),
        QStringLiteral("            \"例如 C:/Keil_v5/ARM/ARMCLANG（其下有 bin/armclang.exe 与 include/）。\")"),
        QStringLiteral("    endif ()"),
        QStringLiteral("endif ()"),
        QStringLiteral("file(TO_CMAKE_PATH \"${MCU_AC6_DIR}\" MCU_AC6_DIR)"),
        QStringLiteral("set(MCU_AC6_DIR \"${MCU_AC6_DIR}\" CACHE PATH \"armclang 工具链根目录\" FORCE)"),
        QStringLiteral(""),
        QStringLiteral("# 调试信息：方言开关串 / 链接脚本 / 系统处理器名由 preset 注入"),
        QStringLiteral("set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES"),
        QStringLiteral("    MCU_AC6_DIR MCU_DIALECT MCU_C_FLAGS MCU_CXX_FLAGS MCU_LINK_FLAGS"),
        QStringLiteral("    MCU_SYSTEM_PROCESSOR MCU_CPU MCU_LD_SCRIPT MCU_EXTRA_LINK_FLAGS)"),
        QStringLiteral(""),
        QStringLiteral("# 方言字段默认值（preset 未给时不至于空跑）"),
        QStringLiteral("set(MCU_DIALECT \"ac6\" CACHE STRING \"编译器方言\")"),
        QStringLiteral("set(MCU_C_FLAGS \"\" CACHE STRING \"armclang C 开关串\")"),
        QStringLiteral("set(MCU_CXX_FLAGS \"\" CACHE STRING \"armclang C++ 开关串\")"),
        QStringLiteral("set(MCU_LINK_FLAGS \"\" CACHE STRING \"armlink 链接开关串\")"),
        QStringLiteral("set(MCU_SYSTEM_PROCESSOR \"cortex-m4\" CACHE STRING \"CMake 系统处理器\")"),
        QStringLiteral("set(MCU_CPU \"cortex-m4\" CACHE STRING \"内核（信息展示，开关在 MCU_C_FLAGS）\")"),
        QStringLiteral("set(MCU_EXTRA_LINK_FLAGS \"\" CACHE STRING \"附加链接参数\")"),
        QStringLiteral(""),
        QStringLiteral("set(CMAKE_SYSTEM_NAME Generic)"),
        QStringLiteral("set(CMAKE_SYSTEM_PROCESSOR \"${MCU_SYSTEM_PROCESSOR}\")"),
        QStringLiteral("set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)"),
        QStringLiteral(""),
        QStringLiteral("# ---- 工具路径（绝对 + 正斜杠）----"),
        QStringLiteral("if (NOT EXISTS \"${MCU_AC6_DIR}/bin/armclang.exe\")"),
        QStringLiteral("    message(FATAL_ERROR \"MCU_AC6_DIR 下没有 bin/armclang.exe：${MCU_AC6_DIR}\")"),
        QStringLiteral("endif ()"),
        QStringLiteral("set(CMAKE_C_COMPILER    \"${MCU_AC6_DIR}/bin/armclang.exe\")"),
        QStringLiteral("set(CMAKE_CXX_COMPILER  \"${MCU_AC6_DIR}/bin/armclang.exe\")"),
        QStringLiteral("set(CMAKE_ASM_COMPILER  \"${MCU_AC6_DIR}/bin/armclang.exe\")"),
        QStringLiteral("set(CMAKE_AR            \"${MCU_AC6_DIR}/bin/armar.exe\")"),
        QStringLiteral("set(CMAKE_LINKER        \"${MCU_AC6_DIR}/bin/armlink.exe\")"),
        QStringLiteral("set(CMAKE_NM            \"${MCU_AC6_DIR}/bin/armclang.exe\")"),
        QStringLiteral("set(CMAKE_OBJDUMP       \"${MCU_AC6_DIR}/bin/fromelf.exe\")"),
        QStringLiteral("set(CMAKE_SIZE          \"${MCU_AC6_DIR}/bin/fromelf.exe\")"),
        QStringLiteral("# fromelf 兼作 hex/bin 转换（POST_BUILD 由 CMakeLists 按方言调用）"),
        QStringLiteral("set(MCU_FROMELF         \"${MCU_AC6_DIR}/bin/fromelf.exe\")"),
        QStringLiteral(""),
        QStringLiteral("# armlib 头文件目录：armclang 默认不把它当系统 include，需显式注入"),
        QStringLiteral("set(CMAKE_C_FLAGS_INIT   \"${MCU_C_FLAGS} -I\\\"${MCU_AC6_DIR}/include\\\"\")"),
        QStringLiteral("set(CMAKE_CXX_FLAGS_INIT \"${MCU_CXX_FLAGS} -I\\\"${MCU_AC6_DIR}/include\\\"\")"),
        QStringLiteral("set(CMAKE_ASM_FLAGS_INIT \"\")"),
        QStringLiteral(""),
        QStringLiteral("# 优化等级由 preset 的 MCU_OPT_LEVEL 唯一决定（对齐 GCC 版）"),
        QStringLiteral("set(MCU_C_STD \"gnu11\" CACHE STRING \"C 标准\")"),
        QStringLiteral("set(MCU_OPT_LEVEL \"\" CACHE STRING \"优化等级\")"),
        QStringLiteral("set(CMAKE_C_FLAGS_DEBUG           \"-g\"          CACHE STRING \"\" FORCE)"),
        QStringLiteral("set(CMAKE_CXX_FLAGS_DEBUG         \"-g\"          CACHE STRING \"\" FORCE)"),
        QStringLiteral("set(CMAKE_C_FLAGS_RELEASE         \"-DNDEBUG\"    CACHE STRING \"\" FORCE)"),
        QStringLiteral("set(CMAKE_CXX_FLAGS_RELEASE       \"-DNDEBUG\"    CACHE STRING \"\" FORCE)"),
        QStringLiteral("set(CMAKE_C_FLAGS_RELWITHDEBINFO  \"-g -DNDEBUG\" CACHE STRING \"\" FORCE)"),
        QStringLiteral("set(CMAKE_CXX_FLAGS_RELWITHDEBINFO \"-g -DNDEBUG\" CACHE STRING \"\" FORCE)"),
        QStringLiteral("set(CMAKE_C_FLAGS_MINSIZEREL      \"-DNDEBUG\"    CACHE STRING \"\" FORCE)"),
        QStringLiteral("set(CMAKE_CXX_FLAGS_MINSIZEREL    \"-DNDEBUG\"    CACHE STRING \"\" FORCE)"),
        QStringLiteral(""),
        QStringLiteral("# ---- 链接：armlink 开关串 + scatter 脚本 ----"),
        QStringLiteral("set(CMAKE_EXE_LINKER_FLAGS_INIT \"${MCU_LINK_FLAGS}\")"),
        QStringLiteral("if (MCU_EXTRA_LINK_FLAGS)"),
        QStringLiteral("    set(CMAKE_EXE_LINKER_FLAGS_INIT"),
        QStringLiteral("        \"${CMAKE_EXE_LINKER_FLAGS_INIT} ${MCU_EXTRA_LINK_FLAGS}\")"),
        QStringLiteral("endif ()"),
        QStringLiteral("if (MCU_LD_SCRIPT)"),
        QStringLiteral("    file(TO_CMAKE_PATH \"${MCU_LD_SCRIPT}\" MCU_LD_SCRIPT)"),
        QStringLiteral("    set(CMAKE_EXE_LINKER_FLAGS_INIT"),
        QStringLiteral("        \"${CMAKE_EXE_LINKER_FLAGS_INIT} --scatter \\\"${MCU_LD_SCRIPT}\\\"\")"),
        QStringLiteral("endif ()"),
        QStringLiteral(""),
        QStringLiteral("set(CMAKE_FIND_ROOT_PATH \"${MCU_AC6_DIR}\")"),
        QStringLiteral("set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)"),
        QStringLiteral("set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)"),
        QStringLiteral("set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)"),
        QStringLiteral("set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)"),
        QStringLiteral(""),
        QStringLiteral("message(STATUS \"AC6: root=${MCU_AC6_DIR} cpu=${MCU_SYSTEM_PROCESSOR} scatter=${MCU_LD_SCRIPT}\")"),
    };
    return out.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

QStringList ArmToolchainFile::extraCmsisHeaders(bool ac6)
{
    if (!ac6)
        return {};
    return {QStringLiteral("cmsis_armclang.h"), QStringLiteral("cmsis_armclang_ltm.h")};
}

} // namespace McuPack::Domain
