// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// FreeRTOS 组件计划（阶段二）离线用例：
//   - 三内核 port 目录 / 五 heap 源路径与受控资产逐字对齐。
//   - 配置宏值按规格生成；CM0 无 syscall 优先级宏、CM3/CM4F 有。
//   - 校验拒绝非法规格（零时钟/零堆/非法枚举/双关分配）；不虚报半套计划。
//   - 渲染 #define 文本；与真编译夹具的 FreeRTOSConfig.h 宏对齐。
// 全部纯 domain 函数，不依赖生成器/IO/真机。

#include "freertos_component.h"

#include <QtTest>

using namespace McuPack::Domain;

namespace {

// 默认合法规格：CM3 + heap_4 + 72MHz（对齐 F103 真编译夹具）。
FreeRtosComponentSpec validSpec()
{
    FreeRtosComponentSpec s;
    s.core = FreeRtosCore::CM3;
    s.heap = FreeRtosHeap::Heap4;
    s.cpuClockHz = 72000000u;
    s.tickRateHz = 1000u;
    s.totalHeapSize = 10u * 1024u;
    s.maxPriorities = 32u;
    s.minimalStackSize = 128u;
    return s;
}

// 在宏表里找宏名，返回是否存在及值。
bool findMacro(const FreeRtosComponentPlan &plan, const QString &name, QString &value)
{
    for (const FreeRtosMacro &m : plan.configMacros) {
        if (m.first == name) {
            value = m.second;
            return true;
        }
    }
    return false;
}

bool hasMacro(const FreeRtosComponentPlan &plan, const QString &name)
{
    QString unused;
    return findMacro(plan, name, unused);
}

} // namespace

class TestFreertosComponent : public QObject
{
    Q_OBJECT

private slots:
    void defaultSpecProducesValidPlan();
    void coreSourceNamesMatchAssets();
    void portDirPerCore();
    void iarPortPerCoreAndDialect();
    void heapSourcePerStrategy();
    void configMacroValues();
    void cm0HasNoSyscallPriorityMacro();
    void cm3AndCm4fHaveSyscallPriorityMacro();
    void vectorHandlersRemappedToCmsisNames();
    void renderDefines();
    void renderApplicationHooksOnlyWhenStatic();
    void renderIarApplicationHooks();
    void halTickBridgeEnablesWeakTickHook();
    void rejectsInvalidSpecs_data();
    void rejectsInvalidSpecs();
    void invalidPlanHasNoPartialAssets();
    void matchesCompiledFixtureMacros();
};

void TestFreertosComponent::defaultSpecProducesValidPlan()
{
    const FreeRtosComponentPlan p = planFreeRtosComponent(validSpec());
    QVERIFY(p.valid);
    QVERIFY(p.error.isEmpty());
    QCOMPARE(p.coreSources.size(), 7);
    QCOMPARE(p.portDir, QStringLiteral("portable/GCC/ARM_CM3"));
    QCOMPARE(p.portSources, QStringList{QStringLiteral("port.c")});
    QCOMPARE(p.heapSource, QStringLiteral("portable/MemMang/heap_4.c"));
    QCOMPARE(p.includeDirs, QStringList({QStringLiteral("include"),
                                         QStringLiteral("portable/GCC/ARM_CM3")}));
}

void TestFreertosComponent::coreSourceNamesMatchAssets()
{
    const QStringList names = freertosCoreSourceNames();
    QCOMPARE(names, QStringList({
        QStringLiteral("croutine.c"), QStringLiteral("event_groups.c"),
        QStringLiteral("list.c"), QStringLiteral("queue.c"),
        QStringLiteral("stream_buffer.c"), QStringLiteral("tasks.c"),
        QStringLiteral("timers.c")
    }));
}

void TestFreertosComponent::portDirPerCore()
{
    QCOMPARE(freertosPortDir(FreeRtosCore::CM0), QStringLiteral("portable/GCC/ARM_CM0"));
    QCOMPARE(freertosPortDir(FreeRtosCore::CM3), QStringLiteral("portable/GCC/ARM_CM3"));
    QCOMPARE(freertosPortDir(FreeRtosCore::CM4F), QStringLiteral("portable/GCC/ARM_CM4F"));
    QVERIFY(freertosPortDir(static_cast<FreeRtosCore>(99)).isEmpty());
}

