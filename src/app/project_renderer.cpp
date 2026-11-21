// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58 后本文件只剩**通用骨架**：newlib 桩、main 框架、向量表、CMake/preset。
// 系列特定的硬件知识（F1 时钟树、GPIO CRL/CRH、USART 方案）已搬进 domain 的
// ICoreProfile，这里通过档案接口取片段 —— 加一颗 F4 不需要改本文件。

#include "project_renderer.h"

#include "partitions.h"

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>

namespace McuPack::App::ProjectRenderer {

const QString kCrLf = QStringLiteral("\r\n");

QString toSlash(QString p)
{
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return p;
}

// A10：用户宏进 target_compile_definitions 前的安全检查。宏名必须是 C 标识符，
// 宏值只允许常见字面量字符；引号 / 括号 / 分号 / $ / 反斜杠 / 空白 / 换行一律拒绝，
// 因为它们能闭合 CMake 参数或注入命令。空值（NAME=）合法。
bool isSafeCMakeDefine(const QString &raw)
{
    if (raw.isEmpty() || raw.size() > 128)
        return false;
    const qsizetype eq = raw.indexOf(QLatin1Char('='));
    const QString name = eq < 0 ? raw : raw.left(eq);
    const QString value = eq < 0 ? QString() : raw.mid(eq + 1);
    if (name.isEmpty())
        return false;
    // D15：必须 ASCII 白名单——QChar::isLetterOrNumber 是 Unicode 感知的，
    // CJK 全角字符也算 letter，中文宏名/宏值能过这里，错误推迟到用户构建期
    // （CMake/编译器才报）。C 宏语义就是 ASCII，这里就拦死。
    auto asciiIdent = [](QChar c) {
        const ushort u = c.unicode();
        return (u >= QLatin1Char('0').unicode() && u <= QLatin1Char('9').unicode())
               || (u >= QLatin1Char('a').unicode() && u <= QLatin1Char('z').unicode())
               || (u >= QLatin1Char('A').unicode() && u <= QLatin1Char('Z').unicode())
               || u == QLatin1Char('_').unicode();
    };
    const ushort first = name.at(0).unicode();
    const bool firstOk = (first >= QLatin1Char('a').unicode()
                          && first <= QLatin1Char('z').unicode())
                         || (first >= QLatin1Char('A').unicode()
                             && first <= QLatin1Char('Z').unicode())
                         || first == QLatin1Char('_').unicode();
    if (!firstOk)
        return false;
    for (const QChar c : name)
        if (!asciiIdent(c))
            return false;
    for (const QChar c : value) {
        if (asciiIdent(c))
            continue;
        switch (c.unicode()) {
        case '.': case '+': case '-': case '/': case ':':
            break;
        default:
            return false;
        }
    }
    return true;
}

bool isSafeVendorFileName(const QString &raw)
{
    // 文件名（basename）会被拼进 CMakeLists 源清单与生成物落盘路径。恶意 pack
    // 可用含引号 / 括号 / $ / 分号 / 换行 / 路径分隔符的名字断句注入 CMake，
    // 或用 ../ 穿越目录。这里统一按 ASCII 文件名白名单拦死，与 D15 同口径。
    if (raw.isEmpty() || raw.size() > 255)
        return false;
    if (raw == QLatin1String(".") || raw == QLatin1String(".."))
        return false;
    auto asciiChar = [](QChar c) {
        const ushort u = c.unicode();
        return (u >= QLatin1Char('0').unicode() && u <= QLatin1Char('9').unicode())
               || (u >= QLatin1Char('a').unicode() && u <= QLatin1Char('z').unicode())
               || (u >= QLatin1Char('A').unicode() && u <= QLatin1Char('Z').unicode())
               || u == QLatin1Char('_').unicode() || u == QLatin1Char('.').unicode()
               || u == QLatin1Char('+').unicode() || u == QLatin1Char('-').unicode();
    };
    for (const QChar c : raw)
        if (!asciiChar(c))
            return false;
    return true;
}

bool isSafeCMakeDir(const QString &raw)
{
    if (raw.isEmpty() || raw.size() > 1024)
        return false;
    for (const QChar c : raw) {
        if (c.isLetterOrNumber() || c.isMark() || c.unicode() > 127)
            continue;  // 中文 / 全角路径合法
        switch (c.unicode()) {
        case '_': case '.': case '/': case '\\': case ':':
        case '-': case '+': case ' ': case '@': case '~': case ',':
            break;
        case '"': case '$': case ';': case '\'': case '\n': case '\r': case '\t':
            return false;  // 能断句 / 展开 / 注入的元字符
        default:
            break;
        }
    }
    return true;
}

QString cmakeQuotedString(const QString &raw, bool escapeDollar)
{
    QString s = raw;
    s.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    s.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    if (escapeDollar)
        s.replace(QLatin1Char('$'), QStringLiteral("\\$"));  // 工程内变量前缀要保留展开
    s.replace(QLatin1Char(';'), QStringLiteral("\\;"));
    return QStringLiteral("\"%1\"").arg(s);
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
CoreVectorLayout coreVectorLayoutFor(const QString &cpu)
{
    const bool m0Like = cpu.startsWith(QStringLiteral("cortex-m0"))
                        || cpu == QStringLiteral("cortex-m23");
    // M23 的核心异常布局与 M0+ 相同（官方 startup_gd32e23x.s 实锤：HardFault 与
    // SVC 间 7 保留、SVC 后 2 保留，无 MemManage/BusFault/UsageFault/DebugMon）
    // ——v2.79 加进 m0Like 分支，硬套 v7-M 布局会让外部中断向量整体错位 3 槽。
    if (m0Like) {
        return {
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
    }
    // v2.80：M33 核心异常 = v7-M 16 项 **+ SecureFault@槽7**（官方
    // startup_stm32l552xx.S 实锤：UsageFault 后是 SecureFault_Handler，再 3 保留、
    // SVC@11、DebugMon@12、保留、PendSV、SysTick）。硬套 v7-M 默认分支会让槽7
    // 填 Default_Handler（TrustZone 关闭态虽不触发 SecureFault，但向量表须与内核一致）。
    if (cpu == QStringLiteral("cortex-m33")) {
        return {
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
    }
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

QString startupSources(const QVector<QString> &vectors, const QString &device,
                       const QString &coreCpu)
{
    const CoreVectorLayout layout = coreVectorLayoutFor(coreCpu);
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

// M49：跨文件符号声明区（定义都在 .c 侧）的按语言条件包装——C TU 里零影响，
// C++ TU 里保住 C 链接；同一份渲染函数双语言通吃，host_sim 的 cl 直编 C 不受影响。
void externCBegin(QStringList &out)
{
    out << QStringLiteral("#ifdef __cplusplus");
    out << QStringLiteral("extern \"C\" {");
    out << QStringLiteral("#endif");
}

void externCEnd(QStringList &out)
{
    out << QStringLiteral("#ifdef __cplusplus");
    out << QStringLiteral("}");
    out << QStringLiteral("#endif");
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

    // 注释里的串口与 syscalls.c 的实际选项一致（D14：大小写不敏感匹配档案方案，
    // 匹配不上回退第一个——与 syscallsSource 的解析同口径，注释不再与实际打印
    // 串口不一致）。档案无方案时与 syscalls 一致视为关闭（D19 配套）。
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const QString defaultUart = plans.isEmpty() ? QString() : plans.first().name;
    const bool uartOff = req.printfUart == QLatin1String("-") || plans.isEmpty();
    QString uartName;
    if (!uartOff && !req.printfUart.trimmed().isEmpty()) {
        const QString wanted = req.printfUart.trimmed();
        uartName = defaultUart;   // 匹配不上时与 syscalls 的回退一致
        for (const Domain::UartPlan &p : plans) {
            if (wanted.compare(p.name, Qt::CaseInsensitive) == 0) {
                uartName = p.name;
                break;
            }
        }
    } else {
        uartName = defaultUart;
    }

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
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
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    out << QStringLiteral("void mcupack_uart_baud(uint32_t baud);");
    externCEnd(out);
    out << QString();
    if (hasLed) {
        // v2.79：LED 的寄存器访问式按档案家族出（与 coreVectorLayoutFor 的按内核出
        // 同构）。GD32E23x 起是 GD 宏式寄存器（REG32 函数宏）——无 GPIOx->ODR 结构体
        // 写法：输出电平走 GPIO_OCTL、翻转走 GPIO_TG（寄存器式翻转）。
        // v2.85：GD32F4xx（cm4-gd32f4）同为 GD 宏式，改用 id 含 gd32 判定（覆盖所有
        // GD 宏式档案，不再绑定具体内核前缀）；ST 各家（cm3/cm4-f4/cm7…）不含 gd32。
        const bool gdMacroStyle = profile.id().contains(QStringLiteral("gd32"));
        out << QStringLiteral("#define LED_PORT  %1").arg(portObj);
        out << QStringLiteral("#define LED_PIN   %1u").arg(pin);
        out << QStringLiteral("#define LED_ON    %1").arg(req.ledActiveLow ? QStringLiteral("0u") : QStringLiteral("1u"));
        out << QStringLiteral("#define LED_OFF   %1").arg(req.ledActiveLow ? QStringLiteral("1u") : QStringLiteral("0u"));
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << profile.gpioInitLines(port, QStringLiteral("LED_PORT"), pin, 0x2u);
        if (gdMacroStyle) {
            out << QStringLiteral("    GPIO_OCTL(LED_PORT) = (GPIO_OCTL(LED_PORT) & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);");
        } else {
            out << QStringLiteral("    LED_PORT->ODR = (LED_PORT->ODR & ~(1u << LED_PIN)) | (LED_OFF << LED_PIN);");
        }
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        if (gdMacroStyle) {
            out << QStringLiteral("    GPIO_TG(LED_PORT) = (1u << LED_PIN);");
        } else {
            out << QStringLiteral("    LED_PORT->ODR ^= (1u << LED_PIN);");
        }
        out << QStringLiteral("}");
        out << QString();
    }
    out << QStringLiteral("/* 忙等延时：SystemCoreClock/32 ≈ 250 ms 半周期（-O0 下 volatile 循环");
    out << QStringLiteral(" * 一圈约 8 个周期），肉眼可见；时钟降级/换主频后自动跟随，不用重算 */");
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
        // v2.61 ⑥：多 target 工程 app_a/app_b 共用这份 main.c，tick 带槽名才分得清
        // 跑的是哪个槽。槽名由 CMakeLists 的 MCUPACK_SLOT_NAME 编译定义注入（每
        // target 一条）；#else 兜底——host_sim 的 cl 直编与本文件不挂 define。
        out << QStringLiteral("        led_toggle();");
        out << QStringLiteral("#ifdef MCUPACK_SLOT_NAME");
        out << QStringLiteral("        printf(\"[\" MCUPACK_SLOT_NAME \"] tick\\r\\n\");");
        out << QStringLiteral("#else");
        out << QStringLiteral("        printf(\"[mcupack] tick\\r\\n\");");
        out << QStringLiteral("#endif");
    }
    out << QStringLiteral("        delay(SystemCoreClock / 32u);");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// ---- P0-4：SPL / LL / HAL 三套模板的 main.c ------------------------------
// 骨架与 mainSource 相同（printf ready / 时钟降级提示 / 点灯循环），初始化部分
// 各用各家库的 API。串口方案仍从档案的 uartPlans() 取：UartPlan 的时钟位名
// （RCC_APB2ENR_USART1EN 这类）按各库的命名规则翻译成自己的常量。

namespace {

// uartName 为空回退第一个方案；"-" 表示关闭（不生成 uart_init）。
const Domain::UartPlan *pickUartPlan(const QVector<Domain::UartPlan> &plans, const QString &uartName)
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

QString uartComment(const Domain::UartPlan &plan)
{
    QString letter = plan.port;
    letter.remove(QStringLiteral("GPIO"), Qt::CaseInsensitive);
    return QStringLiteral("TX=P%1%2 / RX=P%1%3").arg(letter).arg(plan.txPin).arg(plan.rxPin);
}

// main() 的公共段：printf ready / 降级提示 / led 初始化打印 / 循环。
// loopLines 是循环体（各模板自己的 toggle + tick + 延时）。
void appendMainBody(QStringList &out, const QString &device, bool hasLed, const QString &port,
                    int pin, const QStringList &loopLines)
{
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
    out << QString();
    out << QStringLiteral("    for (;;) {");
    out << loopLines;
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
}

QStringList delayLoopLines(bool hasLed)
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

QStringList halLoopLines(bool hasLed)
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

QStringList commonDelayFn()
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

} // namespace

// SPL：库结构体初始化（GPIO_InitTypeDef / USART_InitTypeDef）。外设时钟位名
// 由档案的 RCC_APB2ENR_USART1EN 翻译成 SPL 的 RCC_APB2Periph_USART1。
QString splMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                      const QString &device, const GenerationRequest &req)
{
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，标准外设库模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    }
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_Pin_%1").arg(pin);
        out << QStringLiteral("#define LED_ON    %1").arg(req.ledActiveLow ? QStringLiteral("Bit_RESET")
                                                                            : QStringLiteral("Bit_SET"));
        out << QStringLiteral("#define LED_OFF   %1").arg(req.ledActiveLow ? QStringLiteral("Bit_SET")
                                                                              : QStringLiteral("Bit_RESET"));
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio;");
        out << QStringLiteral("    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIO%1, ENABLE);").arg(port);
        out << QStringLiteral("    gpio.GPIO_Pin = GPIO_Pin_%1;").arg(pin);
        out << QStringLiteral("    gpio.GPIO_Mode = GPIO_Mode_Out_PP;");
        out << QStringLiteral("    gpio.GPIO_Speed = GPIO_Speed_50MHz;");
        out << QStringLiteral("    GPIO_Init(LED_PORT, &gpio);");
        out << QStringLiteral("    GPIO_WriteBit(LED_PORT, LED_PIN, LED_OFF);");
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_WriteBit(LED_PORT, LED_PIN,");
        out << QStringLiteral("                  (BitAction)(1u - GPIO_ReadOutputDataBit(LED_PORT, LED_PIN)));");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        // clockBit（RCC_APB1ENR_USART2EN）→ SPL 常量（RCC_APB1Periph_USART2），
        // 总线函数按档案的 clockReg 分派：APB1ENR → RCC_APB1PeriphClockCmd
        const QString bus = plan->clockReg.left(plan->clockReg.size() - 3);   // APB2ENR → APB2
        QString periph = plan->clockBit;
        periph.replace(QStringLiteral("ENR_"), QStringLiteral("Periph_"));
        // CMSIS 位名带 EN 后缀（USART1EN），SPL 外设常量不带（RCC_APB2Periph_USART1）
        if (periph.endsWith(QLatin1String("EN")))
            periph.chop(2);
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio;");
        out << QStringLiteral("    USART_InitTypeDef uart;");
        out << QStringLiteral("    /* %1 复用推挽 50MHz（TX）；RX 浮空输入 */").arg(uartComment(*plan));
        out << QStringLiteral("    RCC_APB2PeriphClockCmd(RCC_APB2Periph_%1, ENABLE);").arg(plan->port);
        out << QStringLiteral("    RCC_%1PeriphClockCmd(%2, ENABLE);").arg(bus, periph);
        out << QStringLiteral("    gpio.GPIO_Pin = GPIO_Pin_%1;").arg(plan->txPin);
        out << QStringLiteral("    gpio.GPIO_Mode = GPIO_Mode_AF_PP;");
        out << QStringLiteral("    gpio.GPIO_Speed = GPIO_Speed_50MHz;");
        out << QStringLiteral("    GPIO_Init(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    gpio.GPIO_Pin = GPIO_Pin_%1;").arg(plan->rxPin);
        out << QStringLiteral("    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;");
        out << QStringLiteral("    GPIO_Init(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    /* USART_Init 内部按 RCC 实际时钟算 BRR（APB1 分频也拿得准） */");
        out << QStringLiteral("    uart.USART_BaudRate = 115200u;");
        out << QStringLiteral("    uart.USART_WordLength = USART_WordLength_8b;");
        out << QStringLiteral("    uart.USART_StopBits = USART_StopBits_1;");
        out << QStringLiteral("    uart.USART_Parity = USART_Parity_No;");
        out << QStringLiteral("    uart.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;");
        out << QStringLiteral("    uart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;");
        out << QStringLiteral("    USART_Init(%1, &uart);").arg(plan->name);
        out << QStringLiteral("    USART_Cmd(%1, ENABLE);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    out << commonDelayFn();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed));
    return out.join(kCrLf) + kCrLf;
}

// LL：内联函数直配。外设时钟位名翻译成 LL_APB2_GRP1_PERIPH_USART1 这类。
// 家族差异（M66）：F1 的 GPIO 在 APB2、F4 的 GPIO 在 AHB1；F4 支持 8/16 倍
// 过采样（SetBaudRate 四参签名）且 AF 矩阵要给引脚 AF 号（USART1/2/3 都是 AF7）。
QString llMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                     const QString &device, const GenerationRequest &req,
                     const FamilyTraits &fam)
{
    const bool isF4 = fam.key == QLatin1String("f4");
    const QString gpioBus = isF4 ? QStringLiteral("AHB1_GRP1") : QStringLiteral("APB2_GRP1");
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，Cube LL 模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + 点灯循环") : QStringLiteral(""));
    }
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include \"%1ll_bus.h\"").arg(fam.halPrefix);
    out << QStringLiteral("#include \"%1ll_rcc.h\"").arg(fam.halPrefix);
    out << QStringLiteral("#include \"%1ll_gpio.h\"").arg(fam.halPrefix);
    out << QStringLiteral("#include \"%1ll_usart.h\"").arg(fam.halPrefix);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   LL_GPIO_PIN_%1").arg(pin);
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    /* GPIO 时钟：%1 上在 %2 */")
                   .arg(port, isF4 ? QStringLiteral("AHB1") : QStringLiteral("APB2"));
        out << QStringLiteral("    LL_%1_EnableClock(LL_%1_PERIPH_GPIO%2);").arg(gpioBus, port);
        out << QStringLiteral("    LL_GPIO_SetPinMode(LED_PORT, LED_PIN, LL_GPIO_MODE_OUTPUT);");
        out << QStringLiteral("    LL_GPIO_SetPinOutputType(LED_PORT, LED_PIN, LL_GPIO_OUTPUT_PUSHPULL);");
        out << QStringLiteral("    LL_GPIO_SetPinSpeed(LED_PORT, LED_PIN, LL_GPIO_SPEED_FREQ_LOW);");
        out << QStringLiteral("    /* 初始灭灯 */");
        out << (req.ledActiveLow ? QStringLiteral("    LL_GPIO_SetOutputPin(LED_PORT, LED_PIN);")
                                 : QStringLiteral("    LL_GPIO_ResetOutputPin(LED_PORT, LED_PIN);"));
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    LL_GPIO_TogglePin(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        // RCC_APB2ENR_USART1EN → LL_APB2_GRP1_PERIPH_USART1 / RCC_APB1ENR_USART2EN
        // → LL_APB1_GRP1_PERIPH_USART2；LL 位名与 CMSIS 一一对应但常量不带 EN 后缀
        QString periph = plan->clockBit;
        periph.replace(QStringLiteral("RCC_APB2ENR_"), QStringLiteral("LL_APB2_GRP1_PERIPH_"));
        periph.replace(QStringLiteral("RCC_APB1ENR_"), QStringLiteral("LL_APB1_GRP1_PERIPH_"));
        if (periph.endsWith(QLatin1String("EN")))
            periph.chop(2);
        const bool onApb2 = plan->clockReg == QLatin1String("APB2ENR");
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    LL_RCC_ClocksTypeDef clocks;");
        out << QStringLiteral("    /* %1 复用推挽（TX）；RX 浮空输入 */").arg(uartComment(*plan));
        out << QStringLiteral("    LL_%1_EnableClock(LL_%1_PERIPH_%2);").arg(gpioBus, plan->port);
        out << QStringLiteral("    LL_%1_EnableClock(%2);")
                   .arg(onApb2 ? QStringLiteral("APB2_GRP1") : QStringLiteral("APB1_GRP1"), periph);
        out << QStringLiteral("    LL_GPIO_SetPinMode(%1, LL_GPIO_PIN_%2, LL_GPIO_MODE_ALTERNATE);")
                   .arg(plan->port).arg(plan->txPin);
        out << QStringLiteral("    LL_GPIO_SetPinOutputType(%1, LL_GPIO_PIN_%2, LL_GPIO_OUTPUT_PUSHPULL);")
                   .arg(plan->port).arg(plan->txPin);
        out << QStringLiteral("    LL_GPIO_SetPinSpeed(%1, LL_GPIO_PIN_%2, LL_GPIO_SPEED_FREQ_HIGH);")
                   .arg(plan->port).arg(plan->txPin);
        if (isF4) {
            // F4 的 AF 矩阵：USART1/2/3 都在 AF7，TX/RX 都要挂上（实盘踩过 RX 漏配）
            out << QStringLiteral("    LL_GPIO_SetAFPin_0_7(%1, LL_GPIO_PIN_%2, LL_GPIO_AF_7);")
                       .arg(plan->port).arg(plan->txPin);
            out << QStringLiteral("    LL_GPIO_SetPinMode(%1, LL_GPIO_PIN_%2, LL_GPIO_MODE_ALTERNATE);")
                       .arg(plan->port).arg(plan->rxPin);
            out << QStringLiteral("    LL_GPIO_SetAFPin_0_7(%1, LL_GPIO_PIN_%2, LL_GPIO_AF_7);")
                       .arg(plan->port).arg(plan->rxPin);
        } else {
            out << QStringLiteral("    LL_GPIO_SetPinMode(%1, LL_GPIO_PIN_%2, LL_GPIO_MODE_FLOATING);")
                       .arg(plan->port).arg(plan->rxPin);
        }
        out << QStringLiteral("    LL_USART_SetTransferDirection(%1, LL_USART_DIRECTION_TX_RX);")
                   .arg(plan->name);
        if (isF4) {
            out << QStringLiteral("    /* F4 支持 8/16 倍过采样：四参 SetBaudRate 直接收过采样档 */");
            out << QStringLiteral("    /* 波特率按该串口所在总线时钟算：USART1 在 APB2，USART2/3 在 APB1 */");
            out << QStringLiteral("    LL_RCC_GetSystemClocksFreq(&clocks);");
            out << QStringLiteral("    LL_USART_SetBaudRate(%1, clocks.%2_Frequency, LL_USART_OVERSAMPLING_16, 115200u);")
                       .arg(plan->name, onApb2 ? QStringLiteral("PCLK2") : QStringLiteral("PCLK1"));
        } else {
            out << QStringLiteral("    /* F1 的 CMSIS 头不定义 USART_CR1_OVER8：LL 只支持 16 倍过采样，");
            out << QStringLiteral("     * LL_USART_SetOverSampling 在 F1 上整个编译掉了，直接配波特率 */");
            out << QStringLiteral("    /* 波特率按该串口所在总线时钟算：USART1 在 APB2，USART2/3 在 APB1 */");
            out << QStringLiteral("    LL_RCC_GetSystemClocksFreq(&clocks);");
            out << QStringLiteral("    LL_USART_SetBaudRate(%1, clocks.%2_Frequency, 115200u);")
                       .arg(plan->name, onApb2 ? QStringLiteral("PCLK2") : QStringLiteral("PCLK1"));
        }
        out << QStringLiteral("    LL_USART_Enable(%1);").arg(plan->name);
        out << QStringLiteral("}");
        out << QString();
    }
    out << commonDelayFn();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, delayLoopLines(hasLed));
    return out.join(kCrLf) + kCrLf;
}

// HAL：句柄初始化 + MspInit 惯例。SysTick_Handler 在这里接 HAL_IncTick
// （HAL_Init 开了 SysTick 中断，不接的话 HAL_Delay 直接卡死）。
// 家族差异（M66）：F4 起 AF 矩阵，串口引脚要给 gpio.Alternate（USART1/2/3 = AF7）。
QString halMainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                      const QString &device, const GenerationRequest &req,
                      const FamilyTraits &fam)
{
    const bool isF4 = fam.key == QLatin1String("f4");
    const bool hasLed = !req.ledPort.isEmpty() && req.ledPort != QLatin1String("-");
    const QString port = req.ledPort.toUpper();
    const int pin = req.ledPin;
    const QString mhz = QString::number(profile.maxClockHz() / 1000000u);
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const Domain::UartPlan *plan = pickUartPlan(plans, req.printfUart);
    const bool uartOff = req.printfUart == QLatin1String("-") || !plan;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— 由 McuPack 生成的最小可跑工程（%2，Cube HAL 模板）")
               .arg(req.cpp ? QStringLiteral("cpp") : QStringLiteral("c"), device);
    if (uartOff) {
        out << QStringLiteral(" * 行为：%1 MHz 主频（printf 输出已关闭）%2")
                   .arg(mhz, hasLed ? QStringLiteral(" + HAL_Delay 点灯循环") : QStringLiteral(""));
    } else {
        out << QStringLiteral(" * 行为：%1 MHz 主频 + %2 115200 打印一行%3")
                   .arg(mhz, plan->name,
                        hasLed ? QStringLiteral(" + HAL_Delay 点灯循环") : QStringLiteral(""));
    }
    out << QStringLiteral(" * printf 仍走 syscalls.c 的寄存器 _write（不依赖 HAL_UART_Transmit）");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#include <stdio.h>");
    out << QString();
    externCBegin(out);
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QStringLiteral("extern void SystemClock_Config(void);");
    out << QStringLiteral("extern volatile unsigned char g_mcupack_clock_failed;");
    externCEnd(out);
    out << QString();
    if (hasLed) {
        out << QStringLiteral("#define LED_PORT  GPIO%1").arg(port);
        out << QStringLiteral("#define LED_PIN   GPIO_PIN_%1").arg(pin);
        out << QStringLiteral("#define LED_ON    %1").arg(req.ledActiveLow ? QStringLiteral("GPIO_PIN_RESET")
                                                                            : QStringLiteral("GPIO_PIN_SET"));
        out << QStringLiteral("#define LED_OFF   %1").arg(req.ledActiveLow ? QStringLiteral("GPIO_PIN_SET")
                                                                              : QStringLiteral("GPIO_PIN_RESET"));
        out << QString();
        out << QStringLiteral("static void led_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio = {0};");
        out << QStringLiteral("    __HAL_RCC_GPIO%1_CLK_ENABLE();").arg(port);
        out << QStringLiteral("    gpio.Pin = GPIO_PIN_%1;").arg(pin);
        out << QStringLiteral("    gpio.Mode = GPIO_MODE_OUTPUT_PP;");
        out << QStringLiteral("    gpio.Speed = GPIO_SPEED_FREQ_LOW;");
        out << QStringLiteral("    HAL_GPIO_Init(LED_PORT, &gpio);");
        out << QStringLiteral("    HAL_GPIO_WritePin(LED_PORT, LED_PIN, LED_OFF);");
        out << QStringLiteral("}");
        out << QString();
        out << QStringLiteral("static void led_toggle(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    HAL_GPIO_TogglePin(LED_PORT, LED_PIN);");
        out << QStringLiteral("}");
        out << QString();
    }
    if (!uartOff) {
        out << QStringLiteral("static void uart_init(void)");
        out << QStringLiteral("{");
        out << QStringLiteral("    GPIO_InitTypeDef gpio = {0};");
        out << QStringLiteral("    UART_HandleTypeDef huart = {0};");
        out << QStringLiteral("    /* %1 复用推挽（TX）；RX 上拉输入 */").arg(uartComment(*plan));
        out << QStringLiteral("    __HAL_RCC_%1_CLK_ENABLE();").arg(plan->port);
        out << QStringLiteral("    __HAL_RCC_%1_CLK_ENABLE();").arg(plan->name);
        out << QStringLiteral("    gpio.Pin = GPIO_PIN_%1;").arg(plan->txPin);
        out << QStringLiteral("    gpio.Mode = GPIO_MODE_AF_PP;");
        out << QStringLiteral("    gpio.Speed = GPIO_SPEED_FREQ_HIGH;");
        if (isF4)
            out << QStringLiteral("    gpio.Alternate = GPIO_AF7_%1;").arg(plan->name);
        out << QStringLiteral("    HAL_GPIO_Init(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    gpio.Pin = GPIO_PIN_%1;").arg(plan->rxPin);
        if (isF4) {
            // F4 的 RX 也走 AF 矩阵（INPUT 模式接不到 USART）
            out << QStringLiteral("    gpio.Mode = GPIO_MODE_AF_PP;");
            out << QStringLiteral("    gpio.Pull = GPIO_PULLUP;");
            out << QStringLiteral("    gpio.Alternate = GPIO_AF7_%1;").arg(plan->name);
        } else {
            out << QStringLiteral("    gpio.Mode = GPIO_MODE_INPUT;");
            out << QStringLiteral("    gpio.Pull = GPIO_PULLUP;");
        }
        out << QStringLiteral("    HAL_GPIO_Init(%1, &gpio);").arg(plan->port);
        out << QStringLiteral("    /* HAL_UART_Init 按实际 PCLK 算 BRR，并回调 HAL_UART_MspInit */");
        out << QStringLiteral("    huart.Instance = %1;").arg(plan->name);
        out << QStringLiteral("    huart.Init.BaudRate = 115200u;");
        out << QStringLiteral("    huart.Init.WordLength = UART_WORDLENGTH_8B;");
        out << QStringLiteral("    huart.Init.StopBits = UART_STOPBITS_1;");
        out << QStringLiteral("    huart.Init.Parity = UART_PARITY_NONE;");
        out << QStringLiteral("    huart.Init.Mode = UART_MODE_TX_RX;");
        out << QStringLiteral("    huart.Init.HwFlowCtl = UART_HWCONTROL_NONE;");
        out << QStringLiteral("    huart.Init.OverSampling = UART_OVERSAMPLING_16;");
        out << QStringLiteral("    if (HAL_UART_Init(&huart) != HAL_OK) {");
        out << QStringLiteral("        /* 初始化失败不应静默继续：printf 会无声丢数据，停机便于 J-Link 定位 */");
        out << QStringLiteral("        for (;;) {}");
        out << QStringLiteral("    }");
        out << QStringLiteral("}");
        out << QString();
    }
    out << QStringLiteral("/* HAL_InitTick 开了 SysTick 中断：不接 HAL_IncTick 的话 HAL_Delay 卡死 */");
    out << QStringLiteral("void SysTick_Handler(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    HAL_IncTick();");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemClock_Config();   /* 先配主频，HAL_Init 的 1 ms tick 按主频算 */");
    out << QStringLiteral("    HAL_Init();");
    if (!uartOff)
        out << QStringLiteral("    uart_init();");
    appendMainBody(out, device, hasLed, port, pin, halLoopLines(hasLed));
    return out.join(kCrLf) + kCrLf;
}

QString splConfSource(const QStringList &extraHeaders)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * stm32f10x_conf.h —— 由 McuPack 生成");
    out << QStringLiteral(" * 基础集 RCC/GPIO/USART + 向导里勾选的外设（v2.46-B 外设导入）：");
    out << QStringLiteral(" * 还要别的外设，把对应的 stm32f10x_xxx.h 加进来并把 .c 放进 src/spl/。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#ifndef __STM32F10X_CONF_H");
    out << QStringLiteral("#define __STM32F10X_CONF_H");
    out << QString();
    out << QStringLiteral("#include \"stm32f10x_rcc.h\"");
    out << QStringLiteral("#include \"stm32f10x_gpio.h\"");
    out << QStringLiteral("#include \"stm32f10x_usart.h\"");
    for (const QString &h : extraHeaders)
        out << QStringLiteral("#include \"%1\"").arg(h);
    out << QString();
    out << QStringLiteral("#ifdef  USE_FULL_ASSERT");
    out << QStringLiteral("void assert_failed(uint8_t *file, uint32_t line);");
    out << QStringLiteral("#define assert_param(expr) ((expr) ? (void)0 : assert_failed((uint8_t *)__FILE__, __LINE__))");
    out << QStringLiteral("#else");
    out << QStringLiteral("#define assert_param(expr) ((void)0)");
    out << QStringLiteral("#endif");
    out << QString();
    out << QStringLiteral("#endif /* __STM32F10X_CONF_H */");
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
// M68-②：同一份头再给出分区表类型（boot/app 共享）——常量定义在 src/partitions.c，
// 落 .partition_table 段；boot 的跳转样板按它找 App 分区。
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
        // 与校验器/ld 构建同口径：activeImage 匹配不区分大小写
        if (p.name.compare(layout.activeImage, Qt::CaseInsensitive) == 0)
            active = upper;
    }
    out << QString();
    out << QStringLiteral("/* 启动镜像所在分区：链接脚本的全部代码段（.text/.rodata/拷贝表）落在这里 */");
    if (!active.isEmpty())
        out << QStringLiteral("#define MCUPACK_ACTIVE_IMAGE_%1 1").arg(active);
    out << QString();
    // M68-②：分区表（编译期常量，boot/app 共享同一份）。name[24] 而不是 16——
    // 校验器允许 16 字符名，C 字符串还要留 NUL。
    out << QStringLiteral("/* ---- 分区表（M68）：常量定义在 src/partitions.c，落 .partition_table 段 ---- */");
    out << QStringLiteral("#define MCUPACK_PARTITION_MAGIC      0x4D505442u  /* \"MPTB\" */");
    out << QStringLiteral("#define MCUPACK_PARTITION_VERSION    1u");
    out << QStringLiteral("#define MCUPACK_PARTITION_KIND_BOOT  0u");
    out << QStringLiteral("#define MCUPACK_PARTITION_KIND_APP   1u");
    out << QStringLiteral("#define MCUPACK_PARTITION_KIND_PARAM 2u");
    out << QString();
    out << QStringLiteral("typedef struct {");
    out << QStringLiteral("    uint32_t magic;        /* = MCUPACK_PARTITION_MAGIC */");
    out << QStringLiteral("    char     name[24];     /* 分区名（大写，NUL 结尾） */");
    out << QStringLiteral("    uint32_t kind;         /* KIND_BOOT / KIND_APP / KIND_PARAM */");
    out << QStringLiteral("    uint32_t start;");
    out << QStringLiteral("    uint32_t size;");
    out << QStringLiteral("} mcupack_partition_t;");
    out << QString();
    out << QStringLiteral("typedef struct {");
    out << QStringLiteral("    uint32_t magic;");
    out << QStringLiteral("    uint32_t version;");
    out << QStringLiteral("    uint32_t count;");
    out << QStringLiteral("    mcupack_partition_t entries[%1];").arg(layout.partitions.size());
    out << QStringLiteral("} mcupack_partition_table_t;");
    out << QString();
    out << QStringLiteral("extern const mcupack_partition_table_t mcupack_partition_table;");
    out << QString();
    // M49：下面的函数定义在 .c 侧（partitions.c / partition_store.c）——C++ TU
    // include 本头时保住 C 链接；C TU 零影响。
    out << QStringLiteral("#ifdef __cplusplus");
    out << QStringLiteral("extern \"C\" {");
    out << QStringLiteral("#endif");
    // M68-③：运行期活动镜像表——有参数区才出。只覆盖「启动哪个 App」；
    // 分区几何仍是编译期事实（上面的宏 + .partition_table），改几何必须同时
    // 重烧 boot/app，把几何放进参数区只会引入第三份会漂移的事实。
    const Domain::MemoryPartition *param = nullptr;
    for (const Domain::MemoryPartition &p : layout.partitions) {
        if (p.kind == Domain::PartitionKind::Param) {
            param = &p;
            break;
        }
    }
    if (param) {
        const QString paramUpper = Domain::PartitionLayoutValidator::regionName(param->name);
        out << QStringLiteral("/* ---- 运行期活动镜像表（M68-③）：存参数区，双槽冗余防写表断电 ---- */");
        out << QStringLiteral("#define MCUPACK_RT_MAGIC       0x4D505452u  /* \"MPTR\" */");
        out << QStringLiteral("#define MCUPACK_RT_VERSION     2u");
        out << QStringLiteral("#define MCUPACK_RT_SLOT_COUNT  2u");
        out << QStringLiteral("/* 未确认启动上限（M70-⑤ 设备侧回滚）：attempts 连续涨到这个值，");
        out << QStringLiteral(" * boot 判该镜像起不来，自动切另一 App 槽。App 稳定后调");
        out << QStringLiteral(" * mcupack_rt_confirm() 清零。 */");
        out << QStringLiteral("#define MCUPACK_RT_MAX_ATTEMPTS 3u");
        out << QStringLiteral("/* 槽间距 = 擦除单元（每槽独占一页，擦一槽不伤邻槽）：");
        out << QStringLiteral(" * F1 高密度/互联/XL 页 2KB，其余 1KB */");
        out << QStringLiteral("#if defined(STM32F10X_HD) || defined(STM32F10X_XL) || defined(STM32F10X_CL)");
        out << QStringLiteral("#define MCUPACK_RT_SLOT_SIZE 2048u");
        out << QStringLiteral("#else");
        out << QStringLiteral("#define MCUPACK_RT_SLOT_SIZE 1024u");
        out << QStringLiteral("#endif");
        out << QStringLiteral("#define MCUPACK_RT_BASE MCUPACK_REGION_%1_BASE").arg(paramUpper);
        out << QString();
        out << QStringLiteral("#include <stddef.h>   /* offsetof（MCUPACK_RT_CRC_LEN 语义对照） */");
        out << QStringLiteral("typedef struct {");
        out << QStringLiteral("    uint32_t magic;      /* = MCUPACK_RT_MAGIC */");
        out << QStringLiteral("    uint32_t version;    /* = MCUPACK_RT_VERSION */");
        out << QStringLiteral("    uint32_t seq;        /* 单调递增；比较用带符号差（防回绕） */");
        out << QStringLiteral("    char     active[24]; /* 活动 App 分区名（大写，NUL 结尾） */");
        out << QStringLiteral("    uint32_t attempts;   /* 未确认启动计数（M70-⑤）：boot 复位时 +1，");
        out << QStringLiteral("                          * App confirm 清零；到 MAX_ATTEMPTS 判死回退 */");
        out << QStringLiteral("    uint32_t crc;        /* CRC-32（反射 poly 0xEDB88320），覆盖前 40 字节 */");
        out << QStringLiteral("} mcupack_rt_record_t;");
        out << QStringLiteral("#define MCUPACK_RT_CRC_LEN 40u  /* magic+version+seq+active+attempts，crc 前 */");
        out << QString();
        out << QStringLiteral("/* 读：双槽过 magic/version/CRC 三关取 seq 最大者；全无效返回 -1 */");
        out << QStringLiteral("int mcupack_rt_load(mcupack_rt_record_t *out);");
        out << QStringLiteral("/* 写：只写最旧槽（断电只伤旧槽），erase→program→读回比对；成功 0。");
        out << QStringLiteral(" * 写入 attempts = 0（切换即确认新槽从零计数）。写路径全程关中断。 */");
        out << QStringLiteral("int mcupack_rt_save(const char *active_name);");
        out << QStringLiteral("/* 未确认启动计数 +1（M70-⑤）：boot 在跳转未确认镜像前调用。");
        out << QStringLiteral(" * 无表/写失败返回 -1（不影响本次跳转决策）。 */");
        out << QStringLiteral("int mcupack_rt_bump_attempts(void);");
        out << QStringLiteral("/* 未确认启动是否已达上限（M70-⑤ 判死判定）：最新有效表记录的");
        out << QStringLiteral(" * attempts >= MCUPACK_RT_MAX_ATTEMPTS 返回 1；无表/未达返回 0。 */");
        out << QStringLiteral("int mcupack_rt_attempts_ge_limit(void);");
        out << QStringLiteral("/* App 自报告（M70-⑤）：把本镜像（MCUPACK_SLOT_NAME 编译期注入）写回表、");
        out << QStringLiteral(" * attempts 清零——跑稳了就确认。已是 active 且 attempts=0 时幂等不写");
        out << QStringLiteral(" * （零 Flash 磨损）。未定义 MCUPACK_SLOT_NAME 时返回 -1。 */");
        out << QStringLiteral("int mcupack_rt_confirm(void);");
        out << QStringLiteral("/* App 侧切镜像（M70-⑤）：校验目标名在分区表命中 APP 类型后写表");
        out << QStringLiteral(" * （attempts=0）。成功 0 后由业务择机 NVIC_SystemReset()——boot 复位后");
        out << QStringLiteral(" * 按表跳新镜像。名字不命中/无表/写失败返回 -1，不复位。 */");
        out << QStringLiteral("int mcupack_rt_switch_to(const char *app_name);");
        out << QStringLiteral("/* Flash 擦/写钩子：默认 weak 返回 -1（load 只读可用，save 不可用）；");
        out << QStringLiteral(" * 家族驱动给强符号覆盖（F1 见 src/partition_flash_f1.c） */");
        out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size);");
        out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len);");
        out << QStringLiteral("#ifdef __cplusplus");
        out << QStringLiteral("}");
        out << QStringLiteral("#endif");
        out << QString();
    }
    out << QStringLiteral("#endif /* MCUPACK_PARTITIONS_H */");
    return out.join(kCrLf) + kCrLf;
}

