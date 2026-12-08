// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.177 §6.6.40：CM0Swm260 档案的"数据与胶水"半边。时钟树整文件在
// cm0_swm260_clock.cpp，串口硬件代码块在 cm0_swm260_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。
// SWM260 是**结构体式**（SYS->CLKEN0 / GPIOA->ODR / UART0->BAUD），CSL 独立
// 于 201/211 共用的 SWM2X1（设备头 SWM260.h 自足，无宏分派壳）；渲染器按
// 档案 id 走 swm260 分支（LED 电平/翻转都走 GPIOx->ODR）。

#include "cm0_swm260_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

// 纯字符串取 basename（领域层不碰文件系统，不用 QFileInfo）
QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

} // namespace

QString CM0Swm260Profile::id() const
{
    return QStringLiteral("cm0-swm260");
}

// 系列门槛：pdsc compile 只有 header=SWM260.h（自足头，无宏分派壳、无 define），
// 用设备头名 SWM260.h 与器件名前缀 SWM260 双路判定。64 MHz 是 pdsc Dclock
// 上限；首版目标 48 MHz（内部 HRC DBL 档，官方默认），超过才提示。
CoreSupport CM0Swm260Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool swmHeader = header.compare(QLatin1String("SWM260.h"), Qt::CaseInsensitive) == 0;
    const bool swmName = dev.name.startsWith(QLatin1String("SWM260"), Qt::CaseInsensitive);
    if (!swmHeader && !swmName)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 SWM260 pdsc Dclock 上限 64 MHz；首版按内部 HRC 48 MHz 生成。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0Swm260Profile::coreHeader() const
{
    return QStringLiteral("core_cm0.h");
}

// M0 无 FPU：soft + multilib thumb/v6-m/nofp（181/190/201/211 离线真编译
// 同款验证：-mcpu=cortex-m0 链接产出 armv6-m soft-float ELF）。
ProcessorProfile CM0Swm260Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0");
    p.cpu = QStringLiteral("cortex-m0");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0Swm260Profile::systemHeaderName() const
{
    return QStringLiteral("system_SWM260.h");
}

quint32 CM0Swm260Profile::maxClockHz() const
{
    // pdsc Dclock=64M（硬件上限走 PLL/XTAL）；首版目标 48M（官方默认 HRC DBL 档）。
    return 64000000u;
}

QString CM0Swm260Profile::gpioPortRange() const
{
    // SWM260.h 实锤：GPIOA..GPIOD 四口（CLKEN0 @0/1/2/3），比 201 的 A/B/M 多 C/D。
    return QStringLiteral("ABCD");
}

// mode 沿用渲染器的 0x2 = 推挽输出编码。SWM260 的方向是 1bit/pin 在 GPIOx->DIR
// （0 输入 / 1 输出），电平在 GPIOx->ODR（读改写同一寄存器）；端口时钟
// GPIOA..D 全在 SYS->CLKEN0 @0..3（GPIOD@3，比 201 多两个口）。
QStringList CM0Swm260Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                             int pin, unsigned mode) const
{
    QStringList out;
    const QString letter = portLetter.toUpper();
    out << QStringLiteral("    SYS->CLKEN0 |= SYS_CLKEN0_GPIO%1_Msk;   /* A/B/C/D 口时钟都在 CLKEN0 */")
               .arg(letter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* GPIO 模式 0x2：推挽输出（DIR 1bit/pin = 1） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（SWM260 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1->DIR |= (1u << %2);   /* 输出 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0Swm260Profile::uartPlans() const
{
    // SWM260 的 UART0 **不在 PA0/PA1**——官方 SWM260_port.h 仅两组复用：
    // PORTD_PIN4_UART0_TX=1 / PORTD_PIN5_UART0_RX=1、PORTC_PIN13/14 func=2。
    // 本档案选 PORTD func=1：TX=PIN4、RX=PIN5（plan.port 是 GPIO 结构体名，
    // 引脚复用寄存器在对应 PORTD——uartCode 里按 port 字母映射）。
    // 时钟：SYS->CLKEN0 的 UART0@6 / GPIOD@3。
    return {
        {QStringLiteral("UART0"), QStringLiteral("GPIOD"), 4, 5, QStringLiteral("CLKEN0"),
         QStringLiteral("SYS_CLKEN0_UART0_Msk"), QStringLiteral("SYS_CLKEN0_GPIOD_Msk"), false, 0u},
    };
}

// 合成 system_SWM260.h：正常路径 pack 的 DeviceSupport 里自带该头（声明式，
// 会被 extraHeaderDirs 拷进 include/），不会走到合成；这段只为头缺失的 pack
// 兜底。声明与 src/system_clock.c 一一对应——包含官方 switchTo24/48MHz API、
// 以及 >48M Flash 适应位写入所依赖的 SystemCoreClockUpdate。
QString CM0Swm260Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 DeviceSupport 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_SWM260.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef __SYSTEM_SWM260_H__\n"
           << "#define __SYSTEM_SWM260_H__\n"
           << "\n"
           << "#include <stdint.h>\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "extern \"C\" {\n"
           << "#endif\n"
           << "\n"
           << "extern uint32_t SystemCoreClock;\n"
           << "extern uint32_t CyclesPerUs;\n"
           << "extern volatile unsigned char g_mcupack_clock_failed;\n"
           << "extern void SystemInit(void);\n"
           << "extern void SystemCoreClockUpdate(void);\n"
           << "extern void SystemClock_Config(void);\n"
           << "extern void switchTo24MHz(void);\n"
           << "extern void switchTo48MHz(void);\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "}\n"
           << "#endif\n"
           << "\n"
           << "#endif /* __SYSTEM_SWM260_H__ */\n";
    return out;
}

} // namespace McuPack::Domain
