// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.192：CM3Ch32f103 档案的「数据与胶水」半边。时钟整文件在
// cm3_ch32f103_clock.cpp，串口发送体在 cm3_ch32f103_uart.cpp。
//
// 寄存器事实（沁恒官方 Keil.WCH32F1xx_DFP 1.0.2，Device/Include/ch32f10x.h）：
//   * RCC 寄存器字段是 CTLR / CFGR0 / APB2PCENR / APB1PCENR（ST 的 CR/CFGR/
//     APB2ENR/APB1ENR），GPIO 是 CFGLR / CFGHR / OUTDR / BSHR / BCR；
//   * 时钟：RCC_CFGR0 位布局与 ST F1 相同（SW[1:0]、SWS[3:2]、PPRE1[10:8]、
//     PLLSRC=bit16、PLLXTPRE=bit17、PLLMULL[21:18] 编码=倍数-2），
//     FLASH->ACTLR 的 LATENCY=2（72 MHz）/ PRFTBE=0x10；
//   * GPIO 时钟在 RCC->APB2PCENR 的 RCC_IOPAEN..RCC_IOPDEN（A~D 四口）；
//   * USART1/2/3 同 ST F103 脚位（PA9/10、PA2/3、PB10/11），寄存器
//     SR/DR/BRR/CR1 在 WCH 头里叫 STATR/DATAR/BRR/CTLR1；
//   * 器件头 ch32f10x.h 末尾无条件 #include "ch32f10x_conf.h"（SPL/REG 都需要它）。

#include "cm3_ch32f103_profile.h"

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

QString CM3Ch32f103Profile::id() const
{
    return QStringLiteral("cm3-ch32f103");
}

// 系列门槛：CH32F103（DFP 1.0.2 三器件 CH32F103C6/C8/R8）。三条证据任一命中：
//   1) 器件头 ch32f10x.h（pdsc compile@header）；
//   2) packName 含 WCH32F1xx（Keil.WCH32F1xx_DFP）；
//   3) 器件名以 CH32F103 开头。
CoreSupport CM3Ch32f103Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool chHeader = header.compare(QLatin1String("ch32f10x.h"), Qt::CaseInsensitive) == 0;
    const bool chPack = dev.packName.contains(QLatin1String("WCH32F1xx"), Qt::CaseInsensitive);
    const bool chName = dev.name.startsWith(QLatin1String("CH32F103"), Qt::CaseInsensitive);
    if (!chHeader && !chPack && !chName)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 CH32F103 上限生成的 72 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM3Ch32f103Profile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

// M3 无 FPU：soft-float + multilib thumb/v7-m/nofp（同 cm3-f1）。
ProcessorProfile CM3Ch32f103Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3Ch32f103Profile::systemHeaderName() const
{
    return QStringLiteral("system_ch32f10x.h");
}

quint32 CM3Ch32f103Profile::maxClockHz() const
{
    return 72000000u;
}

QString CM3Ch32f103Profile::gpioPortRange() const
{
    // 器件头实盘：RCC_APB2PCENR 只定义 RCC_IOPAEN..RCC_IOPDEN（A~D）。
    return QStringLiteral("ABCD");
}

QStringList CM3Ch32f103Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                               int pin, unsigned mode) const
{
    QStringList out;
    out << QStringLiteral("    RCC->APB2PCENR |= RCC_IOP%1EN;").arg(portLetter.toUpper());
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出 2 MHz：MODE=10, CNF=00 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1 */").arg(QString::number(mode, 16).toUpper());
    // WCH 的 GPIO 配置寄存器叫 CFGLR/CFGHR，4bit 布局与 ST F103 CRL/CRH 相同。
    const bool low = pin < 8;
    const int shift = (low ? pin : pin - 8) * 4;
    const QString cfg = low ? QStringLiteral("CFGLR") : QStringLiteral("CFGHR");
    const QString hex = QString::number(mode, 16).toUpper();
    out << QStringLiteral("    %1->%2 = (%1->%2 & ~(0xFu << %3)) | (0x%4 << %3);")
               .arg(portExpr, cfg).arg(shift).arg(hex);
    return out;
}

QVector<UartPlan> CM3Ch32f103Profile::uartPlans() const
{
    // 与 ST F103 同脚位；USART1 在 APB2，USART2/3 在 APB1（APB1 最高 48 MHz）。
    // 注意：ch32f10x.h 漏定义 RCC_USART3EN 宏（ch32f10x_rcc.h 的
    // RCC_APB1Periph_USART3 = 0x00040000 有），时钟位名保留给 SPL 常量翻译，
    // 寄存器代码里的字面量在 cm3_ch32f103_uart.cpp 里按位值露出。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2PCENR"),
         QStringLiteral("RCC_USART1EN"), QStringLiteral("RCC_IOPAEN"), false},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1PCENR"),
         QStringLiteral("RCC_USART2EN"), QStringLiteral("RCC_IOPAEN"), true},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1PCENR"),
         QStringLiteral("RCC_USART3EN"), QStringLiteral("RCC_IOPBEN"), true},
    };
}

// 合成 system_ch32f10x.h：官方头把 SystemCoreClock 声明成 unsigned int，
// 与生成代码（main/syscalls/system_clock）的 uint32_t 在 ARM GCC 下是不同类型
// （uint32_t = long unsigned int）会报 conflicting types；家族特征设了
// overridesPackSystemHeader=true，统一改用本头（uint32_t 一致）。
QString CM3Ch32f103Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。 */\n"
           << "#ifndef __SYSTEM_CH32F10x_H\n"
           << "#define __SYSTEM_CH32F10x_H\n"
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
           << "#endif /* __SYSTEM_CH32F10x_H */\n";
    return out;
}

} // namespace McuPack::Domain