void TestFreertosComponent::iarPortPerCoreAndDialect()
{
    // IAR 方言：官方 portable/IAR/ARM_CMx，port.c + portasm.s（iasmarm 汇编）。
    QCOMPARE(freertosPortDir(FreeRtosCore::CM0, CompilerDialect::Iar),
             QStringLiteral("portable/IAR/ARM_CM0"));
    QCOMPARE(freertosPortDir(FreeRtosCore::CM3, CompilerDialect::Iar),
             QStringLiteral("portable/IAR/ARM_CM3"));
    QCOMPARE(freertosPortDir(FreeRtosCore::CM4F, CompilerDialect::Iar),
             QStringLiteral("portable/IAR/ARM_CM4F"));
    const FreeRtosComponentPlan iar = planFreeRtosComponent(validSpec(), CompilerDialect::Iar);
    QVERIFY(iar.valid);
    QCOMPARE(iar.portDir, QStringLiteral("portable/IAR/ARM_CM3"));
    QCOMPARE(iar.portSources, QStringList({QStringLiteral("port.c"), QStringLiteral("portasm.s")}));
    QCOMPARE(iar.includeDirs, QStringList({QStringLiteral("include"),
                                           QStringLiteral("portable/IAR/ARM_CM3")}));
    QVERIFY(hasMacro(iar, QStringLiteral("configMAX_SYSCALL_INTERRUPT_PRIORITY")));

    // AC6/Clang 复用官方 GCC port（零回归）。
    for (CompilerDialect d : {CompilerDialect::Gcc, CompilerDialect::ArmClang, CompilerDialect::Clang}) {
        const FreeRtosComponentPlan p = planFreeRtosComponent(validSpec(), d);
        QCOMPARE(p.portDir, QStringLiteral("portable/GCC/ARM_CM3"));
        QCOMPARE(p.portSources, QStringList{QStringLiteral("port.c")});
    }
}

void TestFreertosComponent::heapSourcePerStrategy()
{
    QCOMPARE(freertosHeapSource(FreeRtosHeap::Heap1), QStringLiteral("portable/MemMang/heap_1.c"));
    QCOMPARE(freertosHeapSource(FreeRtosHeap::Heap2), QStringLiteral("portable/MemMang/heap_2.c"));
    QCOMPARE(freertosHeapSource(FreeRtosHeap::Heap3), QStringLiteral("portable/MemMang/heap_3.c"));
    QCOMPARE(freertosHeapSource(FreeRtosHeap::Heap4), QStringLiteral("portable/MemMang/heap_4.c"));
    QCOMPARE(freertosHeapSource(FreeRtosHeap::Heap5), QStringLiteral("portable/MemMang/heap_5.c"));
    QVERIFY(freertosHeapSource(static_cast<FreeRtosHeap>(99)).isEmpty());
}

void TestFreertosComponent::configMacroValues()
{
    FreeRtosComponentSpec s = validSpec();
    s.cpuClockHz = 168000000u;
    s.tickRateHz = 500u;
    s.totalHeapSize = 32768u;
    s.maxPriorities = 8u;
    s.minimalStackSize = 256u;
    s.usePreemption = false;
    s.supportStatic = false;
    const FreeRtosComponentPlan p = planFreeRtosComponent(s);
    QVERIFY(p.valid);

    QString v;
    QVERIFY(findMacro(p, QStringLiteral("configUSE_PREEMPTION"), v));
    QCOMPARE(v, QStringLiteral("0"));
    QVERIFY(findMacro(p, QStringLiteral("configCPU_CLOCK_HZ"), v));
    QCOMPARE(v, QStringLiteral("168000000"));
    QVERIFY(findMacro(p, QStringLiteral("configTICK_RATE_HZ"), v));
    QCOMPARE(v, QStringLiteral("500"));
    QVERIFY(findMacro(p, QStringLiteral("configMAX_PRIORITIES"), v));
    QCOMPARE(v, QStringLiteral("8"));
    QVERIFY(findMacro(p, QStringLiteral("configMINIMAL_STACK_SIZE"), v));
    QCOMPARE(v, QStringLiteral("256"));
    QVERIFY(findMacro(p, QStringLiteral("configTOTAL_HEAP_SIZE"), v));
    QCOMPARE(v, QStringLiteral("32768"));
    QVERIFY(findMacro(p, QStringLiteral("configSUPPORT_STATIC_ALLOCATION"), v));
    QCOMPARE(v, QStringLiteral("0"));
    QVERIFY(findMacro(p, QStringLiteral("configUSE_16_BIT_TICKS"), v));
    QCOMPARE(v, QStringLiteral("0"));
}

