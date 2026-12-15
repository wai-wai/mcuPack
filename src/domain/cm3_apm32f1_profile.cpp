// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.187：CM3Apm32f1 档案 —— Geehy APM32F1xx（F103 全系，Cortex-M3，96 MHz）。
// 与 APM32E1 同属 Geehy "F103 克隆改名"寄存器层：RCM->CTRL_B/CFG_B/APB2CLKEN_B、
// GPIOx->CFGLOW/CFGHIG/ODATA、USARTx->CTRL1_B/STS_B/DATA/BR（位段式，无 ST 位宏）。
// 与 E1 的关键差异：PLL 位名是 PLL1SRCSEL/PLL1MULCFG/PLL1EN/PLL1RDYFLG（E1 是
// PLLSRCSEL/PLLMULCFG/PLLEN/PLLRDYFLG），系数编码同为 ×n-2；官方默认 72 MHz
// （HSE×9），上限 96 MHz（HSE×12，PLL1MULCFG=10，FMC WS=2、APB1 ÷2）。
// 互联型 F105/F107 的 PLL2+PLL1 两级路径不在本档案覆盖范围（按 F103 主流档生成）。

#include "cm3_apm32f1_profile.h"

#include <QTextStream>

namespace McuPack::Domain {

namespace {

// 纯字符串取 basename（领域层不碰文件系统，不用 QFileInfo）
QString headerBaseName(const QString &path)
{
    const int slash = qMax(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

// APM32F1 每脚 4 位（同 F1 CRL/CRH 布局）：pin<8 走 CFGLOW，否则 CFGHIG。
// mode 是该脚的 4 位值（CNF<<2 | MODE）。
QStringList gpioConfigLines(const QString &portExpr, int pin, unsigned mode)
{
    const bool low = pin < 8;
    const int shift = (low ? pin : pin - 8) * 4;
    const QString cr = low ? QStringLiteral("CFGLOW") : QStringLiteral("CFGHIG");
    const QString hex = QString::number(mode, 16).toUpper();
    return { QStringLiteral("    %1->%2 = (%1->%2 & ~(0xFu << %3)) | (0x%4 << %3);")
                 .arg(portExpr, cr).arg(shift).arg(hex) };
}

// GPIOA + 2 → "PA2"（写进注释）
QString pinLabel(const QString &port, int pin)
{
    QString letter = port;
    if (letter.startsWith(QLatin1String("GPIO")))
        letter.remove(0, 4);
    return QStringLiteral("P%1%2").arg(letter).arg(pin);
}

} // namespace

QString CM3Apm32f1Profile::id() const
{
    return QStringLiteral("cm3-apm32f1");
}

// 系列门槛：设备头是 apm32f10x.h（pdsc compile@header，全系同一壳头），
// 或 define 是 APM32F103x 前缀（pdsc 写 APM32F103x8/xB/xE）。不属于 → matches=false。
// 上限 96 MHz：pdsc Dclock 标 96M，官方 system_apm32f10x.c 的 96M 档
// （HSE ×12、FMC WS=2、APB1PSC÷2）；超上限 → matches=true + E005。
CoreSupport CM3Apm32f1Profile::evaluate(const DeviceDescriptor &dev) const
{
    const QString header = headerBaseName(dev.compileHeader);
    const bool apmHeader = header.compare(QLatin1String("apm32f10x.h"), Qt::CaseInsensitive) == 0;
    bool apmDefine = false;
    for (const QString &define : dev.compileDefines) {
        if (define.startsWith(QLatin1String("APM32F103x"), Qt::CaseInsensitive))
            apmDefine = true;
    }
    if (!apmHeader && !apmDefine)
        return {false, QString()};
    if (dev.clockHz != 0 && dev.clockHz > maxClockHz()) {
        return {true, QStringLiteral("[MCU-E005] 器件时钟 %1 Hz 超过 REG 模板按 APM32F1 上限生成的 96 MHz 时钟树。")
                          .arg(dev.clockHz)};
    }
    return {true, QString()};
}

QString CM3Apm32f1Profile::coreHeader() const
{
    return QStringLiteral("core_cm3.h");
}

ProcessorProfile CM3Apm32f1Profile::processor() const
{
    ProcessorProfile p;
    p.id = QStringLiteral("cortex-m3");
    p.cpu = QStringLiteral("cortex-m3");
    p.floatAbi = QStringLiteral("soft");
    p.thumb = true;
    p.runtimeDir = QStringLiteral("thumb/v7-m/nofp");
    return p;
}

QString CM3Apm32f1Profile::systemHeaderName() const
{
    return QStringLiteral("system_apm32f10x.h");
}

quint32 CM3Apm32f1Profile::maxClockHz() const
{
    // APM32F103：官方默认 72 MHz、上限 96 MHz（pdsc Dclock=96M，HSE×12）
    return 96000000u;
}

QString CM3Apm32f1Profile::gpioPortRange() const
{
    // APM32F103 引脚表：GPIOA..GPIOG（F103ZE 144 脚封顶 G 口）
    return QStringLiteral("ABCDEFG");
}

QStringList CM3Apm32f1Profile::gpioInitLines(const QString &portLetter, const QString &portExpr,
                                             int pin, unsigned mode) const
{
    // 端口时钟全在 APB2CLKEN（位段 PAEN..PGEN）；位段式写法（pack 头无 IOPxEN 位宏）
    QStringList out;
    out << QStringLiteral("    RCM->APB2CLKEN_B.P%1EN = 1u;").arg(portLetter.toUpper());
    if (mode == 0x2u)
        out << QStringLiteral("    /* 推挽输出 2 MHz：CNF=00, MODE=10 */");
    else
        out << QStringLiteral("    /* GPIO 模式 0x%1 */").arg(QString::number(mode, 16).toUpper());
    out << gpioConfigLines(portExpr, pin, mode);
    return out;
}

QVector<UartPlan> CM3Apm32f1Profile::uartPlans() const
{
    // F103 中容量：USART1/2/3（UART4/5 仅高密度封装，本档案不列）（只给 1/2/3，够 printf 用；UART4/5 引脚
    // 不在默认复用口上）。USART1@APB2（PA9/PA10）、USART2@APB1（PA2/PA3）、
    // USART3@APB1（PB10/PB11）。时钟位段名取自 APB2CLKEN_B/APB1CLKEN_B 实盘。
    // 方案表 USART1 在前（向导 P3 默认串口 = 首方案，HC32 站先例）。
    return {
        {QStringLiteral("USART1"), QStringLiteral("GPIOA"), 9, 10, QStringLiteral("APB2CLKEN"),
         QStringLiteral("USART1EN"), QStringLiteral("PAEN"), false, 0u},
        {QStringLiteral("USART2"), QStringLiteral("GPIOA"), 2, 3, QStringLiteral("APB1CLKEN"),
         QStringLiteral("USART2EN"), QStringLiteral("PAEN"), true, 0u},
        {QStringLiteral("USART3"), QStringLiteral("GPIOB"), 10, 11, QStringLiteral("APB1CLKEN"),
         QStringLiteral("USART3EN"), QStringLiteral("PBEN"), true, 0u},
    };
}

// 合成 system_apm32f10x.h：正常路径 pack 的 Device/Include 里自带该头（声明式），
// 不会走到合成；这段只为头缺失的 pack 兜底，声明与 src/system_clock.c 一一对应。
QString CM3Apm32f1Profile::systemHeaderSource(const QString &deviceHeader) const
{
    QString out;
    QTextStream stream(&out);
    stream << "/* 由 mcuPack 生成器合成：" << deviceHeader << " 会无条件 #include 本头，\n"
           << "   但这个 pack 的 Device/Include 里没有它。声明与 src/system_clock.c 一一对应。\n"
           << "   不要换成官方 system_apm32e10x.c —— 那是带 SystemInit 实现的源文件形态，\n"
           << "   会和 src/system_clock.c 重复定义。 */\n"
           << "#ifndef SYSTEM_APM32F103xH\n"
           << "#define SYSTEM_APM32F103xH\n"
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
           << "#endif /* SYSTEM_APM32F103xH */\n";
    return out;
}

// 时钟树：APM32F1 的 96 MHz 流程（官方 system_apm32f10x.c 的 SYSTEM_CLOCK_96MHz
// 段实锤：FMC WS=2、APB1PSC=÷2、HSE ×12 → PLL1MULCFG=10）。F103 非互联型
// 单级 PLL：PLL1SRCSEL=1（HSE 直接进）、PLL1EN/PLL1RDYFLG，倍数 2~16
// （PLL1MULCFG = 倍数-2）。互联型 F105/F107 的 PLL2+PLL1 两级路径本档案
// 不覆盖——pdsc 虽列互联型，但时钟树按 F103 主流档生成，选 F105/F107 会
// 由 traits 的 SPL 路径 denied（库源虽有，寄存器映射另属互联型）。
// 两处限时等待与 HSI 回退同 F1（M56）。ADC 时钟不碰（模板不含 ADC；官方 96M
// 段同样未配 ADCPSC，复位默认 ÷2）。
QString CM3Apm32f1Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    Q_UNUSED(deviceName);
    const quint32 kTargetHz = 96000000u;
    const quint32 mul = hseHz ? kTargetHz / hseHz : 0u;
    const bool reachable = hseHz && (kTargetHz % hseHz == 0u) && mul >= 2u && mul <= 16u;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    if (reachable) {
        out << QStringLiteral(" * HSE = %1 Hz，PLL ×%2 → 96 MHz（APM32F1 上限，官方 96M 档）；HSE 起振失败自动退回 HSI 8 MHz。")
                   .arg(hseHz).arg(mul);
    } else {
        out << QStringLiteral(" * HSE = %1 Hz 无法用 2~16 整倍数拉到 96 MHz，本模板停在 HSI 8 MHz。")
                   .arg(hseHz);
    }
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;");
    out << QString();
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 向量表重定位到本镜像基址（分区 APP 也正确，M65 修复） */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗与低功耗时钟（仅调试器在位时生效） */");
    out << QStringLiteral("    DBGMCU->CFG_B.IWDT_STS = 1u;");
    out << QStringLiteral("    DBGMCU->CFG_B.WWDT_STS = 1u;");
    out << QStringLiteral("    DBGMCU->CFG_B.STOP_CLK_STS = 1u;");
    out << QStringLiteral("    DBGMCU->CFG_B.STANDBY_CLK_STS = 1u;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 HSI（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    if (reachable) {
        out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
        out << QStringLiteral("        SystemCoreClock = 8000000u;   /* 降级：时钟停在复位默认 HSI */");
        out << QStringLiteral("    } else {");
        out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
        out << QStringLiteral("    }");
    } else {
        out << QStringLiteral("    SystemCoreClock = 8000000u;");
    }
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    if (!reachable) {
        out << QStringLiteral("    /* 该晶振拉不到 96 MHz：用复位默认的 HSI 8 MHz，不碰 PLL */");
        out << QStringLiteral("    SystemCoreClock = 8000000u;");
        out << QStringLiteral("}");
        return out.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
    }
    out << QStringLiteral("    RCM->CTRL_B.HSEEN = 1u;");
    out << QStringLiteral("    for (uint32_t i = 0; i < 0x2000u; ++i) {");
    out << QStringLiteral("        if (RCM->CTRL_B.HSERDYFLG) {");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (RCM->CTRL_B.HSERDYFLG == 0u) {");
    out << QStringLiteral("        /* 晶振没起振：退回 HSI，保证程序还能跑（串口打印会提示） */");
    out << QStringLiteral("        RCM->CFG_B.SCLKSEL = 0u;");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;   /* F8-1：HSE 失败也是降级，否则 Update 报回 96 MHz */\r\n"
                          "        SystemCoreClock = 8000000u;\r\n        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    FMC->CTRL1_B.PBEN = 1u;   /* 预取缓冲 */");
    out << QStringLiteral("    FMC->CTRL1_B.WS = 2u;      /* 96 MHz：Flash 2 等待周期（官方 96M 段实锤） */");
    out << QStringLiteral("    /* HSE ×%1 → 96 MHz：APB1 二分频（位段式，位位置与 F1 CFGR 同构） */").arg(mul);
    out << QStringLiteral("    RCM->CFG_B.AHBPSC = 0u;      /* HCLK = SYSCLK ÷1 */");
    out << QStringLiteral("    RCM->CFG_B.APB2PSC = 0u;     /* APB2 ÷1 */");
    out << QStringLiteral("    RCM->CFG_B.APB1PSC = 4u;     /* APB1 ÷2（100，官方 96M 段同值） */");
    out << QStringLiteral("    RCM->CFG_B.PLL1SRCSEL = 1u;   /* PLL 源 = HSE */");
    out << QStringLiteral("    RCM->CFG_B.PLLHSEPSC = 0u;   /* HSE 不分频进 PLL */");
    out << QStringLiteral("    RCM->CFG_B.PLL1MULCFG = %1u;  /* ×%2（编码 = 倍数-2，官方 ×12=10 同式） */").arg(mul - 2u).arg(mul);
    out << QStringLiteral("    RCM->CTRL_B.PLL1EN = 1u;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：@ HSI 8 MHz 实测 100~160 ms，只为不把板子等死 */");
    out << QStringLiteral("        while (RCM->CTRL_B.PLL1RDYFLG == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCM->CFG_B.SCLKSEL = 2u;   /* 10 = PLL */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 切换 SCLKSELSTS 同样限时（M56） */");
    out << QStringLiteral("        while (RCM->CFG_B.SCLKSELSTS != 2u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                /* 关键：SCLKSEL 已经写成 PLL，超时后必须写回 HSI。");
    out << QStringLiteral("                   否则硬件稍后真正锁定时实际跑 72 MHz，而软件按 8 MHz 算波特率/延时，全差 9 倍。 */");
    out << QStringLiteral("                RCM->CFG_B.SCLKSEL = 0u;");
    out << QStringLiteral("                timeout = 0x2000u;");
    out << QStringLiteral("                while (RCM->CFG_B.SCLKSELSTS != 0u) {");
    out << QStringLiteral("                    if ((--timeout) == 0u)");
    out << QStringLiteral("                        break;   /* HSI 是复位默认源；切不回去就只留标志给上层 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = 96000000u;");
    out << QStringLiteral("}");
    return out.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

// 串口硬件代码块：CTRL1_B/STS_B/DATA/BR 位段式（pack 头无 USART_CR1_UE 位宏）。
UartCode CM3Apm32f1Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;

    // ---- mcupack_uart_baud 的函数体（GPIO + 时钟 + BR + CTRL1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    RCM->APB2CLKEN_B.%1 = 1u;").arg(plan.portClockBit);
    b << QStringLiteral("    RCM->%1_B.%2 = 1u;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用推挽 50MHz（TX） */").arg(pinLabel(plan.port, plan.txPin));
    b << gpioConfigLines(plan.port, plan.txPin, 0xBu);
    b << QStringLiteral("    /* %1 上拉输入（RX） */").arg(pinLabel(plan.port, plan.rxPin));
    b << gpioConfigLines(plan.port, plan.rxPin, 0x4u);
    b << QStringLiteral("    %1->ODATA |= (1u << %2);   /* 上拉，避免悬空收到噪声 */")
             .arg(plan.port)
             .arg(plan.rxPin);
    if (plan.onApb1) {
        // 审核问题 7（F1 站同款）：APB1PSC 在 CFG bits 8..10 运行期才定，
        // 时钟降级（M56）写回 HSI 时仍保留 ÷2，按 SystemCoreClock 硬算差 2 倍。
        b << QStringLiteral("    /* APB1 时钟 = HCLK / APB1PSC 分频（读 CFG 实际位，别按主频猜） */");
        b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
        b << QStringLiteral("    const uint32_t ppsc = (RCM->CFG >> 8) & 0x7u;");
        b << QStringLiteral("    if (ppsc >= 0x4u)");
        b << QStringLiteral("        pclk >>= (ppsc - 0x3u);   /* 100=÷2 101=÷4 110=÷8 111=÷16 */");
        b << QStringLiteral("    %1->BR = (pclk + baud / 2u) / baud;").arg(plan.name);
    } else {
        b << QStringLiteral("    /* USART1 在 APB2：本模板 APB2 恒不分频，时钟即主频 */");
        b << QStringLiteral("    %1->BR = (SystemCoreClock + baud / 2u) / baud;").arg(plan.name);
    }
    b << QStringLiteral("    %1->CTRL1_B.UEN = 1u;").arg(plan.name);
    b << QStringLiteral("    %1->CTRL1_B.TXEN = 1u;").arg(plan.name);
    b << QStringLiteral("    %1->CTRL1_B.RXEN = 1u;").arg(plan.name);

    // ---- _write 的发送循环体（轮询 TXBEFLG，写 DATA）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while (%1->STS_B.TXBEFLG == 0u) {").arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->DATA = (uint8_t)ptr[i];").arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
