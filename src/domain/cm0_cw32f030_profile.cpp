// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：CM0Cw32f030 档案的数据与胶水半边。时钟树见 cm0_cw32f030_clock.cpp，
// 串口硬件块见 cm0_cw32f030_uart.cpp。
// 端口 A/B/C/F；GPIO 位运算全按引脚单 bit（无 2bit MODER 布局），复用走
// AFRL/AFRH 每引脚 4bit（复用编号 2 = UART1/2 默认映射）。

#include "cm0_cw32f030_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

} // namespace

QString CM0Cw32f030Profile::id() const
{
    return QStringLiteral("cm0-cw32f030");
}

// 系列门槛：器件名 CW32F030* 或设备头 cw32f030.h（核心头自带家族判定）。
CoreSupport CM0Cw32f030Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool cwHeader = header.compare(QLatin1String("cw32f030.h"), Qt::CaseInsensitive) == 0;
    const bool cwName = dev.name.startsWith(QLatin1String("CW32F030"), Qt::CaseInsensitive);
    if (!cwHeader && !cwName)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 CW32F030 REG 模板生成的 64 MHz 上限。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0Cw32f030Profile::coreHeader() const
{
    return QStringLiteral("core_cm0plus.h");
}

ProcessorProfile CM0Cw32f030Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0plus");
    p.cpu = QStringLiteral("cortex-m0plus");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0Cw32f030Profile::systemHeaderName() const
{
    return QStringLiteral("system_cw32f030.h");
}

quint32 CM0Cw32f030Profile::maxClockHz() const
{
    return 64000000u;
}

QString CM0Cw32f030Profile::gpioPortRange() const
{
    // cw32f030.h 实盘：GPIOA/GPIOB/GPIOC/GPIOF。
    return QStringLiteral("ABCF");
}

QStringList CM0Cw32f030Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    QStringList out;
    out << QStringLiteral("    CW_SYSCTRL->AHBEN |= SYSCTRL_AHBEN_GPIO%1_Msk;")
               .arg(portLetter.toUpper());
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：ANALOG=0 DIR=0 OPENDRAIN=0 SPEED=1 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（CW32F030 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1->ANALOG &= ~(0x1u << %2);").arg(portExpr).arg(pin);
    out << QStringLiteral("    %1->DIR &= ~(0x1u << %2);").arg(portExpr).arg(pin);
    out << QStringLiteral("    %1->OPENDRAIN &= ~(0x1u << %2);").arg(portExpr).arg(pin);
    out << QStringLiteral("    %1->SPEED |= (0x1u << %2);").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0Cw32f030Profile::uartPlans() const
{
    // 官方 gpio.h 复用宏实盘：PA8/PA9 = AF2 UART1 TX/RX，PA2/PA3 = AF2 UART2 TX/RX。
    // UART1 时钟在 APBEN2[9]，UART2 在 APBEN1[7]；两者共用 SYSCTRL->CR0 的 PCLKPRS。
    return {
        {QStringLiteral("UART1"), QStringLiteral("GPIOA"), 8, 9, QStringLiteral("APBEN2"),
         QStringLiteral("SYSCTRL_APBEN2_UART1_Msk"), QStringLiteral("SYSCTRL_AHBEN_GPIOA_Msk"), false, 2u},
        {QStringLiteral("UART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APBEN1"),
         QStringLiteral("SYSCTRL_APBEN1_UART2_Msk"), QStringLiteral("SYSCTRL_AHBEN_GPIOA_Msk"), true, 2u},
    };
}

// pack 的 device 头 include system_cw32f030.h，但 DFP 只在 Device/Source 放实现、
// 不在 Device/Include 放头 → 由档案合成声明头（与 src/system_clock.c 对应）。
// 另外补 GPIOx/UARTx 兼容别名：CW32 官方头把实例宏叫 CW_GPIOA/CW_UART1，
// 通用 REG/LED/串口模板按 ST 风格写 GPIOA/UART1，别名在展开时落到 CW_*。
QString CM0Cw32f030Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   DFP 里该头只随 Device/Source 发布，声明与 src/system_clock.c 对应。 */\n"
           << "#ifndef SYSTEM_CW32F030_H\n"
           << "#define SYSTEM_CW32F030_H\n"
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
           << "/* 通用模板用 GPIOA/UART1 名字；CW32 头定义的是 CW_GPIOA/CW_UART1。\n"
           << "   SPL 模板编译时全局定义 USE_STDPERIPH_DRIVER：厂商库靠位域名 UART1/UART2\n"
           << "   访问 SYSCTRL 寄存器，宏别名会把位域改坏，故 SPL 场景不出别名。 */\n"
           << "#ifndef USE_STDPERIPH_DRIVER\n"
           << "#ifndef GPIOA\n"
           << "#define GPIOA CW_GPIOA\n"
           << "#endif\n"
           << "#ifndef GPIOB\n"
           << "#define GPIOB CW_GPIOB\n"
           << "#endif\n"
           << "#ifndef GPIOC\n"
           << "#define GPIOC CW_GPIOC\n"
           << "#endif\n"
           << "#ifndef GPIOF\n"
           << "#define GPIOF CW_GPIOF\n"
           << "#endif\n"
           << "#ifndef UART1\n"
           << "#define UART1 CW_UART1\n"
           << "#endif\n"
           << "#ifndef UART2\n"
           << "#define UART2 CW_UART2\n"
           << "#endif\n"
           << "#ifndef UART3\n"
           << "#define UART3 CW_UART3\n"
           << "#endif\n"
           << "#endif /* !USE_STDPERIPH_DRIVER */\n"
           << "\n"
           << "#endif /* SYSTEM_CW32F030_H */\n";
    return out;
}

} // namespace McuPack::Domain