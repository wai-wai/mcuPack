// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// FreeRTOS 集成阶段二（组件计划纯函数）：按目标内核/heap 策略/时钟堆参数，
// 产出"要拷贝哪些源码、port 选哪个、include 目录、FreeRTOSConfig.h 宏表"的
// 计划。纯函数：只吃规格 + 输出清单，不碰 IO/IDE/生成器，不实际拷贝或写文件。
//
// 资产依据：tools/sdk/freertos（FreeRTOS Kernel V10.3.1，核心与 GCC port 来自
// STM32CubeF1 V1.8.7，IAR port 来自官方 FreeRTOS-Kernel V10.3.1-kernel-only）。
// 核心 7 源、GCC/IAR port（ARM_CM0/CM3/CM4F）、MemMang heap1~5 的文件名与相对路径
// 均与受控资产逐字对齐；计划产出的清单可交给生成器层 collectFreeRtosAssets 拷贝，
// 本层不负责拷贝。
//
// 数据驱动纪律（§5.4 规则 7）：内核/heap/时钟/堆/优先级/特性开关全由调用方
// 以 FreeRtosComponentSpec 传入，逻辑不写死某具体工程的取值。
// 内核差异（实测 portmacro.h）：CM0 只需 configUSE_16_BIT_TICKS + configTICK_RATE_HZ，
// 不含 syscall 优先级宏；CM3/CM4F 还需 configMAX_SYSCALL_INTERRUPT_PRIORITY 等。
// 计划按内核产出对应宏表，避免把 CM3 配置套到 CM0 上。

#pragma once

