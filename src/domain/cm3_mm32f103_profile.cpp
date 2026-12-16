// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.190：CM3Mm32f103 档案的「数据与胶水」半边。时钟整文件在
// cm3_mm32f103_clock.cpp，串口发送体在 cm3_mm32f103_uart.cpp。
//
// 寄存器事实（MindMotion DFP 1.4.8 的 Device/MM32F103x8xB/Include/MM32F103x8xB.h
// 与 UM_MM32F103xx Ver1.69 第 6/20 章实盘核对）：
//   * GPIO 同 ST F103：CRL/CRH 每脚 4 位（MODE[1:0] + CNF[1:0]），ODR/BSRR/BRR；
//     端口时钟 RCC->APB2ENR 的 IOPAEN@2 .. IOPGEN@8。
//   * RCC->CFGR 的 HPRE/PPRE1/PPRE2/PLLSRC 与 ST 同布局；但 PLL 倍频/分频不在
//     CFGR，而在 RCC->CR 的 PLLDN[31:26]（N=PLLDN+1）/ PLLDM[22:20]（M=PLLDM+1）：
//     F_CLKO = F_REFIN × N / M（UM 6.3.1），PLLSRC=1 时 F_REFIN=HSE。
//   * UART 是 MM32 自有外设：TDR/RDR/CSR/ISR/IER/ICR/GCR/CCR/BRR/FRA；
//     f_baud = f_PCLK / (16 × UARTDIV)，UARTDIV = BRR + FRA/16（UM 20.3.4）。
//   * 本 DFP 无库源码（HAL_conf.h 亦不随包，仅 USE_STDPERIPH_DRIVER 时才 include）→ REG-only。

#include "cm3_mm32f103_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

// MM32F103x8/xB 的 pdsc Dname 形态：MM32F103 + 封装字母 + 容量位(8=64K / B=128K) + T/U。
// 容量位在索引 9；xC/xE 等其它子族（另一份 DFP）不归本档案。
bool isX8xBName(const QString &name)
{
    if (!name.startsWith(QLatin1String("MM32F103"), Qt::CaseInsensitive) || name.size() < 10)
        return false;
    const QChar density = name.at(9).toUpper();
    return density == QLatin1Char('8') || density == QLatin1Char('B');
}

// 每脚 4 位：pin 0..7 在 CRL，8..15 在 CRH；ST F103 编码（MODE[1:0] 低、CNF[1:0] 高）。
QString gpioNibbleLine(const QString &portExpr, int pin, unsigned value)
{
    const QString reg = pin < 8 ? QStringLiteral("CRL") : QStringLiteral("CRH");
    const int shift = (pin % 8) * 4;
    return QStringLiteral("    %1->%2 = (%1->%2 & ~(0xFu << %3)) | (0x%4u << %3);")
        .arg(portExpr, reg).arg(shift).arg(value, 1, 16, QLatin1Char('0'));
}

} // namespace

QString CM3Mm32f103Profile::id() const
{
    return QStringLiteral("cm3-mm32f103");
}

CoreSupport CM3Mm32f103Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool mmHeader = header.compare(QLatin1String("mm32f103x8xb.h"), Qt::CaseInsensitive) == 0;
    if (!mmHeader && !isX8xBName(dev.name))
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz())
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 MM32F103 上限生成的 96 MHz 时钟树。")
                          .arg(dev.clockHz)};
    return {true, QString()};
}

QString CM3Mm32f103Profile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

// M3 无 FPU：soft-float + multilib thumb/v7-m/nofp（同 cm3-f1）。
ProcessorProfile CM3Mm32f103Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3Mm32f103Profile::systemHeaderName() const
{
    return QStringLiteral("system_MM32F103x8xB.h");
}

quint32 CM3Mm32f103Profile::maxClockHz() const
{
    return 96000000u;
}

QString CM3Mm32f103Profile::gpioPortRange() const
{
    // RCC_APB2ENR 位宏实盘：IOPAEN@2 .. IOPGEN@8（A~G）。
    return QStringLiteral("ABCDEFG");
}

QStringList CM3Mm32f103Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    QStringList out;
    out << QStringLiteral("    RCC->APB2ENR |= RCC_APB2ENR_IOP%1EN;").arg(portLetter.toUpper());
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出 50 MHz：MODE=11, CNF=00（每脚 4 位 = 0x3） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（MM32F103 档案只翻译 0x2 = 推挽输出） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << gpioNibbleLine(portExpr, pin, 0x3u);
    return out;
}

QVector<UartPlan> CM3Mm32f103Profile::uartPlans() const
{
    // MM32F103 的 UART 叫 UART1/2/3（器件头里的外设指针名），默认引脚无重映射：
    // UART1 TX=PA9/RX=PA10（APB2ENR@14，APB2）；UART2 TX=PA2/RX=PA3（APB1ENR@17）；
    // UART3 TX=PB10/RX=PB11（APB1ENR@18）。方案表 UART1 在前（CLI 默认回退）。
    return {
        {QStringLiteral("UART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_UART1EN"), QStringLiteral("RCC_APB2ENR_IOPAEN"), false},
        {QStringLiteral("UART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_UART2EN"), QStringLiteral("RCC_APB2ENR_IOPAEN"), true},
        {QStringLiteral("UART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_UART3EN"), QStringLiteral("RCC_APB2ENR_IOPBEN"), true},
    };
}

QString CM3Mm32f103Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 对应的官方 system 头在 pack 的\n"
           << "   Device/MM32F103x8xB/Source/ 下（不在 Device/Include），按 include/ 布局随工程\n"
           << "   生成这一份声明头，与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_MM32F103x8xB.c —— 那份自带 SystemInit，会与\n"
           << "   src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_MM32F103X8XB_H\n"
           << "#define SYSTEM_MM32F103X8XB_H\n"
           << "\n#include <stdint.h>\n"
           << "\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
           << "\nextern uint32_t SystemCoreClock;\n"
           << "extern void SystemInit(void);\n"
           << "extern void SystemCoreClockUpdate(void);\n"
           << "\n#ifdef __cplusplus\n}\n#endif\n"
           << "\n#endif /* SYSTEM_MM32F103X8XB_H */\n";
    return out;
}

} // namespace McuPack::Domain