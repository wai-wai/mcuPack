// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.73 §6.4.4：CM3F2 档案的"数据与胶水"半边。时钟树整文件在 cm3_f2_clock.cpp，
// 串口硬件代码块在 cm3_f2_uart.cpp；这里放身份、系列门槛、内核参数、GPIO 与串口方案表。
// GPIO 位域与 F4 同代（MODER/OTYPER/AFR/PUPDR/AHB1ENR），工具直接复用 cm4_f4_pins.h
// ——这一复用已由"F4 生成代码 + F2 原生头"真编译验证（唯一差异 PWR_CR_VOS 在时钟树半边）。

#include "cm3_f2_profile.h"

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

QString CM3F2Profile::id() const
{
    return QStringLiteral("cm3-f2");
}

// 系列门槛（审核问题 6）：设备头是 stm32f2xx.h 或 define 带 STM32F2 才算 F2。
// define 是新包风格（STM32F205xx/207xx/215xx/217xx，混合大小写），startsWith
// 不区分大小写即可全族覆盖；与 F4 的 "STM32F4" 前缀在第 7 字符互斥（2 vs 4），
// 与 F1 的 "STM32F10X_" 更不相干，注册表遍历顺序无歧义。
// 不属于 F2 → matches=false；属于 F2 但超 120 MHz 上限 → matches=true + error。
CoreSupport CM3F2Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool f2Header = header.compare(QLatin1String("stm32f2xx.h"), Qt::CaseInsensitive) == 0;
    bool f2Define = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("STM32F2"), Qt::CaseInsensitive))
            f2Define = true;
    }
    if (!f2Header && !f2Define)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 F2 上限生成的 120 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM3F2Profile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

// 与 CM3F1 同款：M3 无 FPU，floatAbi=soft + multilib thumb/v7-m/nofp。
ProcessorProfile CM3F2Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3F2Profile::systemHeaderName() const
{
    return QStringLiteral("system_stm32f2xx.h");
}

quint32 CM3F2Profile::maxClockHz() const
{
    return 120000000u;
}

QString CM3F2Profile::gpioPortRange() const
{
    // 与 F4 同代布局：VE（LQFP100）A~E，ZG/ZET（LQFP144）到 G；收到 G，
    // 选了封装上不存在的端口会在链接/编译期暴露，比误放行更可解释。
    return QStringLiteral("ABCDEFG");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）：F2 与 F4 的 GPIO 位域
// 完全同代，翻译成 MODER=01 输出 + OTYPER 推挽，逐字对齐 CM4F4 的实现。
QStringList CM3F2Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                        int pin, unsigned mode) const
{
    QStringList out;
    out << Cm4F4Pins::clockEnableLine(portLetter);
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：MODER=01 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（F2 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << Cm4F4Pins::moderLine(portExpr, pin, mode == 0x2u ? 0x1u : 0x0u);
    out << QStringLiteral("    %1->OTYPER &= ~(0x1u << %2);   /* 推挽 */").arg(portExpr).arg(pin);
    return out;
}

QVector<UartPlan> CM3F2Profile::uartPlans() const
{
    // F2 与 F4 的 USART 引脚复用完全一致（USART1/2/3 都是 AF7）：USART1 在
    // APB2（120 MHz），USART2/3 在 APB1（60 MHz 上限）——BRR 按 CFGR 的实际
    // 分频位换算，不按主频猜（F1/F4 同坑，审核问题 7）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2ENR"),
         QStringLiteral("RCC_APB2ENR_USART1EN"), QStringLiteral("RCC_AHB1ENR_GPIOAEN"), false},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART2EN"), QStringLiteral("RCC_AHB1ENR_GPIOAEN"), true},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1ENR"),
         QStringLiteral("RCC_APB1ENR_USART3EN"), QStringLiteral("RCC_AHB1ENR_GPIOBEN"), true},
    };
}

// 合成 system_stm32f2xx.h：与 F4 同款。正常路径 F2 pack 的 Device/Include 里
// 自带该头（hasSystemHeader=true），不会走到合成；这段只为头缺失的 pack 兜底，
// 声明与 src/system_clock.c 一一对应，不与 ST 原版头重复定义。
QString CM3F2Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成 ST 原版 system_stm32f2xx.h —— 原版自带 SystemInit 与 HSE_VALUE\n"
           << "   配置，会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_STM32F2XX_H\n"
           << "#define SYSTEM_STM32F2XX_H\n"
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
           << "#endif /* SYSTEM_STM32F2XX_H */\n";
    return out;
}

} // namespace McuPack::Domain
