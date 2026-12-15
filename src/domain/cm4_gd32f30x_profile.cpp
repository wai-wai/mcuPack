// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：CM4Gd32f30x 档案的「数据与胶水」半边。时钟整文件在
// cm4_gd32f30x_clock.cpp，串口发送体在 cm4_gd32f30x_uart.cpp。
//
// GD32F30x 是 Cortex-M4F（FPU）+ 旧 GD API 固件库：GPIO_CTL0/CTL1 每脚 4 位、
// GPIO 时钟在 RCU_APB2EN（A~G）；120 MHz = HXTAL 8 MHz /2 ×30，且必须按官方
// system_gd32f30x.c 先开 PMU 时钟/LDOVS、PLL 锁定后进高驱动（HDEN/HDS）。
// CL 子族（GD32F305/307）用 25 MHz HXTAL + PLL1 链路，本档案明确拒绝。

#include "cm4_gd32f30x_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

QString ctlReg(int pin)
{
    return QStringLiteral("GPIO_CTL%1").arg(pin < 8 ? 0 : 1);
}

int ctlShift(int pin)
{
    return (pin % 8) * 4;
}

} // namespace

QString CM4Gd32f30xProfile::id() const
{
    return QStringLiteral("cm4-gd32f30x");
}

CoreSupport CM4Gd32f30xProfile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool gdHeader = header.compare(QLatin1String("gd32f30x.h"), Qt::CaseInsensitive) == 0;
    bool gdDefine = false;
    bool cl = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("GD32F30X"), Qt::CaseInsensitive))
            gdDefine = true;
        if (define.startsWith(QLatin1String("GD32F30X_CL"), Qt::CaseInsensitive))
            cl = true;
    }
    if (!gdHeader && !gdDefine)
        return {false, QString()};
    if (cl)
        return {true, QStringLiteral("GD32F30X_CL（GD32F305/307）官方时钟走 25 MHz HXTAL + PLL1/PREDV0 链路，"
                                     "本档案只覆盖 8 MHz HXTAL 的 HD/XD（GD32F303）120 MHz 固定档；"
                                     "请改用 REG 模板自行替换 system_clock.c，或选 F303 器件。")};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz())
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG/SPL 模板按 GD32F30x 上限生成的 120 MHz 时钟树。")
                          .arg(dev.clockHz)};
    return {true, QString()};
}

QString CM4Gd32f30xProfile::coreHeader() const
{
    return QStringLiteral("core_cm4.h");
}

// M4F：FPv4-SP FPU + hard-float（同 cm4-gd32f4，工具链按 floatAbi 拼
// -mfpu=fpv4-sp-d16 -mfloat-abi=hard，multilib 走 thumb/v7e-m+fp/hard）。
ProcessorProfile CM4Gd32f30xProfile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m4");
    p.cpu = QStringLiteral("cortex-m4");
    p.floatAbi = QStringLiteral("hard");
    p.fpu = QStringLiteral("fpv4-sp-d16");   // 必须显式给：只给 hard ABI 不会自动带 -mfpu
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7e-m+fp/hard");
    return p;
}

QString CM4Gd32f30xProfile::systemHeaderName() const
{
    return QStringLiteral("system_gd32f30x.h");
}

quint32 CM4Gd32f30xProfile::maxClockHz() const
{
    return 120000000u;
}

QString CM4Gd32f30xProfile::gpioPortRange() const
{
    return QStringLiteral("ABCDEFG");
}

QStringList CM4Gd32f30xProfile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    const QString reg = ctlReg(pin);
    const int shift = ctlShift(pin);
    QStringList out;
    out << QStringLiteral("    RCU_APB2EN |= RCU_APB2EN_P%1EN;").arg(portLetter.toUpper());
    if (mode == 0x2u)
        out << QStringLiteral("    /* 50 MHz 推挽输出：GPIO_CTL 每脚 4 位 = 0x3（CTL=00/MD=11） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（GD32F30x 档案只翻译 0x2 = 推挽输出） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1(%2) = (%1(%2) & ~(0xFu << %3)) | (0x3u << %3);")
               .arg(reg, portExpr).arg(shift);
    return out;
}

QVector<UartPlan> CM4Gd32f30xProfile::uartPlans() const
{
    // 与 F10x 同引脚口径（官方库默认映射，无 AFSEL）：USART1 PA2/PA3@APB1EN、
    // USART0 PA9/PA10@APB2EN；GPIO 时钟都从 APB2EN 开。
    // af=0（旧 GD API 没有 AF 矩阵参数）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1EN"),
         QStringLiteral("RCU_APB1EN_USART1EN"), QStringLiteral("RCU_APB2EN_PAEN"), true, 0u},
        {QStringLiteral("USART0"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2EN"),
         QStringLiteral("RCU_APB2EN_USART0EN"), QStringLiteral("RCU_APB2EN_PAEN"), false, 0u},
    };
}

QString CM4Gd32f30xProfile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_gd32f30x.c —— 那份自带 SystemInit，会与\n"
           << "   src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_GD32F30X_H\n"
           << "#define SYSTEM_GD32F30X_H\n"
           << "\n#include <stdint.h>\n"
           << "\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
           << "\nextern uint32_t SystemCoreClock;\n"
           << "extern void SystemInit(void);\n"
           << "extern void SystemCoreClockUpdate(void);\n"
           << "\n#ifdef __cplusplus\n}\n#endif\n"
           << "\n#endif /* SYSTEM_GD32F30X_H */\n";
    return out;
}

} // namespace McuPack::Domain
