// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.81 §6.4.4：CM33U5 档案的"数据与胶水"半边。时钟树整文件在 cm33_u5_clock.cpp，
// 串口硬件代码块在 cm33_u5_uart.cpp；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。
// GPIO 位域与 F4/G0/L5 同代（MODER/OTYPER/PUPDR/AFR），行构造复用 cm4_f4_pins.h；
// 端口时钟是 U5 特有的 AHB2ENR1（不是 L5 的 AHB2ENR，也不是 F4 的 AHB1ENR）。

#include "cm33_u5_profile.h"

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

// U5 的端口时钟在 AHB2ENR1（GPIO 全挂 AHB2ENR1）。
inline QString ahb2ClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIO%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM33U5Profile::id() const
{
    return QStringLiteral("cm33-u5");
}

// 系列门槛：设备头是 stm32u5xx.h（pdsc compile@header），或 define 是 STM32U5 前缀
// （STM32U575xx/STM32U585xx 风格）。不属于 U5 → matches=false；
// 属于但超 160 MHz 上限 → matches=true + error。
CoreSupport CM33U5Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool u5Header = header.compare(QLatin1String("stm32u5xx.h"), Qt::CaseInsensitive) == 0;
    bool u5Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32U5"), Qt::CaseInsensitive))
            u5Define = true;
    }
    if (!u5Header && !u5Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 STM32U5 上限生成的 160 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM33U5Profile::coreHeader() const
{
    // core_cm33.h 需要 mpu_armv8.h（CMSIS 5.9 的 M33 头无条件 include）。
    return QStringLiteral("core_cm33.h");
}

// M33 SP FPU：fpv5-sp-d16 hard（路线图 §6.4.4 指定；multilib thumb/v8-m.main+fp/hard，
// 离线真编译 ELF Flags=hard-float ABI + VFP 寄存器传参实锤）。TrustZone 关闭态：
// 不定义 __ARM_FEATURE_CMSE=3，device header 的外设别名落到 _NS。
ProcessorProfile CM33U5Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m33");
    p.cpu = QStringLiteral("cortex-m33");
    p.fpu = QStringLiteral("fpv5-sp-d16");
    p.floatAbi = QStringLiteral("hard");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v8-m.main+fp/hard");
    return p;
}

QString CM33U5Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32u5xx.h");
}

quint32 CM33U5Profile::maxClockHz() const
{
    return 160000000u;
}

QString CM33U5Profile::gpioPortRange() const
{
    // U575ZI（LQFP144）真实端口 A~I；TrustZone 关闭态用 _NS 别名，端口字母不变。
    return QStringLiteral("ABCDEFGHI");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：MODER 位域与 F4 同代，
// 端口时钟 AHB2ENR1（U5 特有）。
QStringList CM33U5Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                         int pin, unsigned mode) const
{
    QStringList out;
    out << ahb2ClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（U5 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM33U5Profile::uartPlans() const
{
    // 引脚与复用编号取自 pack 自带官方 HAL gpio_ex.h（stm32u5xx_hal_gpio_ex.h）：
    // USART1 TX=PA9/RX=PA10 走 AF7（GPIO_AF7_USART1）；
    // USART2 TX=PA2/RX=PA3 走 AF3（GPIO_AF3_USART2，同 L5；U5 另有 AF7 映射取 AF3）。
    // 外设时钟：USART1→APB2ENR@14、USART2→APB1ENR1@17；端口时钟都是 AHB2ENR1。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_AHB2ENR1_GPIOAEN"), false, 7u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR1"),
         QStringLiteral("RCC_APB1ENR1_USART2EN"), QStringLiteral("RCC_AHB2ENR1_GPIOAEN"), true, 3u},
    };
}

// 合成 system_stm32u5xx.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM33U5Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_stm32u5xx.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32U5XX_H\n"
           << "#define SYSTEM_STM32U5XX_H\n"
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
           << "#endif /* SYSTEM_STM32U5XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
