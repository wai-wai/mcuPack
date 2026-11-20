// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.83 §6.4.4：CM0C0 档案的"数据与胶水"半边。时钟树整文件在 cm0_c0_clock.cpp，
// 串口硬件代码块在 cm0_c0_uart.cpp；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。
// GPIO 位域与 F0/F4/G0 同代（MODER/OTYPER/PUPDR/AFR），行构造复用 cm4_f4_pins.h——
// 端口时钟寄存器 IOPENR（同 G0/Air001），外设时钟寄存器 APBENR1/2（同 G0）。

#include "cm0_c0_profile.h"

#include "cm4_f4_pins.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

// 纯字符串取 basename（领域层不碰文件系统，不用 QFileInfo）
QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

// C0 的端口时钟在 IOPENR（同 G0/Air001）。
inline QString iopenrClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCC->IOPENR |= RCC_IOPENR_GPIO%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM0C0Profile::id() const
{
    return QStringLiteral("cm0-c0");
}

// 系列门槛：设备头是 stm32c0xx.h（pdsc compile@header），或 define 是 STM32C0 前缀
// （STM32C011xx/STM32C031xx 风格）。不属于 C0 → matches=false；
// 属于但超 48 MHz 上限 → matches=true + error。
CoreSupport CM0C0Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool c0Header = header.compare(QLatin1String("stm32c0xx.h"), Qt::CaseInsensitive) == 0;
    bool c0Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32C0"), Qt::CaseInsensitive))
            c0Define = true;
    }
    if (!c0Header && !c0Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 STM32C0 上限生成的 48 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0C0Profile::coreHeader() const
{
    return QStringLiteral("core_cm0plus.h");
}

// M0+ 无 FPU 有 MPU：floatAbi=soft + multilib thumb/v6-m/nofp（离线真编译验证：
// -mcpu=cortex-m0plus 链接产出 armv6S-M ELF）。
ProcessorProfile CM0C0Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0plus");
    p.cpu = QStringLiteral("cortex-m0plus");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0C0Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32c0xx.h");
}

quint32 CM0C0Profile::maxClockHz() const
{
    return 48000000u;
}

QString CM0C0Profile::gpioPortRange() const
{
    // 设备头实盘：GPIOA..GPIOD + GPIOF（C031 的 LQFP48 无 GPIOE）。
    return QStringLiteral("ABCDF");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：MODER 位域与 F4 同代，
// 翻译成 MODER=01 输出 + OTYPER 推挽，行构造逐字对齐 CM0G0/CM0F0/CMAir001。
QStringList CM0C0Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                        int pin, unsigned mode) const
{
    QStringList out;
    out << iopenrClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（C0 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0C0Profile::uartPlans() const
{
    // 引脚实盘取自 ST 官方 STM32C0316-DK 的 STCubeGenerated main.c（pack 内）：
    // USART1 TX=PB6/RX=PB7 走 AF0（不是 G0/F0 的 PA9/PA10 AF1！）；
    // USART2 TX=PA2/RX=PA3 走 AF1（同 G0/F0）。
    // 外设时钟同 G0 命名：USART1 在 APBENR2、USART2 在 APBENR1。
    // C0 只有一个 APB 分频 PPRE（CFGR 位 12..14），两个方案的 PCLK 读法相同。
    // af 字段由 uartCode 使用（v2.74 引入的方案行复用编号）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOB"), 6, 7, QStringLiteral("APBENR2"),
         QStringLiteral("RCC_APBENR2_USART1EN"), QStringLiteral("RCC_IOPENR_GPIOBEN"), false, 0u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APBENR1"),
         QStringLiteral("RCC_APBENR1_USART2EN"), QStringLiteral("RCC_IOPENR_GPIOAEN"), true, 1u},
    };
}

// 合成 system_stm32c0xx.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM0C0Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_stm32c0xx.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32C0XX_H\n"
           << "#define SYSTEM_STM32C0XX_H\n"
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
           << "#endif /* SYSTEM_STM32C0XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
