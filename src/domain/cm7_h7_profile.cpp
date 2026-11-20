// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.76 §6.4.4：CM7H7 档案的"数据与胶水"半边。时钟树整文件在 cm7_h7_clock.cpp
// （480 MHz + PWR VOS0 + 4WS），串口硬件代码块在 cm7_h7_uart.cpp（TXFE +
// D1/D2CFGR 运行期分频换算）；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。
// GPIO 位域与 F4/F7 同代（MODER/OTYPER/AFR/PUPDR），工具直接复用
// cm4_f4_pins.h——离线真编译实验（生成形态 + stm32h743xx.h）已实锤；
// 端口时钟在 AHB4ENR（与 F4 的 AHB1ENR 不同），由 uartPlans 的 portClockBit
// 与 gpioInitLines 的时钟行各自写对。

#include "cm7_h7_profile.h"

#include "cm4_f4_pins.h"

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

QString CM7H7Profile::id() const
{
    return QStringLiteral("cm7-h7");
}

// 系列门槛（审核问题 6）：设备头是 stm32h7xx.h 或 define 带 STM32H7 才算 H7。
// define 是 ST 新包风格（STM32H743xx/750xx/…，混合大小写），startsWith 不区分
// 大小写即可全族覆盖；与 F7 的 "STM32F7" 前缀在第 6 字符互斥（H vs F），
// 与 F4/F2/F1 互斥，注册表遍历顺序无歧义。
// 不属于 H7 → matches=false；属于 H7 但超 480 MHz 上限 → matches=true + error。
CoreSupport CM7H7Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool h7Header = header.compare(QLatin1String("stm32h7xx.h"), Qt::CaseInsensitive) == 0;
    bool h7Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32H7"), Qt::CaseInsensitive))
            h7Define = true;
    }
    if (!h7Header && !h7Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 H7 上限生成的 480 MHz 时钟树"
                                     "（且 480 MHz 仅 rev V 硅支持）。").arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM7H7Profile::coreHeader() const
{
    // core_cm7.h 需要 cachel1_armv7.h（与 F7 同，CMSIS 5.9 的 M7 头无条件 include）。
    return QStringLiteral("core_cm7.h");
}

// M7 DP FPU：fpv5-d16 hard（H743 双精度；与 F7 同 multilib，REG 档不按子系列分档）。
ProcessorProfile CM7H7Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m7");
    p.cpu = QStringLiteral("cortex-m7");
    p.fpu = QStringLiteral("fpv5-d16");
    p.floatAbi = QStringLiteral("hard");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7e-m+dp/hard");
    return p;
}

QString CM7H7Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32h7xx.h");
}

quint32 CM7H7Profile::maxClockHz() const
{
    return 480000000u;
}

QString CM7H7Profile::gpioPortRange() const
{
    // H743 LQFP144（ZG/ZIT）真实端口 A~I；J/K 在 BGA 上才有。同 F4 口径，
    // 选了封装上不存在的端口在编译/链接期暴露，比误放行更可解释。
    return QStringLiteral("ABCDEFGHI");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：H7 与 F4/F7 的 GPIO
// 位域同代，翻译成 MODER=01 输出 + OTYPER 推挽，逐字对齐 CM4F4 的实现。
// 端口时钟：H7 的 GPIO 挂 AHB4ENR（F4/F7 是 AHB1ENR）。
QStringList CM7H7Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                        int pin, unsigned mode) const
{
    QStringList out;
    out << QStringLiteral("    RCC->AHB4ENR |= RCC_AHB4ENR_GPIO%1EN;").arg(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（H7 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM7H7Profile::uartPlans() const
{
    // H7 的 USART1/2/3 引脚复用与 F4/F7 一致（都是 AF7）：USART1 在 APB2
    // （120 MHz 上限），USART2/3 在 APB1L（H7 拆 APB1L/H，clockReg 写 APB1LENR）
    // ——BRR 按 D1CFGR/D2CFGR 的实际分频位换算（见 cm7_h7_uart.cpp）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_AHB4ENR_GPIOAEN"), false},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1LENR"),
         QStringLiteral("RCC_APB1LENR_USART2EN"), QStringLiteral("RCC_AHB4ENR_GPIOAEN"), true},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1LENR"),
         QStringLiteral("RCC_APB1LENR_USART3EN"), QStringLiteral("RCC_AHB4ENR_GPIOBEN"), true},
    };
}

// 合成 system_stm32h7xx.h：与 F2/F4/F7 同款。正常路径 H7 pack 的 Device/Include
// 里自带该头（hasSystemHeader=true），不会走到合成；这段只为头缺失的 pack 兜底，
// 声明与 src/system_clock.c 一一对应，不与 ST 原版头重复定义。
QString CM7H7Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成 ST 原版 system_stm32h7xx.h —— 原版自带 SystemInit 与 HSE_VALUE\n"
           << "   配置，会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32H7XX_H\n"
           << "#define SYSTEM_STM32H7XX_H\n"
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
           << "#endif /* SYSTEM_STM32H7XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