// M68-②：分区表常量定义（src/partitions.c）。used 防优化掉（boot 靠它找 App），
// section(".partition_table") 由链接脚本 KEEP 收进 ROM。
QString partitionsTableSource(const Domain::PartitionLayout &layout)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partitions.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * 分区表常量：boot/app 共享同一份事实（头在 src/partitions.h）。");
    out << QStringLiteral(" * 运行期「启动哪个 App」的切换表在参数区（M68-③，src/partition_store.c）——");
    out << QStringLiteral(" * 这里的几何仍是唯一事实，运行期表只覆盖活动镜像选择。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("const mcupack_partition_table_t mcupack_partition_table");
    out << QStringLiteral("    __attribute__((used, section(\".partition_table\"))) = {");
    out << QStringLiteral("    MCUPACK_PARTITION_MAGIC,");
    out << QStringLiteral("    MCUPACK_PARTITION_VERSION,");
    out << QStringLiteral("    %1u,").arg(layout.partitions.size());
    out << QStringLiteral("    {");
    for (const Domain::MemoryPartition &p : layout.partitions) {
        const QString upper = Domain::PartitionLayoutValidator::regionName(p.name);
        QString kind;
        if (p.kind == Domain::PartitionKind::Boot)
            kind = QStringLiteral("MCUPACK_PARTITION_KIND_BOOT");
        else if (p.kind == Domain::PartitionKind::Param)
            kind = QStringLiteral("MCUPACK_PARTITION_KIND_PARAM");
        else
            kind = QStringLiteral("MCUPACK_PARTITION_KIND_APP");
        const QString base = QString::number(p.start, 16).toUpper().rightJustified(8, QLatin1Char('0'));
        const QString size = QString::number(p.size, 16).toUpper().rightJustified(8, QLatin1Char('0'));
        out << QStringLiteral("        { MCUPACK_PARTITION_MAGIC, \"%1\", %2, 0x%3u, 0x%4u },")
                   .arg(upper, kind, base, size);
    }
    out << QStringLiteral("    }");
    out << QStringLiteral("};");
    return out.join(kCrLf) + kCrLf;
}

