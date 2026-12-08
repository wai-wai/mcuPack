// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.178 §6.6.42：CM4Swm320 档案的"数据与胶水"半边。时钟树整文件在
// cm4_swm320_clock.cpp，串口硬件代码块在 cm4_swm320_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。
// SWM320 是**结构体式**（SYS->CLKEN / GPIOA->DATA / UART0->BAUD），渲染器按
// 档案 id 走 swm320 分支（LED 电平/翻转都走 GPIOx->DATA 读改写——同 SWM181
// 的 DATA 分支，非 190/201/211/260 的 ODR 分支）。

#include "cm4_swm320_profile.h"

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

QString CM4Swm320Profile::id() const
{
    return QStringLiteral("cm4-swm320");
}

// 系列门槛：pdsc compile 只有 header=SWM320.h（自足头），用设备头名 SWM320.h
// 与器件名前缀 SWM320 双路判定。120 MHz 是 pdsc Dclock（官方默认档即 120M）。
CoreSupport CM4Swm320Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool swmHeader = header.compare(QLatin1String("SWM320.h"), Qt::CaseInsensitive) == 0;
    const bool swmName = dev.name.startsWith(QLatin1String("SWM320"), Qt::CaseInsensitive);
    if (!swmHeader && !swmName)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 SWM320 pdsc Dclock 上限 120 MHz；按官方默认 PLL 120 MHz 生成。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM4Swm320Profile::coreHeader() const
{
    return QStringLiteral("core_cm4.h");
}

// **M4 无 FPU**（pdsc Dfpu=0）：soft + multilib thumb/v7e-m/nofp（GCC 10.3
// 实测 -print-multi-directory：-mcpu=cortex-m4 -mfloat-abi=soft → thumb/v7e-m/nofp；
// hard 才是 thumb/v7e-m+fp/hard）。
ProcessorProfile CM4Swm320Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m4");
    p.cpu = QStringLiteral("cortex-m4");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7e-m/nofp");
    return p;
}

QString CM4Swm320Profile::systemHeaderName() const
{
    return QStringLiteral("system_SWM320.h");
}

quint32 CM4Swm320Profile::maxClockHz() const
{
    // pdsc Dclock=120M，官方默认档即 120M PLL。
    return 120000000u;
}

QString CM4Swm320Profile::gpioPortRange() const
{
    // SWM320.h 实锤：GPIOA/B/C/M/N/P 六口（CLKEN @0/1/2/4/5/21——无 D/E）。
    return QStringLiteral("ABCMNP");
}

// mode 沿用渲染器的 0x2 = 推挽输出编码。SWM320 的方向是 1bit/pin 在 GPIOx->DIR
// （0 输入 / 1 输出），电平在 **GPIOx->DATA**（读写合一，同 SWM181——无 ODR）；
// 端口时钟全在 SYS->CLKEN 单寄存器（GPIOA@0/B@1/C@2/M@4/N@5/P@21）。
QStringList CM4Swm320Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                             int pin, unsigned mode) const
{
    QStringList out;
    const QString letter = portLetter.toUpper();
    out << QStringLiteral("    SYS->CLKEN |= SYS_CLKEN_GPIO%1_Msk;   /* A/B/C/M/N/P 口时钟都在 CLKEN 单寄存器 */")
               .arg(letter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* GPIO 模式 0x2：推挽输出（DIR 1bit/pin = 1） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（SWM320 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1->DIR |= (1u << %2);   /* 输出 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM4Swm320Profile::uartPlans() const
{
    // SWM320 的 UART0 无固定引脚（FUNMUX 通用映射：FUNMUX0_UART0_RXD=100 /
    // FUNMUX1_UART0_TXD=100）——约定 PA0=RX / PA1=TX（MUX 通道 0）。
    // 时钟：SYS->CLKEN 的 UART0@11 / GPIOA@0。
    return {
        {QStringLiteral("UART0"), QStringLiteral("GPIOA"), 1, 0, QStringLiteral("CLKEN"),
         QStringLiteral("SYS_CLKEN_UART0_Msk"), QStringLiteral("SYS_CLKEN_GPIOA_Msk"), false, 0u},
    };
}

// 合成 system_SWM320.h：正常路径 pack 的 DeviceSupport 里自带该头（声明式，
// 会被 extraHeaderDirs 拷进 include/），不会走到合成；这段只为头缺失的 pack
// 兜底。声明与 src/system_clock.c 一一对应——包含官方 switchCLK/PLLInit API、
// 以及 ROM IAP 四档 Flash 适应所依赖的 SystemCoreClockUpdate。
QString CM4Swm320Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 DeviceSupport 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_SWM320.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef __SYSTEM_SWM320_H__\n"
           << "#define __SYSTEM_SWM320_H__\n"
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
           << "extern void PLLInit(void);\n"
           << "extern void switchCLK_PLL(void);\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "}\n"
           << "#endif\n"
           << "\n"
           << "#endif /* __SYSTEM_SWM320_H__ */\n";
    return out;
}

} // namespace McuPack::Domain
