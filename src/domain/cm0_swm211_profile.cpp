// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.176 §6.6.38：CM0Swm211 档案的"数据与胶水"半边。时钟树整文件在
// cm0_swm211_clock.cpp，串口硬件代码块在 cm0_swm211_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。
// SWM211 是**结构体式**（SYS->CLKEN0 / GPIOA->ODR / UART0->BAUD），与
// 190/201 同代（共用 SWM2X1.h），但不是 ST 的 RCC-> / GD 的 REG32 宏 /
// HDSC 实例宏；渲染器按档案 id 走 swm211 分支（LED 电平/翻转走 GPIOx->ODR，
// 与 190/201 并列钉住）。

#include "cm0_swm211_profile.h"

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

QString CM0Swm211Profile::id() const
{
    return QStringLiteral("cm0-swm211");
}

// 系列门槛：pdsc 无 define 属性（compile 只有 header，CHIP_SWM211 宏由设备头
// SWM2X1.h 内部条件编译决定），所以用设备头名 SWM211.h 与器件名前缀 SWM211
// 双路判定。头名不同与 SWM201 天然互斥（不能认 SWM2X1.h——201/211 共用）。
// 90 MHz 是官方描述 "up to 90MHz" 的硬件上限（PLL FBDIV=45 档）；pdsc
// Dclock=60M 是官方默认档——首版目标 60M PLL，超过 90M 才拒。
CoreSupport CM0Swm211Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool swmHeader = header.compare(QLatin1String("SWM211.h"), Qt::CaseInsensitive) == 0;
    const bool swmName = dev.name.startsWith(QLatin1String("SWM211"), Qt::CaseInsensitive);
    if (!swmHeader && !swmName)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 SWM211 硬件上限 90 MHz（pdsc Dclock=60M 为官方默认档）；首版按官方默认 60M PLL 生成。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0Swm211Profile::coreHeader() const
{
    return QStringLiteral("core_cm0.h");
}

// M0 无 FPU：soft + multilib thumb/v6-m/nofp（离线真编译验证：
// -mcpu=cortex-m0 链接产出 armv6-m soft-float ELF，__ARM_ARCH_6M__ 且 __ARM_FP 未定义）。
ProcessorProfile CM0Swm211Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0");
    p.cpu = QStringLiteral("cortex-m0");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0Swm211Profile::systemHeaderName() const
{
    return QStringLiteral("system_SWM211.h");
}

quint32 CM0Swm211Profile::maxClockHz() const
{
    // 官方描述 "up to 90MHz"（PLL FBDIV=45 档）；pdsc Dclock=60M 是官方默认档。
    return 90000000u;
}

QString CM0Swm211Profile::gpioPortRange() const
{
    // SWM211.h 实锤：只有 GPIOA / GPIOB / GPIOM（无 C/D/E），CLKEN0 @0/1/4。
    return QStringLiteral("ABM");
}

// mode 沿用渲染器的 0x2 = 推挽输出编码。SWM211 的方向是 1bit/pin 在 GPIOx->DIR
// （0 输入 / 1 输出），电平在 GPIOx->ODR（读改写同一寄存器）——无 ST 的
// MODER/OTYPER、无 GD 的 CTL/PUD/OMODE；端口时钟全在 SYS->CLKEN0（无 CLKEN1——
// 211 的 CLKEN1 只有 IOFILT/BTIMR/QEI，模板用不到）。
QStringList CM0Swm211Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                             int pin, unsigned mode) const
{
    QStringList out;
    const QString letter = portLetter.toUpper();
    out << QStringLiteral("    SYS->CLKEN0 |= SYS_CLKEN0_GPIO%1_Msk;   /* A/B/M 口时钟都在 CLKEN0 */")
               .arg(letter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* GPIO 模式 0x2：推挽输出（DIR 1bit/pin = 1） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（SWM211 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1->DIR |= (1u << %2);   /* 输出 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0Swm211Profile::uartPlans() const
{
    // SWM211 官方默认 PA0=RX / PA1=TX（func=3——190 是 1、201 是 2，三代各不同；
    // 官方 SWM211_port.h：PORTA_PIN0_UART0_RX=3 / PORTA_PIN1_UART0_TX=3）。
    // 时钟：SYS->CLKEN0 的 UART0@6 / GPIOA@0（无 APB 分频概念）。
    return {
        {QStringLiteral("UART0"), QStringLiteral("GPIOA"), 1, 0, QStringLiteral("CLKEN0"),
         QStringLiteral("SYS_CLKEN0_UART0_Msk"), QStringLiteral("SYS_CLKEN0_GPIOA_Msk"), false, 0u},
    };
}

// 合成 system_SWM211.h：正常路径 pack 的 DeviceSupport 里自带该头（声明式，
// 会被 extraHeaderDirs 拷进 include/），不会走到合成；这段只为头缺失的 pack
// 兜底。声明与 src/system_clock.c 一一对应——包含官方 PLLInit/switchTo12MHz/
// switchToPLL API，以及 ROM IAP Flash 适应位所依赖的 SystemCoreClockUpdate。
QString CM0Swm211Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 DeviceSupport 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_SWM211.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef __SYSTEM_SWM211_H__\n"
           << "#define __SYSTEM_SWM211_H__\n"
           << "\n"
           << "#include <stdint.h>\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "extern \"C\" {\n"
           << "#endif\n"
           << "\n"
           << "extern uint32_t SystemCoreClock;\n"
           << "extern uint32_t CyclesPerUs;\n"
           << "extern volatile unsigned char g_mcupack_clock_failed;\n"
           << "extern void SystemInit(void);\n"
           << "extern void SystemCoreClockUpdate(void);\n"
           << "extern void SystemClock_Config(void);\n"
           << "extern void switchTo12MHz(void);\n"
           << "extern void PLLInit(void);\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "}\n"
           << "#endif\n"
           << "\n"
           << "#endif /* __SYSTEM_SWM211_H__ */\n";
    return out;
}

} // namespace McuPack::Domain