#include "compiler_dialect.h"

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::Domain {

// 目标 Cortex-M 内核（对应受控资产的 GCC port 目录）。
enum class FreeRtosCore {
    CM0,
    CM3,
    CM4F
};

// heap 策略（对应 MemMang/heap_N.c）。
enum class FreeRtosHeap {
    Heap1,      // 静态分配，不能释放
    Heap2,      // 支持释放，会产生碎片
    Heap3,      // 包装 malloc/free（需 libc 堆）
    Heap4,      // 支持释放 + 相邻空闲块合并（最常用）
    Heap5       // 支持多个不连续内存块
};

// 组件规格：全部由调用方给出，本层不猜目标值。
struct FreeRtosComponentSpec
{
    FreeRtosCore core = FreeRtosCore::CM3;
    FreeRtosHeap heap = FreeRtosHeap::Heap4;
    quint32 cpuClockHz = 0;         // configCPU_CLOCK_HZ，必须 > 0
    quint32 tickRateHz = 1000;      // configTICK_RATE_HZ，必须 > 0
    quint32 totalHeapSize = 0;      // configTOTAL_HEAP_SIZE（字节），必须 > 0
    quint32 maxPriorities = 32;     // configMAX_PRIORITIES，必须 > 0
    quint32 minimalStackSize = 128; // configMINIMAL_STACK_SIZE（word），必须 > 0
    bool usePreemption = true;      // configUSE_PREEMPTION
    bool supportStatic = true;      // configSUPPORT_STATIC_ALLOCATION
    bool supportDynamic = true;     // configSUPPORT_DYNAMIC_ALLOCATION
    // HAL 模板与 FreeRTOS 组合：SysTick 向量归 FreeRTOS port，HAL 的 1ms 时基
    // 由弱 vApplicationTickHook() 桥接 HAL_IncTick()，避免 SysTick_Handler 重复定义。
    bool halTickBridge = false;     // configUSE_TICK_HOOK（仅 HAL 模板开启）
    // 应用模板：main() 创建示例任务并调用 vTaskStartScheduler()（默认关闭零回归）。
    // 开启后内核 API 进入 ELF，不再被 --gc-sections 裁空；关闭时由应用自己在
    // USER CODE 区启动调度器。
    bool startScheduler = false;
};

// 配置宏表项：<宏名, 宏值文本>。值文本是可直接放进 #define 的表达式，
// 如 "168000000" / "4" / "( 5 << ( 8 - configPRIO_BITS ) )"。
using FreeRtosMacro = QPair<QString, QString>;

// 组件计划：相对 tools/sdk/freertos 资产根的路径清单 + 配置宏表。
struct FreeRtosComponentPlan
{
    bool valid = false;                 // 规格合法且清单齐全
    QString error;                      // 非法时的人话提示，合法时为空
    QStringList coreSources;            // 顶层 7 个核心 .c
    QString portDir;                    // 如 "portable/GCC/ARM_CM3" / "portable/IAR/ARM_CM3"
    QStringList portSources;            // GCC: port.c；IAR: port.c + portasm.s
    QString heapSource;                 // 如 "portable/MemMang/heap_4.c"
    QStringList includeDirs;            // 如 "include" + plan.portDir
    QVector<FreeRtosMacro> configMacros; // FreeRTOSConfig.h 宏表
};

// 受控资产的核心源文件名（7 个，相对资产根）。按固定顺序，供 UI/测试复用。
QStringList freertosCoreSourceNames();

// 内核 ↔ 字符串（JSON 落档 / CLI 参数 / 向导取值的单一来源）。
// 非法/未知返回 false，out 不变。
QString freertosCoreToString(FreeRtosCore core);
bool freertosCoreFromString(const QString &text, FreeRtosCore &out);
QString freertosHeapToString(FreeRtosHeap heap);
bool freertosHeapFromString(const QString &text, FreeRtosHeap &out);

// 内核 + 方言 → port 相对目录（GCC/AC6: "portable/GCC/ARM_CM3"，
// IAR: "portable/IAR/ARM_CM3"）。非法内核返回空串。
QString freertosPortDir(FreeRtosCore core, CompilerDialect dialect = CompilerDialect::Gcc);

// heap 策略 → MemMang 源相对路径（如 "portable/MemMang/heap_4.c"）。
// 非法 heap 返回空串。
QString freertosHeapSource(FreeRtosHeap heap);

// 规格校验：时钟/tick/堆/优先级/栈均须 > 0；内核/heap 枚举须在范围内。
// 返回 false 时 error 给人话提示（§9.5 不虚报）。
bool validateFreeRtosSpec(const FreeRtosComponentSpec &spec, QString &error);

// 制定组件计划：先校验，再按内核/heap/方言选源与 port，最后生成配置宏表。
// IAR 方言选官方 portable/IAR/ARM_CMx（含 portasm.s）；其余方言仍用 GCC port（AC6 复用）。
// 任何非法项返回 valid=false + error，清单为空，不产出半套计划。
FreeRtosComponentPlan planFreeRtosComponent(const FreeRtosComponentSpec &spec,
                                            CompilerDialect dialect = CompilerDialect::Gcc);

// 把计划的配置宏表渲染成 FreeRTOSConfig.h 的 #define 片段（纯字符串拼接，
// 不写文件）。顺序与 configMacros 一致；每个宏一行 "#define NAME value"。
QString renderFreeRtosConfig(const FreeRtosComponentPlan &plan);

// 静态分配默认钩子（纯字符串拼接，不写文件）：configSUPPORT_STATIC_ALLOCATION=1 时
// tasks.c/timers.c 强引用 vApplicationGetIdleTaskMemory / vApplicationGetTimerTaskMemory。
// GCC 的 --gc-sections 在用户未调用内核 API 时会裁掉引用，但 AC6/armlink 全量链接会
// 直接报 L6218E 未定义符号；用 __attribute__((weak)) 提供可覆盖的默认实现，用户可自定义。
// IAR 方言下 iccarm 不识别该属性且开 --require_prototypes，改用函数原型 + #pragma weak。
// 关闭静态分配时返回空串（不落文件，零回归）。
QString renderFreeRtosApplicationHooks(const FreeRtosComponentPlan &plan,
                                       CompilerDialect dialect = CompilerDialect::Gcc);

} // namespace McuPack::Domain