void TestFreertosComponent::cm0HasNoSyscallPriorityMacro()
{
    FreeRtosComponentSpec s = validSpec();
    s.core = FreeRtosCore::CM0;
    const FreeRtosComponentPlan p = planFreeRtosComponent(s);
    QVERIFY(p.valid);
    QCOMPARE(p.portDir, QStringLiteral("portable/GCC/ARM_CM0"));
    // CM0 的 portmacro.h 不读 syscall 优先级宏，不能产出，否则套用 CM3 配置会编译失败。
    QVERIFY(!hasMacro(p, QStringLiteral("configMAX_SYSCALL_INTERRUPT_PRIORITY")));
    QVERIFY(!hasMacro(p, QStringLiteral("configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY")));
    QVERIFY(!hasMacro(p, QStringLiteral("configPRIO_BITS")));
}

void TestFreertosComponent::cm3AndCm4fHaveSyscallPriorityMacro()
{
    for (FreeRtosCore core : {FreeRtosCore::CM3, FreeRtosCore::CM4F}) {
        FreeRtosComponentSpec s = validSpec();
        s.core = core;
        const FreeRtosComponentPlan p = planFreeRtosComponent(s);
        QVERIFY(p.valid);
        QVERIFY(hasMacro(p, QStringLiteral("configMAX_SYSCALL_INTERRUPT_PRIORITY")));
        QVERIFY(hasMacro(p, QStringLiteral("configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY")));
        QVERIFY(hasMacro(p, QStringLiteral("configPRIO_BITS")));
        QString v;
        QVERIFY(findMacro(p, QStringLiteral("configPRIO_BITS"), v));
        QCOMPARE(v, QStringLiteral("4"));
    }
}

void TestFreertosComponent::vectorHandlersRemappedToCmsisNames()
{
    // 三内核 port.c 定义的 vPort*Handler 必须重映射到生成工程 startup.c 用的
    // CMSIS 标准名，否则调度器接管不了 SVC/PendSV/SysTick（真编译会缺符号）。
    for (FreeRtosCore core : {FreeRtosCore::CM0, FreeRtosCore::CM3, FreeRtosCore::CM4F}) {
        FreeRtosComponentSpec s = validSpec();
        s.core = core;
        const FreeRtosComponentPlan p = planFreeRtosComponent(s);
        QVERIFY(p.valid);
        QString v;
        QVERIFY(findMacro(p, QStringLiteral("vPortSVCHandler"), v));
        QCOMPARE(v, QStringLiteral("SVC_Handler"));
        QVERIFY(findMacro(p, QStringLiteral("xPortPendSVHandler"), v));
        QCOMPARE(v, QStringLiteral("PendSV_Handler"));
        QVERIFY(findMacro(p, QStringLiteral("xPortSysTickHandler"), v));
        QCOMPARE(v, QStringLiteral("SysTick_Handler"));
    }
}

void TestFreertosComponent::renderDefines()
{
    const FreeRtosComponentPlan p = planFreeRtosComponent(validSpec());
    const QString text = renderFreeRtosConfig(p);
    QVERIFY(text.contains(QStringLiteral("#define configCPU_CLOCK_HZ 72000000\n")));
    QVERIFY(text.contains(QStringLiteral("#define configUSE_PREEMPTION 1\n")));
    QVERIFY(text.contains(QStringLiteral("#define configMAX_SYSCALL_INTERRUPT_PRIORITY ( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << ( 8 - configPRIO_BITS ) )\n")));

    FreeRtosComponentSpec bad = validSpec();
    bad.cpuClockHz = 0;
    QVERIFY(renderFreeRtosConfig(planFreeRtosComponent(bad)).isEmpty());
}

