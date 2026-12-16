// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.191：CM3Hk32f103a 档案的「数据与胶水」半边。时钟整文件在
// cm3_hk32f103a_clock.cpp，串口发送体在 cm3_hk32f103a_uart.cpp。
//
// 寄存器事实（航顺官方 Libraries/CMSIS/HK32F103xxxxA/Include/hk32f103xxxxa.h）：
//   * 器件头是 bit-mask 宏风格：RCC_CFGR_PLLMULL_Pos=18 / _Mask=0xF<<18，
//     RCC_CFGR_PLLSRC_Pos=16，RCC_CFGR_HPRE/PPRE1/PPRE2 同 ST F1 位置；
//     ST 风格的 RCC_CFGR_PLLMULL12 等常量只存在于官方 system_hk32f103xxxxa.c 里；
//   * 时钟（官方 SetSysClockTo96_HSE8M_PLL）：HSE 8M ×12 = 96 MHz，FLASH
//     Latency=4（FLASH_Latency_4），HPRE=÷1、PPRE2=÷1、PPRE1=÷2；
//   * GPIO 同 ST F103：RCC->APB2ENR 的 IOPAEN..IOPEEN（A~E 五口）、CRL/CRH 4bit；
//   * USART1/2/3 同 ST F103 引脚（PA9/10、PA2/3、PB10/11），寄存器 SR/DR/BRR/CR1。

#include "cm3_hk32f103a_profile.h"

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

QString CM3Hk32f103aProfile::id() const
{
    return QStringLiteral("cm3-hk32f103a");
}

// 系列门槛：只有 HK32F103xxxxA（新版 A 系列）归本档案。旧 HK32F103（非 A）DFP
// 与它器件名有重叠（HK32F103RCT6 等两边都有），不能只看前缀——用三条证据认领：
//   1) 器件头文件名 hk32f103xxxxa.h（合并 pack 的 compile@header）；
//   2) packName 含 HK32F103xxxxA（HKMicroChip.HK32F103xxxxA_DFP）；
//   3) 器件名 HK32F103* 且以 A 结尾（C8T6A / CBT6A / …，旧系列无此后缀）。
CoreSupport CM3Hk32f103aProfile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool hkHeader = header.compare(QLatin1String("hk32f103xxxxa.h"), Qt::CaseInsensitive) == 0;
    const bool hkPack = dev.packName.contains(QLatin1String("HK32F103xxxxA"), Qt::CaseInsensitive);
    const bool hkA = dev.name.startsWith(QLatin1String("HK32F103"), Qt::CaseInsensitive)
                     && dev.name.endsWith(QLatin1Char('A'), Qt::CaseInsensitive);
    if (!hkHeader && !hkPack && !hkA)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 HK32F103A 上限生成的 96 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM3Hk32f103aProfile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

// M3 无 FPU：soft-float + multilib thumb/v7-m/nofp（同 cm3-f1）。
ProcessorProfile CM3Hk32f103aProfile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3Hk32f103aProfile::systemHeaderName() const
{
    return QStringLiteral("system_hk32f103xxxxa.h");
}

quint32 CM3Hk32f103aProfile::maxClockHz() const
{
    return 96000000u;
}

QString CM3Hk32f103aProfile::gpioPortRange() const
{
    // 器件头实盘：RCC_APB2ENR 只有 IOPAEN..IOPEEN（A~E）。
    return QStringLiteral("ABCDE");
}

QStringList CM3Hk32f103aProfile::gpioInitLines(const QString &portLetter, const QString &portExpr,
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

QVector<UartPlan> CM3Hk32f103aProfile::uartPlans() const
{
    // 与 ST F103 同脚位；USART1 在 APB2，USART2/3 在 APB1（APB1 最高 48 MHz）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_APB2ENR_IOPAEN"), false},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART2EN"), QStringLiteral("RCC_APB2ENR_IOPAEN"), true},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART3EN"), QStringLiteral("RCC_APB2ENR_IOPBEN"), true},
    };
}

// 合成 system_hk32f103xxxxa.h：合并 pack 已带官方头（只有 extern 声明，无宏冲突）；
// 此函数只在 pack 缺该头时兜底，声明与 src/system_clock.c 一一对应。
QString CM3Hk32f103aProfile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。 */\n"
           << "#ifndef __SYSTEM_HK32F103xxxxA_H\n"
           << "#define __SYSTEM_HK32F103xxxxA_H\n"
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
           << "#endif /* __SYSTEM_HK32F103xxxxA_H */\n";
    return out;
}

} // namespace McuPack::Domain