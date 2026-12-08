// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.177 §6.6.40：CM0Swm260 档案的串口半边。**SWM260 结构体式 + 4bit FUNC 映射**：
//   * UART0 引脚**不在 PA0/PA1**——官方 SWM260_port.h 仅两组复用：
//     PORTD PIN4=TX/PIN5=RX func=1、PORTC PIN13=TX/PIN14=RX func=2；本档案
//     选 PORTD func=1（PIN4/PIN5 都 < PIN8 → FUNC0，4bit/pin 内联展开，
//     不调库函数——生成器只产四源，链不到 CSL 的 SWM260_port.c，190/201
//     同款链接坑）；
//   * 端口时钟在 SYS->CLKEN0（GPIOD@3 / UART0@6）——UART4 才在 CLKEN1，
//     本站只用 CLKEN0；
//   * 关键寄存器在 UART_TypeDef（SWM260.h 内）：BAUD 14bit@0 **无 FRAC
//     纯整数分频**（官方 UART_Init：BAUD = SystemCoreClock/16/Baudrate - 1，
//     TXD/RXD 电平读位占 14/15）；**CTRL 的波特率使能位 @13 必须写 1**
//     （同 SWM190，异于 201/211 无此位——260 官方 UART_Init 实锤
//     UARTx->CTRL |= BAUDEN 在写 BAUD 之前）；
//   * **DATA 是收发同一寄存器**（官方 UART_WriteByte 直接写 UARTx->DATA），
//     发送前轮询 CTRL.TXIDLE@0（1=空闲），CTRL.EN@9 打开串口；
//     官方 UART_Init 先 UART_Close（仅 CTRL &= ~EN）再配置——同款顺序；
//   * 8N1 = 清 DATA9b@18 / PARITY@19（3bit 域）/ STOP2b@22（2bit 域）。

#include "cm0_swm260_profile.h"

namespace McuPack::Domain {

UartCode CM0Swm260Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const QString portObj = plan.port;             // GPIOD（GPIO 结构：DIR/ODR）
    const QString portNum = portObj.mid(4);        // D
    const QString portReg = QStringLiteral("PORT") + portNum;  // PORTD（引脚复用寄存器）
    const QString uart = plan.name;                // UART0
    const int txPin = plan.txPin;                  // 4
    const int rxPin = plan.rxPin;                  // 5

    // ---- mcupack_uart_baud 的函数体（CLKEN0 + FUNC + GPIO 方向 + BAUDEN + BAUD + CTRL）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    SYS->CLKEN0 |= %1;   /* 端口时钟（GPIOD@3 在 CLKEN0） */")
             .arg(plan.portClockBit);
    b << QStringLiteral("    SYS->CLKEN0 |= %1;   /* 串口时钟（UART0@6；UART4 才在 CLKEN1） */")
             .arg(plan.clockBit);
    // 官方 PORT_Init(PORTx, n, func, digit_in_en) 写 FUNC0/1 的 4bit/pin + INEN。
    // 这里**内联展开**其寄存器操作而不调库函数（生成器四源链不到 SWM260_port.c）。
    // UART0 引脚官方仅两组：PORTD PIN4=TX/PIN5=RX func=1、PORTC PIN13/14 func=2；
    // 本档案用 PORTD func=1。PIN4/PIN5 都 < PIN8 → FUNC0。
    const int txFuncReg = txPin < 8 ? 0 : 1;
    const int txFuncShift = (txPin < 8 ? txPin : txPin - 8) * 4;
    const int rxFuncReg = rxPin < 8 ? 0 : 1;
    const int rxFuncShift = (rxPin < 8 ? rxPin : rxPin - 8) * 4;
    b << QStringLiteral("    /* %1：官方 PORT_Init 内联展开——FUNC0/1 的 4bit/pin + INEN（PIN4=TX/PIN5=RX func=1） */")
             .arg(portReg);
    b << QStringLiteral("    %1->FUNC%2 = (%1->FUNC%2 & ~(0x0Fu << %3)) | (1u << %3);   /* TX func=1 */")
             .arg(portReg).arg(txFuncReg).arg(txFuncShift);
    b << QStringLiteral("    %1->INEN &= ~(1u << %2);   /* TX：数字输入关 */")
             .arg(portReg).arg(txPin);
    b << QStringLiteral("    %1->FUNC%2 = (%1->FUNC%2 & ~(0x0Fu << %3)) | (1u << %3);   /* RX func=1 */")
             .arg(portReg).arg(rxFuncReg).arg(rxFuncShift);
    b << QStringLiteral("    %1->INEN |= (1u << %2);   /* RX：数字输入开 */")
             .arg(portReg).arg(rxPin);
    b << QStringLiteral("    %1->DIR |= (1u << %2);   /* TX 输出 */").arg(portObj).arg(txPin);
    b << QStringLiteral("    /* 关键寄存器只能在串口关闭时设置（官方 UART_Init 先 UART_Close 同款） */");
    b << QStringLiteral("    %1->CTRL &= ~UART_CTRL_EN_Msk;").arg(uart);
    // v2.177：SWM260 官方 UART_Init 实锤——波特率使能位 @13 **必须写 1**，
    // 且在写 BAUD 之前置位（同 190；201/211 头里没有这个位宏，勿混淆）。
    b << QStringLiteral("    %1->CTRL |= UART_CTRL_BAUDEN_Msk;   /* 官方同款：该位必须写 1 */").arg(uart);
    b << QStringLiteral("    %1->BAUD &= ~UART_BAUD_BAUD_Msk;   /* 14bit 整数分频，无 FRAC（TXD/RXD 读位在 @14/15） */")
             .arg(uart);
    b << QStringLiteral("    %1->BAUD |= ((SystemCoreClock / 16u / baud - 1u) << UART_BAUD_BAUD_Pos);   /* 官方公式逐句等价 */")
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
