// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.74 §6.4.4：CM0Air001 档案的"数据与胶水"半边。时钟树整文件在 cm0_air001_clock.cpp，
// 串口硬件代码块在 cm0_air001_uart.cpp；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。
// GPIO 位域与 F2/F4 同代（MODER/OTYPER/PUPDR/AFR），行构造复用 cm4_f4_pins.h——
// 但端口时钟寄存器不同（Air001 是 IOPENR，F4 是 AHB1ENR），时钟行使本地 Cm0Air001Pins。

#include "cm0_air001_profile.h"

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

// Air001 的端口时钟在 IOPENR（G0 风），不是 F4 的 AHB1ENR——不能复用
// Cm4F4Pins::clockEnableLine，本地出行。
inline QString iopenrClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCC->IOPENR |= RCC_IOPENR_GPIO%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM0Air001Profile::id() const
{
    return QStringLiteral("cm0-air001");
}

// 系列门槛：设备头是 air001xx.h（pdsc compile@header）或 air001_dev.h（真正的
// CMSIS 设备头，REG 重定向后的 include 名），或 define 是 AIR001 前缀。
// 与 F1/F2/F4 档案的 STM32 系列互不相干，注册顺序无歧义。
// 不属于 Air001 → matches=false；属于但超 48 MHz 上限 → matches=true + error。
CoreSupport CM0Air001Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool airHeader = header.compare(QLatin1String("air001xx.h"), Qt::CaseInsensitive) == 0
        || header.compare(QLatin1String("air001_dev.h"), Qt::CaseInsensitive) == 0;
    bool airDefine = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("AIR001"), Qt::CaseInsensitive))
            airDefine = true;
    }
    if (!airHeader && !airDefine)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 Air001 上限生成的 48 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0Air001Profile::coreHeader() const
{
    return QStringLiteral("core_cm0plus.h");
}

// M0+ 无 FPU：floatAbi=soft + multilib thumb/v6-m/nofp（离线真编译验证：
// -mcpu=cortex-m0plus 链接产出 armv6s-m ELF）。
ProcessorProfile CM0Air001Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0plus");
    p.cpu = QStringLiteral("cortex-m0plus");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0Air001Profile::systemHeaderName() const
{
    return QStringLiteral("system_air001xx.h");
}

quint32 CM0Air001Profile::maxClockHz() const
{
    return 48000000u;
}

QString CM0Air001Profile::gpioPortRange() const
{
    // SVD 实盘：GPIOA/GPIOB/GPIOF 三个端口（TSSOP20 共 18 个 IO）。
    return QStringLiteral("ABF");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：MODER 位域与 F4 同代，
// 翻译成 MODER=01 输出 + OTYPER 推挽，行构造逐字对齐 CM3F2/CM4F4。
QStringList CM0Air001Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                            int pin, unsigned mode) const
{
    QStringList out;
    out << iopenrClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（Air001 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0Air001Profile::uartPlans() const
{
    // 引脚与复用编号取自官方 Arduino core PeripheralPins.c（AirM2M 出品）：
    //   USART1 TX=PA2/RX=PA3 都走 AF1；USART2 TX=PA0/RX=PA1 都走 AF9。
    // 两个 USART 的外设时钟都在 APB：USART1 在 APBENR2、USART2 在 APBENR1；
    // Air001 只有一个 APB 分频 PPRE（CFGR 位 12..14），两个方案的 PCLK 读法相同。
    // af 字段（v2.74 新增）由 uartCode 使用；F1/F4 档案不设置（默认 0，各自硬编码 AF7）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APBENR2"),
         QStringLiteral("RCC_APBENR2_USART1EN"), QStringLiteral("RCC_IOPENR_GPIOAEN"), false, 1u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 0, 1, QStringLiteral("APBENR1"),
         QStringLiteral("RCC_APBENR1_USART2EN"), QStringLiteral("RCC_IOPENR_GPIOAEN"), false, 9u},
    };
}

// 合成 system_air001xx.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM0Air001Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_air001xx.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_AIR001XX_H\n"
           << "#define SYSTEM_AIR001XX_H\n"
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
           << "#endif /* SYSTEM_AIR001XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
