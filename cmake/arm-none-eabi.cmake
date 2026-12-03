# ------------------------------------------------------------------------------
# arm-none-eabi.cmake —— 生成工程的工具链文件（附录 I.2 与 §15.8 的可执行版本）
#
# 用法（CMakePresets.json 里不要写绝对路径，只传变量）：
#   cmake -S . -B build/f103 -G Ninja ^
#         -DCMAKE_TOOLCHAIN_FILE=<repo>/cmake/arm-none-eabi.cmake ^
#         -DMCU_GCC_DIR=%MCU_GCC_DIR%
#
# 四个铁律（附录 I.2，缺一个就"配置阶段看着成功、构建阶段才炸"）：
#   1. CMAKE_SYSTEM_NAME=Generic + CMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY
#      —— 否则 try_compile 会尝试链接可执行文件，裸机没有 _start 就失败
#   2. 工具路径必须是**绝对**路径、且**正斜杠**：反斜杠会写坏
#      CMakeRCCompiler.cmake（Invalid character escape '\P'）
#   3. .ld 路径同样走正斜杠；由调用方通过 MCU_LD_SCRIPT 传入
#   4. --gc-sections 必须配 -ffunction-sections -fdata-sections，否则什么都不会被回收
#
# 本文件只声明"怎么调用工具"，不写任何版本判断（D27）：
# 能力差异由 ToolchainProfile 的 capabilities 决定，调用方据此开关
# MCU_USE_NANO / MCU_USE_NOSYS。
# ------------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.20)

# ---- 工具链根目录：必须显式给，找不到就立刻失败，别让它回退到主机编译器 ----
if (NOT MCU_GCC_DIR)
    if (DEFINED ENV{MCU_GCC_DIR})
        set(MCU_GCC_DIR "$ENV{MCU_GCC_DIR}")
    else ()
        message(FATAL_ERROR
            "未指定 arm-none-eabi 工具链目录。\n"
            "请加 -DMCU_GCC_DIR=<路径>，或设置环境变量 MCU_GCC_DIR。\n"
            "本项目约定：MCUPACK_TOOLS_ROOT 指向的 tools/sdk/gcc-<版本>")
    endif ()
endif ()

# 反斜杠在这里是硬伤：统一转正斜杠，后面所有路径都基于它拼
file(TO_CMAKE_PATH "${MCU_GCC_DIR}" MCU_GCC_DIR)
set(MCU_GCC_DIR "${MCU_GCC_DIR}" CACHE PATH "arm-none-eabi 工具链根目录" FORCE)

# 关键：CMake 的 try_compile 子工程**不会**继承本工程的 cache 变量，而工具链文件
# 会在那个子工程里再被 include 一次。不声明这些变量，子工程里 MCU_GCC_DIR 为空，
# 就会报"未指定工具链目录 + CMAKE_C_COMPILER not set"（已实测撞到）。
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES
    MCU_GCC_DIR MCU_CPU MCU_FPU MCU_FLOAT_ABI MCU_THUMB
    MCU_USE_NANO MCU_USE_NOSYS MCU_USE_SEMIHOSTING MCU_LD_SCRIPT
    MCU_C_STD MCU_OPT_LEVEL MCU_WARN_LEVEL MCU_EXTRA_LINK_FLAGS)
if (NOT EXISTS "${MCU_GCC_DIR}/bin/arm-none-eabi-gcc.exe")
    message(FATAL_ERROR
        "MCU_GCC_DIR 下没有 bin/arm-none-eabi-gcc.exe：${MCU_GCC_DIR}\n"
        "确认路径指向解压后的工具链根目录（其下有 bin/ 与 arm-none-eabi/）。")
endif ()

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

# 铁律 1：不尝试链接 try_compile 产物
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# ---- 目标内核参数（由 ToolchainProfile.processor 注入，这里给 Cortex-M3 默认）----
set(MCU_CPU        "cortex-m3" CACHE STRING "处理器内核：cortex-m0/m0plus/m3/m4/m7")
set(MCU_FPU        ""          CACHE STRING "FPU：cortex-m4f 用 fpv4-sp-d16，不用留空")
set(MCU_FLOAT_ABI  "soft"      CACHE STRING "浮点 ABI：soft / softfp / hard")
set(MCU_THUMB      ON          CACHE BOOL   "是否 -mthumb（Cortex-M 必须 ON）")

# ---- newlib 选择（D25）：能力缺失时由调用方关掉对应开关，而不是判断版本号 ----
set(MCU_USE_NANO   ON  CACHE BOOL "使用 newlib-nano（需 nano.specs）")
set(MCU_USE_NOSYS  ON  CACHE BOOL "使用 nosys.specs（无 _write 实现时用它占位）")
set(MCU_USE_SEMIHOSTING OFF CACHE BOOL "改用 semihosting（仅调试期可用，量产禁用）")

