// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.179 §6.6.45：CM33Swm341 档案的串口半边。**SWM341 结构体式 + 4bit FUNC 映射
// + BAUD/FRAC 双段**（混合代际：GPIO/复用同 M0 家族，内核是 CM33）：
//   * 端口/外设时钟都在 SYS->CLKEN0（GPIOA@0 / UART0@6）——SWM341 的 CLKEN1
//     只有 GPIOE/SPI2/SDRAM 等，串口/GPIOA 用不到；
//   * 引脚按官方 PORT_Init(PORTA, PINn, func, digit_in_en) 的 FUNC0/1 4bit/pin
//     内联展开（不调库——生成器只产四源，链不到 CSL 的 SWM341_port.c；v2.174
//     SWM190 同款坑）：官方 SWM341_port.h 默认 **PA12=RX / PA13=TX func=1**
//     （不同于 190/201/211 的 PA0/PA1），两脚都 ≥ PIN8 → 写 FUNC1 寄存器
//     的 (n-8)*4 位段；
//   * 关键寄存器 UART_TypeDef（SWM341.h）：BAUD = ((clk/baud)-1)/16 写 BAUD@0
//     （14bit，Msk 0x3FFF）+ %16 写 FRAC@28（官方 UART_Init 实锤）；
//     **无波特率使能位**（同 201/211，异于 190/260/320 的 @13 位宏——不照抄）；
//   * **DATA 是收发同一寄存器**（官方 UART_WriteByte 直接写 UARTx->DATA），
//     发送前轮询 CTRL.TXIDLE@0（1=空闲），CTRL.EN@9 打开串口；
//   * 8N1 = 清 DATA9b@18 / PARITY@19 / STOP2b@22 三个位域（官方 UART_Init）。

#include "cm33_swm341_profile.h"

namespace McuPack::Domain {

UartCode CM33Swm341Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const QString portObj = plan.port;             // GPIOA
    const QString portNum = portObj.mid(4);        // A
    const QString portReg = QStringLiteral("PORT") + portNum;  // PORTA
    const QString uart = plan.name;                // UART0
    const int txPin = plan.txPin;                  // 13
    const int rxPin = plan.rxPin;                  // 12

    // ---- mcupack_uart_baud 的函数体（CLKEN0 + FUNC + GPIO 方向 + BAUD/FRAC + CTRL）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    SYS->CLKEN0 |= %1;   /* 端口时钟（A/B/C/D/M/N 在 CLKEN0） */")
             .arg(plan.portClockBit);
    b << QStringLiteral("    SYS->CLKEN0 |= %1;   /* 串口时钟 */").arg(plan.clockBit);
    // 官方 PORT_Init(PORTx, n, func, digit_in_en) 写 FUNC0/1 的 4bit/pin + INEN。
    // 内联展开其寄存器操作而不调库函数（同 190/201/211/260 的链接坑规避）：
    // PA12=RX / PA13=TX 都 ≥ PIN8 → FUNC1 的 (n-8)*4 位段，func=1 逐脚写入。
    const int txFuncReg = txPin < 8 ? 0 : 1;
    const int txFuncShift = (txPin < 8 ? txPin : txPin - 8) * 4;
    const int rxFuncReg = rxPin < 8 ? 0 : 1;
    const int rxFuncShift = (rxPin < 8 ? rxPin : rxPin - 8) * 4;
    b << QStringLiteral("    /* %1：官方 PORT_Init 内联展开——FUNC0/1 的 4bit/pin + INEN（PA12=RX/PA13=TX func=1） */")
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
    b << QStringLiteral("    /* 关键寄存器只能在串口关闭时设置（官方 UART_Init 同款） */");
    b << QStringLiteral("    %1->CTRL &= ~UART_CTRL_EN_Msk;").arg(uart);
    // v2.179：SWM341 官方头**没有**波特率使能位宏（190/260/320 有），
    // 不要照抄那行——生成代码会因未定义宏编译失败（v2.175/176 同款差异）。
    b << QStringLiteral("    %1->BAUD &= ~(UART_BAUD_BAUD_Msk | UART_BAUD_FRAC_Msk);").arg(uart);
    b << QStringLiteral("    %1->BAUD |= ((((SystemCoreClock / baud) - 1u) / 16u) << UART_BAUD_BAUD_Pos)")
             .arg(uart);
    b << QStringLiteral("             | ((((SystemCoreClock / baud) - 1u) % 16u) << UART_BAUD_FRAC_Pos);");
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
