// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.79 §6.4.4：CM23Gd32e23 档案的"数据与胶水"半边。时钟树整文件在
// cm23_gd32e23_clock.cpp，串口硬件代码块在 cm23_gd32e23_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。
// **本项目第一个非 ST 寄存器 API 档案**：GD 宏式（REG32(base+offset) 函数宏 +
// 位宏），GPIO 行不能复用 cm4_f4_pins.h（那是 GPIOx->MODER 结构体式）——本文件
// 直接出宏式行。端口时钟在 RCU_AHBEN（位宏 PAEN/PBEN/PCEN/PFEN，端口 A/B/C/F）。

#include "cm23_gd32e23_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

// 纯字符串取 basename（领域层不碰文件系统，不用 QFileInfo）
QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

// GD 宏式的端口时钟行：RCU_AHBEN |= RCU_AHBEN_PAEN（位宏名是 PAEN，非 ST 的
// IOPAEN 也不是 G0 的 GPIOAEN）。
inline QString ahbenClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCU_AHBEN |= RCU_AHBEN_P%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM23Gd32e23Profile::id() const
{
    return QStringLiteral("cm23-gd32e23");
}

// 系列门槛：设备头是 gd32e23x.h（pdsc compile@header），或 define 是 GD32E23 前缀
// （GD32E23x——pdsc 写法，GD32E230/GD32E231/GD32E235 共用）。不属于 → matches=false；
// 属于但超 72 MHz 上限 → matches=true + error。
CoreSupport CM23Gd32e23Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool gdHeader = header.compare(QLatin1String("gd32e23x.h"), Qt::CaseInsensitive) == 0;
    bool gdDefine = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("GD32E23"), Qt::CaseInsensitive))
            gdDefine = true;
    }
    if (!gdHeader && !gdDefine)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 GD32E23x 上限生成的 72 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM23Gd32e23Profile::coreHeader() const
{
    return QStringLiteral("core_cm23.h");
}

// M23 无 FPU 无 MPU 无 TrustZone：floatAbi=soft + multilib thumb/v8-m.base/nofp
// （离线真编译验证：-mcpu=cortex-m23 链接产出 940B soft-float ABI ELF，
// __ARM_ARCH_8M_BASE__ 且 __ARM_FP 未定义实锤 nofp 目录）。
ProcessorProfile CM23Gd32e23Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m23");
    p.cpu = QStringLiteral("cortex-m23");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v8-m.base/nofp");
    return p;
}

QString CM23Gd32e23Profile::systemHeaderName() const
{
    return QStringLiteral("system_gd32e23x.h");
}

quint32 CM23Gd32e23Profile::maxClockHz() const
{
    return 72000000u;
}

QString CM23Gd32e23Profile::gpioPortRange() const
{
    // RCU_AHBEN 位宏实盘：只有 PAEN/PBEN/PCEN/PFEN——GD32E230 端口 A/B/C/F。
    return QStringLiteral("ABCF");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）。GD 宏式三行：
// CTL 2bit/pin = 01（OUT）、PUD 2bit/pin = 00（浮空）、OMODE 1bit/pin = 0（推挽）。
// 行式对齐 cm0 档案的"时钟 + 注释 + 位域"结构，只是寄存器访问是宏式。
QStringList CM23Gd32e23Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    const int shift = pin * 2;
    QStringList out;
    out << ahbenClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：GPIO_CTL 2bit/pin = 01（OUT） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（GD32E23x 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    GPIO_CTL(%1) = (GPIO_CTL(%1) & ~(0x3u << %2)) | (0x1u << %2);")
               .arg(portExpr).arg(shift);
    out << QStringLiteral("    GPIO_PUD(%1) &= ~(0x3u << %2);   /* 浮空 */").arg(portExpr).arg(shift);
    out << QStringLiteral("    GPIO_OMODE(%1) &= ~(0x1u << %2);  /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM23Gd32e23Profile::uartPlans() const
{
    // 引脚与复用编号取自 GD32E230 datasheet AF 表（括号编号）+ 官方固件库 demo：
    // USART0 TX=PA9/RX=PA10 都走 AF1（PA9/PA10 行无括号 = 默认 AF1）；
    // USART1 TX=PA2/RX=PA3 都走 AF4（datasheet 括号 USART1_TX(4)/USART1_RX(4)——
    // 网上部分博客写 AF1 是错的，以 datasheet 为准）。
    // 外设时钟：USART0 在 RCU_APB2EN@14、USART1 在 RCU_APB1EN@17（GD 位宏名）；
    // APB 分频编码 = ST 老式非连续（0=÷1 4=÷2 5=÷4 6=÷8 7=÷16），APB2PSC@11..13、
    // APB1PSC@8..10，uartCode 按方案行 onApb1 选移位基址。
    return {
        {QStringLiteral("USART0"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2EN"),
         QStringLiteral("RCU_APB2EN_USART0EN"), QStringLiteral("RCU_AHBEN_PAEN"), false, 1u},
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1EN"),
         QStringLiteral("RCU_APB1EN_USART1EN"), QStringLiteral("RCU_AHBEN_PAEN"), true, 4u},
    };
}

// 合成 system_gd32e23x.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM23Gd32e23Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_gd32e23x.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_GD32E23X_H\n"
           << "#define SYSTEM_GD32E23X_H\n"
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
           << "#endif /* SYSTEM_GD32E23X_H */\n";
    return out;
}

} // namespace McuPack::Domain