void TestFreertosComponent::renderApplicationHooksOnlyWhenStatic()
{
    // 静态分配默认开：AC6/armlink 全量链接强依赖这两个弱钩子。
    const QString text = renderFreeRtosApplicationHooks(planFreeRtosComponent(validSpec()));
    QVERIFY(text.contains(QStringLiteral("__attribute__((weak)) void vApplicationGetIdleTaskMemory")));
    QVERIFY(text.contains(QStringLiteral("__attribute__((weak)) void vApplicationGetTimerTaskMemory")));
    QVERIFY(text.contains(QStringLiteral("configMINIMAL_STACK_SIZE")));
    QVERIFY(text.contains(QStringLiteral("configTIMER_TASK_STACK_DEPTH")));

    // 关闭静态分配：不落文件（零回归）。
    FreeRtosComponentSpec dyn = validSpec();
    dyn.supportStatic = false;
    QVERIFY(renderFreeRtosApplicationHooks(planFreeRtosComponent(dyn)).isEmpty());

    // 非法规格：不产出半套钩子。
    FreeRtosComponentSpec bad = validSpec();
    bad.totalHeapSize = 0;
    QVERIFY(renderFreeRtosApplicationHooks(planFreeRtosComponent(bad)).isEmpty());
}

void TestFreertosComponent::renderIarApplicationHooks()
{
    // iccarm 不识别 __attribute__((weak)) 且开 --require_prototypes：
    // IAR 钩子须带函数原型 + #pragma weak，且不含 GNU 属性。
    const QString text = renderFreeRtosApplicationHooks(
        planFreeRtosComponent(validSpec(), CompilerDialect::Iar), CompilerDialect::Iar);
    QVERIFY(text.contains(QStringLiteral("void vApplicationGetIdleTaskMemory(StaticTask_t **, StackType_t **, uint32_t *);")));
    QVERIFY(text.contains(QStringLiteral("void vApplicationGetTimerTaskMemory(StaticTask_t **, StackType_t **, uint32_t *);")));
    QVERIFY(text.contains(QStringLiteral("#pragma weak vApplicationGetIdleTaskMemory")));
    QVERIFY(text.contains(QStringLiteral("#pragma weak vApplicationGetTimerTaskMemory")));
    QVERIFY(!text.contains(QStringLiteral("__attribute__((weak))")));
    QVERIFY(text.contains(QStringLiteral("configMINIMAL_STACK_SIZE")));
    QVERIFY(text.contains(QStringLiteral("configTIMER_TASK_STACK_DEPTH")));

    FreeRtosComponentSpec dyn = validSpec();
    dyn.supportStatic = false;
    QVERIFY(renderFreeRtosApplicationHooks(planFreeRtosComponent(dyn, CompilerDialect::Iar),
                                           CompilerDialect::Iar).isEmpty());
}

void TestFreertosComponent::halTickBridgeEnablesWeakTickHook()
{
    // 默认关闭 tick hook（夹具口径零回归）。
    QString val;
    QVERIFY(findMacro(planFreeRtosComponent(validSpec()),
                      QStringLiteral("configUSE_TICK_HOOK"), val));
    QCOMPARE(val, QStringLiteral("0"));
    QVERIFY(!renderFreeRtosApplicationHooks(planFreeRtosComponent(validSpec()))
                 .contains(QStringLiteral("vApplicationTickHook")));

    // HAL 模板组合打开桥接：开启 configUSE_TICK_HOOK 并产弱默认钩子，
    // 供 main.c 的强 vApplicationTickHook 覆盖（GCC/AC6 与 IAR 两方言）。
    FreeRtosComponentSpec hal = validSpec();
    hal.halTickBridge = true;
    const FreeRtosComponentPlan plan = planFreeRtosComponent(hal);
    QVERIFY(findMacro(plan, QStringLiteral("configUSE_TICK_HOOK"), val));
    QCOMPARE(val, QStringLiteral("1"));
    const QString gnu = renderFreeRtosApplicationHooks(plan);
    QVERIFY(gnu.contains(QStringLiteral("__attribute__((weak)) void vApplicationTickHook(void) {}")));

    const FreeRtosComponentPlan iarPlan = planFreeRtosComponent(
        hal, CompilerDialect::Iar);
    const QString iar = renderFreeRtosApplicationHooks(iarPlan, CompilerDialect::Iar);
    QVERIFY(iar.contains(QStringLiteral("void vApplicationTickHook(void);")));
    QVERIFY(iar.contains(QStringLiteral("#pragma weak vApplicationTickHook")));
    QVERIFY(!iar.contains(QStringLiteral("__attribute__((weak))")));

    // 关闭静态分配时，tick hook 仍须保留（HAL 桥接与分配策略正交）。
    hal.supportStatic = false;
    QVERIFY(renderFreeRtosApplicationHooks(planFreeRtosComponent(hal))
                .contains(QStringLiteral("vApplicationTickHook")));
}