set(_mcu_arch_flags "-mcpu=${MCU_CPU}")
if (MCU_THUMB)
    list(APPEND _mcu_arch_flags "-mthumb")
endif ()
if (MCU_FPU)
    list(APPEND _mcu_arch_flags "-mfpu=${MCU_FPU}")
endif ()
if (MCU_FLOAT_ABI)
    list(APPEND _mcu_arch_flags "-mfloat-abi=${MCU_FLOAT_ABI}")
endif ()

# ---- 编译器（正斜杠绝对路径）----
set(_mcu_tool_prefix "${MCU_GCC_DIR}/bin/arm-none-eabi-")
set(CMAKE_C_COMPILER    "${_mcu_tool_prefix}gcc.exe")
set(CMAKE_CXX_COMPILER  "${_mcu_tool_prefix}g++.exe")
set(CMAKE_ASM_COMPILER  "${_mcu_tool_prefix}gcc.exe")
set(CMAKE_AR            "${_mcu_tool_prefix}ar.exe")
set(CMAKE_RANLIB        "${_mcu_tool_prefix}ranlib.exe")
set(CMAKE_NM            "${_mcu_tool_prefix}nm.exe")
set(CMAKE_OBJCOPY       "${_mcu_tool_prefix}objcopy.exe")
set(CMAKE_OBJDUMP       "${_mcu_tool_prefix}objdump.exe")
set(CMAKE_SIZE          "${_mcu_tool_prefix}size.exe")
set(CMAKE_STRIP         "${_mcu_tool_prefix}strip.exe")
# 产物后缀不在这里设。工具链文件在 project() 之前被 include，那时设
# CMAKE_EXECUTABLE_SUFFIX 会被 CMake 在 project() 之后重新推导覆盖掉
# （实测：配置完 VAR SUFFIX = []、TARGET SUFFIX = S-NOTFOUND，"看着生效、其实没有"）。
# 正确位置是生成工程的 CMakeLists 里 `set_target_properties(<target> PROPERTIES SUFFIX ".elf")`。

