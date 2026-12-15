// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.170 §6.6.29：CM3Gd32f1x0 档案的"数据与胶水"半边。时钟树整文件在
// cm3_gd32f1x0_clock.cpp，串口硬件代码块在 cm3_gd32f1x0_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。**首个 CM3 + GD 宏式组合**：寄存器
// API 是 GD 宏式（REG32(base+offset) 函数宏 + 位宏），GPIO 行不能复用
// cm4_f4_pins.h（那是 GPIOx->MODER 结构体式）——本文件直接出宏式行。
// 端口时钟在 RCU_AHBEN（位宏 PAEN/PBEN/PCEN/PDEN/PFEN，端口 A/B/C/D/F，无 E）。

#include "cm3_gd32f1x0_profile.h"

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
// IOPAEN 也不是 G0 的 GPIOAEN；与 E23/F4 同款）。
inline QString ahbenClockLine(const QString &portLetter)
{
    return QStringLiteral("    RCU_AHBEN |= RCU_AHBEN_P%1EN;").arg(portLetter.toUpper());
}

} // namespace

QString CM3Gd32f1x0Profile::id() const
{
    return QStringLiteral("cm3-gd32f1x0");
}

// 系列门槛：设备头是 gd32f1x0.h（pdsc compile@header，全系同一头），或 define
// 是 GD32F1X0（pdsc 写法，GD32F130x/F150x 共用宏 GD32F1x0）。v2.188 收紧：
// GD32F10x 的 GD32F10X_MD/HD 也以 GD32F1 开头，旧口径会抢走新档案。
// 不属于 → matches=false。可达上限按 maxClockHz()=72M 判定：pdsc 两子族 Dclock
// 都乐观标 72M（GD32F130 真实上限 48M），分档在时钟树按器件名前缀处理——
// 这里若按 48M 拒 F130，会把 pdsc 标 72M 的全部 F130 误杀。
CoreSupport CM3Gd32f1x0Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool gdHeader = header.compare(QLatin1String("gd32f1x0.h"), Qt::CaseInsensitive) == 0;
    bool gdDefine = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("GD32F1X0"), Qt::CaseInsensitive))
            gdDefine = true;
    }
    if (!gdHeader && !gdDefine)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 GD32F1x0 上限生成的 72 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM3Gd32f1x0Profile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

// M3 无 FPU：floatAbi=soft + multilib thumb/v7-m/nofp（离线真编译验证：
// -mcpu=cortex-m3 链接产出 soft-float ABI ELF，__ARM_ARCH_7EM__ 且 __ARM_FP 未定义）。
ProcessorProfile CM3Gd32f1x0Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3Gd32f1x0Profile::systemHeaderName() const
{
    return QStringLiteral("system_gd32f1x0.h");
}

quint32 CM3Gd32f1x0Profile::maxClockHz() const
{
    return 72000000u;
}

QString CM3Gd32f1x0Profile::gpioPortRange() const
{
    // RCU_AHBEN 位宏实盘：PAEN@17/PBEN@18/PCEN@19/PDEN@20/PFEN@22——端口
    // A/B/C/D/F，无 E（GD32F130xx datasheet 引脚表同口径）。
    return QStringLiteral("ABCDF");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）。GD 宏式三行：
// CTL 2bit/pin = 01（OUT）、PUD 2bit/pin = 00（浮空）、OMODE 1bit/pin = 0（推挽）。
// 与 E23 站同款（F1x0 的 CTL/PUD/OMODE 宏同 E23）；输出脚不碰 AFSEL0/1。
QStringList CM3Gd32f1x0Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    const int shift = pin * 2;
    QStringList out;
    out << ahbenClockLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：GPIO_CTL 2bit/pin = 01（OUT） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（GD32F1x0 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    GPIO_CTL(%1) = (GPIO_CTL(%1) & ~(0x3u << %2)) | (0x1u << %2);")
               .arg(portExpr).arg(shift);
    out << QStringLiteral("    GPIO_PUD(%1) &= ~(0x3u << %2);   /* 浮空 */").arg(portExpr).arg(shift);
    out << QStringLiteral("    GPIO_OMODE(%1) &= ~(0x1u << %2);  /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM3Gd32f1x0Profile::uartPlans() const
{
    // 引脚与复用编号取自 GD32F130xx datasheet AF 表（Table 2-9 坐标级抽取实锤）：
    // USART0 TX=PA9/RX=PA10=AF1；USART1 TX=PA2/RX=PA3=AF2（注脚：PA2/3 的
    // AF2=USART1 仅 x6/x8 器件——门禁器件 GD32F130C8 无冲突；与 E23 的
    // AF1/AF4 不同，网上博客写 USART1=AF4/AF1 的都不适用于 F1x0）。
    // 方案表 USART1 在前（向导 P3 默认串口 = 首方案，HC32 站先例）。
    // 外设时钟：USART0 在 RCU_APB2EN@14、USART1 在 RCU_APB1EN@17（GD 位宏名）；
    // APB 分频编码 = ST 老式非连续（0=÷1 4=÷2 5=÷4 6=÷8 7=÷16），APB1PSC@8..10、
    // APB2PSC@11..13，uartCode 按方案行 onApb1 选移位基址——F1x0 的 APB1 有
    // 36M 上限（本档案 APB1 一律 DIV2），读实际位算波特率是硬需求不是保险。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1EN"),
         QStringLiteral("RCU_APB1EN_USART1EN"), QStringLiteral("RCU_AHBEN_PAEN"), true, 2u},
        {QStringLiteral("USART0"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2EN"),
         QStringLiteral("RCU_APB2EN_USART0EN"), QStringLiteral("RCU_AHBEN_PAEN"), false, 1u},
    };
}

// 合成 system_gd32f1x0.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM3Gd32f1x0Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_gd32f1x0.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_GD32F1X0_H\n"
           << "#define SYSTEM_GD32F1X0_H\n"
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
           << "#endif /* SYSTEM_GD32F1X0_H */\n";
    return out;
}

} // namespace McuPack::Domain