void TestFreertosComponent::rejectsInvalidSpecs_data()
{
    QTest::addColumn<QString>("caseName");
    QTest::addColumn<quint32>("clock");
    QTest::addColumn<quint32>("tick");
    QTest::addColumn<quint32>("heap");
    QTest::addColumn<quint32>("prio");
    QTest::addColumn<quint32>("stack");
    QTest::addColumn<bool>("stat");
    QTest::addColumn<bool>("dyn");

    QTest::newRow("zero-clock")   << QStringLiteral("zero-clock")   << 0u << 1000u << 10240u << 32u << 128u << true << true;
    QTest::newRow("zero-tick")    << QStringLiteral("zero-tick")    << 72000000u << 0u << 10240u << 32u << 128u << true << true;
    QTest::newRow("zero-heap")    << QStringLiteral("zero-heap")    << 72000000u << 1000u << 0u << 32u << 128u << true << true;
    QTest::newRow("zero-prio")    << QStringLiteral("zero-prio")    << 72000000u << 1000u << 10240u << 0u << 128u << true << true;
    QTest::newRow("zero-stack")   << QStringLiteral("zero-stack")   << 72000000u << 1000u << 10240u << 32u << 0u << true << true;
    QTest::newRow("both-off")     << QStringLiteral("both-off")     << 72000000u << 1000u << 10240u << 32u << 128u << false << false;
}

void TestFreertosComponent::rejectsInvalidSpecs()
{
    QFETCH(QString, caseName);
    QFETCH(quint32, clock);
    QFETCH(quint32, tick);
    QFETCH(quint32, heap);
    QFETCH(quint32, prio);
    QFETCH(quint32, stack);
    QFETCH(bool, stat);
    QFETCH(bool, dyn);

    FreeRtosComponentSpec s = validSpec();
    s.cpuClockHz = clock;
    s.tickRateHz = tick;
    s.totalHeapSize = heap;
    s.maxPriorities = prio;
    s.minimalStackSize = stack;
    s.supportStatic = stat;
    s.supportDynamic = dyn;

    QString error;
    QVERIFY2(!validateFreeRtosSpec(s, error), qPrintable(caseName));
    QVERIFY2(!error.isEmpty(), qPrintable(caseName));
    const FreeRtosComponentPlan p = planFreeRtosComponent(s);
    QVERIFY(!p.valid);
    QVERIFY(!p.error.isEmpty());
}

void TestFreertosComponent::invalidPlanHasNoPartialAssets()
{
    FreeRtosComponentSpec s = validSpec();
    s.core = static_cast<FreeRtosCore>(99);
    const FreeRtosComponentPlan p = planFreeRtosComponent(s);
    QVERIFY(!p.valid);
    QVERIFY(p.coreSources.isEmpty());
    QVERIFY(p.portDir.isEmpty());
    QVERIFY(p.portSources.isEmpty());
    QVERIFY(p.heapSource.isEmpty());
    QVERIFY(p.includeDirs.isEmpty());
    QVERIFY(p.configMacros.isEmpty());
}

void TestFreertosComponent::matchesCompiledFixtureMacros()
{
    // 与 tests/data/freertos_min/FreeRTOSConfig.h 的关键宏对齐：
    // 计划产出的值若与真编译夹具不一致，组件计划就不反映已验证的可用配置。
    const FreeRtosComponentPlan p = planFreeRtosComponent(validSpec());
    QString v;
    QVERIFY(findMacro(p, QStringLiteral("configCPU_CLOCK_HZ"), v));
    QCOMPARE(v, QStringLiteral("72000000"));
    QVERIFY(findMacro(p, QStringLiteral("configTICK_RATE_HZ"), v));
    QCOMPARE(v, QStringLiteral("1000"));
    QVERIFY(findMacro(p, QStringLiteral("configUSE_16_BIT_TICKS"), v));
    QCOMPARE(v, QStringLiteral("0"));
    QVERIFY(hasMacro(p, QStringLiteral("configMAX_SYSCALL_INTERRUPT_PRIORITY")));
}

QTEST_MAIN(TestFreertosComponent)
#include "test_freertos_component.moc"
