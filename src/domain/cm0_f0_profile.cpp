// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.77 §6.4.4：CM0F0 档案的"数据与胶水"半边。时钟树整文件在 cm0_f0_clock.cpp，
// 串口硬件代码块在 cm0_f0_uart.cpp；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。
// GPIO 位域与 F2/F4 同代（MODER/OTYPER/PUPDR/AFR），行构造复用 cm4_f4_pins.h——
// 但端口时钟寄存器不同（F0 是 AHBENR，F4 是 AHB1ENR、Air001 是 IOPENR），时钟行使本地行。

#include "cm0_f0_profile.h"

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

// F0 的端口时钟在 AHBENR（GPIO 挂 AHB2 总线，但使能寄存器叫 AHBENR）——
// 与 F4 的 AHB1ENR、Air001 的 IOPENR 都不同名，不能复用。
inline QString ahbenrClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCC->AHBENR |= RCC_AHBENR_GPIO%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM0F0Profile::id() const
{
    return QStringLiteral("cm0-f0");
}

// 系列门槛：设备头是 stm32f0xx.h（pdsc compile@header），或 define 是 STM32F0 前缀
// （STM32F030x8/F051x8/F072xB 风格，同 F1 时代的 define 命名）。
// 不属于 F0 → matches=false；属于但超 48 MHz 上限 → matches=true + error。
CoreSupport CM0F0Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool f0Header = header.compare(QLatin1String("stm32f0xx.h"), Qt::CaseInsensitive) == 0;
    bool f0Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32F0"), Qt::CaseInsensitive))
            f0Define = true;
    }
    if (!f0Header && !f0Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 STM32F0 上限生成的 48 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0F0Profile::coreHeader() const
{
    return QStringLiteral("core_cm0.h");
}

// M0 无 FPU 无 MPU：floatAbi=soft + multilib thumb/v6-m/nofp（离线真编译验证：
// -mcpu=cortex-m0 链接产出 armv6S-M ELF）。
ProcessorProfile CM0F0Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0");
    p.cpu = QStringLiteral("cortex-m0");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0F0Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32f0xx.h");
}

quint32 CM0F0Profile::maxClockHz() const
{
    return 48000000u;
}

QString CM0F0Profile::gpioPortRange() const
{
    // 设备头实盘：GPIOA..GPIOF 六个端口（F030x8 小封装只引出 A/B/C/F 的一部分）。
    return QStringLiteral("ABCDEF");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：MODER 位域与 F4 同代，
// 翻译成 MODER=01 输出 + OTYPER 推挽，行构造逐字对齐 CM0Air001。
QStringList CM0F0Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                        int pin, unsigned mode) const
{
    QStringList out;
    out << ahbenrClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（F0 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0F0Profile::uartPlans() const
{
    // 引脚与复用编号取自官方 Arduino core PeripheralPins.c（F030R8T variant）：
    //   USART1 TX=PA9/RX=PA10 都走 AF1（另一组 PB6/PB7 AF0）；USART2 TX=PA2/RX=PA3 都走 AF1。
    // 外设时钟按经典 STM32 分工：USART1 在 APB2ENR、USART2 在 APB1ENR；
    // F0 只有一个 APB 分频 PPRE（CFGR 位 8..10），两个方案的 PCLK 读法相同。
    // af 字段由 uartCode 使用（v2.74 引入的方案行复用编号）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_AHBENR_GPIOAEN"), false, 1u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART2EN"), QStringLiteral("RCC_AHBENR_GPIOAEN"), true, 1u},
    };
}

// 合成 system_stm32f0xx.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM0F0Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_stm32f0xx.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32F0XX_H\n"
           << "#define SYSTEM_STM32F0XX_H\n"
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
           << "#endif /* SYSTEM_STM32F0XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
