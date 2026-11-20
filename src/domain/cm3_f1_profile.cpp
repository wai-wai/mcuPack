// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58：CM3F1 档案的"数据与胶水"半边。时钟树整文件在 cm3_f1_clock.cpp，
// 串口硬件代码块在 cm3_f1_uart.cpp；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。

#include "cm3_f1_profile.h"

#include "cm3_f1_pins.h"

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

QString CM3F1Profile::id() const
{
    return QStringLiteral("cm3-f1");
}

// 系列门槛（审核问题 6）：设备头是 stm32f10x.h 或 define 带 STM32F10X_ 才算 F1。
// 不属于 F1 → matches=false（注册表据此判"无档案"）；属于 F1 但超频 → matches=true + error。
CoreSupport CM3F1Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool f1Header = header.compare(QLatin1String("stm32f10x.h"), Qt::CaseInsensitive) == 0;
    bool f1Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32F10X_"), Qt::CaseInsensitive))
            f1Define = true;
    }
    if (!f1Header && !f1Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 F1 上限生成的 72 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM3F1Profile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

ProcessorProfile CM3F1Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3F1Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32f10x.h");
}

quint32 CM3F1Profile::maxClockHz() const
{
    return 72000000u;
}

QString CM3F1Profile::gpioPortRange() const
{
    return QStringLiteral("ABCDEFG");
}

QStringList CM3F1Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                        int pin, unsigned mode) const
{
    QStringList out;
    out << Cm3F1Pins::clockEnableLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出 2 MHz：MODE=10, CNF=00 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1 */").arg(QString::number(mode, 16).toUpper());
    out << Cm3F1Pins::configLine(portExpr, pin, mode);
    return out;
}

QVector<UartPlan> CM3F1Profile::uartPlans() const
{
    // F103 高密度只有 USART1/2/3；USART6 只在互联型(F105/107)、UART4/5 只在超大容量。
    // 让用户选了不存在的串口是"生成后编译报错"，不如当场拒绝（渲染器据此回退并告警）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_APB2ENR_IOPAEN"), false},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART2EN"), QStringLiteral("RCC_APB2ENR_IOPAEN"), true},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART3EN"), QStringLiteral("RCC_APB2ENR_IOPBEN"), true},
    };
}

// 合成 system_stm32f10x.h：器件头 include 它，但部分 pack 里没有这个文件（M63）。
// 只声明、不定义 —— 实现仍在 src/system_clock.c，避免和 ST 原版头重复。
QString CM3F1Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成 ST 原版 system_stm32f10x.h —— 原版自带 SystemInit 与 HSE_VALUE\n"
           << "   配置，会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32F10X_H\n"
           << "#define SYSTEM_STM32F10X_H\n"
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
           << "#endif /* SYSTEM_STM32F10X_H */\n";
    return out;
}

} // namespace McuPack::Domain