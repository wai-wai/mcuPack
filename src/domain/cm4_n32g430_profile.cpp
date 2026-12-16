// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：CM4N32g430 档案的数据与胶水半边。时钟树见 cm4_n32g430_clock.cpp，
// 串口硬件块见 cm4_n32g430_uart.cpp。
// N32G430 GPIO：PMODE 每脚 2bit（00 输入 / 01 输出 PP / 10 复用 PP / 11 模拟），
// POTYPE 每脚 1bit（0 推挽 / 1 开漏），PUPD 每脚 2bit（01 上拉），AF 每脚 4bit：
// PIN0..7 在 AFL、PIN8..15 在 AFH；电平输出 POD，置位/清位 PBSC/PBC。

#include "cm4_n32g430_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

} // namespace

QString CM4N32g430Profile::id() const
{
    return QStringLiteral("cm4-n32g430");
}

CoreSupport CM4N32g430Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool n32Header = header.compare(QLatin1String("n32g430.h"), Qt::CaseInsensitive) == 0;
    const bool n32Name = dev.name.startsWith(QLatin1String("N32G430"), Qt::CaseInsensitive);
    if (!n32Header && !n32Name)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 N32G430 REG 模板生成的 128 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM4N32g430Profile::coreHeader() const
{
    return QStringLiteral("core_cm4.h");
}

ProcessorProfile CM4N32g430Profile::processor() const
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

QString CM4N32g430Profile::systemHeaderName() const
{
    return QStringLiteral("system_n32g430.h");
}

quint32 CM4N32g430Profile::maxClockHz() const
{
    return 128000000u;
}

QString CM4N32g430Profile::gpioPortRange() const
{
    // n32g430.h 实盘：GPIOA/GPIOB/GPIOC/GPIOD（range "ABCD"）。
    return QStringLiteral("ABCD");
}

QStringList CM4N32g430Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                             int pin, unsigned mode) const
{
    QStringList out;
    out << QStringLiteral("    RCC->AHBPCLKEN |= RCC_AHBPCLKEN_IOP%1EN;")
               .arg(portLetter.toUpper());
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：PMODE=01，POTYPE=0 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（N32G430 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1->PMODE = (%1->PMODE & ~(0x3u << %2)) | (0x1u << %2);")
               .arg(portExpr).arg(pin * 2);
    out << QStringLiteral("    %1->POTYPE &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM4N32g430Profile::uartPlans() const
{
    // 数据手册复用映射：USART1 TX=PA9/RX=PA10 AF5（APB2），USART2 TX=PA2/RX=PA3
    // AF5（APB1 另有 PA6/PA7 AF11 备选，默认取 PA2/PA3）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2PCLKEN"),
         QStringLiteral("RCC_APB2PCLKEN_USART1EN"), QStringLiteral("RCC_AHBPCLKEN_IOPAEN"), false, 5u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1PCLKEN"),
         QStringLiteral("RCC_APB1PCLKEN_USART2EN"), QStringLiteral("RCC_AHBPCLKEN_IOPAEN"), true, 5u},
    };
}

// 合成 system_n32g430.h：pack 原版头在 Device/Include（会被自动拷贝），但其中
// 没有 ODR 兼容别名，故 family.overridesPackSystemHeader=true 走本合成版。
// n32g430.h 用到的 system 头内容只有 SystemClockFrequency / System_Initializes
// / System_Clock_Frequency_Update 声明；另外补 ODR→POD：通用 LED main 按 ST
// 风格写 GPIO->ODR，N32 的输出电平寄存器叫 POD。
QString CM4N32g430Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 需要本头；声明与官方\n"
           << "   system_n32g430.h 一致，另加 ODR→POD 兼容别名（N32 GPIO 输出电平\n"
           << "   寄存器叫 POD，通用 REG/LED 模板写 GPIO->ODR）。 */\n"
           << "#ifndef SYSTEM_N32G430_H\n"
           << "#define SYSTEM_N32G430_H\n"
           << "\n"
           << "#include <stdint.h>\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "extern \"C\" {\n"
           << "#endif\n"
           << "\n"
           << "#define SYSCLK_FREQ_128M (128000000)\n"
           << "#define SYSCLK_FREQ_64M (64000000)\n"
           << "#define SYSCLK_FREQ_32M (32000000)\n"
           << "#define SYSCLK_FREQ_39M (39000000)\n"
           << "\n"
           << "extern uint32_t SystemCoreClock;\n"
           << "extern uint32_t SystemClockFrequency;\n"
           << "extern void System_Initializes(void);\n"
           << "extern void System_Clock_Frequency_Update(void);\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "}\n"
           << "#endif\n"
           << "\n"
           << "#ifndef ODR\n"
           << "#define ODR POD\n"
           << "#endif\n"
           << "\n"
           << "#endif /* SYSTEM_N32G430_H */\n";
    return out;
}

} // namespace McuPack::Domain