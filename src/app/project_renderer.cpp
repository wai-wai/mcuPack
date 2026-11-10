// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "project_renderer.h"

#include "device_resolver.h"
#include "ld_script_builder.h"
#include "partitions.h"
#include "pdsc_reader.h"
#include "svd_interrupts.h"

#include "pack/pack_archive.h"
#include "toolchain_probe.h"
#include "toolchain_profile.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

const QString kCrLf = QStringLiteral("\r\n");

QString toSlash(QString p)
{
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return p;
}

QString coreHeaderFor(const QString &cpu)
{
    const QString c = cpu.toLower();
    if (c.contains(QLatin1String("m0plus")))
        return QStringLiteral("core_cm0plus.h");
    if (c.contains(QLatin1String("m0")))
        return QStringLiteral("core_cm0.h");
    if (c.contains(QLatin1String("m4")))
        return QStringLiteral("core_cm4.h");
    if (c.contains(QLatin1String("m7")))
        return QStringLiteral("core_cm7.h");
    return QStringLiteral("core_cm3.h");
}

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

// 审核问题 10：器件名等外部字符串不能原样拼进 C 字符串字面量——名字里出现
// 引号/反斜杠会把生成代码变成另一段语义。控制字符用三位八进制（\x 后跟十六
// 进制字符会被 C 吃进同一个转义，\ooo 无歧义）。
QString cStringLiteral(const QString &raw)
{
    QString out;
    out.reserve(raw.size() + 2);
    for (const QChar ch : raw) {
        const ushort u = ch.unicode();
        if (ch == QLatin1Char('\\'))
            out += QStringLiteral("\\\\");
        else if (ch == QLatin1Char('"'))
            out += QStringLiteral("\\\"");
        else if (u == '\r')
            out += QStringLiteral("\\r");
        else if (u == '\n')
            out += QStringLiteral("\\n");
        else if (u == '\t')
            out += QStringLiteral("\\t");
        else if (u < 0x20 || u == 0x7f)
            out += QStringLiteral("\\%1").arg(u, 3, 8, QLatin1Char('0'));
        else
            out.append(ch);
    }
    return out;
}

// 审核问题 10：写进 CMakePresets.json 的字符串值做 JSON 转义（项目名来自用户输入）。
QString jsonEscape(const QString &raw)
{
    QString out;
    out.reserve(raw.size() + 2);
    for (const QChar ch : raw) {
        const ushort u = ch.unicode();
        if (ch == QLatin1Char('\\'))
            out += QStringLiteral("\\\\");
        else if (ch == QLatin1Char('"'))
            out += QStringLiteral("\\\"");
        else if (u == '\b')
            out += QStringLiteral("\\b");
        else if (u == '\f')
            out += QStringLiteral("\\f");
        else if (u == '\n')
            out += QStringLiteral("\\n");
        else if (u == '\r')
            out += QStringLiteral("\\r");
        else if (u == '\t')
            out += QStringLiteral("\\t");
        else if (u < 0x20)
            out += QStringLiteral("\\u%1").arg(u, 4, 16, QLatin1Char('0'));
        else
            out.append(ch);
    }
    return out;
}

