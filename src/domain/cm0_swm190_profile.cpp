// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.174 §6.6.33：CM0Swm190 档案的"数据与胶水"半边。时钟树整文件在
// cm0_swm190_clock.cpp，串口硬件代码块在 cm0_swm190_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。
// SWM190 是**结构体式**（SYS->CLKEN0/1 / GPIOA->ODR / UART0->BAUD），不是
// ST 的 RCC-> 结构、不是 GD 的 REG32 函数宏、不是 HDSC 的实例宏——渲染器
// 按档案 id 走 swm190 分支（LED 电平/翻转都走 GPIOx->ODR）。

#include "cm0_swm190_profile.h"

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

QString CM0Swm190Profile::id() const
{
    return QStringLiteral("cm0-swm190");
}

// 系列门槛：pdsc 无 define 属性（compile 只有 header），所以用设备头名
// SWM190.h 与器件名前缀 SWM190 双路判定（x9/xB 两器件共用一头）。
// 64 MHz 是 pdsc Dclock 上限；首版目标 48 MHz（官方 SYS_CLK 默认档），
// maxClockHz 记上限，超过 64M 才拒。
CoreSupport CM0Swm190Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool swmHeader = header.compare(QLatin1String("SWM190.h"), Qt::CaseInsensitive) == 0;
    const bool swmName = dev.name.startsWith(QLatin1String("SWM190"), Qt::CaseInsensitive);
    if (!swmHeader && !swmName)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 SWM190 pdsc Dclock 上限记录的 64 MHz；首版按官方默认 48 MHz 内部 HRC 生成。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM0Swm190Profile::coreHeader() const
{
    return QStringLiteral("core_cm0.h");
}

// M0 无 FPU：soft + multilib thumb/v6-m/nofp（离线真编译验证：
// -mcpu=cortex-m0 链接产出 armv6-m soft-float ELF，__ARM_ARCH_6M__ 且 __ARM_FP 未定义）。
ProcessorProfile CM0Swm190Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m0");
    p.cpu = QStringLiteral("cortex-m0");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v6-m/nofp");
    return p;
}

QString CM0Swm190Profile::systemHeaderName() const
{
    return QStringLiteral("system_SWM190.h");
}

quint32 CM0Swm190Profile::maxClockHz() const
{
    // pdsc Dclock=64M（PLL 可达上限）；首版目标 48M（官方 SYS_CLK_48MHz 默认）。
    return 64000000u;
}

QString CM0Swm190Profile::gpioPortRange() const
{
    // SWM190.h 实盘：CLKEN0 GPIOA..D @0..3 + CLKEN1 GPIOE @0（五个端口全有）。
    return QStringLiteral("ABCDE");
}

// mode 沿用渲染器的 0x2 = 推挽输出编码。SWM190 的方向是 1bit/pin 在 GPIOx->DIR
// （0 输入 / 1 输出），电平在 GPIOx->ODR（读改写同一寄存器）——无 ST 的
// MODER/OTYPER、无 GD 的 CTL/PUD/OMODE；端口时钟按 A-D / E 分 CLKEN0/1。
QStringList CM0Swm190Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                             int pin, unsigned mode) const
{
    QStringList out;
    const QString letter = portLetter.toUpper();
    if (letter == QStringLiteral("E"))
        out << QStringLiteral("    SYS->CLKEN1 |= SYS_CLKEN1_GPIOE_Msk;   /* E 口时钟在 CLKEN1 */");
    else
        out << QStringLiteral("    SYS->CLKEN0 |= SYS_CLKEN0_GPIO%1_Msk;   /* A-D 口时钟在 CLKEN0 */")
                   .arg(letter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* GPIO 模式 0x2：推挽输出（DIR 1bit/pin = 1） */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（SWM190 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    %1->DIR |= (1u << %2);   /* 输出 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM0Swm190Profile::uartPlans() const
{
    // SWM190 官方默认 PA0=RX / PA1=TX（func=1，与 SWM181 的 PA0=TX/PA1=RX
    // 极性相反）。四路 UART 只放 UART0 一个方案——首版最小骨架，P3 默认串口即它。
    // 时钟：SYS->CLKEN0 的 UART0@6 / GPIOA@0（无 APB 分频概念）。
    return {
        {QStringLiteral("UART0"), QStringLiteral("GPIOA"), 1, 0, QStringLiteral("CLKEN0"),
         QStringLiteral("SYS_CLKEN0_UART0_Msk"), QStringLiteral("SYS_CLKEN0_GPIOA_Msk"), false, 0u},
    };
}

// 合成 system_SWM190.h：正常路径 pack 的 DeviceSupport 里自带该头（声明式，
// 会被 extraHeaderDirs 拷进 include/），不会走到合成；这段只为头缺失的 pack
// 兜底。声明与 src/system_clock.c 一一对应——包含官方 switchTo24/48MHz API，
// 因为 SWM190.h 会 #include "system_SWM190.h"。
QString CM0Swm190Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 DeviceSupport 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_SWM190.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef __SYSTEM_SWM190_H__\n"
           << "#define __SYSTEM_SWM190_H__\n"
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
           << "extern void switchTo24MHz(void);\n"
           << "extern void switchTo48MHz(void);\n"
           << "\n"
           << "#ifdef __cplusplus\n"
           << "}\n"
           << "#endif\n"
           << "\n"
           << "#endif /* __SYSTEM_SWM190_H__ */\n";
    return out;
}

} // namespace McuPack::Domain
