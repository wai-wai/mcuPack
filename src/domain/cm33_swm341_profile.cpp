// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.179 §6.6.45：CM33Swm341 档案的"数据与胶水"半边。时钟树整文件在
// cm33_swm341_clock.cpp，串口硬件代码块在 cm33_swm341_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。
// SWM341 是**结构体式**（SYS->CLKEN0 / GPIOA->ODR / UART0->BAUD），与 190/
// 201/211/260 同代（GPIO ODR + FUNC0/1 4bit 复用 + UART BAUD/FRAC），但内核
// 是 CM33+DSP+SP_FPU——processor 走现有 cm33-l5/u5/h5 体系（fpv5-sp-d16 /
// hard / thumb/v8-m.main+fp/hard，勘察 GCC 10.3 multilib 实锤同目录）。

#include "cm33_swm341_profile.h"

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

QString CM33Swm341Profile::id() const
{
    return QStringLiteral("cm33-swm341");
}

// 系列门槛：pdsc 无 define 属性（compile 只有 header），所以用设备头名
// SWM341.h 与器件名前缀 SWM341 双路判定（SWM341.h 独立自足，非 2X1 宏壳）。
// 140 MHz 是官方描述 "up to 140MHz" 的硬件上限；pdsc Dclock=120M 是官方
// 默认档——首版目标 120M，超过 140M 才拒。
CoreSupport CM33Swm341Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool swmHeader = header.compare(QLatin1String("SWM341.h"), Qt::CaseInsensitive) == 0;
    const bool swmName = dev.name.startsWith(QLatin1String("SWM341"), Qt::CaseInsensitive);
    if (!swmHeader && !swmName)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 SWM341 硬件上限 140 MHz（pdsc Dclock=120M 为官方默认档）；首版按 120M PLL 生成。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM33Swm341Profile::coreHeader() const
{
    // SWM341.h 自身 include core_cm33.h（并先定义 __FPU_PRESENT/__DSP_PRESENT=1，
    // 见 pack CSL/SWM341/CMSIS/DeviceSupport/SWM341.h）。M33 头需要 mpu_armv8.h，
    // 与 cm33-l5/u5/h5 同口径。
    return QStringLiteral("core_cm33.h");
}

// CM33 + DSP + SP_FPU：fpv5-sp-d16 / hard / thumb/v8-m.main+fp/hard。
// 勘察离线实锤（GCC 10.3）：-mcpu=cortex-m33 -mfloat-abi=hard 落该 runtimeDir，
// ±nodsp 同目录（GCC 10.3 不分 DSP 变体），与 cm33-l5/u5/h5 完全相同。
ProcessorProfile CM33Swm341Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m33");
    p.cpu = QStringLiteral("cortex-m33");
    p.fpu = QStringLiteral("fpv5-sp-d16");
    p.floatAbi = QStringLiteral("hard");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v8-m.main+fp/hard");
    return p;
}

QString CM33Swm341Profile::systemHeaderName() const
{
    return QStringLiteral("system_SWM341.h");
}

quint32 CM33Swm341Profile::maxClockHz() const
{
    // 官方描述 "up to 140MHz"（Flash ROM IAP 150M 档支持超频）；pdsc Dclock=120M
    // 是官方默认 SYS_CLK_PLL 档，首版固定 120M。
    return 140000000u;
}

QString CM33Swm341Profile::gpioPortRange() const
{
    // SWM341.h 实锤：GPIOA/B/C/D/E/M/N 七口；A/B/C/D/M/N 在 CLKEN0@0..5，
    // GPIOE 在 CLKEN1@0（双门控，同 190）。
    return QStringLiteral("ABCDEMN");
}

// mode 沿用渲染器的 0x2 = 推挽输出编码。SWM341 的方向是 1bit/pin 在
// GPIOx->DIR（0 输入 / 1 输出），电平在 GPIOx->ODR（读改写同一寄存器）——
// 与 190/201/211/260 同代，无 ST 的 MODER/OTYPER；端口时钟 A/B/C/D/M/N 在
// SYS->CLKEN0，E 在 SYS->CLKEN1。
QStringList CM33Swm341Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                             int pin, unsigned mode) const
{
    QStringList out;
    const QString letter = portLetter.toUpper();
    if (letter == QLatin1String("E"))
        out << QStringLiteral("    SYS->CLKEN1 |= SYS_CLKEN1_GPIOE_Msk;   /* E 口时钟在 CLKEN1 */");
    else
        out << QStringLiteral("    SYS->CLKEN0 |= SYS_CLKEN0_GPIO%1_Msk;   /* A/B/C/D/M/N 口时钟在 CLKEN0 */")
                   .arg(letter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* GPIO 模式 0x2：推挽输出（DIR 1bit/pin = 1） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（SWM341 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1->DIR |= (1u << %2);   /* 输出 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM33Swm341Profile::uartPlans() const
{
    // SWM341 官方默认 UART0 RX=PA12 / TX=PA13，func=1（官方 SWM341_port.h：
    // PORTA_PIN12_UART0_RX=1 / PORTA_PIN13_UART0_TX=1；不同于 190/201/211 的
    // PA0/PA1 和 260 的 PORTD PIN4/5）。时钟 SYS->CLKEN0 的 UART0@6 / GPIOA@0。
    return {
        {QStringLiteral("UART0"), QStringLiteral("GPIOA"), 13, 12, QStringLiteral("CLKEN0"),
         QStringLiteral("SYS_CLKEN0_UART0_Msk"), QStringLiteral("SYS_CLKEN0_GPIOA_Msk"), false, 0u},
    };
}

// 合成 system_SWM341.h：正常路径 pack 的 DeviceSupport 里自带该头（声明式，
// 会被 extraHeaderDirs 拷进 include/），不会走到合成；这段只为头缺失的 pack
// 兜底。声明与 src/system_clock.c 一一对应——包含官方 PLLInit/switchTo20MHz
// API，以及 ROM IAP Flash 参数适应所依赖的 SystemCoreClockUpdate。
QString CM33Swm341Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 DeviceSupport 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_SWM341.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef __SYSTEM_SWM341_H__\n"
           << "#define __SYSTEM_SWM341_H__\n"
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
           << "extern void switchTo20MHz(void);\n"
           << "extern void PLLInit(void);\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "}\n"
           << "#endif\n"
           << "\n"
           << "#endif /* __SYSTEM_SWM341_H__ */\n";
    return out;
}

} // namespace McuPack::Domain