QString startupSources(const QVector<QString> &vectors, const QString &device)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * startup.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * 器件：%1").arg(device);
    out << QStringLiteral(" * 向量表来源：设备头 IRQn_Type 优先（对齐器件真实的 IRQ 序号），"
                         "SVD <interrupt> 兜底；系统异常 16 项固定");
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

    // 系统异常的弱符号声明
    static const char *kSysHandlers[] = {"NMI_Handler",        "HardFault_Handler",
                                         "MemManage_Handler",  "BusFault_Handler",
                                         "UsageFault_Handler", "SVC_Handler",
                                         "DebugMon_Handler",   "PendSV_Handler",
                                         "SysTick_Handler"};
    for (const char *h : kSysHandlers) {
        out << QStringLiteral("void %1(void) __attribute__((weak, alias(\"Default_Handler\")));")
                   .arg(QLatin1String(h));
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
    out << QStringLiteral("    NMI_Handler,");
    out << QStringLiteral("    HardFault_Handler,");
    out << QStringLiteral("    MemManage_Handler,");
    out << QStringLiteral("    BusFault_Handler,");
    out << QStringLiteral("    UsageFault_Handler,");
    out << QStringLiteral("    Default_Handler,              /* 保留 */");
    out << QStringLiteral("    Default_Handler,              /* 保留 */");
    out << QStringLiteral("    Default_Handler,              /* 保留 */");
    out << QStringLiteral("    Default_Handler,              /* 保留 */");
    out << QStringLiteral("    SVC_Handler,");
    out << QStringLiteral("    DebugMon_Handler,");
    out << QStringLiteral("    Default_Handler,              /* 保留 */");
    out << QStringLiteral("    PendSV_Handler,");
    out << QStringLiteral("    SysTick_Handler,");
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

// 合成 system_stm32f10x.h：器件头 include 它，但部分 pack 里没有这个文件（M63）。
// 只声明、不定义 —— 实现仍在 src/system_clock.c，避免和 ST 原版头重复。
QString systemHeaderSource(const QString &deviceHeader)
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成 ST 原版 system_stm32f10x.h —— 原版自带 SystemInit 与 HSE_VALUE\n"
           << "   配置，会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32F10X_H\n"
           << "#define SYSTEM_STM32F10X_H\n"
           << "\n"
           << "#include <stdint.h>\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "extern \"C\" {\n"
           << "#endif\n"
           << "\n"
           << "extern uint32_t SystemCoreClock;\n"
           << "extern void SystemInit(void);\n"
           << "extern void SystemCoreClockUpdate(void);\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "}\n"
           << "#endif\n"
           << "\n"
           << "#endif /* SYSTEM_STM32F10X_H */\n";
    return out;
}

