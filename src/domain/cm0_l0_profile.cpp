// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.84 §6.4.4：CM0L0 档案的"数据与胶水"半边。时钟树整文件在 cm0_l0_clock.cpp，
// 串口硬件代码块在 cm0_l0_uart.cpp；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。
// GPIO 位域与 F0/G0/C0 同代（MODER/OTYPER/PUPDR/AFR），行构造复用 cm4_f4_pins.h——
// 端口时钟寄存器 IOPENR（同 G0/C0/Air001），但外设时钟寄存器是 APB1ENR/APB2ENR
// （不是 G0/C0 的 APBENR1/APBENR2）。

#include "cm0_l0_profile.h"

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

// L0 的端口时钟在 IOPENR（同 G0/C0/Air001）。
inline QString iopenrClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCC->IOPENR |= RCC_IOPENR_GPIO%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM0L0Profile::id() const
{
    return QStringLiteral("cm0-l0");
}

// 系列门槛：设备头是 stm32l0xx.h（pdsc compile@header），或 define 是 STM32L0 前缀
// （STM32L072xx/STM32L083xx 风格）。不属于 L0 → matches=false；
// 属于但超 32 MHz 上限 → matches=true + error。
CoreSupport CM0L0Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool l0Header = header.compare(QLatin1String("stm32l0xx.h"), Qt::CaseInsensitive) == 0;
    bool l0Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32L0"), Qt::CaseInsensitive))
            l0Define = true;
    }
    if (!l0Header && !l0Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 STM32L0 上限生成的 32 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0L0Profile::coreHeader() const
{
    return QStringLiteral("core_cm0plus.h");
}

// M0+ 无 FPU 有 MPU：floatAbi=soft + multilib thumb/v6-m/nofp（离线真编译验证：
// -mcpu=cortex-m0plus 链接产出 soft-float ABI ELF）。
ProcessorProfile CM0L0Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0plus");
    p.cpu = QStringLiteral("cortex-m0plus");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0L0Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32l0xx.h");
}

quint32 CM0L0Profile::maxClockHz() const
{
    return 32000000u;
}

QString CM0L0Profile::gpioPortRange() const
{
    // 设备头实盘：GPIOA..GPIOD + GPIOE（L072CZ LQFP48 具体端口由 board 决定，头定义 A~H 全集）。
    return QStringLiteral("ABCDEFGH");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：MODER 位域与 F4/G0/C0 同代，
// 翻译成 MODER=01 输出 + OTYPER 推挽，行构造逐字对齐 CM0C0/CM0G0/CM0F0/CMAir001。
QStringList CM0L0Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                        int pin, unsigned mode) const
{
    QStringList out;
    out << iopenrClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（L0 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0L0Profile::uartPlans() const
{
    // 引脚实盘取自 pack 内 ST 官方 HAL AF 表（stm32l0xx_hal_gpio_ex.h L082/L072 段）：
    //   PA9/PA10 USART1 AF4（表行 PA9/PA10 列 AF4）；PA2/PA3 USART2 AF4。
    // 外设时钟：USART1 在 **APB2ENR@14**、USART2 在 **APB1ENR@17**（不是 G0/C0 的
    // APBENR2/APBENR1！——L0 沿用 F1/F0 的 APB1ENR/APB2ENR 命名）。
    // 双 APB：USART2 onApb1=true 按 PPRE1 换算、USART1 按 PPRE2 换算（uartCode 读 CFGR）。
    // af 字段由 uartCode 使用（v2.74 方案行复用编号）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_IOPENR_GPIOAEN"), false, 4u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART2EN"), QStringLiteral("RCC_IOPENR_GPIOAEN"), true, 4u},
    };
}

// 合成 system_stm32l0xx.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM0L0Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_stm32l0xx.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32L0XX_H\n"
           << "#define SYSTEM_STM32L0XX_H\n"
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
           << "#endif /* SYSTEM_STM32L0XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