// M68-②：boot 跳转样板（启动镜像 = Boot 分区时替换常规 main.c）。
// 关中断 → 分区表找活动 App → 校验初始 SP / Reset 向量 → boot_deinit 清硬件
// （停 SysTick/NVIC 全关/RCC 外设时钟全清/时钟树回复位，M70-④⑨）→ VTOR → 换栈跳转。
// 双 App 的 active 切换与 CRC 校验随 M68-③ 的运行期分区表落地。
QString bootMainSource(const QString &deviceHeader, bool cpp, const QString &familyKey)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * main.%1 —— boot 跳转样板，由 McuPack 生成（M68-②），请勿手改")
               .arg(cpp ? QStringLiteral("cpp") : QStringLiteral("c"));
    out << QStringLiteral(" * 启动镜像 = Boot 分区：复位后从分区表找 App，校验向量表基本合法性");
    out << QStringLiteral(" * 后跳过去。校验不过停在 boot_fail（WFI 死循环，调试器可在此断住）。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("static void boot_fail(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 无 App/向量校验不过：停在 boot。表记录 CRC 已在 rt_load 把关。 */");
    out << QStringLiteral("    for (;;)");
    out << QStringLiteral("        __WFI();");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* M70-④⑨：跳转前把 boot 开过的一切收干净——app 必须拿到「复位等价」状态，");
    out << QStringLiteral(" * 否则外设时钟/中断使能残留会让 app 一开中断就炸。");
    out << QStringLiteral(" * 寄存器名按家族条件化（D16）：F1 的 AHBENR / F4 的 AHB1/2/3ENR。");
    out << QStringLiteral(" * F4 的完整时钟树复位仍待专项真机验证（PLLI2S/PLLSAI 等）。 */");
    out << QStringLiteral("static void boot_deinit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 1. 停系统滴答：不停的话 SysTick 会打进 app 的启动早期 */");
    out << QStringLiteral("    SysTick->CTRL = 0u;");
    out << QStringLiteral("    SysTick->LOAD = 0u;");
    out << QStringLiteral("    SysTick->VAL  = 0u;");
    out << QString();
    out << QStringLiteral("    /* 2. NVIC 全 8 组：先关断再清 pending（关了使能 pending 仍会挂着） */");
    out << QStringLiteral("    for (uint32_t i = 0u; i < 8u; ++i) {");
    out << QStringLiteral("        NVIC->ICER[i] = 0xFFFFFFFFu;");
    out << QStringLiteral("        NVIC->ICPR[i] = 0xFFFFFFFFu;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 3. 外设时钟使能全清：时钟一关，外设寄存器整体回复位态——里面");
    out << QStringLiteral("     * 挂着的 TXEIE/RXNEIE 等中断使能随寄存器一起消失，");
    out << QStringLiteral("     * app 重新开时钟时拿到的是干净外设 */");
    out << QStringLiteral("    RCC->APB1ENR = 0u;");
    out << QStringLiteral("    RCC->APB2ENR = 0u;");
    if (familyKey == QLatin1String("f4")) {
        // D16：F4 没有 AHBENR（F1 才有），外设时钟分 AHB1/2/3 三条。
        // 注意 F4 的时钟树复位（PLLI2S/PLLSAI 等）仍需专项真机验证，这里只纠正
        // 「生成即编不过」的寄存器名——F4 分区工程此前会卡在 RCC->AHBENR 未定义。
        out << QStringLiteral("    RCC->AHB1ENR = 0u;");
        out << QStringLiteral("    RCC->AHB2ENR = 0u;");
        out << QStringLiteral("    RCC->AHB3ENR = 0u;");
    } else {
        out << QStringLiteral("    RCC->AHBENR  = 0u;");
    }
    out << QString();
    out << QStringLiteral("    /* 4. 时钟树回复位态（与实跑验证的参考工程序列对齐）：");
    out << QStringLiteral("     * 先显式开 HSI 等就绪（不假设 boot 用户代码没关它），切回 HSI 等");
    out << QStringLiteral("     * SWS 落下，再关 PLL/HSE（PLL 必须在 SW != PLL 时才能关）；");
    out << QStringLiteral("     * 预分频随 CFGR=0 复位——app 的 SystemInit 按自己的节奏重新配 */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSION;");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_HSIRDY) == 0u)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    RCC->CFGR = 0u;");
    out << QStringLiteral("    while ((RCC->CFGR & RCC_CFGR_SWS) != 0u)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    RCC->CR &= (uint32_t)~(RCC_CR_HSEON | RCC_CR_CSSON | RCC_CR_PLLON);");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_HSERDY) != 0u)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_PLLRDY) != 0u)");
    out << QStringLiteral("        ;");
    out << QString();
    out << QStringLiteral("    /* 5. Flash 等待周期回 0（HSI 8M 对应零等待），预取保持 */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0 | FLASH_ACR_PRFTBE;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int main(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __disable_irq();");
    out << QString();
    out << QStringLiteral("    /* 取活动 App：运行期表指定的优先（M68-③，参数区双槽+CRC）；");
    out << QStringLiteral("     * 无表/名字不命中回落第一个 App（编译期事实） */");
    out << QStringLiteral("    const mcupack_partition_t *app = 0;");
    out << QStringLiteral("    const char *wanted = 0;");
    out << QStringLiteral("#ifdef MCUPACK_RT_BASE");
    out << QStringLiteral("    {");
    out << QStringLiteral("        mcupack_rt_record_t rt;");
    out << QStringLiteral("        if (mcupack_rt_load(&rt) == 0)");
    out << QStringLiteral("            wanted = rt.active;");
    out << QStringLiteral("    }");
    out << QStringLiteral("#endif");
    out << QStringLiteral("    if (wanted != 0) {");
    out << QStringLiteral("        for (uint32_t i = 0u; i < mcupack_partition_table.count; ++i) {");
    out << QStringLiteral("            const mcupack_partition_t *p = &mcupack_partition_table.entries[i];");
    out << QStringLiteral("            if (p->kind != MCUPACK_PARTITION_KIND_APP)");
    out << QStringLiteral("                continue;");
    out << QStringLiteral("            uint32_t j = 0u;");
    out << QStringLiteral("            while (p->name[j] != '\\0' && p->name[j] == wanted[j])");
    out << QStringLiteral("                ++j;");
    out << QStringLiteral("            if (p->name[j] == '\\0' && wanted[j] == '\\0') {");
    out << QStringLiteral("                app = p;");
    out << QStringLiteral("                break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* M70-⑤ 设备侧回滚安全网：表指定的镜像连续 MAX_ATTEMPTS 次启动");
    out << QStringLiteral("     * 没被 confirm（新镜像启动即挂死/复位循环）→ 判死，自动切另一 App");
    out << QStringLiteral("     * 槽。attempts < 上限则先 +1 再跳（本次也是未确认启动）。已确认");
    out << QStringLiteral("     * 镜像（attempts=0）零写表——正常运行零 Flash 磨损。单 App 无处");
    out << QStringLiteral("     * 可退时表不动（回退只会原地打转，白磨损）。 */");
    out << QStringLiteral("#ifdef MCUPACK_RT_BASE");
    out << QStringLiteral("    if (app != 0) {");
    out << QStringLiteral("        if (mcupack_rt_attempts_ge_limit()) {");
    out << QStringLiteral("            const mcupack_partition_t *other = 0;");
    out << QStringLiteral("            for (uint32_t i = 0u; i < mcupack_partition_table.count; ++i) {");
    out << QStringLiteral("                const mcupack_partition_t *p = &mcupack_partition_table.entries[i];");
    out << QStringLiteral("                if (p->kind != MCUPACK_PARTITION_KIND_APP || p == app)");
    out << QStringLiteral("                    continue;");
    out << QStringLiteral("                other = p;");
    out << QStringLiteral("                break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("            if (other != 0) {");
    out << QStringLiteral("                if (mcupack_rt_save(other->name) == 0) {");
    out << QStringLiteral("                    app = other;   /* 判死回退：改跳备用槽 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                /* 写表失败：表可能坏，跳当前槽（编译期兜底逻辑在上） */");
    out << QStringLiteral("            }");
    out << QStringLiteral("        } else {");
    out << QStringLiteral("            mcupack_rt_bump_attempts();");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("#endif");
    out << QStringLiteral("    if (app == 0) {");
    out << QStringLiteral("        for (uint32_t i = 0u; i < mcupack_partition_table.count; ++i) {");
    out << QStringLiteral("            if (mcupack_partition_table.entries[i].kind == MCUPACK_PARTITION_KIND_APP) {");
    out << QStringLiteral("                app = &mcupack_partition_table.entries[i];");
    out << QStringLiteral("                break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (app == 0)");
    out << QStringLiteral("        boot_fail();");
    out << QString();
    out << QStringLiteral("    /* 向量表基本合法性：[0] 初始 SP（非 0、8 字节对齐），[1] Reset（Thumb 位、");
    out << QStringLiteral("     * 落在本分区内）。表记录的 CRC 在 rt_load 里已把关。 */");
    out << QStringLiteral("    const uint32_t *vt = (const uint32_t *)(uintptr_t)app->start;");
    out << QStringLiteral("    const uint32_t sp = vt[0];");
    out << QStringLiteral("    const uint32_t pc = vt[1];");
    out << QStringLiteral("    if (sp == 0u || (sp & 7u) != 0u)");
    out << QStringLiteral("        boot_fail();");
    out << QStringLiteral("    if ((pc & 1u) != 1u || pc < app->start || pc >= app->start + app->size)");
    out << QStringLiteral("        boot_fail();");
    out << QString();
    out << QStringLiteral("    /* 校验已过：清理硬件 → 换栈换向量表 → 跳。清理必须在换栈前，");
    out << QStringLiteral("     * 换栈后本函数再用栈就炸了。清理序列见 boot_deinit（序列与实跑验证的");
    out << QStringLiteral("     * 参考工程对齐：FAULTMASK 清零 + CONTROL=0 切回 MSP + PRIMASK 开）。 */");
    out << QStringLiteral("    boot_deinit();");
    out << QStringLiteral("    __set_FAULTMASK(0);  /* 故障掩码复位态：app 自己控制 */");
    out << QStringLiteral("    __set_CONTROL(0);    /* 用 MSP（boot 里用过 PSP 也能安全切回） */");
    out << QStringLiteral("    __enable_irq();   /* PRIMASK 恢复复位态：app 启动代码不会替 boot 开中断 */");
    out << QStringLiteral("    __set_MSP(sp);");
    out << QStringLiteral("    SCB->VTOR = app->start;");
    out << QStringLiteral("    __DSB();");
    out << QStringLiteral("    __ISB();");
    out << QStringLiteral("    ((void (*)(void))(uintptr_t)pc)();");
    out << QString();
    out << QStringLiteral("    boot_fail();   /* 不应到达 */");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// M68-③：运行期活动镜像表的读/写实现（src/partition_store.c，家族中立）。
// 双槽在参数区：读 = magic+version+CRC 三关 + seq 带符号差取最新；写 = 永远只写
// 「最旧」槽（最新有效槽永不动），写一半断电只伤旧槽，boot 下次复位仍读到旧表。
// 擦/写本体走 mcupack_partition_flash_erase/program 钩子（weak 默认 -1，F1 有驱动）。
QString partitionStoreSource()
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_store.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * 运行期活动镜像表（M68-③）：参数区双槽冗余，防「写表写一半断电」变砖。");
    out << QStringLiteral(" * 记录类型与槽布局见 partitions.h；本文件不碰任何器件寄存器——");
    out << QStringLiteral(" * Flash 擦/写走弱符号钩子，家族驱动（F1 见 partition_flash_f1.c）覆盖。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("/* CRC-32（反射 poly 0xEDB88320）：无表逐位实现——48 字节记录不值得");
    out << QStringLiteral(" * 搬 256 项表进来，boot 启动时 384 次迭代无感。 */");
    out << QStringLiteral("static uint32_t rt_crc32(const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t crc = 0xFFFFFFFFu;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; ++i) {");
    out << QStringLiteral("        crc ^= data[i];");
    out << QStringLiteral("        for (int bit = 0; bit < 8; ++bit)");
    out << QStringLiteral("            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return crc ^ 0xFFFFFFFFu;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static uint32_t rt_slot_addr(uint32_t slot)");
    out << QStringLiteral("{");
    out << QStringLiteral("    return MCUPACK_RT_BASE + slot * MCUPACK_RT_SLOT_SIZE;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 最新有效槽的下标；全无效（空片/全坏）返回 -1 */");
    out << QStringLiteral("static int rt_best_slot(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    int best = -1;");
    out << QStringLiteral("    uint32_t bestSeq = 0u;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < MCUPACK_RT_SLOT_COUNT; ++i) {");
    out << QStringLiteral("        const mcupack_rt_record_t *r =");
    out << QStringLiteral("            (const mcupack_rt_record_t *)(uintptr_t)rt_slot_addr(i);");
    out << QStringLiteral("        if (r->magic != MCUPACK_RT_MAGIC || r->version != MCUPACK_RT_VERSION)");
    out << QStringLiteral("            continue;   /* 空槽（0xFF）或异版本记录 */");
    out << QStringLiteral("        if (rt_crc32((const uint8_t *)r, MCUPACK_RT_CRC_LEN) != r->crc)");
    out << QStringLiteral("            continue;   /* 写一半断电/位翻转：这个槽不可信 */");
    out << QStringLiteral("        /* 带符号差比较 seq：回绕时（0xFFFFFFFF→0）仍能分出新旧 */");
    out << QStringLiteral("        if (best < 0 || (int32_t)(r->seq - bestSeq) > 0) {");
    out << QStringLiteral("            best = (int)i;");
    out << QStringLiteral("            bestSeq = r->seq;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return best;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_load(mcupack_rt_record_t *out)");
    out << QStringLiteral("{");
    out << QStringLiteral("    const int best = rt_best_slot();");
    out << QStringLiteral("    if (best < 0)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    *out = *(const mcupack_rt_record_t *)(uintptr_t)rt_slot_addr((uint32_t)best);");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 统一写路径（M70-⑤）：active 名 + attempts 拼记录、erase→program→读回比对。");
    out << QStringLiteral(" * 全程 PRIMASK 保存/恢复式关中断——boot 调用时本就关着（重复关无害），");
    out << QStringLiteral(" * App 调用时擦写期间不进中断（代码同 bank 取指 stall 由硬件保证，");
    out << QStringLiteral(" * 中断若放进来，handler 取指同样 stall 拉长写时序窗口）。");
    out << QStringLiteral(" * 本文件不 include 器件头（家族无关），PRIMASK 走 Cortex-M 通用内联汇编。 */");
    out << QStringLiteral("static uint32_t rt_primask_get(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t v;");
    out << QStringLiteral("    __asm volatile (\"mrs %0, primask\" : \"=r\"(v));");
    out << QStringLiteral("    return v;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_irq_off(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __asm volatile (\"cpsid i\" ::: \"memory\");");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_irq_on(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __asm volatile (\"cpsie i\" ::: \"memory\");");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static int rt_write(const char *active_name, uint32_t attempts)");
    out << QStringLiteral("{");
    out << QStringLiteral("    const int best = rt_best_slot();");
    out << QStringLiteral("    /* 目标槽 = 最新有效槽的另一块（都无效 → 槽 0）。最新槽永不动：");
    out << QStringLiteral("     * 写一半断电只伤旧槽，boot 下次复位仍读得到旧表。 */");
    out << QStringLiteral("    const uint32_t target = (best >= 0) ? ((uint32_t)best ^ 1u) : 0u;");
    out << QStringLiteral("    const uint32_t seq = (best >= 0)");
    out << QStringLiteral("        ? ((const mcupack_rt_record_t *)(uintptr_t)rt_slot_addr((uint32_t)best))->seq + 1u");
    out << QStringLiteral("        : 1u;");
    out << QString();
    out << QStringLiteral("    mcupack_rt_record_t rec;");
    out << QStringLiteral("    rec.magic = MCUPACK_RT_MAGIC;");
    out << QStringLiteral("    rec.version = MCUPACK_RT_VERSION;");
    out << QStringLiteral("    rec.seq = seq;");
    out << QStringLiteral("    /* 名字 24 字节：最多 23 字符 + NUL（分区名 ≤16，绰绰有余） */");
    out << QStringLiteral("    uint32_t i = 0u;");
    out << QStringLiteral("    for (; i < 23u && active_name[i] != '\\0'; ++i)");
    out << QStringLiteral("        rec.active[i] = active_name[i];");
    out << QStringLiteral("    for (; i < 24u; ++i)");
    out << QStringLiteral("        rec.active[i] = '\\0';");
    out << QStringLiteral("    rec.attempts = attempts;");
    out << QStringLiteral("    rec.crc = rt_crc32((const uint8_t *)&rec, MCUPACK_RT_CRC_LEN);");
    out << QString();
    out << QStringLiteral("    const uint32_t pm = rt_primask_get();");
    out << QStringLiteral("    rt_irq_off();");
    out << QStringLiteral("    const uint32_t addr = rt_slot_addr(target);");
    out << QStringLiteral("    int rc = mcupack_partition_flash_erase(addr, MCUPACK_RT_SLOT_SIZE);");
    out << QStringLiteral("    if (rc == 0)");
    out << QStringLiteral("        rc = mcupack_partition_flash_program(addr, (const uint8_t *)&rec,");
    out << QStringLiteral("                                             (uint32_t)sizeof(rec));");
    out << QStringLiteral("    if (rc == 0) {");
    out << QStringLiteral("        /* 读回比对：写歪在本次就报出来，不留「下次复位才发现」的哑弹 */");
    out << QStringLiteral("        const uint8_t *w = (const uint8_t *)&rec;");
    out << QStringLiteral("        const uint8_t *r = (const uint8_t *)(uintptr_t)addr;");
    out << QStringLiteral("        for (uint32_t j = 0u; j < sizeof(rec); ++j) {");
    out << QStringLiteral("            if (w[j] != r[j]) {");
    out << QStringLiteral("                rc = -1;");
    out << QStringLiteral("                break;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (pm == 0u)");
    out << QStringLiteral("        rt_irq_on();   /* 原本开着才恢复；boot 上下文保持关 */");
    out << QStringLiteral("    return rc;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_save(const char *active_name)");
    out << QStringLiteral("{");
    out << QStringLiteral("    return rt_write(active_name, 0u);   /* 切换即确认：新槽从零计数 */");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_bump_attempts(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    mcupack_rt_record_t rt;");
    out << QStringLiteral("    if (mcupack_rt_load(&rt) != 0)");
    out << QStringLiteral("        return -1;   /* 无表：boot 走编译期兜底，不必计数 */");
    out << QStringLiteral("    return rt_write(rt.active, rt.attempts + 1u);");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_attempts_ge_limit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    mcupack_rt_record_t rt;");
    out << QStringLiteral("    if (mcupack_rt_load(&rt) != 0)");
    out << QStringLiteral("        return 0;   /* 无表：无从判死（编译期兜底） */");
    out << QStringLiteral("    return rt.attempts >= MCUPACK_RT_MAX_ATTEMPTS ? 1 : 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_confirm(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("#ifdef MCUPACK_SLOT_NAME");
    out << QStringLiteral("    mcupack_rt_record_t rt;");
    out << QStringLiteral("    if (mcupack_rt_load(&rt) != 0)");
    out << QStringLiteral("        return -1;   /* 无表：无从确认（boot 每次都走编译期兜底，无回滚态） */");
    out << QStringLiteral("    if (rt.attempts == 0u)");
    out << QStringLiteral("        return 0;    /* 已确认：幂等不写，零 Flash 磨损 */");
    out << QStringLiteral("    return rt_write(rt.active, 0u);   /* 只清计数，不换 active */");
    out << QStringLiteral("#else");
    out << QStringLiteral("    return -1;   /* boot/无名镜像调 confirm 无意义 */");
    out << QStringLiteral("#endif");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_rt_switch_to(const char *app_name)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 名字必须命中分区表里的 APP 分区：写进一个不存在的名字，");
    out << QStringLiteral("     * boot 名字不命中会静默回落第一个 App——切换意图悄悄丢失。 */");
    out << QStringLiteral("    int hit = 0;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < mcupack_partition_table.count; ++i) {");
    out << QStringLiteral("        const mcupack_partition_t *p = &mcupack_partition_table.entries[i];");
    out << QStringLiteral("        if (p->kind != MCUPACK_PARTITION_KIND_APP)");
    out << QStringLiteral("            continue;");
    out << QStringLiteral("        uint32_t j = 0u;");
    out << QStringLiteral("        while (p->name[j] != '\\0' && app_name[j] == p->name[j])");
    out << QStringLiteral("            ++j;");
    out << QStringLiteral("        if (p->name[j] == '\\0' && app_name[j] == '\\0') {");
    out << QStringLiteral("            hit = 1;");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (!hit)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    return rt_write(app_name, 0u);");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 弱钩子：没有家族驱动时 save 不可用（返回 -1），load 纯读不受影响 */");
    out << QStringLiteral("__attribute__((weak)) int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)addr;");
    out << QStringLiteral("    (void)size;");
    out << QStringLiteral("    return -1;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("__attribute__((weak)) int mcupack_partition_flash_program(uint32_t addr,");
    out << QStringLiteral("                                                          const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)addr;");
    out << QStringLiteral("    (void)data;");
    out << QStringLiteral("    (void)len;");
    out << QStringLiteral("    return -1;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// M68-③：F1 内置 Flash 驱动（src/partition_flash_f1.c，仅 F1 家族生成）——
// 页擦 + 半字编程，强符号覆盖 partition_store.c 的 weak 钩子。
// F1 页大小：高密度/互联/XL 2KB，其余 1KB（与 partitions.h 的 SLOT_SIZE 同条件，
// 保证「擦一槽不伤邻槽」）。代码与参数区同 bank，擦写期间 CPU 被总线停住，
// 轮询 BSY 的取指会在操作结束后恢复——ST 标准库同款写法。
QString partitionFlashF1Source(const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_f1.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * F1 内置 Flash 驱动（M68-③）：为 partition_store.c 的擦/写钩子供实现。");
    out << QStringLiteral(" * 寄存器结构来自 CMSIS 器件头，位掩码这里自带（器件头不含外设位定义）。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#if defined(STM32F10X_HD) || defined(STM32F10X_XL) || defined(STM32F10X_CL)");
    out << QStringLiteral("#define RT_PAGE_SIZE 2048u");
    out << QStringLiteral("#else");
    out << QStringLiteral("#define RT_PAGE_SIZE 1024u");
    out << QStringLiteral("#endif");
    out << QString();
    out << QStringLiteral("#define RT_FLASH_CR_PG    (1u << 0)");
    out << QStringLiteral("#define RT_FLASH_CR_PER   (1u << 1)");
    out << QStringLiteral("#define RT_FLASH_CR_STRT  (1u << 6)");
    out << QStringLiteral("#define RT_FLASH_CR_LOCK  (1u << 7)");
    out << QStringLiteral("#define RT_FLASH_SR_BSY   (1u << 0)");
    out << QStringLiteral("#define RT_FLASH_SR_PGERR (1u << 2)      /* 编程/校验错误 */");
    out << QStringLiteral("#define RT_FLASH_SR_WRPRTERR (1u << 4) /* 写保护错误 */");
    out << QString();
    // A12：等 BSY 清后读 SR 错误位；出错时清标志并返回负值。
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_FLASH_SR_BSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t sr = FLASH->SR;");
    out << QStringLiteral("    if (sr & (RT_FLASH_SR_PGERR | RT_FLASH_SR_WRPRTERR)) {");
    out << QStringLiteral("        /* 写 1 清标志（F1 SR 错误位 rc_w1） */");
    out << QStringLiteral("        FLASH->SR = sr & (RT_FLASH_SR_PGERR | RT_FLASH_SR_WRPRTERR);");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_FLASH_SR_BSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    if (FLASH->CR & RT_FLASH_CR_LOCK) {");
    out << QStringLiteral("        FLASH->KEYR = 0x45670123u;");
    out << QStringLiteral("        FLASH->KEYR = 0xCDEF89ABu;");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_lock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    FLASH->CR |= RT_FLASH_CR_LOCK;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    /* 擦掉覆盖 [addr, addr+size) 的所有页（页起点向下取整到页边界） */");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    for (uint32_t page = addr - (addr % RT_PAGE_SIZE); page <= last;");
    out << QStringLiteral("         page += RT_PAGE_SIZE) {");
    out << QStringLiteral("        FLASH->CR |= RT_FLASH_CR_PER;");
    out << QStringLiteral("        FLASH->AR = page;");
    out << QStringLiteral("        FLASH->CR |= RT_FLASH_CR_STRT;");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        FLASH->CR &= ~RT_FLASH_CR_PER;");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* A12：擦除失败不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (len == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    if (addr & 1u)");
    out << QStringLiteral("        return -1;   /* F1 只能半字编程 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    FLASH->CR |= RT_FLASH_CR_PG;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += 2u) {");
    out << QStringLiteral("        /* 尾部落单：高字节补 0xFF——对已擦区域写 1 是无操作，安全 */");
    out << QStringLiteral("        const uint16_t half = (uint16_t)data[i]");
    out << QStringLiteral("            | (uint16_t)((i + 1u < len) ? data[i + 1u] : 0xFFu) << 8;");
    out << QStringLiteral("        *(volatile uint16_t *)(uintptr_t)(addr + i) = half;");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            FLASH->CR &= ~RT_FLASH_CR_PG;");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* A12：写保护/校验错不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    FLASH->CR &= ~RT_FLASH_CR_PG;");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

QString cmakeListsSource(const QString &projectName, const QStringList &defines,
                         const QStringList &extraSources, const QStringList &extraIncludeDirs,
                         const QString &slotName, bool cpp, const QString &gccDir)
{
    QStringList out;
    out << QStringLiteral("# 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral("cmake_minimum_required(VERSION 3.20)");
    // L4 实测：QtC kit 默认构建配置不带 CMAKE_TOOLCHAIN_FILE / MCU_GCC_DIR
    // （都是工程内/生成时路径，kit 不可知），而工具链文件必须在 project() 编译器
    // 探测之前生效——否则平台被误判 Windows-GNU，链接规则给 arm-none-eabi-ld
    // 传 PE 专用选项（--major-image-version）导致 CMAKE_C_COMPILER_WORKS 试编译
    // 失败。所以在 project() 之前兜底到生成时写入的工具链路径。
    out << QStringLiteral("if (NOT CMAKE_TOOLCHAIN_FILE)");
    out << QStringLiteral("    if (EXISTS \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake\")");
    out << QStringLiteral("        set(CMAKE_TOOLCHAIN_FILE \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake\"");
    out << QStringLiteral("            CACHE FILEPATH \"McuPack 交叉工具链（工程内自带）\" FORCE)");
    if (!gccDir.isEmpty()) {
        out << QStringLiteral("        if (NOT MCU_GCC_DIR)");
        out << QStringLiteral("            set(MCU_GCC_DIR %1")
                    .arg(cmakeQuotedString(toSlash(gccDir)));
        out << QStringLiteral("                CACHE PATH \"arm-none-eabi 工具链根目录（生成时默认）\" FORCE)");
        out << QStringLiteral("        endif ()");
    }
    out << QStringLiteral("    else ()");
    out << QStringLiteral("        message(FATAL_ERROR \"找不到 cmake/arm-none-eabi.cmake；请用 cmake --preset debug 构建\")");
    out << QStringLiteral("    endif ()");
    out << QStringLiteral("endif ()");
    // M49：C++ 变体开 CXX 语言——startup/syscalls 等生成物仍是 .c（C 编），用户区
    // .cpp 由 g++ 编，链接期 __libc_init_array 跑静态构造（工具链文件已带 C++ 开关）。
    out << QStringLiteral("project(%1 LANGUAGES %2 ASM)")
               .arg(projectName, cpp ? QStringLiteral("C CXX") : QStringLiteral("C"));
    out << QString();
    for (const QString &line : linkerFlagsSelfHealLines())
        out << line;
    out << QString();
    // 用户代码区：右键往 src/user/ 加 .c/.cpp 即自动进编译，不需要手改本文件。
    // CONFIGURE_DEPENDS 让 Ninja 在重跑时重新 glob（新增/删除文件都会被看见）。
    // 生成物（startup/system_clock/syscalls）与 vendor 库仍走显式列表——它们归
    // 生成器管，不归用户管。
    out << QStringLiteral("file(GLOB MCU_USER_SOURCES CONFIGURE_DEPENDS");
    out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/user/*.c)");
    if (cpp) {
        out << QStringLiteral("file(GLOB MCU_USER_CPP_SOURCES CONFIGURE_DEPENDS");
        out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/user/*.cpp)");
    }
    out << QStringLiteral("add_executable(${PROJECT_NAME}");
    out << QStringLiteral("    src/user/%1").arg(cpp ? QStringLiteral("main.cpp")
                                                     : QStringLiteral("main.c"));
    out << QStringLiteral("    src/startup.c");
    out << QStringLiteral("    src/system_clock.c");
    out << QStringLiteral("    src/syscalls.c");
    for (const QString &src : extraSources)
        out << QStringLiteral("    %1").arg(src);
    out << QStringLiteral("    ${MCU_USER_SOURCES}");
    if (cpp)
        out << QStringLiteral("    ${MCU_USER_CPP_SOURCES}");
    out << QStringLiteral(")");
    out << QString();
    // 产物后缀钉成 .elf（ARM 生态惯例，objcopy / gdb / Qt Creator 的
    // BuildTargetInfo 都按它走）。注意：工具链文件里写 CMAKE_EXECUTABLE_SUFFIX
    // 会被 CMake 在 project() 之后清掉（实测），只有 target 属性才作数 ——
    // 这条是 v2.27 审计抓出来的死代码，改成属性后才有真后缀。
    out << QStringLiteral("set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX \".elf\")");
    out << QString();
    out << QStringLiteral("target_include_directories(${PROJECT_NAME} PRIVATE");
    out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/include");
    // M64-②：相对路径拼工程根；绝对路径（盘符或 / 开头）原样透传。
    for (const QString &dir : extraIncludeDirs) {
        if (!isSafeCMakeDir(dir))
            continue;  // A10：注入值丢弃（生成器侧已记 warning）
        const bool absolute = dir.startsWith(QLatin1Char('/'))
                              || (dir.size() > 1 && dir.at(1) == QLatin1Char(':'));
        out << QStringLiteral("    %1").arg(
            absolute ? cmakeQuotedString(dir)
                     : cmakeQuotedString(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/") + dir,
                                         false));
    }
    out << QStringLiteral(")");
    // 器件头靠宏分派（stm32f10x.h 的 STM32F10X_HD）：宏必须来自 pdsc 的 compile@define，
    // 漏了就会报 "Please select first the target STM32F10x device"（实测）
    // v2.61 ⑥：分区工程再带上启动镜像槽名（main.c 的 tick 打印用，#ifdef 兜底）
    // A10：槽名来自分区表（regionName 已归一为标识符），单独校验后走带引号宏；
    // 带引号宏本身含 \"，不能跟用户宏一起过白名单。
    QString slotDefine;
    if (!slotName.isEmpty() && isSafeCMakeDefine(slotName))
        slotDefine = QStringLiteral("MCUPACK_SLOT_NAME=\\\"%1\\\"").arg(slotName);
    if (!defines.isEmpty() || !slotDefine.isEmpty()) {
        out << QString();
        out << QStringLiteral("target_compile_definitions(${PROJECT_NAME} PRIVATE");
        for (const QString &d : defines) {
            if (!isSafeCMakeDefine(d))
                continue;  // A10：只接受安全宏 token
            out << QStringLiteral("    %1").arg(d);
        }
        if (!slotDefine.isEmpty())
            out << QStringLiteral("    %1").arg(slotDefine);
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

// v2.70 L4：构建缓存自愈段 + 链接期静音段——两个 CMakeLists 模板共用，插在
// project() 之后。
// QtC 把 BC 初始 CMake 参数固化在 .qtcreator/CMakeLists.txt.user 里，升级删掉
// preset 的 MCU_LD_SCRIPT 后旧值仍会每次 configure 注回 CMakeCache（sticky），
// toolchain 再把 -T 旧脚本拼进全局链接参数，而旧 ld 已不存在 → ld 报
// "cannot open linker script file ... Invalid argument"。删 CMakeCache 只好
// 一次（重新 configure 又被注回，实测）。根治 = 每次 configure 都把指向
// 不存在文件的 -T 剔除并写回 cache。必须放 project() 之后：toolchain 在
// project() 里加载，MCU_LD_SCRIPT 注入发生在那时。
QStringList ProjectRenderer::rwxSilenceLines()
{
    // L4 实测（删分区验收）：binutils 2.39+ 对裸机固件的 LOAD segment RWX
    // 提示是噪音（startup/向量表段天然读+写+执行），每 target 三条刷屏。
    // GNU ld 2.39 起认识 --no-warn-rwx-segments，按 GCC 版本闸（插件自带
    // gcc-12.3 的 binutils ≥2.39；老 GCC 的 ld 不认识这选项会直接报错）。
    return {
        QStringLiteral("# ---- binutils 2.39+ 的 RWX 段提示对裸机固件是噪音，统一静默 ----"),
        QStringLiteral("if(CMAKE_C_COMPILER_ID STREQUAL \"GNU\" AND CMAKE_C_COMPILER_VERSION "
                       "VERSION_GREATER_EQUAL 12.2)"),
        QStringLiteral("    add_link_options(-Wl,--no-warn-rwx-segments)"),
        QStringLiteral("endif()"),
    };
}

QStringList ProjectRenderer::linkerFlagsSelfHealLines()
{
    QStringList out = {
        QStringLiteral("# ---- McuPack 构建缓存自愈：剔除指向已不存在文件的 -T 链接参数 ----"),
        QStringLiteral("set(_mcupack_flags \"${CMAKE_EXE_LINKER_FLAGS}\")"),
        QStringLiteral("string(REGEX MATCHALL \"-Wl,-T\\\"[^\\\"]+\\\"\" "
                       "_mcupack_ts \"${_mcupack_flags}\")"),
        QStringLiteral("foreach(_t IN LISTS _mcupack_ts)"),
        QStringLiteral("    string(REGEX REPLACE \"^-Wl,-T\\\"|\\\"$\" \"\" _p \"${_t}\")"),
        QStringLiteral("    if(NOT EXISTS \"${_p}\")"),
        QStringLiteral("        string(REPLACE \"${_t}\" \"\" _mcupack_flags "
                       "\"${_mcupack_flags}\")"),
        QStringLiteral("        message(STATUS \"McuPack: 剔除失效链接脚本参数 ${_p}\")"),
        QStringLiteral("    endif()"),
        QStringLiteral("endforeach()"),
        QStringLiteral("if(NOT _mcupack_flags STREQUAL \"${CMAKE_EXE_LINKER_FLAGS}\")"),
        QStringLiteral("    set(CMAKE_EXE_LINKER_FLAGS \"${_mcupack_flags}\" CACHE STRING "
                       "\"\" FORCE)"),
        QStringLiteral("endif()"),
        QStringLiteral("unset(_mcupack_flags)"),
        QStringLiteral("unset(_mcupack_ts)"),
    };
    out << rwxSilenceLines();
    return out;
}

QString ProjectRenderer::ensureRwxSilenceInCMake(const QString &cmakeText, bool *changed)
{
    if (changed)
        *changed = false;
    if (cmakeText.isEmpty()
        || cmakeText.contains(QStringLiteral("--no-warn-rwx-segments")))
        return {};

    // readTextFile 走 QIODevice::Text，盘上 CRLF 读进来已是 LF；出 CRLF 与
    // 生成器惯例一致（同 insertMissingSourcesIntoSingleCMake）。防御式剥掉
    // 行尾 '\r'（上游直接传盘上原文时 split 会留 '\r'，不剥 join 出 \r\r\n）
    QStringList lines;
    for (const QString &raw : cmakeText.split(QLatin1Char('\n')))
        lines << (raw.endsWith(QLatin1Char('\r')) ? raw.left(raw.size() - 1) : raw);
    int anchor = -1;
    bool afterSelfHeal = false;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).trimmed() == QLatin1String("unset(_mcupack_ts)")) {
            anchor = i;
            afterSelfHeal = true;
            break;
        }
    }
    if (anchor < 0) {
        for (int i = 0; i < lines.size(); ++i) {
            if (lines.at(i).startsWith(QLatin1String("project("))) {
                anchor = i;
                break;
            }
        }
    }
    if (anchor < 0)   // 非 McuPack 生成物，不动
        return {};

    QStringList out;
    for (int i = 0; i <= anchor; ++i)
        out << lines.at(i);
    if (!afterSelfHeal)
        out << QString();
    out << rwxSilenceLines();
    if (!afterSelfHeal)
        out << QString();
    for (int i = anchor + 1; i < lines.size(); ++i)
        out << lines.at(i);
    if (changed)
        *changed = true;
    return out.join(kCrLf);
}

// M70-④ / v2.66 泛化：多 target 顶层 CMakeLists——N boot + M app 个可执行目标。
// 结构与单 target 版同源：生成物显式列表、用户区 glob（CONFIGURE_DEPENDS）、
// 后缀钉 .elf（target 属性才作数，见单 target 版注释）、objcopy 后处理。
// 链接脚本不走 preset 的 MCU_LD_SCRIPT（那会把一份 ld 挂到全局链接参数），
// 每个 target 用 target_link_options 挂自己的 ld/<target>.ld。
QVector<MultiTargetSpec> multiTargetSpecs(const Domain::PartitionLayout &layout)
{
    // BOOT/App 分组，各自按起始地址排序（行序/地址序约定，与 UI 一致）
    QVector<QPair<quint32, const Domain::MemoryPartition *>> boots;
    QVector<QPair<quint32, const Domain::MemoryPartition *>> apps;
    for (const Domain::MemoryPartition &p : layout.partitions) {
        if (p.kind == Domain::PartitionKind::Boot)
            boots << qMakePair(p.start, &p);
        else if (p.kind == Domain::PartitionKind::App)
            apps << qMakePair(p.start, &p);
    }
    auto byStart = [](const auto &a, const auto &b) { return a.first < b.first; };
    std::stable_sort(boots.begin(), boots.end(), byStart);
    std::stable_sort(apps.begin(), apps.end(), byStart);

    QVector<MultiTargetSpec> specs;
    for (int i = 0; i < boots.size(); ++i) {
        MultiTargetSpec s;
        s.isBoot = true;
        s.partitionName = boots.at(i).second->name;
        s.slotName = Domain::PartitionLayoutValidator::regionName(s.partitionName);
        s.target = boots.size() == 1 ? QStringLiteral("boot")
                                     : QStringLiteral("boot_%1")
                                           .arg(QLatin1Char('a' + i));
        specs << s;
    }
    for (int i = 0; i < apps.size(); ++i) {
        MultiTargetSpec s;
        s.isBoot = false;
        s.partitionName = apps.at(i).second->name;
        s.slotName = Domain::PartitionLayoutValidator::regionName(s.partitionName);
        s.target = QStringLiteral("app_%1").arg(QLatin1Char('a' + i));
        specs << s;
    }
    return specs;
}

QString cmakeListsMultiTargetSource(const QString &projectName, const QStringList &defines,
                                    const QStringList &extraIncludeDirs,
                                    const QStringList &bootExtraSources,
                                    const QStringList &appExtraSources,
                                    const QVector<MultiTargetSpec> &targets, bool cpp,
                                    const QString &gccDir)
{
    QStringList out;
    out << QStringLiteral("# 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral("# M70-④ 多 target：boot* = 引导（跳转样板 + 运行期表），");
    out << QStringLiteral("# app_* = 同一份应用源码各链一次（分别落在各自 App 槽基址）");
    out << QStringLiteral("cmake_minimum_required(VERSION 3.20)");
    // 与单 target 版同理：工具链 + MCU_GCC_DIR 兜底必须在 project() 之前
    // （kit 默认构建配置两者都不带，探测期平台误判 Windows-GNU 会挂）。
    out << QStringLiteral("if (NOT CMAKE_TOOLCHAIN_FILE)");
    out << QStringLiteral("    if (EXISTS \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake\")");
    out << QStringLiteral("        set(CMAKE_TOOLCHAIN_FILE \"${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake\"");
    out << QStringLiteral("            CACHE FILEPATH \"McuPack 交叉工具链（工程内自带）\" FORCE)");
    if (!gccDir.isEmpty()) {
        out << QStringLiteral("        if (NOT MCU_GCC_DIR)");
        out << QStringLiteral("            set(MCU_GCC_DIR %1")
                    .arg(cmakeQuotedString(toSlash(gccDir)));
        out << QStringLiteral("                CACHE PATH \"arm-none-eabi 工具链根目录（生成时默认）\" FORCE)");
        out << QStringLiteral("        endif ()");
    }
    out << QStringLiteral("    else ()");
    out << QStringLiteral("        message(FATAL_ERROR \"找不到 cmake/arm-none-eabi.cmake；请用 cmake --preset debug 构建\")");
    out << QStringLiteral("    endif ()");
    out << QStringLiteral("endif ()");
    out << QStringLiteral("project(%1 LANGUAGES %2 ASM)")
               .arg(projectName, cpp ? QStringLiteral("C CXX") : QStringLiteral("C"));
    out << QString();
    for (const QString &line : linkerFlagsSelfHealLines())
        out << line;
    out << QString();
    // 用户代码区：boot 只收 src/boot/*.c，app 收 src/app/*.c（a/b 两个目标共用同一份源码，
    // CMake 会各自编译成各自的 .o——改一处代码，两个槽的镜像同步更新）
    out << QStringLiteral("file(GLOB MCU_BOOT_SOURCES CONFIGURE_DEPENDS");
    out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/boot/*.c)");
    out << QStringLiteral("file(GLOB MCU_APP_SOURCES CONFIGURE_DEPENDS");
    out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.c)");
    if (cpp) {
        out << QStringLiteral("file(GLOB MCU_BOOT_CPP_SOURCES CONFIGURE_DEPENDS");
        out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/boot/*.cpp)");
        out << QStringLiteral("file(GLOB MCU_APP_CPP_SOURCES CONFIGURE_DEPENDS");
        out << QStringLiteral("    ${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp)");
    }
    out << QString();
    out << QStringLiteral("set(MCU_SHARED_SOURCES");
    out << QStringLiteral("    src/startup.c");
    out << QStringLiteral("    src/system_clock.c");
    out << QStringLiteral("    src/syscalls.c");
    out << QStringLiteral(")");
    // 主应用 = 第一个 app 目标：输出名 = 工程名（A1：IDE 侧 Run/Debug 的
    // buildKey/产物定位按 <projectName>.elf 找，F5 零适配）；其余保持自己的名字
    QString mainAppTarget;
    for (const MultiTargetSpec &s : targets) {
        if (!s.isBoot) {
            mainAppTarget = s.target;
            break;
        }
    }
    QStringList targetNames;
    for (const MultiTargetSpec &s : targets)
        targetNames << s.target;
    for (const MultiTargetSpec &spec : targets) {
        const QString &t = spec.target;
        const bool isBoot = spec.isBoot;
        // v2.61 ⑥：每 target 一条槽名编译定义（各指各的分区名）——同一份
        // src/app/main.c 编进多个槽，tick 打印带槽名才分得清
        out << QStringLiteral("add_executable(%1").arg(t);
        if (isBoot) {
            out << QStringLiteral("    src/boot/main.%1").arg(cpp ? QStringLiteral("cpp")
                                                                  : QStringLiteral("c"));
            for (const QString &src : bootExtraSources)
                out << QStringLiteral("    %1").arg(src);
            out << QStringLiteral("    ${MCU_BOOT_SOURCES}");
            if (cpp)
                out << QStringLiteral("    ${MCU_BOOT_CPP_SOURCES}");
        } else {
            out << QStringLiteral("    src/app/main.%1").arg(cpp ? QStringLiteral("cpp")
                                                                 : QStringLiteral("c"));
            for (const QString &src : appExtraSources)
                out << QStringLiteral("    %1").arg(src);
            out << QStringLiteral("    ${MCU_APP_SOURCES}");
            if (cpp)
                out << QStringLiteral("    ${MCU_APP_CPP_SOURCES}");
        }
        out << QStringLiteral("    ${MCU_SHARED_SOURCES}");
        out << QStringLiteral(")");
        if (t == mainAppTarget)
            out << QStringLiteral("set_target_properties(%1 PROPERTIES SUFFIX \".elf\" OUTPUT_NAME \"%2\")")
                    .arg(t, projectName);
        else
            out << QStringLiteral("set_target_properties(%1 PROPERTIES SUFFIX \".elf\")").arg(t);
        out << QStringLiteral("target_link_options(%1 PRIVATE -T \"${CMAKE_CURRENT_SOURCE_DIR}/ld/%1.ld\")")
                .arg(t);
        if (!spec.slotName.isEmpty() && isSafeCMakeDefine(spec.slotName)) {
            // CMake 的带引号宏惯用法（\\\" 进 CMake 字面量）：gcc 收到 -DNAME="值"，
            // 宏值带引号，main.c 里 "[" MCUPACK_SLOT_NAME "]" 才是合法字符串拼接
            out << QStringLiteral("target_compile_definitions(%1 PRIVATE MCUPACK_SLOT_NAME=\\\"%2\\\")")
                    .arg(t, spec.slotName);
        }
        out << QString();
    }
    out << QStringLiteral("set(MCU_TARGETS %1)").arg(targetNames.join(QLatin1Char(' ')));
    out << QStringLiteral("foreach(t ${MCU_TARGETS})");
    out << QStringLiteral("    target_include_directories(${t} PRIVATE");
    out << QStringLiteral("        ${CMAKE_CURRENT_SOURCE_DIR}/include");
    for (const QString &dir : extraIncludeDirs) {
        if (!isSafeCMakeDir(dir))
            continue;  // A10：注入值丢弃（生成器侧已记 warning）
        const bool absolute = dir.startsWith(QLatin1Char('/'))
                              || (dir.size() > 1 && dir.at(1) == QLatin1Char(':'));
        out << QStringLiteral("        %1").arg(
            absolute ? cmakeQuotedString(dir)
                     : cmakeQuotedString(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/") + dir,
                                         false));
    }
    out << QStringLiteral("    )");
    if (!defines.isEmpty()) {
        out << QStringLiteral("    target_compile_definitions(${t} PRIVATE");
        for (const QString &d : defines) {
            if (!isSafeCMakeDefine(d))
                continue;  // A10：只接受安全宏 token
            out << QStringLiteral("        %1").arg(d);
        }
        out << QStringLiteral("    )");
    }
    out << QStringLiteral("    add_custom_command(TARGET ${t} POST_BUILD");
    out << QStringLiteral("        COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${t}>");
    // 基名用 TARGET_FILE_BASE_NAME（跟随 OUTPUT_NAME）：app_a 输出名=工程名（A1），
    // hex/bin 与 elf 同名；boot/app_b 保持自己的名字
    out << QStringLiteral("                ${CMAKE_CURRENT_BINARY_DIR}/$<TARGET_FILE_BASE_NAME:${t}>.hex");
    out << QStringLiteral("        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${t}>");
    out << QStringLiteral("                ${CMAKE_CURRENT_BINARY_DIR}/$<TARGET_FILE_BASE_NAME:${t}>.bin");
    out << QStringLiteral("        COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${t}>");
    out << QStringLiteral("        COMMENT \"生成 ${t} 的 hex/bin 并打印 size\")");
    out << QStringLiteral("endforeach()");
    return out.join(kCrLf) + kCrLf;
}

QString presetsSource(const QString &projectName, const GenerationRequest &req,
                      const QString &cpu, const Domain::ProcessorProfile &proc,
                      bool useNano, bool useNosys, const QString &ldScriptName)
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
    // M64-③ 警告等级 / M64-⑥ 附加链接参数（空格连接成一个串，进工具链文件展开）。
    const QString warnLine = QStringLiteral("        \"MCU_WARN_LEVEL\": \"%1\",")
                                 .arg(jsonEscape(req.warnLevel.isEmpty() ? QStringLiteral("all")
                                                                         : req.warnLevel));
    const QString extraLinkLine = req.extraLinkFlags.isEmpty()
        ? QString()
        : QStringLiteral("        \"MCU_EXTRA_LINK_FLAGS\": \"%1\",")
              .arg(jsonEscape(req.extraLinkFlags.join(QLatin1Char(' '))));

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
    out << warnLine;
    if (!extraLinkLine.isEmpty())
        out << extraLinkLine;
    // 多 target（M70-④）不挂全局 MCU_LD_SCRIPT：三个目标各挂各的 ld（CMakeLists 里
    // target_link_options），preset 挂一份会把 boot.ld 串到 app 的链接参数上。
    // arch 段每行都带尾逗号——没有 LD_SCRIPT 行时，最后一行的尾逗号要吃掉，
    // 否则 cacheVariables 是非法 JSON（m68-rt 门抓到过）。
    if (ldScriptName.isEmpty()) {
        out << archCache.left(archCache.lastIndexOf(QLatin1Char(',')));
        out << QStringLiteral("      }");
    } else {
        out << archCache;
        out << QStringLiteral("        \"MCU_LD_SCRIPT\": \"${sourceDir}/ld/%1\"")
                .arg(jsonEscape(ldScriptName));
        out << QStringLiteral("      }");
    }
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
    out << warnLine;
    if (!extraLinkLine.isEmpty())
        out << extraLinkLine;
    if (ldScriptName.isEmpty()) {
        out << archCache.left(archCache.lastIndexOf(QLatin1Char(',')));
        out << QStringLiteral("      }");
    } else {
        out << archCache;
        out << QStringLiteral("        \"MCU_LD_SCRIPT\": \"${sourceDir}/ld/%1\"")
                .arg(jsonEscape(ldScriptName));
        out << QStringLiteral("      }");
    }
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
                     const QString &templateName, int interrupts, bool ledDirectRegister,
                     bool cpp)
{
    QStringList out;
    out << QStringLiteral("# %1").arg(projectName);
    out << QString();
    out << QStringLiteral("由 McuPack 生成：器件 `%1`，pack `%2`，%3 模板，%4 个外设中断。")
               .arg(device, pack, templateName).arg(interrupts);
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
    out << QStringLiteral("改器件或参数请重新生成。可以随意改的是 `src/user/` 下的文件（含 `main.%1`）：")
               .arg(cpp ? QStringLiteral("cpp") : QStringLiteral("c"));
    out << QStringLiteral("在 IDE 里右键往 `src/user/` 添加新的 `.c`/`.cpp` 文件即可自动参与编译，无需改 CMakeLists。");
    if (ledDirectRegister) {
        // v2.46-D：reg 模板没有外设库，LED 闪烁是裸寄存器写 —— 说明这是设计使然，
        // 不是生成器忘拷库；想要库风格请换 SPL/LL/HAL 模板。
        out << QString();
        out << QStringLiteral("## 关于点灯");
        out << QString();
        out << QStringLiteral("`main.%1` 的 LED 闪烁直接写 GPIO 寄存器（`ODR`），不依赖任何外设库 ——")
                   .arg(cpp ? QStringLiteral("cpp") : QStringLiteral("c"));
        out << QStringLiteral("这是寄存器（REG）模板的设计使然：零库开销、零隐藏依赖。");
        out << QStringLiteral("想要库风格（GPIO_Init / LL_GPIO / HAL_GPIO）请在向导里改选对应模板重新生成。");
    }
    return out.join(kCrLf) + kCrLf;
}


QString crlf()
{
    return kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
