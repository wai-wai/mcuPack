// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.172 §6.6.30：CM0Swm181 档案的串口半边。**SWM 结构体式 + FUNMUX 任意映射**：
//   * 端口/外设时钟统一在 SYS->CLKEN（无 ST 的 APB1/2 分频、无 GD 的 RCU 宏）：
//     GPIOA@0 / UART0@11；
//   * 引脚功能通过 PORTx->FUNMUX0/1/2 的 5bit/pin 选（TXD=101 / RXD=100，
//     编码值 = 宏 - 100），本档案固定 PA0=TX / PA1=RX；
//   * 关键寄存器在 UART_TypeDef（DATA/CTRL/BAUD/FIFO/...）：BAUDEN@13 必须写 1，
//     波特率 BAUD = SystemCoreClock/16/baud - 1（官方 UART_SetBaudrate 实锤，
//     不是 ST 的 (pclk + baud/2)/baud，也不是 GD 的 16 过采样四舍五入）；
//   * **DATA 是收发同一寄存器**（官方 UART_WriteByte 直接写 UARTx->DATA），
//     发送前轮询 CTRL.TXIDLE@0（1=空闲，官方 UART_IsTXBusy 同款）；
//   * 8N1 = 清 DATA9b/PARITY/STOP2b 三个位域（官方 UART_Init 同款），
//     CTRL.EN@9 打开串口。

#include "cm0_swm181_profile.h"

namespace McuPack::Domain {

namespace {

// FUNMUX 编码：pin<=5 在 FUNMUX0（移位 5*pin），6..11 在 FUNMUX1，12..15 在 FUNMUX2
QString funmuxReg(int pin)
{
    if (pin <= 5)
        return QStringLiteral("FUNMUX0");
    if (pin <= 11)
        return QStringLiteral("FUNMUX1");
    return QStringLiteral("FUNMUX2");
}

int funmuxShift(int pin)
{
    return pin <= 5 ? pin * 5 : (pin <= 11 ? (pin - 6) * 5 : (pin - 12) * 5);
}

} // namespace

UartCode CM0Swm181Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const QString portObj = plan.port;             // GPIOA
    const QString portNum = portObj.mid(4);        // A
    const QString portReg = QStringLiteral("PORT") + portNum;  // PORTA
    const QString uart = plan.name;                // UART0

    // ---- mcupack_uart_baud 的函数体（FUNMUX + GPIO 方向 + 时钟 + BAUD + CTRL）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    SYS->CLKEN |= %1;   /* 端口时钟 */").arg(plan.portClockBit);
    b << QStringLiteral("    SYS->CLKEN |= %1;   /* 串口时钟 */").arg(plan.clockBit);
    b << QStringLiteral("    /* %1：FUNMUX UART0 TXD=101 / RXD=100（SWM 任意引脚映射） */")
             .arg(portReg);
    // FUNMUX 宏是 101/100（>99 表示走 FUNMUX 编码），写寄存器时减 100 得 5bit 功能号
    b << QStringLiteral("    %1->%2 = (%1->%2 & ~(0x1Fu << %3)) | ((FUNMUX_UART0_TXD - 100u) << %3);")
             .arg(portReg, funmuxReg(plan.txPin)).arg(funmuxShift(plan.txPin));
    b << QStringLiteral("    %1->%2 = (%1->%2 & ~(0x1Fu << %3)) | ((FUNMUX_UART0_RXD - 100u) << %3);")
             .arg(portReg, funmuxReg(plan.rxPin)).arg(funmuxShift(plan.rxPin));
    b << QStringLiteral("    %1->DIR |= (1u << %2);   /* TX 输出 */").arg(portObj).arg(plan.txPin);
    b << QStringLiteral("    /* 关键寄存器只能在串口关闭时设置（官方 UART_Init 同款） */");
    b << QStringLiteral("    %1->CTRL &= ~UART_CTRL_EN_Msk;").arg(uart);
    b << QStringLiteral("    %1->CTRL |= UART_CTRL_BAUDEN_Msk;   /* BAUDEN@13 必须写 1 */").arg(uart);
    b << QStringLiteral("    %1->BAUD = (%1->BAUD & ~UART_BAUD_BAUD_Msk) | (((SystemCoreClock / 16u / baud) - 1u) << UART_BAUD_BAUD_Pos);")
             .arg(uart);
    b << QStringLiteral("    %1->CTRL &= ~(UART_CTRL_DATA9b_Msk | UART_CTRL_PARITY_Msk | UART_CTRL_STOP2b_Msk);   /* 8N1 */")
             .arg(uart);
    b << QStringLiteral("    %1->CTRL |= UART_CTRL_EN_Msk;   /* 打开串口 */").arg(uart);

    // ---- _write 的发送循环体（轮询 TXIDLE@0，写 DATA——收发合一寄存器）----
    QStringList &w = code.writeBody;
    w << QStringLiteral("    for (int i = 0; i < len; ++i) {");
    w << QStringLiteral("        while ((%1->CTRL & UART_CTRL_TXIDLE_Msk) == 0u) {").arg(uart);
    w << QStringLiteral("        }");
    w << QStringLiteral("        %1->DATA = (uint8_t)ptr[i];   /* SWM 收发同一 DATA 寄存器 */").arg(uart);
    w << QStringLiteral("    }");

    return code;
}

} // namespace McuPack::Domain
