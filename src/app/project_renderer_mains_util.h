// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.186：main.c 渲染的跨 TU 共享小件（原 project_renderer_mains.cpp 匿名命名
// 空间件；SPL 三分支按家族 API 风格拆到 project_renderer_spl.cpp 后共用）。

#pragma once

#include "project_document.h"   // userCodeBeginLine/EndLine（v2.186 拆 TU 时补）
#include "project_renderer.h"

namespace McuPack::App::ProjectRenderer {

// uartName 为空回退第一个方案；"-" 表示关闭（不生成 uart_init）。
inline const Domain::UartPlan *pickUartPlan(const QVector<Domain::UartPlan> &plans,
                                            const QString &uartName)
{
    if (plans.isEmpty())
        return nullptr;
    const QString requested = uartName.trimmed().isEmpty() ? plans.first().name : uartName.trimmed();
    for (const Domain::UartPlan &p : plans) {
        if (requested.compare(p.name, Qt::CaseInsensitive) == 0)
            return &p;
    }
    return &plans.first();
}


inline QString uartComment(const Domain::UartPlan &plan)
{
    QString letter = plan.port;
    letter.remove(QStringLiteral("GPIO"), Qt::CaseInsensitive);
    return QStringLiteral("TX=P%1%2 / RX=P%1%3").arg(letter).arg(plan.txPin).arg(plan.rxPin);
}

// LVGL 桩驱动接线（四套模板共用）：
//   - 声明放进 extern "C" 块，C++ 工程也能链到 C 侧 lvgl_port.c；
//   - 调用放在 main 最前段（时钟/串口/HAL 初始化之后、用户区之前），既保证
//     --gc-sections 不裁掉 LVGL 源，又不踩 USER CODE 区。
// 与 REG 模板同一口径；默认关闭时一个字都不多写（老工程零回归）。
inline void appendLvglExtern(QStringList &out, const GenerationRequest &req)
{
    if (!req.lvglEnabled)
        return;
    out << QStringLiteral("extern void lvgl_port_init(void);");
}

inline void appendLvglInit(QStringList &out, const GenerationRequest &req)
{
    if (!req.lvglEnabled)
        return;
    out << QStringLiteral("    lvgl_port_init();   /* LVGL 桩显示初始化（无电路板，flush_cb 写内存帧缓冲） */");
}

// FreeRTOS 调度器可选启动（四套模板共用，默认关闭零回归）：
//   - 开启时 main() 创建示例任务并调 vTaskStartScheduler()，使内核 API 进入 ELF，
//     不再被 --gc-sections 裁空；启动失败退回裸机主循环。
//   - 动态分配关闭时走 xTaskCreateStatic + 静态 TCB/栈，不依赖 heap_N 的 pvPortMalloc。
//   - 示例任务包在 extern "C" 中，C++ 工程下 TaskFunction_t 链接一致。
inline void appendFreertosPreamble(QStringList &out, const GenerationRequest &req, bool hasLed)
{
    if (!req.freertosEnabled || !req.freertosSpec.startScheduler)
        return;
    out << QStringLiteral("#include \"FreeRTOS.h\"");
    out << QStringLiteral("#include \"task.h\"");
    out << QString();
    out << QStringLiteral("#ifdef __cplusplus");
    out << QStringLiteral("extern \"C\" {");
    out << QStringLiteral("#endif");
    out << QStringLiteral("static void mcupack_freertos_task(void *arg);");
    out << QStringLiteral("static void mcupack_freertos_task(void *arg)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)arg;");
    out << QStringLiteral("    for (;;) {");
    if (hasLed)
        out << QStringLiteral("        led_toggle();");
    out << QStringLiteral("        printf(\"[mcupack] freertos task tick\\r\\n\");");
    out << QStringLiteral("        vTaskDelay(pdMS_TO_TICKS(200u));");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QStringLiteral("#ifdef __cplusplus");
    out << QStringLiteral("}");
    out << QStringLiteral("#endif");
    out << QString();
}

inline void appendFreertosSchedulerStart(QStringList &out, const GenerationRequest &req)
{
    if (!req.freertosEnabled || !req.freertosSpec.startScheduler)
        return;
    out << QStringLiteral("    /* 可选调度器启动：进入任务后不返回；失败则退回裸机主循环 */");
    out << QStringLiteral("    {");
    if (req.freertosSpec.supportDynamic) {
        out << QStringLiteral("        BaseType_t frtStarted = xTaskCreate(mcupack_freertos_task, \"mcupack\",");
        out << QStringLiteral("            configMINIMAL_STACK_SIZE * 2u, NULL, tskIDLE_PRIORITY + 1u, NULL);");
    } else {
        out << QStringLiteral("        static StaticTask_t mcupackFrtTcb;");
        out << QStringLiteral("        static StackType_t mcupackFrtStack[configMINIMAL_STACK_SIZE * 2u];");
        out << QStringLiteral("        BaseType_t frtStarted = (xTaskCreateStatic(mcupack_freertos_task, \"mcupack\",");
        out << QStringLiteral("            configMINIMAL_STACK_SIZE * 2u, NULL, tskIDLE_PRIORITY + 1u,");
        out << QStringLiteral("            mcupackFrtStack, &mcupackFrtTcb) != NULL) ? pdPASS : pdFAIL;");
    }
    out << QStringLiteral("        if (frtStarted == pdPASS) {");
    out << QStringLiteral("            vTaskStartScheduler();");
    out << QStringLiteral("        }");
    out << QStringLiteral("        printf(\"[mcupack] FreeRTOS 调度器启动失败，退回裸机循环\\r\\n\");");
    out << QStringLiteral("    }");
    out << QString();
}

// main() 的公共段：printf ready / 降级提示 / led 初始化打印 / 循环。
// loopLines 是循环体（各模板自己的 toggle + tick + 延时）。
inline void appendMainBody(QStringList &out, const QString &device, bool hasLed, const QString &port,
                    int pin, const QStringList &loopLines, const GenerationRequest &req)
{
    // LVGL 必须在用户区之前接上：用户 USER CODE 里若调 lv 函数，驱动已就绪。
    appendLvglInit(out, req);
    // 审核问题 10：器件名作 %s 实参（转义过）传给 printf，不进格式串
    out << QStringLiteral("    printf(\"\\r\\n[mcupack] %s ready, core %lu Hz\\r\\n\", \"%1\", (unsigned long)SystemCoreClock);")
               .arg(cStringLiteral(device));
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        printf(\"[mcupack] 时钟降级：已退回内部时钟（检查外部晶振/焊接）\\r\\n\");");
    out << QStringLiteral("    }");
    if (hasLed) {
        out << QString();
        out << QStringLiteral("    led_init();");
        out << QStringLiteral("    printf(\"[mcupack] LED = P%1%2\\r\\n\");").arg(port).arg(pin);
    }
    if (hasLed) {
        out << QString();
        // v2.124（M4-1）：主循环前用户初始化区（SPL/LL/HAL 共用）
        out << userCodeBeginLine(QStringLiteral("    //"), QStringLiteral("UserInit"));
        out << userCodeEndLine(QStringLiteral("    //"), QStringLiteral("UserInit"));
    }
    out << QString();
    appendFreertosSchedulerStart(out, req);
    out << QStringLiteral("    for (;;) {");
    out << loopLines;
    // v2.124（M4-1）：循环体内用户区，与 REG 模板同名同语义
    out << userCodeBeginLine(QStringLiteral("        //"), QStringLiteral("UserLoop"));
    out << userCodeEndLine(QStringLiteral("        //"), QStringLiteral("UserLoop"));
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
}

inline QStringList delayLoopLines(bool hasLed)
{
    QStringList loop;
    if (hasLed) {
        loop << QStringLiteral("        led_toggle();");
        // v2.61 ⑥：与 reg 模板同口径——槽名由 MCUPACK_SLOT_NAME 编译定义注入
        loop << QStringLiteral("#ifdef MCUPACK_SLOT_NAME");
        loop << QStringLiteral("        printf(\"[\" MCUPACK_SLOT_NAME \"] tick\\r\\n\");");
        loop << QStringLiteral("#else");
        loop << QStringLiteral("        printf(\"[mcupack] tick\\r\\n\");");
        loop << QStringLiteral("#endif");
    }
    loop << QStringLiteral("        delay(SystemCoreClock / 32u);");
    return loop;
}

inline QStringList halLoopLines(bool hasLed)
{
    QStringList loop;
    if (hasLed) {
        loop << QStringLiteral("        led_toggle();");
        // v2.61 ⑥：与 reg 模板同口径——槽名由 MCUPACK_SLOT_NAME 编译定义注入
        loop << QStringLiteral("#ifdef MCUPACK_SLOT_NAME");
        loop << QStringLiteral("        printf(\"[\" MCUPACK_SLOT_NAME \"] tick\\r\\n\");");
        loop << QStringLiteral("#else");
        loop << QStringLiteral("        printf(\"[mcupack] tick\\r\\n\");");
        loop << QStringLiteral("#endif");
    }
    loop << QStringLiteral("        HAL_Delay(200u);");
    return loop;
}

inline QStringList commonDelayFn()
{
    QStringList out;
    out << QStringLiteral("static void delay(volatile uint32_t n)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (n--) {");
    out << QStringLiteral("        __NOP();");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    return out;
}
} // namespace McuPack::App::ProjectRenderer
