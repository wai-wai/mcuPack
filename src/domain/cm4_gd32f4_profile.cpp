// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.85 §6.4.4：CM4Gd32f4 档案的"数据与胶水"半边。时钟树整文件在
// cm4_gd32f4_clock.cpp，串口硬件代码块在 cm4_gd32f4_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。
// **第二份 GD 宏式寄存器档案**（第一份 GD32E23x/v2.79）：GPIO 行不复用
// cm4_f4_pins.h（那是 ST 的 GPIOx->MODER 结构体式）——本文件直接出宏式行。
// 端口时钟在 RCU_AHB1EN（位宏 PAEN..PIEN，端口 A~I；非 E23x 的 RCU_AHBEN）。

#include "cm4_gd32f4_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

// 纯字符串取 basename（领域层不碰文件系统，不用 QFileInfo）
QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

// GD 宏式的端口时钟行：RCU_AHB1EN |= RCU_AHB1EN_PAEN（GD32F4 的位宏名，
// 与 E23x 的 RCU_AHBEN_PAEN 不同；端口 A~I 全覆盖）。
inline QString ahb1enClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCU_AHB1EN |= RCU_AHB1EN_P%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM4Gd32f4Profile::id() const
{
    return QStringLiteral("cm4-gd32f4");
}

// 系列门槛：设备头是 gd32f4xx.h（pdsc compile@header），或 define 是 GD32F4 前缀
// （GD32F4xx——pdsc 写法，GD32F405/407/425/427/450/470 共用，器件宏 GD32F407 等）。
// 不属于 → matches=false；属于但超 200 MHz 上限 → matches=true + error。
CoreSupport CM4Gd32f4Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool gdHeader = header.compare(QLatin1String("gd32f4xx.h"), Qt::CaseInsensitive) == 0;
    bool gdDefine = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("GD32F4"), Qt::CaseInsensitive))
            gdDefine = true;
    }
    if (!gdHeader && !gdDefine)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 GD32F4xx 上限生成的 200 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM4Gd32f4Profile::coreHeader() const
{
    return QStringLiteral("core_cm4.h");
}

// M4F：FPv4-SP FPU + hard-float：floatAbi=hard + multilib thumb/v7e-m+fp/hard
// （离线真编译验证：-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard 链接产出
// 1408B hard-float ABI ELF，ELF flags 0x5000400 Version5 EABI hard-float）。
ProcessorProfile CM4Gd32f4Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m4");
    p.cpu = QStringLiteral("cortex-m4");
    p.floatAbi = QStringLiteral("hard");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7e-m+fp/hard");
    return p;
}

QString CM4Gd32f4Profile::systemHeaderName() const
{
    return QStringLiteral("system_gd32f4xx.h");
}

quint32 CM4Gd32f4Profile::maxClockHz() const
{
    return 200000000u;
}

QString CM4Gd32f4Profile::gpioPortRange() const
{
    // RCU_AHB1EN 位宏实盘：PAEN@0..PIEN@8——GD32F407 LQFP144 端口 A~I 全覆盖。
    return QStringLiteral("ABCDEFGHI");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）。GD 宏式三行：
// CTL 2bit/pin = 01（OUT）、PUD 2bit/pin = 00（浮空）、OMODE 1bit/pin = 0（推挽）。
// 与 E23x 完全同构，只有端口时钟寄存器名不同（RCU_AHB1EN）。
QStringList CM4Gd32f4Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                            int pin, unsigned mode) const
{
    const int shift = pin * 2;
    QStringList out;
    out << ahb1enClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：GPIO_CTL 2bit/pin = 01（OUT） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（GD32F4xx 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    GPIO_CTL(%1) = (GPIO_CTL(%1) & ~(0x3u << %2)) | (0x1u << %2);")
               .arg(portExpr).arg(shift);
    out << QStringLiteral("    GPIO_PUD(%1) &= ~(0x3u << %2);   /* 浮空 */").arg(portExpr).arg(shift);
    out << QStringLiteral("    GPIO_OMODE(%1) &= ~(0x1u << %2);  /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM4Gd32f4Profile::uartPlans() const
{
    // 引脚：GD32F407 与 STM32F407 引脚兼容，标准 AF7：
    // USART0 TX=PA9/RX=PA10 AF7、USART1 TX=PA2/RX=PA3 AF7（E23x 是 AF1/AF4）；
    // 外设时钟：USART0 在 RCU_APB2EN@4、USART1 在 RCU_APB1EN@17（GD 位宏名）；
    // APB 分频编码 = ST 老式非连续（0=÷1 4=÷2 5=÷4 6=÷8 7=÷16），APB2PSC@13..15、
    // APB1PSC@10..12（位宽/位置与 E23x 的 @11/@8 不同），uartCode 按 onApb1 选移位基址。
    return {
        {QStringLiteral("USART0"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2EN"),
         QStringLiteral("RCU_APB2EN_USART0EN"), QStringLiteral("RCU_AHB1EN_PAEN"), false, 7u},
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1EN"),
         QStringLiteral("RCU_APB1EN_USART1EN"), QStringLiteral("RCU_AHB1EN_PAEN"), true, 7u},
    };
}

// 合成 system_gd32f4xx.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM4Gd32f4Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_gd32f4xx.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_GD32F4XX_H\n"
           << "#define SYSTEM_GD32F4XX_H\n"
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
           << "#endif /* SYSTEM_GD32F4XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
