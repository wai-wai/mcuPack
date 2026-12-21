// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58 后本文件只剩**通用骨架**：newlib 桩、向量表、系列 conf 骨架。
// 系列特定的硬件知识（F1 时钟树、GPIO CRL/CRH、USART 方案）已搬进 domain 的
// ICoreProfile，这里通过档案接口取片段 —— 加一颗 F4 不需要改本文件。
// v2.107 M2：main 家族/分区/构建系统渲染拆到 project_renderer_mains/_partitions/_cmake.cpp。


#include "project_renderer.h"

#include "partitions.h"

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>

namespace McuPack::App::ProjectRenderer {

const QString kCrLf = QStringLiteral("\r\n");

QString sanitizeIdentifier(const QString &raw)
{
    QString out;
    out.reserve(raw.size());
    for (const QChar ch : raw) {
        out.append(ch.isLetterOrNumber() || ch == QLatin1Char('_') ? ch : QLatin1Char('_'));
    }
    if (out.isEmpty())
        out = QStringLiteral("Unknown");
    if (!out.at(0).isLetter())
        out.prepend(QLatin1Char('_'));
    return out;
}

// 核心异常向量布局按内核出（v2.74）：M3/M4/M7 是 16 项（含 MemManage/BusFault/
// UsageFault + 4 保留），M0/M0+ 是 16 项但内容不同（HardFault 与 SVC 之间 7 个
// 保留、SVC 后 2 个保留，无 MemManage/BusFault/UsageFault/DebugMon）——硬套 M3
// 布局会让外部中断向量整体错位 3 个槽（离线真编译 + 参考工程 startup_air001_dev.s
// 双重核实）。数据驱动的映射表，加内核（M23/M33 的 Secure 布局）时在这里加行。
struct CoreVectorLayout
{
    QStringList handlers;   // 弱符号声明的处理器名（保留项不声明）
    QStringList table;      // 向量表本体的核心段整行（含缩进/逗号/注释，直接出）
};

namespace {
// v2.179：CM33 核心异常布局（含 SWM341 device 专档）拆成独立助手——
// coreVectorLayoutFor 本体已近 120 行护栏，SWM341 专档不能继续堆在里面。
CoreVectorLayout cm33VectorLayout(const QString &device)
{
    // v2.80：M33 核心异常 = v7-M 16 项 **+ SecureFault@槽7**（官方
    // startup_stm32l552xx.S 实锤：UsageFault 后是 SecureFault_Handler，再 3 保留、
    // SVC@11、DebugMon@12、保留、PendSV、SysTick）。硬套 v7-M 默认分支会让槽7
    // 填 Default_Handler（TrustZone 关闭态虽不触发 SecureFault，但向量表须与内核一致）。
    CoreVectorLayout layout{
        {QStringLiteral("NMI_Handler"), QStringLiteral("HardFault_Handler"),
         QStringLiteral("MemManage_Handler"),  QStringLiteral("BusFault_Handler"),
         QStringLiteral("UsageFault_Handler"), QStringLiteral("SecureFault_Handler"),
         QStringLiteral("SVC_Handler"),        QStringLiteral("DebugMon_Handler"),
         QStringLiteral("PendSV_Handler"),     QStringLiteral("SysTick_Handler")},
        {QStringLiteral("    NMI_Handler,"),
         QStringLiteral("    HardFault_Handler,"),
         QStringLiteral("    MemManage_Handler,"),
         QStringLiteral("    BusFault_Handler,"),
         QStringLiteral("    UsageFault_Handler,"),
         QStringLiteral("    SecureFault_Handler,          /* M33 专有：槽7 */"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    SVC_Handler,"),
         QStringLiteral("    DebugMon_Handler,"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    PendSV_Handler,"),
         QStringLiteral("    SysTick_Handler,")},
    };
    // v2.179：SWM341 虽是 CM33（DSP+FPU），但 pdsc Dmpu=0/无 TrustZone，
    // 官方 startup_SWM341.s（arm/gcc 一致）核心段走 **v7-M 无 SecureFault
    // 槽形**：槽7/8/9/10/13 全填 0（与 L5/U5/H5 的 SecureFault@7 + Default_Handler
    // 三槽不同）。硬套 CM33 通用分支会让槽7 错位（SecureFault_Handler 弱符号
    // 占了官方的 0 槽），按"照抄官方"原则覆盖——不动其它 CM33 站。
    if (device.startsWith(QLatin1String("SWM341"), Qt::CaseInsensitive)) {
        for (int slot : {5, 6, 7, 8, 11}) {
            layout.table[slot] = QStringLiteral("    0u,                            /* SWM341 官方 startup：保留槽填 0（无 SecureFault） */");
        }
    }
    return layout;
}

CoreVectorLayout coreVectorLayoutFor(const QString &cpu, const QString &device)
{
    const bool m0Like = cpu.startsWith(QStringLiteral("cortex-m0"))
                        || cpu == QStringLiteral("cortex-m23");
    // M23 的核心异常布局与 M0+ 相同（官方 startup_gd32e23x.s 实锤：HardFault 与
    // SVC 间 7 保留、SVC 后 2 保留，无 MemManage/BusFault/UsageFault/DebugMon）
    // ——v2.79 加进 m0Like 分支，硬套 v7-M 布局会让外部中断向量整体错位 3 槽。
    if (m0Like) {
        CoreVectorLayout layout{
            {QStringLiteral("NMI_Handler"), QStringLiteral("HardFault_Handler"),
             QStringLiteral("SVC_Handler"), QStringLiteral("PendSV_Handler"),
             QStringLiteral("SysTick_Handler")},
            {QStringLiteral("    NMI_Handler,"),
             QStringLiteral("    HardFault_Handler,"),
             QStringLiteral("    Default_Handler,              /* 保留 4..10（M0+ 无 MemManage/BusFault/UsageFault） */"),
             QStringLiteral("    Default_Handler,              /* 保留 */"),
             QStringLiteral("    Default_Handler,              /* 保留 */"),
             QStringLiteral("    Default_Handler,              /* 保留 */"),
             QStringLiteral("    Default_Handler,              /* 保留 */"),
             QStringLiteral("    Default_Handler,              /* 保留 */"),
             QStringLiteral("    Default_Handler,              /* 保留 */"),
             QStringLiteral("    SVC_Handler,"),
             QStringLiteral("    Default_Handler,              /* 保留 12..13 */"),
             QStringLiteral("    Default_Handler,              /* 保留 */"),
             QStringLiteral("    PendSV_Handler,"),
             QStringLiteral("    SysTick_Handler,")},
        };
        // v2.173：SWM181 把 ARMv6-M 架构保留槽 8/9/10 复用为启动配置魔数——
        // 官方 startup_SWM181.s 三套工具链（arm/gcc/iar）实锤：槽8=0x0B11FFAC
        // 识别码、槽9=0x6000 配置字、槽10=SRAM_SWITCH。填 Default_Handler 会让
        // 芯片读不到配置字，真机可能不启动。槽10 取 0（16K code + 16K SRAM +
        // Cache）而非 GCC/IAR 示例默认 3（8K SRAM）：DFP pdsc 的 IRAM1=0x4000
        // 与生成链接脚本都是 16K，Keil ARM 版 startup 也是 0。
        if (device.startsWith(QLatin1String("SWM181"), Qt::CaseInsensitive)) {
            layout.table[2] = QStringLiteral("    Default_Handler,              /* 保留 4..7；槽8..10 为 SWM181 启动配置 */");
            layout.table[6] = QStringLiteral("    (vector_t)0x0B11FFACu,        /* SWM181 槽8：启动识别码 */");
            layout.table[7] = QStringLiteral("    (vector_t)0x6000u,             /* SWM181 槽9：启动配置字 */");
            layout.table[8] = QStringLiteral("    (vector_t)0u,                  /* SWM181 槽10：SRAM_SWITCH=0 → 16K SRAM + Cache */");
        } else if (device.startsWith(QLatin1String("SWM190"), Qt::CaseInsensitive)) {
            // v2.174：SWM190 官方 startup 仅槽10 是 MEM_CONFIG（0=Cache On
            // 120K/20K，Keil ARM 默认；GCC/IAR 默认 2=Cache Off 32K/4K）。取 0
            // 匹配 pdsc IRAM1=0x5000（20K SRAM）。槽8/9 官方本就是 0，不动。
            layout.table[8] = QStringLiteral("    (vector_t)0u,                  /* SWM190 槽10：MEM_CONFIG=0 → Cache On + 20K SRAM */");
        } else if (device.startsWith(QLatin1String("SWM201"), Qt::CaseInsensitive)) {
            // v2.175：SWM201 官方 startup_SWM201.s 的槽 4..10 / 12..13 全填 0
            // （既无 181 的三个魔数，也无 190 的 MEM_CONFIG）。这些是 ARMv6-M
            // 架构保留槽，填 0 或 Default_Handler 通常都不影响启动，但按"照抄
            // 官方"原则置 0；槽 8/9（table[6]/[7]）官方本来就是 0，一并钉住。
            for (int slot : {2, 3, 4, 5, 6, 7, 8, 10, 11}) {
                layout.table[slot] = QStringLiteral("    0u,                            /* SWM201 官方 startup：保留槽填 0 */");
            }
        } else if (device.startsWith(QLatin1String("SWM211"), Qt::CaseInsensitive)) {
            // v2.176：SWM211 官方 startup_SWM211.s（arm/gcc 有，IAR 无）的槽
            // 4..10 / 12..13 同样全填 0（无 181 魔数、无 190 MEM_CONFIG），
            // 结构与 201 完全一致——照抄 201 分支，注释换 211 以便区分追溯。
            for (int slot : {2, 3, 4, 5, 6, 7, 8, 10, 11}) {
                layout.table[slot] = QStringLiteral("    0u,                            /* SWM211 官方 startup：保留槽填 0 */");
            }
        } else if (device.startsWith(QLatin1String("SWM260"), Qt::CaseInsensitive)) {
            // v2.177：SWM260 官方 startup_SWM260.s（arm/gcc 一致）的槽
            // 4..10 / 12..13 全填 0——同 201/211 槽形（无 181 魔数、无 190
            // MEM_CONFIG），照抄同款分支，注释换 260 以便区分追溯。
            for (int slot : {2, 3, 4, 5, 6, 7, 8, 10, 11}) {
                layout.table[slot] = QStringLiteral("    0u,                            /* SWM260 官方 startup：保留槽填 0 */");
            }
        }
        return layout;
    }
    // v2.80：M33 核心异常 = v7-M 16 项 **+ SecureFault@槽7**（官方
    // startup_stm32l552xx.S 实锤：UsageFault 后是 SecureFault_Handler，再 3 保留、
    // SVC@11、DebugMon@12、保留、PendSV、SysTick）。硬套 v7-M 默认分支会让槽7
    // 填 Default_Handler（TrustZone 关闭态虽不触发 SecureFault，但向量表须与内核一致）。
    if (cpu == QStringLiteral("cortex-m33"))
        return cm33VectorLayout(device);
    // v7-M 家族（M3/M4/M7 同布局）：16 项核心段——保留行带注释，与历史产物逐字节一致
    return {
        {QStringLiteral("NMI_Handler"),        QStringLiteral("HardFault_Handler"),
         QStringLiteral("MemManage_Handler"),  QStringLiteral("BusFault_Handler"),
         QStringLiteral("UsageFault_Handler"), QStringLiteral("SVC_Handler"),
         QStringLiteral("DebugMon_Handler"),   QStringLiteral("PendSV_Handler"),
         QStringLiteral("SysTick_Handler")},
        {QStringLiteral("    NMI_Handler,"),
         QStringLiteral("    HardFault_Handler,"),
         QStringLiteral("    MemManage_Handler,"),
         QStringLiteral("    BusFault_Handler,"),
         QStringLiteral("    UsageFault_Handler,"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    SVC_Handler,"),
         QStringLiteral("    DebugMon_Handler,"),
         QStringLiteral("    Default_Handler,              /* 保留 */"),
         QStringLiteral("    PendSV_Handler,"),
         QStringLiteral("    SysTick_Handler,")},
    };
}
} // namespace

// 阶段五 T5.1：AC6 版 startup —— 与 Gcc 版共用弱符号/向量表布局，差异在复位流程：
//   * 不声明/不遍历 __mcupack_copy_table/__mcupack_zero_table（armlib __main 自动做）；
//   * 不调用 __libc_init_array / 不定义 _init/_fini（armlib 自带 C++ 构造入口）；
//   * Reset_Handler 调 SystemInit 后跳 __main。
// 栈符号 __StackTop 用 asm 标签绑定 scatter 的 ARM_LIB_STACK 栈顶（向量表首项）。
QString startupSourcesAc6(const QVector<QString> &vectors, const QString &device,
                          const QString &coreCpu)
{
    const CoreVectorLayout layout = coreVectorLayoutFor(coreCpu, device);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * startup.c —— 由 McuPack 生成（AC6/armlib 方言），请勿手改");
    out << QStringLiteral(" * 器件：%1").arg(device);
    out << QStringLiteral(" * 向量表来源：设备头 IRQn_Type 优先，SVD 兜底；内核 %1（%2 项核心段）")
               .arg(coreCpu).arg(layout.table.size());
    out << QStringLiteral(" * 复位流程：SystemInit → __main（armlib 自动初始化 .data/.bss 并进 main）");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("");
    out << QStringLiteral("/* 栈顶直接绑定 armlib 的 scatter 符号（值为 RAM 栈顶地址），");
    out << QStringLiteral(" * 不能用 DCD 存值再取地址——那样向量表首项会变成 Flash 里的存储地址。 */");
    out << QStringLiteral("extern uint32_t __StackTop __asm(\"Image$$ARM_LIB_STACK$$ZI$$Limit\");");
    out << QStringLiteral("/* VTOR 锚点由 system_clock.c 绑定 scatter 执行区基址 */");
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE;");
    out << QStringLiteral("");
    out << QStringLiteral("extern void SystemInit(void);");
    out << QStringLiteral("extern void __main(void);");
    out << QStringLiteral("");
    out << QStringLiteral("typedef void (*vector_t)(void);");
    out << QStringLiteral("");
    out << QStringLiteral("void Default_Handler(void);");
    out << QStringLiteral("void Reset_Handler(void);");
    out << QStringLiteral("");
    for (const QString &h : layout.handlers) {
        out << QStringLiteral("void %1(void) __attribute__((weak, alias(\"Default_Handler\")));")
                   .arg(h);
    }
    for (const QString &v : vectors) {
        if (v.isEmpty())
            continue;
        out << QStringLiteral("void %1_IRQHandler(void) __attribute__((weak, alias(\"Default_Handler\")));")
                   .arg(sanitizeIdentifier(v));
    }
    out << QString();
    out << QStringLiteral("__attribute__((section(\".isr_vector\"), used))");
    out << QStringLiteral("const vector_t g_pfnVectors[] = {");
    out << QStringLiteral("    (vector_t)&__StackTop,        /* 0x00 初始 MSP */");
    out << QStringLiteral("    Reset_Handler,                /* 0x04 Reset */");
    for (const QString &line : layout.table)
        out << line;
    for (const QString &v : vectors) {
        if (v.isEmpty())
            out << QStringLiteral("    Default_Handler,");
        else
            out << QStringLiteral("    %1_IRQHandler,").arg(sanitizeIdentifier(v));
    }
    out << QStringLiteral("};");
    out << QString();
    out << QStringLiteral("void Default_Handler(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    for (;;) {");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void Reset_Handler(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemInit();");
    out << QStringLiteral("    __main();");
    out << QStringLiteral("    for (;;) {");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

QString startupSources(const QVector<QString> &vectors, const QString &device,
                       const QString &coreCpu)
{
    const CoreVectorLayout layout = coreVectorLayoutFor(coreCpu, device);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * startup.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * 器件：%1").arg(device);
    out << QStringLiteral(" * 向量表来源：设备头 IRQn_Type 优先（对齐器件真实的 IRQ 序号），"
                         "SVD <interrupt> 兜底；系统异常按内核出（%1，%2 项核心段）")
               .arg(coreCpu).arg(layout.table.size());
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include <stdint.h>");
    out << QString();
    out << QStringLiteral("/* 链接脚本提供（见 ld 目录） */");
    out << QStringLiteral("extern uint32_t __StackTop;");
    out << QStringLiteral("extern uint32_t __mcupack_copy_table_start__[];");
    out << QStringLiteral("extern uint32_t __mcupack_copy_table_end__[];");
    out << QStringLiteral("extern uint32_t __mcupack_zero_table_start__[];");
    out << QStringLiteral("extern uint32_t __mcupack_zero_table_end__[];");
    out << QString();
    out << QStringLiteral("extern void SystemInit(void);");
    out << QStringLiteral("extern void __libc_init_array(void);");
    out << QStringLiteral("extern int main(void);");
    out << QString();
    out << QStringLiteral("typedef void (*vector_t)(void);");
    out << QString();
    out << QStringLiteral("void Default_Handler(void);");
    out << QStringLiteral("void Reset_Handler(void);");
    out << QString();

    // 系统异常的弱符号声明（按内核布局，保留项不声明）
    for (const QString &h : layout.handlers) {
        out << QStringLiteral("void %1(void) __attribute__((weak, alias(\"Default_Handler\")));")
                   .arg(h);
    }
    for (const QString &v : vectors) {
        if (v.isEmpty())
            continue;
        out << QStringLiteral("void %1_IRQHandler(void) __attribute__((weak, alias(\"Default_Handler\")));")
                   .arg(sanitizeIdentifier(v));
    }
    out << QString();

    // 向量表本体
    out << QStringLiteral("__attribute__((section(\".isr_vector\"), used))");
    out << QStringLiteral("const vector_t g_pfnVectors[] = {");
    out << QStringLiteral("    (vector_t)&__StackTop,        /* 0x00 初始 MSP */");
    out << QStringLiteral("    Reset_Handler,                /* 0x04 Reset */");
    // 核心异常段按内核布局出（v2.74）：M3/M4 与 M0/M0+ 的保留槽位置不同
    for (const QString &line : layout.table) {
        out << line;
    }
    for (const QString &v : vectors) {
        if (v.isEmpty()) {
            out << QStringLiteral("    Default_Handler,");
            continue;
        }
        out << QStringLiteral("    %1_IRQHandler,").arg(sanitizeIdentifier(v));
    }
    out << QStringLiteral("};");
    out << QString();
    out << QStringLiteral("void Default_Handler(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    for (;;) {");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* -nostartfiles 下 crti.o 不参与链接，newlib 的 __libc_init_array 会引用");
    out << QStringLiteral(" * _init/_fini，这里给空实现（否则链接报 undefined reference to `_init'）。 */");
    out << QStringLiteral("void _init(void) {}");
    out << QStringLiteral("void _fini(void) {}");
    out << QString();
    out << QStringLiteral("void Reset_Handler(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* .data 从 Flash 搬到 RAM（表由链接脚本生成） */");
    out << QStringLiteral("    uint32_t *ct = __mcupack_copy_table_start__;");
    out << QStringLiteral("    while (ct < __mcupack_copy_table_end__) {");
    out << QStringLiteral("        uint32_t *src = (uint32_t *)ct[0];");
    out << QStringLiteral("        uint32_t *dst = (uint32_t *)ct[1];");
    out << QStringLiteral("        uint32_t words = ct[2];");
    out << QStringLiteral("        while (words--) {");
    out << QStringLiteral("            *dst++ = *src++;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        ct += 3;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* .bss 清零 */");
    out << QStringLiteral("    uint32_t *zt = __mcupack_zero_table_start__;");
    out << QStringLiteral("    while (zt < __mcupack_zero_table_end__) {");
    out << QStringLiteral("        uint32_t *dst = (uint32_t *)zt[0];");
    out << QStringLiteral("        uint32_t words = zt[1];");
    out << QStringLiteral("        while (words--) {");
    out << QStringLiteral("            *dst++ = 0;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        zt += 2;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    SystemInit();");
    out << QStringLiteral("    __libc_init_array();");
    out << QStringLiteral("    (void)main();");
    out << QStringLiteral("    for (;;) {");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// syscalls.c：newlib 通用骨架（_read/_sbrk/_close/… 与函数外壳）由这里组装，
// 碰硬件的两段函数体（mcupack_uart_baud / _write 发送循环）问档案要。
// 档案不认识请求对象，渲染器不认识任何 RCC/USART 寄存器 —— 各守一层（M58）。
// 阶段五 T5.1：AC6/armlib retarget 与 VTOR 方言适配拆到 project_renderer_ac6.cpp，
// 本文件保留 Gcc/newlib 路径（逐字节零回归）。
QString syscallsSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                       const QString &uartName, QStringList *warnings)
{
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const QString defaultUart = plans.isEmpty() ? QString() : plans.first().name;
    const QString requested = uartName.trimmed().isEmpty() ? defaultUart : uartName.trimmed();
    const bool disabled = requested == QLatin1String("-") || plans.isEmpty();

    const Domain::UartPlan *plan = nullptr;
    if (!disabled) {
        for (const Domain::UartPlan &p : plans) {
            if (requested.compare(p.name, Qt::CaseInsensitive) == 0) {
                plan = &p;
                break;
            }
        }
        if (!plan) {
            if (warnings) {
                QStringList names;
                for (const Domain::UartPlan &p : plans)
                    names << p.name;
                *warnings << QStringLiteral("printfUart=%1 在当前内核档案里不支持（可用 %2），已回退 %3")
                                 .arg(requested, names.join(QStringLiteral("/")), defaultUart);
            }
            plan = &plans.first();
        }
    }
    // D19：档案没有串口方案而用户明确请求了串口（非 "-" 且非空）——printf 会被
    // 静默关闭，必须留 warning 说明，否则用户拿到的工程"看起来会打印"。
    if (plans.isEmpty() && requested != QLatin1String("-") && !requested.isEmpty()
        && warnings) {
        *warnings << QStringLiteral("当前内核档案没有串口方案，printf 输出已关闭（请求 %1 被忽略）")
                         .arg(requested);
    }
    const Domain::UartCode code = disabled ? Domain::UartCode{} : profile.uartCode(*plan);

    QStringList out;
    out << QStringLiteral("/*");
    if (disabled) {
        out << QStringLiteral(" * syscalls.c —— newlib 的最小系统调用实现（printf 输出已关闭）");
    } else {
        out << QStringLiteral(" * syscalls.c —— newlib 的最小系统调用实现（D25：_write 走 %1，TX=%2%3 / RX=%2%4）")
                   .arg(plan->name, plan->port)
                   .arg(plan->txPin)
                   .arg(plan->rxPin);
    }
    out << QStringLiteral(" * printf() 因此在真实板子上能看到输出，不需要 semihosting。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#include <errno.h>");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include <sys/stat.h>");
    out << QString();
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern char __end__;");
    out << QStringLiteral("extern char __HeapLimit;");
    out << QString();
    out << QStringLiteral("void mcupack_uart_baud(uint32_t baud)");
    out << QStringLiteral("{");
    if (disabled)
        out << QStringLiteral("    (void)baud;");
    else
        out << code.baudBody;
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int _write(int fd, char *ptr, int len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)fd;");
    if (disabled)
        out << QStringLiteral("    (void)ptr;   /* printf 输出关闭：不碰硬件 */");
    else
        out << code.writeBody;
    out << QStringLiteral("    return len;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int _read(int fd, char *ptr, int len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)fd; (void)ptr; (void)len;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void *_sbrk(int incr)");
    out << QStringLiteral("{");
    out << QStringLiteral("    static char *brk = 0;");
    out << QStringLiteral("    if (brk == 0) {");
    out << QStringLiteral("        brk = &__end__;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    char *prev = brk;");
    // D51：只查堆上界不够——newlib 释放路径会传负 incr，若绝对值超过当前已用堆量
    // 就会把 brk 退到 __end__ 以下，静默覆盖 .data/.bss。下界同样要挡，且用无符号
    // 差值比较，避免 incr=-INT_MIN 时 -incr 溢出。
    out << QStringLiteral("    if (incr < 0) {");
    out << QStringLiteral("        if ((uintptr_t)(-incr) > (uintptr_t)(brk - &__end__)) {");
    out << QStringLiteral("            errno = ENOMEM;");
    out << QStringLiteral("            return (void *)-1;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    } else if (brk + incr > &__HeapLimit) {");
    out << QStringLiteral("        errno = ENOMEM;");
    out << QStringLiteral("        return (void *)-1;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    brk += incr;");
    out << QStringLiteral("    return (void *)prev;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int _close(int fd) { (void)fd; return -1; }");
    out << QStringLiteral("int _fstat(int fd, struct stat *st)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)fd;");
    out << QStringLiteral("    st->st_mode = S_IFCHR;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QStringLiteral("int _isatty(int fd) { (void)fd; return 1; }");
    out << QStringLiteral("int _lseek(int fd, int off, int whence) { (void)fd; (void)off; (void)whence; return 0; }");
    out << QStringLiteral("int _kill(int pid, int sig) { (void)pid; (void)sig; errno = EINVAL; return -1; }");
    out << QStringLiteral("int _getpid(void) { return 1; }");
    return out.join(kCrLf) + kCrLf;
}

// v2.186：conf 头按家族风格参数化——头名（splConfHeader）、基础三头的文件名
// 词干（ST/AIR=rcc、Geehy=rcm、GD=rcu，都带各自前缀）、统一守卫宏。分发头
// 不一定 include conf（apm32e10x.h 就不 include），SPL main 会显式 include 本头。
// v2.189：时钟词干抽 splClockStem（makeSpl / collectSplAssets 同源，三处曾各抄一份）。
QString splClockStem(const FamilyTraits &fam)
{
    if (fam.splFlavor == FamilyTraits::SplFlavor::Gd
        || fam.splFlavor == FamilyTraits::SplFlavor::GdLegacy)
        return QStringLiteral("rcu");
    if (fam.splFlavor == FamilyTraits::SplFlavor::Geehy)
        return QStringLiteral("rcm");
    if (fam.splFlavor == FamilyTraits::SplFlavor::At)
        return QStringLiteral("crm");
    return QStringLiteral("rcc");
}

QString splUartStem(const FamilyTraits &fam)
{
    if (fam.splFlavor == FamilyTraits::SplFlavor::Whxy)
        return QStringLiteral("uart");
    return QStringLiteral("usart");
}

QString splConfSource(const QStringList &extraHeaders, const FamilyTraits &fam, quint32 hseHz)
{
    const QString clkStem = splClockStem(fam);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * %1 —— 由 McuPack 生成").arg(fam.splConfHeader);
    out << QStringLiteral(" * 基础集 时钟/GPIO/USART + 向导里勾选的外设（v2.46-B 外设导入）：");
    out << QStringLiteral(" * 还要别的外设，把对应的外设头加进来并把 .c 放进 src/spl/。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#ifndef __MCUPACK_SPL_CONF_H");
    out << QStringLiteral("#define __MCUPACK_SPL_CONF_H");
    out << QString();
    // v2.189：AT32 的 SPL 源整段 #ifdef <STEM>_MODULE_ENABLED 门控（官方 conf
    // 自带全开宏）——渲染版 conf 必须对每个 include 的头先 define 对应宏，
    // 否则 crm/gpio/usart 的 .c 编成空 TU，链接全线 undefined。
    const bool atNeedsModuleMacros = fam.splFlavor == FamilyTraits::SplFlavor::At;
    const bool whxyStyle = fam.splFlavor == FamilyTraits::SplFlavor::Whxy;
    if (atNeedsModuleMacros) {
        // AT32 SPL 源（crm.c 的 crm_clocks_freq_get）引用 HEXT_VALUE——官方 conf
        // 顶部自带时钟值宏，渲染版按请求参数补齐（板子晶振改了同步生效）。
        out << QStringLiteral("#define HEXT_VALUE               ((uint32_t)%1u)").arg(hseHz);
        out << QStringLiteral("#define HICK_VALUE               ((uint32_t)8000000u)");
        out << QStringLiteral("#define LEXT_VALUE               ((uint32_t)32768u)");
        out << QStringLiteral("#define HEXT_STARTUP_TIMEOUT     ((uint16_t)0x3000u)");
        out << QString();
    }
    // v2.191：HK32F103A 官方库（rcc.c 的 RCC_DeInit/RCC_GetClocksFreq 等）引用
    // 晶振常量——官方放在 conf 头里，渲染版 conf 按请求 hseHz 补齐。
    if (fam.key == QLatin1String("hk32f103a")) {
        out << QStringLiteral("#define HSE_VALUE               ((uint32_t)%1u)").arg(hseHz);
        out << QStringLiteral("#define HSE_STARTUP_TIMEOUT     ((uint16_t)0xFFFFu)");
        out << QStringLiteral("#define HSI_VALUE               ((uint32_t)8000000u)");
        out << QStringLiteral("#define HSI28M_VALUE            ((uint32_t)28000000u)");
        out << QStringLiteral("#define HSI56M_VALUE            ((uint32_t)56000000u)");
        out << QStringLiteral("#define LSE_VALUE               ((uint32_t)32768u)");
        out << QStringLiteral("#define LSI_VALUE               ((uint32_t)40000u)");
        out << QStringLiteral("#define EXTCLK_VALUE            ((uint32_t)56000000u)");
        // 官方 conf 还带外设总线基址（gpio.h 的 AFIO_BASE/PERIPH_BB_BASE 等吃它）。
        out << QStringLiteral("#define FLASH_BASE              ((uint32_t)0x08000000u)");
        out << QStringLiteral("#define SRAM_BASE               ((uint32_t)0x20000000u)");
        out << QStringLiteral("#define PERIPH_BASE             ((uint32_t)0x40000000u)");
        out << QStringLiteral("#define SRAM_BB_BASE            ((uint32_t)0x22000000u)");
        out << QStringLiteral("#define PERIPH_BB_BASE          ((uint32_t)0x42000000u)");
        out << QStringLiteral("#define APB1PERIPH_BASE         PERIPH_BASE");
        out << QStringLiteral("#define APB2PERIPH_BASE         (PERIPH_BASE + 0x10000u)");
        out << QStringLiteral("#define AHBPERIPH_BASE          (PERIPH_BASE + 0x20000u)");
        // 官方库的 .c 直接 include 各外设头 → 外设头只 include 本 conf：官方 conf
        // 里 include 了器件头，渲染版照做（否则 USART_TypeDef/uint32_t 全部未知）。
        out << QStringLiteral("#include \"%1\"").arg(fam.deviceHeader);
        out << QString();
    }
    // v2.192：CH32F103 器件头把 HSE_VALUE 固定写成 8 MHz 且无条件 include 本
    // conf 头（位于头末尾）——在这里 #undef 后按请求晶振重定义，官方 RCC/Usart
    // 库的 RCC_GetClocksFreq / USART_Init 才算得对波特率；assert_param 走通用尾部。
    if (fam.key == QLatin1String("ch32f103") || fam.key == QLatin1String("ch32f203")) {   // v2.192/193：CH32F103/F203 器件头写死 HSE_VALUE 8MHz 且无条件 include 本 conf（头末尾）——#undef 后按请求晶振重定义
        out << QStringLiteral("#undef HSE_VALUE");
        out << QStringLiteral("#define HSE_VALUE               ((uint32_t)%1u)").arg(hseHz);
    }
    // 基础三件传词干（拼 splPrefix）；v2.189 At 场景先 define 对应门控宏。
    const auto emitInclude = [&](const QString &stem) {
        if (atNeedsModuleMacros)
            out << QStringLiteral("#define %1_MODULE_ENABLED").arg(stem.toUpper());
        out << QStringLiteral("#include \"%1%2.h\"").arg(fam.splPrefix, stem);
    };
    if (whxyStyle)
        out << QStringLiteral("#include \"base_types.h\"");   // CW32 类型/断言宏 + 无 USE_FULL_ASSERT 冲突
    emitInclude(clkStem);
    emitInclude(QStringLiteral("gpio"));
    emitInclude(splUartStem(fam));
    // extraHeaders 是外设目录给出的**完整文件名**（已带 splPrefix）——直接
    // include；At 场景宏名从文件名剥 splPrefix 前缀再取大写（v2.189 修复：
    // 按词干重拼会把 air32f10x_flash.h 拼成 air32f10x_air32f10x_flash.h）。
    for (const QString &h : extraHeaders) {
        if (atNeedsModuleMacros) {
            QString stem = h.left(h.size() - 2);   // 去 ".h"
            if (stem.startsWith(fam.splPrefix, Qt::CaseInsensitive))
                stem.remove(0, fam.splPrefix.size());
            out << QStringLiteral("#define %1_MODULE_ENABLED").arg(stem.toUpper());
        }
        out << QStringLiteral("#include \"%1\"").arg(h);
    }
    out << QString();
    if (!whxyStyle) {   // CW32 base_types.h 已无条件 define USE_FULL_ASSERT / assert_param
        out << QStringLiteral("#ifdef  USE_FULL_ASSERT");
        out << QStringLiteral("void assert_failed(uint8_t *file, uint32_t line);");
        out << QStringLiteral("#define assert_param(expr) ((expr) ? (void)0 : assert_failed((uint8_t *)__FILE__, __LINE__))");
        out << QStringLiteral("#else");
        out << QStringLiteral("#define assert_param(expr) ((void)0)");
        out << QStringLiteral("#endif");
        out << QString();
    }
    out << QStringLiteral("#endif /* __MCUPACK_SPL_CONF_H */");
    return out.join(kCrLf) + kCrLf;
}

QString halConfSource(const QString &confTemplate, const QStringList &extraEnabledMacros)
{
    // 只裁模块开关：HAL 全家桶的头都拷进 include/vendor 了，开着的模块越多
    // 只是声明越多；这里收窄到基础集 7 个 + 勾选外设的模块宏，conf 其余原文保留。
    static const QRegularExpression defined(
        QStringLiteral("^(\\s*)#define\\s+(HAL_[A-Z0-9_]+_MODULE_ENABLED)(.*)$"));
    static const QRegularExpression commented(
        QStringLiteral("^(\\s*)/\\*\\s*#define\\s+(HAL_[A-Z0-9_]+_MODULE_ENABLED)\\s*\\*/(.*)$"));
    QStringList keep = {
        QStringLiteral("HAL_MODULE_ENABLED"), QStringLiteral("HAL_RCC_MODULE_ENABLED"),
        QStringLiteral("HAL_GPIO_MODULE_ENABLED"), QStringLiteral("HAL_UART_MODULE_ENABLED"),
        QStringLiteral("HAL_DMA_MODULE_ENABLED"), QStringLiteral("HAL_CORTEX_MODULE_ENABLED"),
        QStringLiteral("HAL_FLASH_MODULE_ENABLED")};
    keep.append(extraEnabledMacros);

    QStringList out;
    out << QStringLiteral("/* 由 McuPack 生成：以 Cube 的 hal_conf_template.h 为底，");
    out << QStringLiteral(" * 只保留基础集模块 + 勾选的外设（v2.46-B），其余开关注释掉。 */");
    const QStringList lines = confTemplate.split(QLatin1Char('\n'));
    for (QString line : lines) {
        line.remove(QLatin1Char('\r'));
        const auto isDefined = defined.match(line);
        const auto isCommented = commented.match(line);
        QString name;
        if (isDefined.hasMatch())
            name = isDefined.captured(2);
        else if (isCommented.hasMatch())
            name = isCommented.captured(2);
        if (name.isEmpty()) {
            out << line;
            continue;
        }
        const QString indent = isDefined.hasMatch() ? isDefined.captured(1) : isCommented.captured(1);
        const QString tail = isDefined.hasMatch() ? isDefined.captured(3) : isCommented.captured(3);
        // D55：注释掉的模块行也要带回原行尾注释（如 /* #define X */ /* ADC */），
        // 否则 Cube 模板里的外设施用说明被裁掉，可读性下降。
        out << (keep.contains(name)
            ? QStringLiteral("%1#define %2%3").arg(indent, name, tail)
            : QStringLiteral("%1/* #define %2 */%3").arg(indent, name, tail));
    }
    return out.join(kCrLf) + kCrLf;
}

QString halMspSource(const QString &halHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * %1hal_msp.c —— 由 McuPack 生成").arg(halHeader.left(halHeader.indexOf(QLatin1Char('_')) + 1));
    out << QStringLiteral(" * HAL_xxx_Init 会回调对应的 MspInit：把外设时钟/引脚配置搬进来");
    out << QStringLiteral(" * 就是 HAL 的惯例做法。演示工程直接写在 main.c 里，这里留空钩子。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(halHeader);
    out << QString();
    out << QStringLiteral("void HAL_MspInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void HAL_UART_MspInit(UART_HandleTypeDef *huart)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)huart;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

QString halPrescTablesSource(const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * mcu_presc_tables.c —— 由 McuPack 生成");
    out << QStringLiteral(" * HAL 的 hal_rcc.c / LL 的 ll_rcc.c 依赖这两张分频表。原版定义在");
    out << QStringLiteral(" * Cube 的 system_stm32f4xx.c 系文件——那份文件自带 SystemInit，与");
    out << QStringLiteral(" * src/system_clock.c 重名，所以这里只摘表（F1/F4 表值一致，共用）。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("const uint8_t AHBPrescTable[16U] = {0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U,");
    out << QStringLiteral("                                    1U, 2U, 3U, 4U, 6U, 7U, 8U, 9U};");
    out << QStringLiteral("const uint8_t APBPrescTable[8U] = {0U, 0U, 0U, 0U, 1U, 2U, 3U, 4U};");
    return out.join(kCrLf) + kCrLf;
}

// 分区布局头：地址常量与 ld/<工程>.ld 的 MEMORY 区一一对应，用户代码据此寻址
// 参数区（MCUPACK_REGION_PARAM_BASE）或做双区跳转（MCUPACK_REGION_APP_BASE）。

// 阶段五 T5.2：IAR/iccarm 方言 startup。实测 iccarm 8.32 **不支持** GCC 的
// __attribute__((weak,alias)) 与 __asm 标签，故走 IAR 原生语法：
//   * 弱别名用 `#pragma weak H = Default_Handler` + 只声明不定义；
//   * 段定位用 `#pragma location=".isr_vector"`；
//   * 栈符号 __StackTop 用 DLIB 原生符号（= CSTACK 顶），不自定义 define；
//   * 复位流程 SystemInit → __iar_program_start（DLIB 自动初始化 .data/.bss 进 main）。
// 与 Gcc/AC6 共用 coreVectorLayoutFor/sanitizeIdentifier，向量表内容同源。
QString startupSourcesIar(const QVector<QString> &vectors, const QString &device,
                          const QString &coreCpu)
{
    const CoreVectorLayout layout = coreVectorLayoutFor(coreCpu, device);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * startup.c —— 由 McuPack 生成（IAR/DLIB 方言），请勿手改");
    out << QStringLiteral(" * 器件：%1").arg(device);
    out << QStringLiteral(" * 向量表来源：设备头 IRQn_Type 优先，SVD 兜底；内核 %1（%2 项核心段）")
               .arg(coreCpu).arg(layout.table.size());
    out << QStringLiteral(" * 复位流程：SystemInit → __iar_program_start（DLIB 自动初始化 .data/.bss 并进 main）");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include <stdint.h>");
    out << QString();
    out << QStringLiteral("/* __StackTop 由 IAR DLIB 提供（= CSTACK 顶），__MCUPACK_ACTIVE_BASE");
    out << QStringLiteral(" * 由 icf 的 define/export symbol 提供（= 向量表基址），两者取址即得绝对值。 */");
    out << QStringLiteral("extern uint32_t __StackTop;");
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("extern void SystemInit(void);");
    out << QStringLiteral("extern void __iar_program_start(void);");
    out << QString();
    out << QStringLiteral("typedef void (*vector_t)(void);");
    out << QString();
    out << QStringLiteral("void Default_Handler(void);");
    out << QStringLiteral("void Reset_Handler(void);");
    out << QString();
    // IAR 弱别名：只声明，别名绑定交给 pragma（有定义会报 Pe1154）。
    for (const QString &h : layout.handlers) {
        out << QStringLiteral("#pragma weak %1 = Default_Handler").arg(h);
        out << QStringLiteral("void %1(void);").arg(h);
    }
    for (const QString &v : vectors) {
        if (v.isEmpty())
            continue;
        const QString name = sanitizeIdentifier(v) + QStringLiteral("_IRQHandler");
        out << QStringLiteral("#pragma weak %1 = Default_Handler").arg(name);
        out << QStringLiteral("void %1(void);").arg(name);
    }
    out << QString();
    out << QStringLiteral("#pragma location=\".isr_vector\"");
    out << QStringLiteral("const vector_t g_pfnVectors[] = {");
    out << QStringLiteral("    (vector_t)&__StackTop,        /* 0x00 初始 MSP */");
    out << QStringLiteral("    Reset_Handler,                /* 0x04 Reset */");
    for (const QString &line : layout.table)
        out << line;
    for (const QString &v : vectors) {
        if (v.isEmpty())
            out << QStringLiteral("    Default_Handler,");
        else
            out << QStringLiteral("    %1_IRQHandler,").arg(sanitizeIdentifier(v));
    }
    out << QStringLiteral("};");
    out << QString();
    out << QStringLiteral("void Default_Handler(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    for (;;) {");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void Reset_Handler(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemInit();");
    out << QStringLiteral("    __iar_program_start();");
    out << QStringLiteral("    for (;;) {");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