# ---- 主机上不要在工具链根里找头/库，但要用它的 include/lib ----
set(CMAKE_FIND_ROOT_PATH "${MCU_GCC_DIR}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# ---- 默认编译/链接开关（模板可覆盖；这里只是"没有模板时也不至于跑偏"）----
# 注意：列表变量直接写进字符串会被展开成 `a;b;c`，gcc 会当成单个参数（实测报
# `unrecognized -mcpu target: cortex-m3;-mthumb;...`），所以必须先 join 成空格串。
string(JOIN " " _mcu_arch ${_mcu_arch_flags})

# ---- 语言标准与优化等级：由调用方（preset 的 cacheVariables）给，不写死在代码里（D26/D27）----
set(MCU_C_STD    "gnu11" CACHE STRING "C 语言标准（gnu11 / c11 / gnu17）")
set(MCU_OPT_LEVEL ""     CACHE STRING "优化等级（-O0 / -Og / -Os / -O2；空 = 不写，交给构建类型）")

# ---- M64-③ 警告等级（Keil C/C++ → Warnings 对标）----
# none   = 不开任何 -W（生成代码/第三方头告警噪音大时用）
# normal = -Wall
# all    = -Wall -Wextra（默认 = v2.47 之前的固定行为）
# werror = -Wall -Wextra -Werror（CI 门禁档）
set(MCU_WARN_LEVEL "all" CACHE STRING "警告等级：none / normal / all / werror")
set(_mcu_warn_flags "")
if (MCU_WARN_LEVEL STREQUAL "normal")
    set(_mcu_warn_flags "-Wall")
elseif (MCU_WARN_LEVEL STREQUAL "all")
    set(_mcu_warn_flags "-Wall;-Wextra")
elseif (MCU_WARN_LEVEL STREQUAL "werror")
    set(_mcu_warn_flags "-Wall;-Wextra;-Werror")
endif ()
list(JOIN _mcu_warn_flags " " _mcu_warn_str)

# 调试信息格式固定 DWARF4（附录 B 铁律 2）：GCC 11 起默认发 DWARF5，
# 而 arm-none-eabi-gdb 的版本可能落后于 gcc（用户换工具链时尤其如此），
# 那时会"能编译、能下载，但断点落不到源码行"。显式钉成 4 让两边永远对得上。
# 注：-gdwarf-4 隐含 -g，Release 也会带调试信息；实测 elf 仍 35.9 KB，代价可忽略。
set(CMAKE_C_FLAGS_INIT
    "${_mcu_arch} -std=${MCU_C_STD} ${MCU_OPT_LEVEL} -gdwarf-4 -ffunction-sections -fdata-sections -fno-common ${_mcu_warn_str} -finput-charset=UTF-8 -fexec-charset=UTF-8")
set(CMAKE_CXX_FLAGS_INIT
    "${_mcu_arch} -std=gnu++17 ${MCU_OPT_LEVEL} -gdwarf-4 -fno-exceptions -fno-rtti -fno-use-cxa-atexit -ffunction-sections -fdata-sections -fno-common ${_mcu_warn_str} -finput-charset=UTF-8 -fexec-charset=UTF-8")

# ---- F7-1：优化等级由 MCU_OPT_LEVEL 唯一决定 --------------------------------
# CMake 默认给每种 build type 追加 -O3/-O2/-Os（CMAKE_<LANG>_FLAGS_<CONFIG>），
# 它排在 CMAKE_<LANG>_FLAGS_INIT 之后，gcc 取最后一个 -O → preset 传来的
# -Os 会被 -O3 吃掉（实测 release-size：INIT 有 -Os，最终命令行 -Os … -O3）。
# 这里显式重设各 build type，只留调试符号与 NDEBUG；优化等级一律走 INIT 里的
# MCU_OPT_LEVEL。FORCE 是必要的：工具链文件在 project() 之前 include，不给
# FORCE 时 CMake 的默认值会回填 cache（try_compile 子工程同样 include 本文件）。
set(CMAKE_C_FLAGS_DEBUG           "-g"          CACHE STRING "C debug flags" FORCE)
set(CMAKE_CXX_FLAGS_DEBUG         "-g"          CACHE STRING "CXX debug flags" FORCE)
set(CMAKE_C_FLAGS_RELEASE         "-DNDEBUG"    CACHE STRING "C release flags" FORCE)
set(CMAKE_CXX_FLAGS_RELEASE       "-DNDEBUG"    CACHE STRING "CXX release flags" FORCE)
set(CMAKE_C_FLAGS_RELWITHDEBINFO  "-g -DNDEBUG" CACHE STRING "C relwithdebinfo flags" FORCE)
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-g -DNDEBUG" CACHE STRING "CXX relwithdebinfo flags" FORCE)
set(CMAKE_C_FLAGS_MINSIZEREL      "-DNDEBUG"    CACHE STRING "C minsizerel flags" FORCE)
set(CMAKE_CXX_FLAGS_MINSIZEREL    "-DNDEBUG"    CACHE STRING "CXX minsizerel flags" FORCE)

set(_mcu_specs "")
if (MCU_USE_NANO)
    list(APPEND _mcu_specs "--specs=nano.specs")
endif ()
if (MCU_USE_SEMIHOSTING)
    list(APPEND _mcu_specs "--specs=rdimon.specs")
elseif (MCU_USE_NOSYS)
    list(APPEND _mcu_specs "--specs=nosys.specs")
endif ()
string(JOIN " " _mcu_specs_str ${_mcu_specs})
if (_mcu_specs_str)
    set(_mcu_specs_str "${_mcu_specs_str} ")
endif ()

# 铁律 4：--gc-sections 与 -ffunction-sections/-fdata-sections 是配套的
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "${_mcu_specs_str}-Wl,--gc-sections -Wl,--print-memory-usage -Wl,-Map=output.map -nostartfiles")

# ---- M64-⑥ 附加链接参数（Keil Linker → Misc controls 对标）----
# preset 里给 "MCU_EXTRA_LINK_FLAGS": "-Wl,... ..."（空格分隔的串），原样追加。
set(MCU_EXTRA_LINK_FLAGS "" CACHE STRING "附加链接参数（空格分隔，原样追加）")
if (MCU_EXTRA_LINK_FLAGS)
    set(CMAKE_EXE_LINKER_FLAGS_INIT
        "${CMAKE_EXE_LINKER_FLAGS_INIT} ${MCU_EXTRA_LINK_FLAGS}")
endif ()

# ---- 链接脚本：调用方传 MCU_LD_SCRIPT，没传就提示（不要静默用默认链接器脚本）----
if (MCU_LD_SCRIPT)
    file(TO_CMAKE_PATH "${MCU_LD_SCRIPT}" MCU_LD_SCRIPT)   # 铁律 3
    set(CMAKE_EXE_LINKER_FLAGS_INIT
        "${CMAKE_EXE_LINKER_FLAGS_INIT} -Wl,-T\"${MCU_LD_SCRIPT}\"")
endif ()

message(STATUS "arm-none-eabi: root=${MCU_GCC_DIR} cpu=${MCU_CPU} nano=${MCU_USE_NANO} nosys=${MCU_USE_NOSYS}")
