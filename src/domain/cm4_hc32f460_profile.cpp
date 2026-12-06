// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.169 §6.4.4：CM4Hc32F460 档案的"数据与胶水"半边。时钟树整文件在
// cm4_hc32f460_clock.cpp，串口硬件代码块在 cm4_hc32f460_uart.cpp；这里放身份、
// 系列门槛、内核参数、GPIO 与串口方案表。
// **第三份非 ST 寄存器 API 档案**：GPIO 行不复用 cm4_f4_pins.h（ST 结构体式），
// 本文件直接出 HDSC 位段式行——PCRA5_f.POUTE 这种"寄存器名内嵌引脚号"的形态。
// GPIO 无时钟门控（挂 HCLK，FCG0/FCG1 无 GPIO 位），所以 gpioInitLines 不出时钟行。

#include "cm4_hc32f460_profile.h"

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

QString CM4Hc32F460Profile::id() const
{
    return QStringLiteral("cm4-hc32f460");
}

// 系列门槛：设备头是 HC32F460xxx.h（pdsc compile@header，九个封装共用 HC32F460
// 前缀：JETA/JEUA/KETA/KEUA/PETB/PEHB/JCTA/KCTA/PCTB）。
// 不属于 → matches=false；属于但超 200 MHz 上限 → matches=true + error。
CoreSupport CM4Hc32F460Profile::evaluate(const DeviceDescriptor &dev) const
{
    if (!headerBaseName(dev.compileHeader).startsWith(QLatin1String("HC32F460"), Qt::CaseInsensitive))
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 HC32F460 上限生成的 200 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM4Hc32F460Profile::coreHeader() const
{
    return QStringLiteral("core_cm4.h");
}

// M4F：FPv4-SP FPU + hard-float：floatAbi=hard + multilib thumb/v7e-m+fp/hard
//（离线真编译验证：-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard 链接产出
// hard-float ABI ELF；HC32F460 设备头 __FPU_PRESENT=1）。
ProcessorProfile CM4Hc32F460Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m4");
    p.cpu = QStringLiteral("cortex-m4");
    p.floatAbi = QStringLiteral("hard");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7e-m+fp/hard");
    return p;
}

QString CM4Hc32F460Profile::systemHeaderName() const
{
    return QStringLiteral("system_hc32f460.h");
}

quint32 CM4Hc32F460Profile::maxClockHz() const
{
    // 超高速运行模式 ≤200 MHz（RM §5.4.1 表 5-3；数据手册 Keil 器件页同口径）
    return 200000000u;
}

QString CM4Hc32F460Profile::gpioPortRange() const
{
    // M4_PORT 实盘（pack 头结构体成员）：A/B 每端口 PCR0..15 全对；C 只有 C13..C15、
    // H 只有 H0..H2（H0/H1 是 XTAL 脚）——无 D/E 成员（旧式头按引脚名逐个定义，
    // D/E 引脚在结构体里缺席）。模板合法端口只开 A/B（LQFP100 引脚表 + 头成员双实锤）。
    return QStringLiteral("AB");
}

// mode 沿用 F1 编码的语义（渲染器只传 0x2 = 推挽输出）。HDSC 位段式：
// 复位后除 JTAG/SWD/XTAL32 脚外全部 FSEL=0（GPO）+ 高阻，推挽输出只差
// PCRxy.POUTE=1（输出许可）——GPIO 挂 HCLK 无时钟门控，不出时钟行。
QStringList CM4Hc32F460Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                              int pin, unsigned mode) const
{
    Q_UNUSED(portExpr);   // HDSC 寄存器名内嵌引脚号（PCR A5），port 表达式用不上
    const QString pcr = QStringLiteral("PCR%1%2_f").arg(portLetter.toUpper()).arg(pin);
    QStringList out;
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出：复位默认 FSEL=0（GPO）+ 高阻，开输出许可即可 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1（HC32F460 档案按输出翻译的只有 0x2） */")
                   .arg(QString::number(mode, 16).toUpper());
    out << QStringLiteral("    M4_PORT->%1.POUTE = 1u;   /* 输出许可（= POER%1.POUTE%2，per-pin 等价） */")
               .arg(pcr).arg(pin);
    return out;
}

QVector<UartPlan> CM4Hc32F460Profile::uartPlans() const
{
    // 引脚：HDSC 通信功能任意映射（Datasheet 表 2-2）——Func32~63 按 Grp1/Grp2
    // 分组，同组引脚全配同组函数：PA2/PA3 是 Grp1 → USART1_TX=Func32/USART1_RX=33；
    // PB6/PB7 是 Grp2 → USART4_TX=Func36/USART4_RX=37。TX/RX Func 号恒相邻
    //（TX=2k、RX=2k+1），uartCode 按 af=TX 号、RX=af+1 出。引脚表里 PB6/PB7 的
    // "串口3"标注是板级丝印，寄存器映射以 Func 号为准。
    // 外设时钟：FCG 位=0 供时钟（HDSC FCG 体系，与 ST/GD 的 |= 使能相反），
    // USART1@FCG1 bit24、USART4@FCG1 bit27（MSTP_FCG1 位段名 USART1/USART4）；
    // portClockBit 留空 —— GPIO 挂 HCLK 无门控，uartCode 按空跳过端口时钟行。
    // USART1~4 都挂 PCLK1（≤100 MHz），uartCode 按 SCFGR.PCLK1S@4..6 读实际分频。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("FCG1"),
         QStringLiteral("USART1"), QString(), true, 32u},
        {QStringLiteral("USART4"), QStringLiteral("GPIOB"), 6, 7, QStringLiteral("FCG1"),
         QStringLiteral("USART4"), QString(), true, 36u},
    };
}

// 合成 system_hc32f460.h：正常路径 pack 的 Device/Include 里自带该头（声明式，
// 只有 extern，不会与我们 system_clock.c 的实现冲突），不会走到合成；这段只为
// 头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM4Hc32F460Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_hc32f460.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_HC32F460_H\n"
           << "#define SYSTEM_HC32F460_H\n"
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
           << "#endif /* SYSTEM_HC32F460_H */\n";
    return out;
}

} // namespace McuPack::Domain
