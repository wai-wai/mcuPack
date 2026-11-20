// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58：CM4F4 档案的"数据与胶水"半边。时钟树整文件在 cm4_f4_clock.cpp，
// 串口硬件代码块在 cm4_f4_uart.cpp；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。

#include "cm4_f4_profile.h"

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

} // namespace

QString CM4F4Profile::id() const
{
    return QStringLiteral("cm4-f4");
}

// 系列门槛（审核问题 6）：设备头是 stm32f4xx.h 或 define 带 STM32F4 才算 F4。
// 不属于 F4 → matches=false；属于 F4 但超 168 MHz 上限 → matches=true + error。
CoreSupport CM4F4Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool f4Header = header.compare(QLatin1String("stm32f4xx.h"), Qt::CaseInsensitive) == 0;
    bool f4Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32F4"), Qt::CaseInsensitive))
            f4Define = true;
    }
    if (!f4Header && !f4Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 F4 上限生成的 168 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM4F4Profile::coreHeader() const
{
    return QStringLiteral("core_cm4.h");
}

ProcessorProfile CM4F4Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m4");
    p.cpu = QStringLiteral("cortex-m4");
    p.fpu = QStringLiteral("fpv4-sp-d16");
    p.floatAbi = QStringLiteral("hard");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7e-m+fp/hard");
    return p;
}

QString CM4F4Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32f4xx.h");
}

quint32 CM4F4Profile::maxClockHz() const
{
    return 168000000u;
}

QString CM4F4Profile::gpioPortRange() const
{
    // VE（LQFP100）只有 A~E，ZG/ZET（LQFP144）到 G；H/I 在 144 脚封装上没有外引脚，
    // 收到 G——选了封装上不存在的端口会在链接/编译期暴露，比误放行更可解释。
    return QStringLiteral("ABCDEFG");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：F4 翻译成 MODER=01 输出 +
// OTYPER 推挽。OSPEEDR 复位即低速，点灯不追速度，不多写。
QStringList CM4F4Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                        int pin, unsigned mode) const
{
    QStringList out;
    out << Cm4F4Pins::clockEnableLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（F4 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM4F4Profile::uartPlans() const
{
    // F4 常用封装上的 USART1/2/3 默认引脚。USART1 在 APB2（84 MHz），USART2/3 在
    // APB1（42 MHz）——BRR 按 CFGR 的实际分频位换算，不按主频猜（F1 同坑，审核问题 7）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_AHB1ENR_GPIOAEN"), false},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART2EN"), QStringLiteral("RCC_AHB1ENR_GPIOAEN"), true},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART3EN"), QStringLiteral("RCC_AHB1ENR_GPIOBEN"), true},
    };
}

// 合成 system_stm32f4xx.h：与 F1 同款——只声明、不定义，实现仍在 src/system_clock.c，
// 避免和 ST 原版头（自带 SystemInit/HSE_VALUE 配置）重复定义。
QString CM4F4Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成 ST 原版 system_stm32f4xx.h —— 原版自带 SystemInit 与 HSE_VALUE\n"
           << "   配置，会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32F4XX_H\n"
           << "#define SYSTEM_STM32F4XX_H\n"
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
           << "#endif /* SYSTEM_STM32F4XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
