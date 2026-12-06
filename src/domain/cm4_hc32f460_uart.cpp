// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.169 §6.4.4：CM4Hc32F460 档案的串口半边。**第三份非 ST 寄存器代码块**
//（GD32E23x/GD32F4 两站先例同构）；GPIO 行不复用 cm4_f4_pins.h（ST 结构体式）。
// HDSC 体系五处关键形态（全部经 tools/hc32f460_exp 原生头实锤）：
//   * 外设时钟是 FCG 门控：位 =0 供时钟 / =1 停（M4_MSTP->FCG1_f.USARTx = 0u），
//     与 ST/GD 的 |= 使能极性相反；
//   * 引脚复用走 PFSRxy.FSEL[5:0]（通信功能任意映射，Func 号直接写：TX=af、
//     RX=af+1——HDSC 把 TX/RX 编成相邻 Func 号，见 Datasheet 表 2-2）；
//   * GPIO 无时钟门控（挂 HCLK）——不出端口时钟行（UartPlan.portClockBit 为空）；
//   * USART 外设本体是 ST 风格结构体（SR.TXE@7 / DR_f.TDR / CR1_f.TE/RE，无独立
//     UE 位，TE/RE 即使能）；数据口 TDR/RDR 同址共享（写 DR_f.TDR）；
//   * 波特率（FBME=0 小数分频无效，16 过采样 OVER8=0）：
//     B = C / (8×(2−OVER8)×(DIV_INTEGER+1)) → 寄存值 = 商−1（RM §25.5.4 表 25-9）；
//     USART1~4 挂 PCLK1（≤100 MHz），分频读 SCFGR.PCLK1S@4..6 实际位。

#include "cm4_hc32f460_profile.h"

namespace McuPack::Domain {

namespace {

// 引脚标签（注释用）：GPIOA→PA2 风格
QString pinLabel(const QString &port, int pin)
{
    return QStringLiteral("%1P%2").arg(port.mid(4)).arg(pin);
}

} // namespace

UartCode CM4Hc32F460Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    // af = TX 的 Func 号；HDSC 把同组 TX/RX 编成相邻号（USART1_TX=32/RX=33、
    // USART4_TX=36/RX=37），RX 恒为 af+1。方案行必给；兜底 32（USART1_TX）。
    const unsigned txFunc = plan.af != 0u ? plan.af : 32u;
    const unsigned rxFunc = txFunc + 1u;
    const QString letter = plan.port.mid(4).toUpper();   // GPIOA → A

    // GPIO 寄存器名内嵌引脚号：PFSRA2 / PCRA3（M4_PORT 的 union 成员）
    const auto pfsr = [letter](int pin) {
        return QStringLiteral("PFSR%1%2_f").arg(letter).arg(pin);
    };

    // ---- mcupack_uart_baud 的函数体（FCG 门控 + FSEL 复用 + BRR + CR1）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    /* 外设时钟：HDSC FCG 位 =0 供时钟 / =1 停（与 ST/GD 的 |= 使能相反） */");
    b << QStringLiteral("    M4_MSTP->%1_f.%2 = 0u;").arg(plan.clockReg, plan.clockBit);
    b << QStringLiteral("    /* %1 复用 %2_TX（FSEL=Func%3，通信功能任意映射） */")
             .arg(pinLabel(plan.port, plan.txPin)).arg(plan.name).arg(txFunc);
    b << QStringLiteral("    M4_PORT->%1.FSEL = %2u;").arg(pfsr(plan.txPin)).arg(txFunc);
    b << QStringLiteral("    /* %1 复用 %2_RX（Func%3）+ PCR.PUU 上拉，避免悬空收到噪声 */")
             .arg(pinLabel(plan.port, plan.rxPin)).arg(plan.name).arg(rxFunc);
    b << QStringLiteral("    M4_PORT->%1.FSEL = %2u;").arg(pfsr(plan.rxPin)).arg(rxFunc);
    b << QStringLiteral("    M4_PORT->PCR%1%2_f.PUU = 1u;").arg(letter).arg(plan.rxPin);
    // USART1~4 都挂 PCLK1：SCFGR.PCLK1S@4..6，编码 = 二进制连续（0=÷1 1=÷2 2=÷4 3=÷8
    // 4=÷16 5=÷32 6=÷64）。REG 固定档 PCLK1 = HCLK÷2，读位保证按实际分频算波特率。
    b << QStringLiteral("    /* USART 时钟 = PCLK1 = HCLK / PCLK1S 分频（读 SCFGR 实际位，别按主频猜） */");
    b << QStringLiteral("    uint32_t pclk = SystemCoreClock;");
    b << QStringLiteral("    const uint32_t psc = (M4_SYSREG->CMU_SCFGR >> 4) & 0x7u;   /* PCLK1S@4..6 */");
    b << QStringLiteral("    if (psc >= 0x1u)");
    b << QStringLiteral("        pclk >>= psc;   /* 001=÷2 010=÷4 011=÷8 100=÷16 101=÷32 110=÷64 */");
    // 16 过采样（OVER8=0）：B = C/(16×(DIV_INTEGER+1))，寄存值 = 商−1（RM 表 25-9，
    // FBME=0 小数分频无效——不碰 BRR_f.DIV_FRACTION/CR1_f.FBME）
    b << QStringLiteral("    /* 波特率 16 过采样：B = C/(16×(DIV_INTEGER+1))，寄存值 = 商−1 */");
    b << QStringLiteral("    M4_%1->BRR_f.DIV_INTEGER = ((pclk + baud / 2u) / (16u * baud)) - 1u;")
             .arg(plan.name);
    b << QStringLiteral("    /* 使能收发：HDSC 无独立 UE 位，CR1.TE/RE 即使能（位段 TE@3/RE@2） */");
    b << QStringLiteral("    M4_%1->CR1_f.TE = 1u;").arg(plan.name);
    b << QStringLiteral("    M4_%1->CR1_f.RE = 1u;").arg(plan.name);

    // ---- _write 的发送循环体（轮询 SR_f.TXE@7，写共享 DR_f.TDR）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while (0u == (M4_%1->SR_f.TXE)) {   /* TXE@7：发送数据寄存器空 */")
             .arg(plan.name);
    w << QStringLiteral("        }");
    w << QStringLiteral("        M4_%1->DR_f.TDR = (uint8_t)ptr[i];   /* TDR/RDR 同址共享，写 TDR */")
             .arg(plan.name);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
