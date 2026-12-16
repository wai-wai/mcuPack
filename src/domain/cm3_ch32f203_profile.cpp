// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.193：CM3Ch32f203 档案的「数据与胶水」半边。时钟在 cm3_ch32f203_clock.cpp，
// 串口发送体在 cm3_ch32f203_uart.cpp。
//
// 实盘事实（Keil.WCH32F2xx_DFP 1.0.3，Device/Include/ch32f20x.h）：
//   * 寄存器命名与 CH32F103 同方言：RCC CTLR/CFGR0/APB2PCENR/APB1PCENR，
//     GPIO CFGLR/CFGHR/OUTDR/BSHR/BCR，USART STATR/DATAR/BRR/CTLR1；
//   * 器件头末尾无条件 #include "ch32f20x_conf.h"（REG/SPL 都要 conf）；
//   * RCC_APB2PCENR 位宏 RCC_IOPAEN..RCC_IOPDEN（A~D），RCC_USART1EN/2EN；
//     RCC_USART3EN 在器件头仍漏定义（ch32f20x_rcc.h 的 RCC_APB1Periph_USART3
//     = 0x00040000 有）；
//   * HSE_VALUE 固定 8 MHz（D8W 才 32 MHz，本档案不支持 D8W）；
//   * system_ch32f20x.h 声明 uint32_t SystemCoreClock —— 与生成代码一致，无需接管。

#include "cm3_ch32f203_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

} // namespace

QString CM3Ch32f203Profile::id() const
{
    return QStringLiteral("cm3-ch32f203");
}

// 门槛：三路任一命中（器件头 ch32f20x.h / packName 含 WCH32F2xx / 名字 CH32F203*）。
// 命中后只放行 CH32F203 子系列（默认 D6 编码）；F205/F207/F208 的时钟编码/晶振不同，
// 返回明确错误而不是误生成。
CoreSupport CM3Ch32f203Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool chHeader = header.compare(QLatin1String("ch32f20x.h"), Qt::CaseInsensitive) == 0;
    const bool chPack = dev.packName.contains(QLatin1String("WCH32F2xx"), Qt::CaseInsensitive);
    const bool chName = dev.name.startsWith(QLatin1String("CH32F203"), Qt::CaseInsensitive);
    if (!chHeader && !chPack && !chName)
        return {false, QString()};
    if (!chName) {
        return {true, QStringLiteral("[MCU-E005] CH32F20x 当前只接入 CH32F203 子系列；%1 属于 F205/F207/F208"
                                     "（PLL 编码或 32 MHz 晶振不同），请暂选 CH32F203。").arg(dev.name)};
    }
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 CH32F203 上限生成的 144 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM3Ch32f203Profile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

ProcessorProfile CM3Ch32f203Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3Ch32f203Profile::systemHeaderName() const
{
    return QStringLiteral("system_ch32f20x.h");
}

quint32 CM3Ch32f203Profile::maxClockHz() const
{
    return 144000000u;
}

QString CM3Ch32f203Profile::gpioPortRange() const
{
    // 器件头 RCC_APB2PCENR 只给 RCC_IOPAEN..RCC_IOPDEN（A~D）。
    return QStringLiteral("ABCD");
}

QStringList CM3Ch32f203Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                               int pin, unsigned mode) const
{
    QStringList out;
    out << QStringLiteral("    RCC->APB2PCENR |= RCC_IOP%1EN;").arg(portLetter.toUpper());
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出 2 MHz：MODE=10, CNF=00 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1 */").arg(QString::number(mode, 16).toUpper());
    const bool low = pin < 8;
    const int shift = (low ? pin : pin - 8) * 4;
    const QString cfg = low ? QStringLiteral("CFGLR") : QStringLiteral("CFGHR");
    const QString hex = QString::number(mode, 16).toUpper();
    out << QStringLiteral("    %1->%2 = (%1->%2 & ~(0xFu << %3)) | (0x%4 << %3);")
               .arg(portExpr, cfg).arg(shift).arg(hex);
    return out;
}

QVector<UartPlan> CM3Ch32f203Profile::uartPlans() const
{
    // 同 ST F103/CH32F103 脚位：USART1 PA9/10@APB2，USART2 PA2/3、USART3 PB10/11@APB1。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2PCENR"),
         QStringLiteral("RCC_USART1EN"), QStringLiteral("RCC_IOPAEN"), false},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1PCENR"),
         QStringLiteral("RCC_USART2EN"), QStringLiteral("RCC_IOPAEN"), true},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1PCENR"),
         QStringLiteral("RCC_USART3EN"), QStringLiteral("RCC_IOPBEN"), true},
    };
}

// 合成 system_ch32f20x.h：官方头已是 uint32_t 声明（与生成代码一致），
// 正常走 pack 原版；仅当 pack 缺该头时由生成器拿这份兜底。
QString CM3Ch32f203Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成的兜底声明头（pack 缺 " << deviceHeader << " 配套 system 头时使用）*/\n"
           << "#ifndef __SYSTEM_CH32F20x_H\n"
           << "#define __SYSTEM_CH32F20x_H\n"
           << "#include <stdint.h>\n"
           << "#ifdef __cplusplus\n"
           << "extern \"C\" {\n"
           << "#endif\n"
           << "extern uint32_t SystemCoreClock;\n"
           << "extern void SystemInit(void);\n"
           << "extern void SystemCoreClockUpdate(void);\n"
           << "#ifdef __cplusplus\n"
           << "}\n"
           << "#endif\n"
           << "#endif /* __SYSTEM_CH32F20x_H */\n";
    return out;
}

} // namespace McuPack::Domain