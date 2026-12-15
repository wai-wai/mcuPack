// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：CM3Gd32f10x 档案的「数据与胶水」半边。时钟整文件在
// cm3_gd32f10x_clock.cpp，串口发送体在 cm3_gd32f10x_uart.cpp。
//
// 与 cm3-gd32f1x0（GD32F130/150，新 API 的 GPIO_CTL 索引宏）不同：F10x 的
// 官方库是**旧 GD API**，寄存器层用 GPIO_CTL0(gpio)/GPIO_CTL1(gpio) 两个
// 32 位寄存器，每脚 4 位（MD[1:0]=速度/方向，CTL[1:0]=推挽/开漏）；端口
// 时钟在 RCU_APB2EN（PAEN@2..PGEN@8，不是 F1x0 的 RCU_AHBEN）。
// 108 MHz = HXTAL 8 MHz /2 ×27（RCU_CFG0_PREDV0 + RCU_PLL_MUL27），
// 来自 pack 自带 system_gd32f10x.c 的 system_clock_108m_hxtal 实锤。

#include "cm3_gd32f10x_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

// 每脚 4 位：pin 0..7 在 CTL0，8..15 在 CTL1；MD=11（50 MHz 输出）、
// CTL=00（推挽）——与官方 gpio_init(GPIO_MODE_OUT_PP, GPIO_OSPEED_50MHZ)
// 写出的 0x13 同值（位[3:2]=CTL、位[1:0]=MD）。
QString ctlReg(int pin)
{
    return QStringLiteral("GPIO_CTL%1").arg(pin < 8 ? 0 : 1);
}

int ctlShift(int pin)
{
    return (pin % 8) * 4;
}

} // namespace

QString CM3Gd32f10xProfile::id() const
{
    return QStringLiteral("cm3-gd32f10x");
}

CoreSupport CM3Gd32f10xProfile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool gdHeader = header.compare(QLatin1String("gd32f10x.h"), Qt::CaseInsensitive) == 0;
    bool gdDefine = false;
    bool cl = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("GD32F10X"), Qt::CaseInsensitive))
            gdDefine = true;
        if (define.startsWith(QLatin1String("GD32F10X_CL"), Qt::CaseInsensitive))
            cl = true;
    }
    if (!gdHeader && !gdDefine)
        return {false, QString()};
    if (cl)
        return {true, QStringLiteral("GD32F10X_CL（GD32F105/107）官方时钟走 25 MHz HXTAL + PLL1/PREDV0 链路，"
                                     "本档案只覆盖 8 MHz HXTAL 的 MD/HD/XD（GD32F101/103）108 MHz 固定档；"
                                     "请改用 REG 模板自行替换 system_clock.c，或选 F103 器件。")};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz())
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG/SPL 模板按 GD32F10x 上限生成的 108 MHz 时钟树。")
                          .arg(dev.clockHz)};
    return {true, QString()};
}

QString CM3Gd32f10xProfile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

// M3 无 FPU：soft-float + multilib thumb/v7-m/nofp（同 cm3-gd32f1x0）。
ProcessorProfile CM3Gd32f10xProfile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3Gd32f10xProfile::systemHeaderName() const
{
    return QStringLiteral("system_gd32f10x.h");
}

quint32 CM3Gd32f10xProfile::maxClockHz() const
{
    return 108000000u;
}

QString CM3Gd32f10xProfile::gpioPortRange() const
{
    // RCU_APB2EN 位宏实盘：PAEN@2 .. PGEN@8（A~G）。
    return QStringLiteral("ABCDEFG");
}

QStringList CM3Gd32f10xProfile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    const QString reg = ctlReg(pin);
    const int shift = ctlShift(pin);
    QStringList out;
    out << QStringLiteral("    RCU_APB2EN |= RCU_APB2EN_P%1EN;").arg(portLetter.toUpper());
    if (mode == 0x2u)
        out << QStringLiteral("    /* 50 MHz 推挽输出：GPIO_CTL 每脚 4 位 = 0x3（CTL=00/MD=11） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（GD32F10x 档案只翻译 0x2 = 推挽输出） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1(%2) = (%1(%2) & ~(0xFu << %3)) | (0x3u << %3);")
               .arg(reg, portExpr).arg(shift);
    return out;
}

QVector<UartPlan> CM3Gd32f10xProfile::uartPlans() const
{
    // GD32F10x 官方库默认引脚（无 AFIO 重映射）：USART1 TX=PA2/RX=PA3 在
    // APB1EN@17；USART0 TX=PA9/RX=PA10 在 APB2EN@14。GPIO 时钟都在 APB2EN。
    // af=0：旧 GD 库没有 AFSEL 矩阵，gpio_init(AF_PP) 即默认复用。
    // 方案表 USART1 在前（CLI 默认 --printf-uart USART1）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1EN"),
         QStringLiteral("RCU_APB1EN_USART1EN"), QStringLiteral("RCU_APB2EN_PAEN"), true, 0u},
        {QStringLiteral("USART0"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2EN"),
         QStringLiteral("RCU_APB2EN_USART0EN"), QStringLiteral("RCU_APB2EN_PAEN"), false, 0u},
    };
}

QString CM3Gd32f10xProfile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_gd32f10x.c —— 那份自带 SystemInit，会与\n"
           << "   src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_GD32F10X_H\n"
           << "#define SYSTEM_GD32F10X_H\n"
           << "\n#include <stdint.h>\n"
           << "\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
           << "\nextern uint32_t SystemCoreClock;\n"
           << "extern void SystemInit(void);\n"
           << "extern void SystemCoreClockUpdate(void);\n"
           << "\n#ifdef __cplusplus\n}\n#endif\n"
           << "\n#endif /* SYSTEM_GD32F10X_H */\n";
    return out;
}

} // namespace McuPack::Domain