QString systemClockSource(const QString &deviceHeader, quint32 hseHz)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * 默认参数：HSE = %1 Hz，PLL 拉到 72 MHz（F1 上限）；HSE 起振失败自动退回 HSI 8 MHz。")
               .arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 重定位向量表到 Flash 起始（bootloader 场景下由外部改） */");
    out << QStringLiteral("    SCB->VTOR = FLASH_BASE;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 8 MHz HSE → 72 MHz：Flash 2 等待、PLL 9 倍、APB1 二分频 */");
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemCoreClock = 72000000u;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 HSI（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (MCU_HSE_HZ != 8000000u) {");
    out << QStringLiteral("        /* 非 8 MHz 晶振需要按 PLL 倍数另算，模板不猜，直接停在 HSI */");
    out << QStringLiteral("        SystemCoreClock = 8000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSEON;");
    out << QStringLiteral("    for (uint32_t i = 0; i < 0x2000u; ++i) {");
    out << QStringLiteral("        if (RCC->CR & RCC_CR_HSERDY) {");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCC->CR & RCC_CR_HSERDY) == 0u) {");
    out << QStringLiteral("        /* 晶振没起振：退回 HSI，保证程序还能跑（串口打印会提示） */");
    out << QStringLiteral("        RCC->CFGR &= ~RCC_CFGR_SW;");
    out << QStringLiteral("        SystemCoreClock = 8000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY_2;");
    out << QStringLiteral("    RCC->CFGR = RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE2_DIV1 | RCC_CFGR_PPRE1_DIV2");
    out << QStringLiteral("               | RCC_CFGR_ADCPRE_DIV6 | RCC_CFGR_PLLSRC | RCC_CFGR_PLLMULL9;");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：@ HSI 8 MHz 实测 100~160 ms，只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 切换 SWS 同样限时（M56） */");
    out << QStringLiteral("        while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                /* 关键：SW 已经写成 PLL，超时后必须写回 HSI。");
    out << QStringLiteral("                   否则硬件稍后真正锁定时实际跑 72 MHz，而软件按 8 MHz 算波特率/延时，全差 9 倍。 */");
    out << QStringLiteral("                RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;");
    out << QStringLiteral("                timeout = 0x2000u;");
    out << QStringLiteral("                while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {");
    out << QStringLiteral("                    if ((--timeout) == 0u)");
    out << QStringLiteral("                        break;   /* HSI 是复位默认源；切不回去就只留标志给上层 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = 72000000u;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// F1 REG 模板的串口事实表（只有"数据"，没有型号分支）。
// F103 高密度只有 USART1/2/3；USART6 只在互联型(F105/107)、UART4/5 只在超大容量，
// 所以这里只列这三个 —— 让用户选了不存在的串口是"生成后编译报错"，不如当场拒绝。
struct UartPlan
{
    const char *name;          // USART1
    const char *port;          // GPIOA
    int txPin;
    int rxPin;
    const char *uartClockReg;  // APB2ENR / APB1ENR
    const char *uartClockBit;  // RCC_APB2ENR_USART1EN
    const char *portClockBit;  // RCC_APB2ENR_IOPAEN
    bool onApb1;               // APB1 的 PCLK 要按 CFGR 的 PPRE1 分频换算（审核问题 7）
};

const UartPlan kUartPlans[] = {
    {"USART1", "GPIOA", 9, 10, "APB2ENR", "RCC_APB2ENR_USART1EN", "RCC_APB2ENR_IOPAEN", false},
    {"USART2", "GPIOA", 2, 3, "APB1ENR", "RCC_APB1ENR_USART2EN", "RCC_APB2ENR_IOPAEN", true},
    {"USART3", "GPIOB", 10, 11, "APB1ENR", "RCC_APB1ENR_USART3EN", "RCC_APB2ENR_IOPBEN", true},
};

const UartPlan *findUartPlan(const QString &name)
{
    for (const UartPlan &p : kUartPlans) {
        if (name.compare(QLatin1String(p.name), Qt::CaseInsensitive) == 0)
            return &p;
    }
    return nullptr;
}

// 生成端口模式的那一行：pin<8 走 CRL，否则走 CRH；每脚 4 位
QString pinConfigLine(const QString &port, int pin, unsigned mode)
{
    const bool low = pin < 8;
    const int shift = (low ? pin : pin - 8) * 4;
    const QString cr = low ? QStringLiteral("CRL") : QStringLiteral("CRH");
    const QString hex = QString::number(mode, 16).toUpper();   // 0xB（16 进制，不留小写）
    return QStringLiteral("    %1->%2 = (%1->%2 & ~(0xFu << %3)) | (0x%4 << %3);")
        .arg(port, cr)
        .arg(shift)
        .arg(hex);
}

// GPIOA + 2 → "PA2"（写进注释，读代码时不用自己换算）
QString pinLabel(const QString &port, int pin)
{
    QString letter = port;
    if (letter.startsWith(QLatin1String("GPIO")))
        letter.remove(0, 4);
    return QStringLiteral("P%1%2").arg(letter).arg(pin);
}

QString syscallsSource(const QString &deviceHeader, const QString &uartName, QStringList *warnings)
{
    const QString requested = uartName.trimmed().isEmpty() ? QStringLiteral("USART1")
                                                            : uartName.trimmed();
    const bool disabled = requested == QStringLiteral("-");
    const UartPlan *plan = disabled ? nullptr : findUartPlan(requested);
    if (!disabled && !plan && warnings) {
        *warnings << QStringLiteral("printfUart=%1 在 F1 模板里不支持（可用 USART1/USART2/USART3），"
                                    "已回退 USART1").arg(requested);
    }
    if (!disabled && !plan)
        plan = &kUartPlans[0];

    QStringList out;
    out << QStringLiteral("/*");
    if (disabled) {
        out << QStringLiteral(" * syscalls.c —— newlib 的最小系统调用实现（printf 输出已关闭）");
    } else {
        out << QStringLiteral(" * syscalls.c —— newlib 的最小系统调用实现（D25：_write 走 %1，TX=%2%3 / RX=%2%4）")
                   .arg(QLatin1String(plan->name), QLatin1String(plan->port))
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
    if (disabled) {
        out << QStringLiteral("    (void)baud;");
    } else {
        out << QStringLiteral("    RCC->APB2ENR |= %1;").arg(QLatin1String(plan->portClockBit));
        out << QStringLiteral("    RCC->%1 |= %2;")
                   .arg(QLatin1String(plan->uartClockReg), QLatin1String(plan->uartClockBit));
        out << QStringLiteral("    /* %1 复用推挽 50MHz（TX） */").arg(pinLabel(QLatin1String(plan->port), plan->txPin));
        out << pinConfigLine(QLatin1String(plan->port), plan->txPin, 0xBu);
        out << QStringLiteral("    /* %1 上拉输入（RX） */").arg(pinLabel(QLatin1String(plan->port), plan->rxPin));
        out << pinConfigLine(QLatin1String(plan->port), plan->rxPin, 0x4u);
        out << QStringLiteral("    %1->ODR |= (1u << %2);   /* 上拉，避免悬空收到噪声 */")
                   .arg(QLatin1String(plan->port))
                   .arg(plan->rxPin);
        if (plan->onApb1) {
            // 审核问题 7：APB1 外设时钟不等于主频——PPRE1 在 CFGR 里运行期才定，
            // 且时钟降级（M56）写回 HSI 时仍保留 ÷2，按 SystemCoreClock 硬算差 2 倍。
            out << QStringLiteral("    /* APB1 时钟 = HCLK / PPRE1 分频（读 CFGR 实际位，别按主频猜） */");
            out << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
            out << QStringLiteral("    const uint32_t ppre1 = (RCC->CFGR >> 8) & 0x7u;");
            out << QStringLiteral("    if (ppre1 >= 0x4u)");
            out << QStringLiteral("        pclk >>= (ppre1 - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
            out << QStringLiteral("    %1->BRR = (pclk + baud / 2u) / baud;")
                       .arg(QLatin1String(plan->name));
        } else {
            out << QStringLiteral("    /* USART1 在 APB2：本模板 APB2 恒不分频，时钟即主频 */");
            out << QStringLiteral("    %1->BRR = (SystemCoreClock + baud / 2u) / baud;")
                       .arg(QLatin1String(plan->name));
        }
        out << QStringLiteral("    %1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;")
                   .arg(QLatin1String(plan->name));
    }
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int _write(int fd, char *ptr, int len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)fd;");
    if (disabled) {
        out << QStringLiteral("    (void)ptr;   /* printf 输出关闭：不碰硬件 */");
    } else {
        out << QStringLiteral("    for (int i = 0; i < len; ++i) {");
        out << QStringLiteral("        while ((%1->SR & USART_SR_TXE) == 0u) {")
                   .arg(QLatin1String(plan->name));
        out << QStringLiteral("        }");
        out << QStringLiteral("        %1->DR = (uint8_t)ptr[i];").arg(QLatin1String(plan->name));
        out << QStringLiteral("    }");
    }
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
    out << QStringLiteral("    if (brk + incr > &__HeapLimit) {");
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

QString mainSource(const QString &deviceHeader, const QString &device, const GenerationRequest &req)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const QString portObj = QStringLiteral("GPIO") + port;
    const QString enBit = QStringLiteral("RCC_APB2ENR_IOP%1EN").arg(port);
    const int pin = req.ledPin;
    const int shift = (pin < 8) ? pin * 4 : (pin - 8) * 4;
    const QString reg = (pin < 8) ? QStringLiteral("CRL") : QStringLiteral("CRH");

    // 注释里的串口与 syscalls.c 的实际选项一致（别再写死 USART1 —— 问题 7 的残余）
    const bool uartOff = req.printfUart == QLatin1String("-");
    const QString uartName = uartOff || req.printfUart.trimmed().isEmpty()
        ? QStringLiteral("USART1")   // 与 syscallsSource 的默认一致
        : req.printfUart.trimmed();

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.c —— 由 McuPack 生成的最小可跑工程（%1）").arg(device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：72 MHz 主频（printf 输出已关闭）%1")
                   .arg(hasLed ? QStringLiteral(" + %1P%2 点灯（%3电平点亮）")
                                     .arg(port, QString::number(pin),
                                          req.ledActiveLow ? QStringLiteral("低") : QStringLiteral("高"))
                              : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：72 MHz 主频 + %1 115200 打印一行%2")
                   .arg(uartName,
                        hasLed ? QStringLiteral(" + %1P%2 点灯（%3电平点亮）")
                                     .arg(port, QString::number(pin),
                                          req.ledActiveLow ? QStringLiteral("低") : QStringLiteral("高"))
                               : QStringLiteral(""));
    }
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    out << QStringLiteral("void mcupack_uart_baud(uint32_t baud);");
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  %1").arg(portObj);
        out << QStringLiteral("#define LED_PIN   %1u").arg(pin);
        out << QStringLiteral("#define LED_ON    %1").arg(req.ledActiveLow ? QStringLiteral("0u") : QStringLiteral("1u"));
        out << QStringLiteral("#define LED_OFF   %1").arg(req.ledActiveLow ? QStringLiteral("1u") : QStringLiteral("0u"));
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    RCC->APB2ENR |= %1;").arg(enBit);
        out << QStringLiteral("    /* 推挽输出 2 MHz：MODE=10, CNF=00 */");
        out << QStringLiteral("    LED_PORT->%1 = (LED_PORT->%1 & ~(0xFu << %2)) | (0x2u << %2);")
                   .arg(reg).arg(shift);
        out << QStringLiteral("    LED_PORT->ODR = (LED_PORT->ODR & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    LED_PORT->ODR ^= (1u << LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    out << QStringLiteral("static void delay(volatile uint32_t n)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (n--) {");
    out << QStringLiteral("        __NOP();");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    out << QStringLiteral("    mcupack_uart_baud(115200u);");
    out << QString();
    // 审核问题 10：器件名作 %s 实参（转义过）传给 printf，不进格式串——
    // 名字里的 % 会改变格式语义，读出栈上随机值。
    out << QStringLiteral("    printf(\"\\r\\n[mcupack] %s ready, core %lu Hz\\r\\n\", \"%1\", (unsigned long)SystemCoreClock);")
               .arg(cStringLiteral(device));
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        printf(\"[mcupack] 时钟降级：PLL 未锁定，当前 8 MHz HSI（检查 HSE 晶振/焊接）\\r\\n\");");
    out << QStringLiteral("    }");
    if (hasLed) {
        out << QString();
        out << QStringLiteral("    led_init();");
        out << QStringLiteral("    printf(\"[mcupack] LED = P%1%2\\r\\n\");").arg(port).arg(pin);
    }
    out << QString();
    out << QStringLiteral("    for (;;) {");
    if (hasLed) {
        out << QStringLiteral("        led_toggle();");
        out << QStringLiteral("        printf(\"[mcupack] tick\\r\\n\");");
    }
    out << QStringLiteral("        delay(200000u);");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// 分区布局头：地址常量与 ld/<工程>.ld 的 MEMORY 区一一对应，用户代码据此寻址
// 参数区（MCUPACK_REGION_PARAM_BASE）或做双区跳转（MCUPACK_REGION_APP_BASE）。
// 名称已在 PartitionLayoutValidator 校验过是标识符，这里只做大小写归一。
QString partitionsHeader(const Domain::PartitionLayout &layout)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partitions.h —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * 分区地址与 ld 目录下链接脚本的 MEMORY 区一一对应；");
    out << QStringLiteral(" * 参数区没有代码段，只由这些宏给出位置与长度。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#ifndef MCUPACK_PARTITIONS_H");
    out << QStringLiteral("#define MCUPACK_PARTITIONS_H");
    out << QString();
    out << QStringLiteral("#include <stdint.h>");
    out << QString();
    QString active;
    for (const Domain::MemoryPartition &p : layout.partitions) {
        const QString upper = Domain::PartitionLayoutValidator::regionName(p.name);
        const QString base = QString::number(p.start, 16).toUpper().rightJustified(8, QLatin1Char('0'));
        const QString size = QString::number(p.size, 16).toUpper().rightJustified(8, QLatin1Char('0'));
        out << QStringLiteral("#define MCUPACK_REGION_%1_BASE 0x%2u").arg(upper, base);
        out << QStringLiteral("#define MCUPACK_REGION_%1_SIZE 0x%2u").arg(upper, size);
        if (p.name == layout.activeImage)
            active = upper;
    }
    out << QString();
    out << QStringLiteral("/* 启动镜像所在分区：链接脚本的全部代码段（.text/.rodata/拷贝表）落在这里 */");
    if (!active.isEmpty())
        out << QStringLiteral("#define MCUPACK_ACTIVE_IMAGE_%1 1").arg(active);
    out << QString();
    out << QStringLiteral("#endif /* MCUPACK_PARTITIONS_H */");
    return out.join(kCrLf) + kCrLf;
}

QString cmakeListsSource(const QString &projectName, const QStringList &defines)
{
    QStringList out;
    out << QStringLiteral("# 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral("cmake_minimum_required(VERSION 3.20)");
    out << QStringLiteral("project(%1 LANGUAGES C ASM)").arg(projectName);
    out << QString();
    out << QStringLiteral("if (NOT CMAKE_TOOLCHAIN_FILE)");
    out << QStringLiteral("    message(FATAL_ERROR \"请用 cmake --preset debug 构建（preset 里带了工具链文件）\")");
    out << QStringLiteral("endif ()");
    out << QString();
    out << QStringLiteral("add_executable(${PROJECT_NAME}");
    out << QStringLiteral("    src/main.c");
    out << QStringLiteral("    src/startup.c");
    out << QStringLiteral("    src/system_clock.c");
    out << QStringLiteral("    src/syscalls.c");
    out << QStringLiteral(")");
    out << QString();
    // 产物后缀钉成 .elf（ARM 生态惯例，objcopy / gdb / Qt Creator 的
    // BuildTargetInfo 都按它走）。注意：工具链文件里写 CMAKE_EXECUTABLE_SUFFIX
    // 会被 CMake 在 project() 之后清掉（实测），只有 target 属性才作数 ——
    // 这条是 v2.27 审计抓出来的死代码，改成属性后才有真后缀。
    out << QStringLiteral("set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX \".elf\")");
    out << QString();
    out << QStringLiteral("target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)");
    // 器件头靠宏分派（stm32f10x.h 的 STM32F10X_HD）：宏必须来自 pdsc 的 compile@define，
    // 漏了就会报 "Please select first the target STM32F10x device"（实测）
    if (!defines.isEmpty()) {
        out << QString();
        out << QStringLiteral("target_compile_definitions(${PROJECT_NAME} PRIVATE");
        for (const QString &d : defines)
            out << QStringLiteral("    %1").arg(d);
        out << QStringLiteral(")");
    }
    out << QString();
    out << QStringLiteral("# 产物：elf / hex / bin + size（M43 的后处理最小版）");
    out << QStringLiteral("add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD");
    out << QStringLiteral("    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${PROJECT_NAME}>");
    out << QStringLiteral("            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.hex");
    out << QStringLiteral("    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}>");
    out << QStringLiteral("            ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin");
    out << QStringLiteral("    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>");
    out << QStringLiteral("    COMMENT \"生成 hex/bin 并打印 size\")");
    return out.join(kCrLf) + kCrLf;
}

QString presetsSource(const QString &projectName, const GenerationRequest &req,
                      const QString &cpu, bool useNano, bool useNosys)
{
    // 审核问题 10：preset 是严格 JSON——用户输入（工程名、路径、cStd、优化档）先转义再拼。
    const QString gcc = jsonEscape(toSlash(req.gccDir));
    const QString name = jsonEscape(projectName);

    // M60：内核与 newlib 开关来自 Domain::ToolchainProfile + Infra::ToolchainProbe 的探测结果，
    // 而不是靠 cmake/arm-none-eabi.cmake 里写的 cortex-m3 默认（换工具链/换内核只改数据）。
    const Domain::ToolchainProfile profile = Domain::ToolchainProfile::gccArm();
    const Domain::ProcessorProfile proc = profile.processor;
    QStringList arch;
    arch << QStringLiteral("        \"MCU_CPU\": \"%1\",").arg(jsonEscape(cpu));
    arch << QStringLiteral("        \"MCU_FPU\": \"%1\",").arg(jsonEscape(proc.fpu));
    arch << QStringLiteral("        \"MCU_FLOAT_ABI\": \"%1\",")
                .arg(jsonEscape(proc.floatAbi.isEmpty() ? QStringLiteral("soft") : proc.floatAbi));
    arch << QStringLiteral("        \"MCU_THUMB\": \"%1\",").arg(proc.thumb ? QStringLiteral("ON")
                                                                          : QStringLiteral("OFF"));
    arch << QStringLiteral("        \"MCU_USE_NANO\": \"%1\",").arg(useNano ? QStringLiteral("ON")
                                                                             : QStringLiteral("OFF"));
    arch << QStringLiteral("        \"MCU_USE_NOSYS\": \"%1\",").arg(useNosys ? QStringLiteral("ON")
                                                                               : QStringLiteral("OFF"));
    const QString archCache = arch.join(kCrLf);
    // Ninja 路径只在用户显式给了才写死进 preset；否则交给 CMake 从 PATH 找（换机器不会崩）
    const QString ninjaLine = req.ninjaPath.isEmpty()
        ? QString()
        : QStringLiteral("        \"CMAKE_MAKE_PROGRAM\": \"%1\",").arg(jsonEscape(toSlash(req.ninjaPath)));

    QStringList out;
    out << QStringLiteral("{");
    out << QStringLiteral("  \"version\": 3,");
    out << QStringLiteral("  \"cmakeMinimumRequired\": { \"major\": 3, \"minor\": 20, \"patch\": 0 },");
    out << QStringLiteral("  \"configurePresets\": [");
    out << QStringLiteral("    {");
    out << QStringLiteral("      \"name\": \"debug\",");
    out << QStringLiteral("      \"displayName\": \"%1 (Debug)\",").arg(name);
    out << QStringLiteral("      \"binaryDir\": \"${sourceDir}/build/debug\",");
    out << QStringLiteral("      \"generator\": \"Ninja\",");
    out << QStringLiteral("      \"cacheVariables\": {");
    out << QStringLiteral("        \"CMAKE_BUILD_TYPE\": \"Debug\",");
    out << QStringLiteral("        \"CMAKE_TOOLCHAIN_FILE\": \"${sourceDir}/cmake/arm-none-eabi.cmake\",");
    if (!ninjaLine.isEmpty())
        out << ninjaLine;
    out << QStringLiteral("        \"MCU_GCC_DIR\": \"%1\",").arg(gcc);
    out << QStringLiteral("        \"MCU_C_STD\": \"%1\",").arg(jsonEscape(req.cStd));
    out << QStringLiteral("        \"MCU_OPT_LEVEL\": \"%1\",").arg(jsonEscape(req.optLevelDebug));
    out << archCache;
    out << QStringLiteral("        \"MCU_LD_SCRIPT\": \"${sourceDir}/ld/%1.ld\"").arg(name);
    out << QStringLiteral("      }");
    out << QStringLiteral("    },");
    out << QStringLiteral("    {");
    out << QStringLiteral("      \"name\": \"release\",");
    out << QStringLiteral("      \"displayName\": \"%1 (Release)\",").arg(name);
    out << QStringLiteral("      \"binaryDir\": \"${sourceDir}/build/release\",");
    out << QStringLiteral("      \"generator\": \"Ninja\",");
    out << QStringLiteral("      \"cacheVariables\": {");
    out << QStringLiteral("        \"CMAKE_BUILD_TYPE\": \"Release\",");
    out << QStringLiteral("        \"CMAKE_TOOLCHAIN_FILE\": \"${sourceDir}/cmake/arm-none-eabi.cmake\",");
    if (!ninjaLine.isEmpty())
        out << ninjaLine;
    out << QStringLiteral("        \"MCU_GCC_DIR\": \"%1\",").arg(gcc);
    out << QStringLiteral("        \"MCU_C_STD\": \"%1\",").arg(jsonEscape(req.cStd));
    out << QStringLiteral("        \"MCU_OPT_LEVEL\": \"%1\",").arg(jsonEscape(req.optLevelRelease));
    out << archCache;
    out << QStringLiteral("        \"MCU_LD_SCRIPT\": \"${sourceDir}/ld/%1.ld\"").arg(name);
    out << QStringLiteral("      }");
    out << QStringLiteral("    }");
    out << QStringLiteral("  ],");
    out << QStringLiteral("  \"buildPresets\": [");
    out << QStringLiteral("    { \"name\": \"debug\", \"configurePreset\": \"debug\" },");
    out << QStringLiteral("    { \"name\": \"release\", \"configurePreset\": \"release\" }");
    out << QStringLiteral("  ]");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

QString readmeSource(const QString &projectName, const QString &device, const QString &pack,
                     int interrupts)
{
    QStringList out;
    out << QStringLiteral("# %1").arg(projectName);
    out << QString();
    out << QStringLiteral("由 McuPack 生成：器件 `%1`，pack `%2`，REG 模板，%3 个外设中断。").arg(device, pack).arg(interrupts);
    out << QString();
    out << QStringLiteral("## 构建");
    out << QString();
    out << QStringLiteral("```powershell");
    out << QStringLiteral("cmake --preset debug");
    out << QStringLiteral("cmake --build --preset debug");
    out << QStringLiteral("```");
    out << QString();
    out << QStringLiteral("产物在 `build/debug/`：`.elf`、`.hex`、`.bin`。");
    out << QString();
    out << QStringLiteral("> 换机器构建：把 `CMakePresets.json` 里的 `MCU_GCC_DIR` 指到本机的 arm-none-eabi 根目录，");
    out << QStringLiteral("> 或设置环境变量 `MCU_GCC_DIR`（工具链文件会回退到它）。");
    out << QString();
    out << QStringLiteral("## 不要手改");
    out << QString();
    out << QStringLiteral("`startup.c` / `system_clock.c` / `syscalls.c` / `ld/*.ld` / `cmake/*.cmake` 都是生成物，");
    out << QStringLiteral("改器件或参数请重新生成。可以随意改的是 `src/main.c`。");
    return out.join(kCrLf) + kCrLf;
}


QString crlf()
{
    return kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
