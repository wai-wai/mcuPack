// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58 后本文件只剩**通用骨架**：newlib 桩、main 框架、向量表、CMake/preset。
// 系列特定的硬件知识（F1 时钟树、GPIO CRL/CRH、USART 方案）已搬进 domain 的
// ICoreProfile，这里通过档案接口取片段 —— 加一颗 F4 不需要改本文件。

#include "project_renderer.h"

#include "partitions.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App::ProjectRenderer {

const QString kCrLf = QStringLiteral("\r\n");

QString toSlash(QString p)
{
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return p;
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

// syscalls.c：newlib 通用骨架（_read/_sbrk/_close/… 与函数外壳）由这里组装，
// 碰硬件的两段函数体（mcupack_uart_baud / _write 发送循环）问档案要。
// 档案不认识请求对象，渲染器不认识任何 RCC/USART 寄存器 —— 各守一层（M58）。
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

// main.c：通用框架（printf / 延时 / 循环）+ 档案给出的 GPIO 点灯片段。
// 主频注释取档案上限，点灯的模式位/时钟使能问档案要 —— 不再写死 F1 的 CRL/72 MHz。
QString mainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                   const QString &device, const GenerationRequest &req)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const QString portObj = QStringLiteral("GPIO") + port;
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);

    // 注释里的串口与 syscalls.c 的实际选项一致（默认取档案的第一个方案）
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const QString defaultUart = plans.isEmpty() ? QString() : plans.first().name;
    const bool uartOff = req.printfUart == QLatin1String("-");
    const QString uartName = uartOff || req.printfUart.trimmed().isEmpty()
        ? defaultUart
        : req.printfUart.trimmed();

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.c —— 由 McuPack 生成的最小可跑工程（%1）").arg(device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz,
                        hasLed ? QStringLiteral(" + %1P%2 点灯（%3电平点亮）")
                                     .arg(port, QString::number(pin),
                                          req.ledActiveLow ? QStringLiteral("低") : QStringLiteral("高"))
                               : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, uartName,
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
        out << profile.gpioInitLines(port, QStringLiteral("LED_PORT"), pin, 0x2u);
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
    out << QStringLiteral("        printf(\"[mcupack] 时钟降级：已退回内部时钟（检查外部晶振/焊接）\\r\\n\");");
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
                      const QString &cpu, const Domain::ProcessorProfile &proc,
                      bool useNano, bool useNosys)
{
    // 审核问题 10：preset 是严格 JSON——用户输入（工程名、路径、cStd、优化档）先转义再拼。
    const QString gcc = jsonEscape(toSlash(req.gccDir));
    const QString name = jsonEscape(projectName);

    // M58 / D27：内核开关来自档案的 ProcessorProfile（-mcpu/-mfpu/-mfloat-abi/-mthumb），
    // newlib 开关来自 ToolchainProbe 的探测结果 —— 换内核/换工具链只改数据，不改这里。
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
