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

QString freertosPortDir(FreeRtosCore core)
{
    switch (core) {
    case FreeRtosCore::CM0:
        return QStringLiteral("portable/GCC/ARM_CM0");
    case FreeRtosCore::CM3:
        return QStringLiteral("portable/GCC/ARM_CM3");
    case FreeRtosCore::CM4F:
        return QStringLiteral("portable/GCC/ARM_CM4F");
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

// 生成配置宏表：公共宏 + 按内核差异的优先级宏。
QVector<FreeRtosMacro> buildConfigMacros(const FreeRtosComponentSpec &spec)
{
    QVector<FreeRtosMacro> out;
    out.reserve(16);
    out.append(macro(QStringLiteral("configUSE_PREEMPTION"),
                     spec.usePreemption ? QStringLiteral("1") : QStringLiteral("0")));
    out.append(macro(QStringLiteral("configCPU_CLOCK_HZ"),
                     QString::number(spec.cpuClockHz)));
    out.append(macro(QStringLiteral("configTICK_RATE_HZ"),
                     QString::number(spec.tickRateHz)));
    out.append(macro(QStringLiteral("configMAX_PRIORITIES"),
                     QString::number(spec.maxPriorities)));
    out.append(macro(QStringLiteral("configMINIMAL_STACK_SIZE"),
                     QString::number(spec.minimalStackSize)));
    out.append(macro(QStringLiteral("configTOTAL_HEAP_SIZE"),
                     QString::number(spec.totalHeapSize)));
    out.append(macro(QStringLiteral("configSUPPORT_STATIC_ALLOCATION"),
                     spec.supportStatic ? QStringLiteral("1") : QStringLiteral("0")));
    out.append(macro(QStringLiteral("configSUPPORT_DYNAMIC_ALLOCATION"),
                     spec.supportDynamic ? QStringLiteral("1") : QStringLiteral("0")));
    // CM0 是 32 位 tick；CM3/CM4F 默认同样 32 位。统一写 0（16 位会缩短 tick 计数）。
    out.append(macro(QStringLiteral("configUSE_16_BIT_TICKS"), QStringLiteral("0")));
    if (spec.core != FreeRtosCore::CM0)
        appendM3PriorityMacros(out);
    return out;
}

FreeRtosComponentPlan planFreeRtosComponent(const FreeRtosComponentSpec &spec)
{
    FreeRtosComponentPlan plan;
    if (!validateFreeRtosSpec(spec, plan.error))
        return plan;

    plan.coreSources = freertosCoreSourceNames();
    plan.portDir = freertosPortDir(spec.core);
    plan.portSources = QStringList{QStringLiteral("port.c")};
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

} // namespace McuPack::Domain
