// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.194：CM0Py32f030 档案的"数据与胶水"半边。时钟树整文件在
// cm0_py32f030_clock.cpp，串口硬件代码块在 cm0_py32f030_uart.cpp。
// GPIO 位域与 Air001/F4 同代（MODER/OTYPER/AFR），端口时钟在 IOPENR，
// 行构造复用 cm4_f4_pins.h（MODER/AFR 位布局一致）。
// PY32F030 仅 GPIOA/GPIOB/GPIOF 三个端口（设备头 GPIOA_BASE/GPIOB_BASE/GPIOF_BASE）。

#include "cm0_py32f030_profile.h"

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

inline QString iopenrClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCC->IOPENR |= RCC_IOPENR_GPIO%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM0Py32f030Profile::id() const
{
    return QStringLiteral("cm0-py32f030");
}

// 系列门槛：器件名 PY32F030x4/x6/x7/x8（pdsc Dname 带 x 占位）或设备头
// py32f030x[4-8].h。同 pack 的 PY32F002/003/021/031/032/040/071/072 不认领
//（寄存器/时钟树不同，留给各自档案）。>48 MHz 报 MCU-E005。
CoreSupport CM0Py32f030Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool pyHeader = header.compare(QLatin1String("py32f030x4.h"), Qt::CaseInsensitive) == 0
        || header.compare(QLatin1String("py32f030x6.h"), Qt::CaseInsensitive) == 0
        || header.compare(QLatin1String("py32f030x7.h"), Qt::CaseInsensitive) == 0
        || header.compare(QLatin1String("py32f030x8.h"), Qt::CaseInsensitive) == 0;
    const bool pyName = dev.name.startsWith(QLatin1String("PY32F030"), Qt::CaseInsensitive);
    if (!pyHeader && !pyName)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 PY32F030 上限生成的 48 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0Py32f030Profile::coreHeader() const
{
    return QStringLiteral("core_cm0plus.h");
}

ProcessorProfile CM0Py32f030Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0plus");
    p.cpu = QStringLiteral("cortex-m0plus");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0Py32f030Profile::systemHeaderName() const
{
    return QStringLiteral("system_py32f0xx.h");
}

quint32 CM0Py32f030Profile::maxClockHz() const
{
    return 48000000u;
}

QString CM0Py32f030Profile::gpioPortRange() const
{
    // 设备头实盘：GPIOA/GPIOB/GPIOF 三个端口（IOPENR 也只有 A/B/F 位）。
    return QStringLiteral("ABF");
}

QStringList CM0Py32f030Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    QStringList out;
    out << iopenrClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（PY32F030 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0Py32f030Profile::uartPlans() const
{
    // 数据手册表 4-4 端口 A 复用映射：PA9 AF1=USART1_TX / PA10 AF1=USART1_RX；
    // PA2 AF4=USART2_TX / PA3 AF4=USART2_RX。USART1 在 APBENR2、USART2 在 APBENR1；
    // 该芯片只有一个 APB 分频 PPRE（CFGR 位 12..14），两个方案同款 PCLK 读法。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APBENR2"),
         QStringLiteral("RCC_APBENR2_USART1EN"), QStringLiteral("RCC_IOPENR_GPIOAEN"), false, 1u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APBENR1"),
         QStringLiteral("RCC_APBENR1_USART2EN"), QStringLiteral("RCC_IOPENR_GPIOAEN"), false, 4u},
    };
}

// 合成 system_py32f0xx.h 声明头：pack 的该头位于 Drivers/CMSIS 新式布局目录，
// REG 资产只按重定向头补拷 py32f030x8.h（system 头不在 Device/Include 批量拷贝里），
// 故由档案给出与 src/system_clock.c 一致的纯声明版（不要带函数体/表定义）。
QString CM0Py32f030Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但 REG 资产只补拷了设备头本身。声明与 src/system_clock.c 一一对应，\n"
           << "   不要换成官方 system_py32f0xx.c 里的实现——会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_PY32F0XX_H\n"
           << "#define SYSTEM_PY32F0XX_H\n"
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
           << "#endif /* SYSTEM_PY32F0XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
