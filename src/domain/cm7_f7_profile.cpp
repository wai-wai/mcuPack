// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.75 §6.4.4：CM7F7 档案的"数据与胶水"半边。时钟树整文件在 cm7_f7_clock.cpp
// （216 MHz + PWR CR1 VOS + 6WS），串口硬件代码块在 cm7_f7_uart.cpp（新式
// ISR/TDR/RDR）；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。
// GPIO 位域与 F4 同代（MODER/OTYPER/AFR/PUPDR/AHB1ENR），工具直接复用
// cm4_f4_pins.h——离线真编译实验（生成形态 + stm32f746xx.h）已实锤。

#include "cm7_f7_profile.h"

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

QString CM7F7Profile::id() const
{
    return QStringLiteral("cm7-f7");
}

// 系列门槛（审核问题 6）：设备头是 stm32f7xx.h 或 define 带 STM32F7 才算 F7。
// define 是 ST 新包风格（STM32F722xx/746xx/…，混合大小写），startsWith 不区分
// 大小写即可全族覆盖；与 F4 的 "STM32F4" 前缀在第 7 字符互斥（7 vs 4），
// 与 F2（2）、F1（STM32F10X_）互斥，注册表遍历顺序无歧义。
// 不属于 F7 → matches=false；属于 F7 但超 216 MHz 上限 → matches=true + error。
CoreSupport CM7F7Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool f7Header = header.compare(QLatin1String("stm32f7xx.h"), Qt::CaseInsensitive) == 0;
    bool f7Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32F7"), Qt::CaseInsensitive))
            f7Define = true;
    }
    if (!f7Header && !f7Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 F7 上限生成的 216 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM7F7Profile::coreHeader() const
{
    // core_cm7.h 需要 cachel1_armv7.h（F7 带 CACHE，CMSIS 5.9 的 M7 头无条件 include）。
    return QStringLiteral("core_cm7.h");
}

// M7 DP FPU：fpv5-d16 hard（F74x/F75x/F76x/F77x 双精度；F72x/F73x 是 SP_FPU，
// 用 dp multilib 编 SP 器件功能等价仅多占一点代码体积，REG 档不按子系列分档）。
ProcessorProfile CM7F7Profile::processor() const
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

QString CM7F7Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32f7xx.h");
}

quint32 CM7F7Profile::maxClockHz() const
{
    return 216000000u;
}

QString CM7F7Profile::gpioPortRange() const
{
    // 与 F4 同代布局：E（LQFP100）到 ZG/ZET（LQFP144）的 G；同 F2 口径，
    // 选了封装上不存在的端口会在编译/链接期暴露，比误放行更可解释。
    return QStringLiteral("ABCDEFG");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：F7 与 F4 的 GPIO 位域
// 完全同代，翻译成 MODER=01 输出 + OTYPER 推挽，逐字对齐 CM4F4 的实现。
QStringList CM7F7Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                        int pin, unsigned mode) const
{
    QStringList out;
    out << Cm4F4Pins::clockEnableLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（F7 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM7F7Profile::uartPlans() const
{
    // F7 与 F4 的 USART 引脚复用一致（USART1/2/3 都是 AF7）：USART1 在 APB2
    // （216÷2=108 MHz 上限），USART2/3 在 APB1（216÷4=54 MHz 上限）——BRR 按
    // CFGR 的实际分频位换算，不按主频猜（F1/F2/F4 同坑，审核问题 7）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_AHB1ENR_GPIOAEN"), false},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART2EN"), QStringLiteral("RCC_AHB1ENR_GPIOAEN"), true},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART3EN"), QStringLiteral("RCC_AHB1ENR_GPIOBEN"), true},
    };
}

// 合成 system_stm32f7xx.h：与 F2/F4 同款。正常路径 F7 pack 的 Device/Include 里
// 自带该头（hasSystemHeader=true），不会走到合成；这段只为头缺失的 pack 兜底，
// 声明与 src/system_clock.c 一一对应，不与 ST 原版头重复定义。
QString CM7F7Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成 ST 原版 system_stm32f7xx.h —— 原版自带 SystemInit 与 HSE_VALUE\n"
           << "   配置，会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32F7XX_H\n"
           << "#define SYSTEM_STM32F7XX_H\n"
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
           << "#endif /* SYSTEM_STM32F7XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
