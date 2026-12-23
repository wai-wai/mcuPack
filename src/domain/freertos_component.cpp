// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// FreeRTOS 组件计划实现（设计见 freertos_component.h）。
// 清单与 tools/sdk/freertos 受控资产逐字对齐；宏表按内核差异分支。
// 纯函数：不碰 IO/IDE/生成器，不实际拷贝或写文件。

#include "freertos_component.h"

namespace McuPack::Domain {
namespace {

// 把字面量包成宏表项，减少 append 噪声。
FreeRtosMacro macro(const QString &name, const QString &value)
{
    return qMakePair(name, value);
}

// 附加 CM3/CM4F 特有的中断优先级宏（实测 portmacro.h 依赖）。
// CM0 的 port 不读这些宏，不能套用，否则 configMAX_SYSCALL 未定义会编译失败。
void appendM3PriorityMacros(QVector<FreeRtosMacro> &out)
{
    out.append(macro(QStringLiteral("configPRIO_BITS"), QStringLiteral("4")));
    out.append(macro(QStringLiteral("configLIBRARY_LOWEST_INTERRUPT_PRIORITY"),
                     QStringLiteral("15")));
    out.append(macro(QStringLiteral("configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY"),
                     QStringLiteral("5")));
    out.append(macro(QStringLiteral("configKERNEL_INTERRUPT_PRIORITY"),
                     QStringLiteral("( configLIBRARY_LOWEST_INTERRUPT_PRIORITY << ( 8 - configPRIO_BITS ) )")));
    out.append(macro(QStringLiteral("configMAX_SYSCALL_INTERRUPT_PRIORITY"),
                     QStringLiteral("( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << ( 8 - configPRIO_BITS ) )")));
}

} // namespace

QString freertosCoreToString(FreeRtosCore core)
{
    switch (core) {
    case FreeRtosCore::CM0:
        return QStringLiteral("CM0");
    case FreeRtosCore::CM3:
        return QStringLiteral("CM3");
    case FreeRtosCore::CM4F:
        return QStringLiteral("CM4F");
    }
    return QString();
}

bool freertosCoreFromString(const QString &text, FreeRtosCore &out)
{
    if (text == QStringLiteral("CM0")) { out = FreeRtosCore::CM0; return true; }
    if (text == QStringLiteral("CM3")) { out = FreeRtosCore::CM3; return true; }
    if (text == QStringLiteral("CM4F")) { out = FreeRtosCore::CM4F; return true; }
    return false;
}

QString freertosHeapToString(FreeRtosHeap heap)
{
    switch (heap) {
    case FreeRtosHeap::Heap1:
        return QStringLiteral("Heap1");
    case FreeRtosHeap::Heap2:
        return QStringLiteral("Heap2");
    case FreeRtosHeap::Heap3:
        return QStringLiteral("Heap3");
    case FreeRtosHeap::Heap4:
        return QStringLiteral("Heap4");
    case FreeRtosHeap::Heap5:
        return QStringLiteral("Heap5");
    }
    return QString();
}

bool freertosHeapFromString(const QString &text, FreeRtosHeap &out)
{
    if (text == QStringLiteral("Heap1")) { out = FreeRtosHeap::Heap1; return true; }
    if (text == QStringLiteral("Heap2")) { out = FreeRtosHeap::Heap2; return true; }
    if (text == QStringLiteral("Heap3")) { out = FreeRtosHeap::Heap3; return true; }
    if (text == QStringLiteral("Heap4")) { out = FreeRtosHeap::Heap4; return true; }
    if (text == QStringLiteral("Heap5")) { out = FreeRtosHeap::Heap5; return true; }
    return false;
}

QStringList freertosCoreSourceNames()
{
    return QStringList{
        QStringLiteral("croutine.c"),
        QStringLiteral("event_groups.c"),
        QStringLiteral("list.c"),
        QStringLiteral("queue.c"),
        QStringLiteral("stream_buffer.c"),
        QStringLiteral("tasks.c"),
        QStringLiteral("timers.c")
    };
}

QString freertosPortDir(FreeRtosCore core, CompilerDialect dialect)
{
    const QString compiler = (dialect == CompilerDialect::Iar)
                             ? QStringLiteral("IAR")
                             : QStringLiteral("GCC");   // AC6/Clang 复用官方 GCC port
    switch (core) {
    case FreeRtosCore::CM0:
        return QStringLiteral("portable/%1/ARM_CM0").arg(compiler);
    case FreeRtosCore::CM3:
        return QStringLiteral("portable/%1/ARM_CM3").arg(compiler);
    case FreeRtosCore::CM4F:
        return QStringLiteral("portable/%1/ARM_CM4F").arg(compiler);
    }
    return QString();
}

QString freertosHeapSource(FreeRtosHeap heap)
{
    switch (heap) {
    case FreeRtosHeap::Heap1:
        return QStringLiteral("portable/MemMang/heap_1.c");
    case FreeRtosHeap::Heap2:
        return QStringLiteral("portable/MemMang/heap_2.c");
    case FreeRtosHeap::Heap3:
        return QStringLiteral("portable/MemMang/heap_3.c");
    case FreeRtosHeap::Heap4:
        return QStringLiteral("portable/MemMang/heap_4.c");
    case FreeRtosHeap::Heap5:
        return QStringLiteral("portable/MemMang/heap_5.c");
    }
    return QString();
}

bool validateFreeRtosSpec(const FreeRtosComponentSpec &spec, QString &error)
{
    if (freertosPortDir(spec.core).isEmpty()) {
        error = QStringLiteral("FreeRTOS 内核非法：仅支持 CM0/CM3/CM4F");
        return false;
    }
    if (freertosHeapSource(spec.heap).isEmpty()) {
        error = QStringLiteral("FreeRTOS heap 策略非法：仅支持 heap_1~heap_5");
        return false;
    }
    if (spec.cpuClockHz == 0) {
        error = QStringLiteral("CPU 时钟必须大于 0（configCPU_CLOCK_HZ）");
        return false;
    }
    if (spec.tickRateHz == 0) {
        error = QStringLiteral("Tick 频率必须大于 0（configTICK_RATE_HZ）");
        return false;
    }
    if (spec.totalHeapSize == 0) {
        error = QStringLiteral("堆大小必须大于 0（configTOTAL_HEAP_SIZE）");
        return false;
    }
    if (spec.maxPriorities == 0) {
        error = QStringLiteral("最大优先级数必须大于 0（configMAX_PRIORITIES）");
        return false;
    }
    if (spec.minimalStackSize == 0) {
        error = QStringLiteral("最小栈深度必须大于 0（configMINIMAL_STACK_SIZE）");
        return false;
    }
    if (!spec.supportStatic && !spec.supportDynamic) {
        error = QStringLiteral("静态分配与动态分配不能同时关闭，否则任务无法创建");
        return false;
    }
    error.clear();
    return true;
}

// 生成配置宏表：与真编译夹具 tests/data/freertos_min/FreeRTOSConfig.h 等价的完整集。
// FreeRTOS.h 对一批 config 宏强制 #error（缺一个就编不过），所以这里全量产出；
// 用户 spec 覆盖时钟/堆/优先级/栈/开关/内核/heap，其余用已验证的默认值。
QVector<FreeRtosMacro> buildConfigMacros(const FreeRtosComponentSpec &spec)
{
    QVector<FreeRtosMacro> out;
    out.reserve(40);
    const auto add = [&out](const QString &name, const QString &value) {
        out.append(macro(name, value));
    };
    // ---- 用户规格覆盖项 ----
    add(QStringLiteral("configUSE_PREEMPTION"), spec.usePreemption ? QStringLiteral("1") : QStringLiteral("0"));
    add(QStringLiteral("configCPU_CLOCK_HZ"), QString::number(spec.cpuClockHz));
    add(QStringLiteral("configTICK_RATE_HZ"), QString::number(spec.tickRateHz));
    add(QStringLiteral("configMAX_PRIORITIES"), QString::number(spec.maxPriorities));
    add(QStringLiteral("configMINIMAL_STACK_SIZE"), QString::number(spec.minimalStackSize));
    add(QStringLiteral("configTOTAL_HEAP_SIZE"), QString::number(spec.totalHeapSize));
    add(QStringLiteral("configSUPPORT_STATIC_ALLOCATION"), spec.supportStatic ? QStringLiteral("1") : QStringLiteral("0"));
    add(QStringLiteral("configSUPPORT_DYNAMIC_ALLOCATION"), spec.supportDynamic ? QStringLiteral("1") : QStringLiteral("0"));
    // ---- 固定默认（真编译夹具验证过）----
    add(QStringLiteral("configUSE_TIME_SLICING"), QStringLiteral("1"));
    add(QStringLiteral("configUSE_PORT_OPTIMISED_TASK_SELECTION"), QStringLiteral("0"));
    add(QStringLiteral("configUSE_TICKLESS_IDLE"), QStringLiteral("0"));
    add(QStringLiteral("configMAX_TASK_NAME_LEN"), QStringLiteral("16"));
    add(QStringLiteral("configUSE_16_BIT_TICKS"), QStringLiteral("0"));
    add(QStringLiteral("configIDLE_SHOULD_YIELD"), QStringLiteral("1"));
    add(QStringLiteral("configUSE_TASK_NOTIFICATIONS"), QStringLiteral("1"));
    add(QStringLiteral("configUSE_MUTEXES"), QStringLiteral("1"));
    add(QStringLiteral("configUSE_RECURSIVE_MUTEXES"), QStringLiteral("1"));
    add(QStringLiteral("configUSE_COUNTING_SEMAPHORES"), QStringLiteral("1"));
    add(QStringLiteral("configUSE_QUEUE_SETS"), QStringLiteral("0"));
    add(QStringLiteral("configQUEUE_REGISTRY_SIZE"), QStringLiteral("0"));
    add(QStringLiteral("configUSE_MALLOC_FAILED_HOOK"), QStringLiteral("0"));
    add(QStringLiteral("configCHECK_FOR_STACK_OVERFLOW"), QStringLiteral("0"));
    add(QStringLiteral("configUSE_IDLE_HOOK"), QStringLiteral("0"));
    add(QStringLiteral("configUSE_TICK_HOOK"), spec.halTickBridge ? QStringLiteral("1") : QStringLiteral("0"));
    add(QStringLiteral("configUSE_TRACE_FACILITY"), QStringLiteral("0"));
    add(QStringLiteral("configUSE_STATS_FORMATTING_FUNCTIONS"), QStringLiteral("0"));
    add(QStringLiteral("configUSE_CO_ROUTINES"), QStringLiteral("0"));
    add(QStringLiteral("configMAX_CO_ROUTINE_PRIORITIES"), QStringLiteral("2"));
    add(QStringLiteral("configUSE_TIMERS"), QStringLiteral("1"));
    add(QStringLiteral("configTIMER_TASK_PRIORITY"), QStringLiteral("2"));
    add(QStringLiteral("configTIMER_QUEUE_LENGTH"), QStringLiteral("5"));
    add(QStringLiteral("configTIMER_TASK_STACK_DEPTH"), QStringLiteral("128"));
    add(QStringLiteral("configASSERT(x)"), QStringLiteral("do { if (!(x)) { for (;;) {} } } while (0)"));
    add(QStringLiteral("INCLUDE_vTaskDelay"), QStringLiteral("1"));
    add(QStringLiteral("INCLUDE_vTaskDelete"), QStringLiteral("1"));
    add(QStringLiteral("INCLUDE_xTaskGetSchedulerState"), QStringLiteral("1"));
    // ---- 向量重映射：port.c 的 vPort*Handler → 启动文件 CMSIS 标准名 ----
    add(QStringLiteral("vPortSVCHandler"), QStringLiteral("SVC_Handler"));
    add(QStringLiteral("xPortPendSVHandler"), QStringLiteral("PendSV_Handler"));
    add(QStringLiteral("xPortSysTickHandler"), QStringLiteral("SysTick_Handler"));
    if (spec.core != FreeRtosCore::CM0)
        appendM3PriorityMacros(out);
    return out;
}

FreeRtosComponentPlan planFreeRtosComponent(const FreeRtosComponentSpec &spec,
                                            CompilerDialect dialect)
{
    FreeRtosComponentPlan plan;
    if (!validateFreeRtosSpec(spec, plan.error))
        return plan;

    plan.coreSources = freertosCoreSourceNames();
    plan.portDir = freertosPortDir(spec.core, dialect);
    // IAR port 的上下文切换汇编在独立 portasm.s（由工程内 iasmarm.exe 汇编），
    // GCC/AC6 port 内联在 port.c 中。
    plan.portSources = (dialect == CompilerDialect::Iar)
                       ? QStringList{QStringLiteral("port.c"), QStringLiteral("portasm.s")}
                       : QStringList{QStringLiteral("port.c")};
    plan.heapSource = freertosHeapSource(spec.heap);
    plan.includeDirs = QStringList{
        QStringLiteral("include"),
        plan.portDir
    };
    plan.configMacros = buildConfigMacros(spec);
    plan.valid = true;
    return plan;
}

QString renderFreeRtosConfig(const FreeRtosComponentPlan &plan)
{
    if (!plan.valid)
        return QString();
    QString out;
    for (const FreeRtosMacro &m : plan.configMacros)
        out += QStringLiteral("#define ") + m.first + QStringLiteral(" ") + m.second + QStringLiteral("\n");
    return out;
}

QString renderFreeRtosApplicationHooks(const FreeRtosComponentPlan &plan,
                                       CompilerDialect dialect)
{
    if (!plan.valid)
        return QString();
    bool staticAllocation = false;
    for (const FreeRtosMacro &m : plan.configMacros) {
        if (m.first == QStringLiteral("configSUPPORT_STATIC_ALLOCATION")) {
            staticAllocation = (m.second == QStringLiteral("1"));
            break;
        }
    }
    bool tickHookEnabled = false;
    for (const FreeRtosMacro &m : plan.configMacros) {
        if (m.first == QStringLiteral("configUSE_TICK_HOOK")) {
            tickHookEnabled = (m.second == QStringLiteral("1"));
            break;
        }
    }
    // HAL 模板组合时 SysTick 归 FreeRTOS port；HAL_IncTick 由 main.c 的强
    // vApplicationTickHook 接管，这里提供弱空实现供其它模板/用户零改动链接。
    const QString iarTickHook = tickHookEnabled
        ? QStringLiteral("\n#if ( configUSE_TICK_HOOK == 1 )\n"
                         "void vApplicationTickHook(void);\n"
                         "#pragma weak vApplicationTickHook\n"
                         "void vApplicationTickHook(void) {}\n"
                         "#endif /* configUSE_TICK_HOOK */\n")
        : QString();
    const QString gnuTickHook = tickHookEnabled
        ? QStringLiteral("\n#if ( configUSE_TICK_HOOK == 1 )\n"
                         "__attribute__((weak)) void vApplicationTickHook(void) {}\n"
                         "#endif /* configUSE_TICK_HOOK */\n")
        : QString();
    if (!staticAllocation)
        return (dialect == CompilerDialect::Iar) ? iarTickHook : gnuTickHook;

    // IAR：iccarm 不识别 __attribute__((weak)) 且开 --require_prototypes，
    // 用函数原型 + #pragma weak（已由真 iccarm/ilinkarm 门验证）。
    if (dialect == CompilerDialect::Iar) {
        return QStringLiteral(
            "/* FreeRTOS static-allocation default hooks (weak, user can override).\n"
            " * Generated by McuPack for IAR EWARM (#pragma weak + prototypes).\n"
            " */\n"
            "#include \"FreeRTOS.h\"\n"
            "#include \"task.h\"\n"
            "\n"
            "void vApplicationGetIdleTaskMemory(StaticTask_t **, StackType_t **, uint32_t *);\n"
            "#pragma weak vApplicationGetIdleTaskMemory\n"
            "void vApplicationGetIdleTaskMemory(\n"
            "    StaticTask_t ** ppxIdleTaskTCBBuffer,\n"
            "    StackType_t ** ppxIdleTaskStackBuffer,\n"
            "    uint32_t * pulIdleTaskStackSize)\n"
            "{\n"
            "    static StaticTask_t xIdleTaskTCB;\n"
            "    static StackType_t uxIdleTaskStack[configMINIMAL_STACK_SIZE];\n"
            "    *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;\n"
            "    *ppxIdleTaskStackBuffer = uxIdleTaskStack;\n"
            "    *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;\n"
            "}\n"
            "\n"
            "#if ( configUSE_TIMERS == 1 )\n"
            "void vApplicationGetTimerTaskMemory(StaticTask_t **, StackType_t **, uint32_t *);\n"
            "#pragma weak vApplicationGetTimerTaskMemory\n"
            "void vApplicationGetTimerTaskMemory(\n"
            "    StaticTask_t ** ppxTimerTaskTCBBuffer,\n"
            "    StackType_t ** ppxTimerTaskStackBuffer,\n"
            "    uint32_t * pulTimerTaskStackSize)\n"
            "{\n"
            "    static StaticTask_t xTimerTaskTCB;\n"
            "    static StackType_t uxTimerTaskStack[configTIMER_TASK_STACK_DEPTH];\n"
            "    *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;\n"
            "    *ppxTimerTaskStackBuffer = uxTimerTaskStack;\n"
            "    *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;\n"
            "}\n"
            "#endif /* configUSE_TIMERS */\n") + iarTickHook;
    }

    // 数据驱动：栈深度直接引用 FreeRTOSConfig.h 的宏，不写死具体数值。
    return QStringLiteral(
        "/* FreeRTOS static-allocation default hooks (weak, user can override).\n"
        " * Generated by McuPack: required when configSUPPORT_STATIC_ALLOCATION=1\n"
        " * and the linker keeps all sections (e.g. AC6/armlink scatter).\n"
        " */\n"
        "#include \"FreeRTOS.h\"\n"
        "#include \"task.h\"\n"
        "\n"
        "__attribute__((weak)) void vApplicationGetIdleTaskMemory(\n"
        "    StaticTask_t ** ppxIdleTaskTCBBuffer,\n"
        "    StackType_t ** ppxIdleTaskStackBuffer,\n"
        "    uint32_t * pulIdleTaskStackSize)\n"
        "{\n"
        "    static StaticTask_t xIdleTaskTCB;\n"
        "    static StackType_t uxIdleTaskStack[configMINIMAL_STACK_SIZE];\n"
        "    *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;\n"
        "    *ppxIdleTaskStackBuffer = uxIdleTaskStack;\n"
        "    *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;\n"
        "}\n"
        "\n"
        "#if ( configUSE_TIMERS == 1 )\n"
        "__attribute__((weak)) void vApplicationGetTimerTaskMemory(\n"
        "    StaticTask_t ** ppxTimerTaskTCBBuffer,\n"
        "    StackType_t ** ppxTimerTaskStackBuffer,\n"
        "    uint32_t * pulTimerTaskStackSize)\n"
        "{\n"
        "    static StaticTask_t xTimerTaskTCB;\n"
        "    static StackType_t uxTimerTaskStack[configTIMER_TASK_STACK_DEPTH];\n"
        "    *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;\n"
        "    *ppxTimerTaskStackBuffer = uxTimerTaskStack;\n"
        "    *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;\n"
        "}\n"
        "#endif /* configUSE_TIMERS */\n") + gnuTickHook;
}

} // namespace McuPack::Domain
