// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.178 §6.6.42：CM4Swm320 档案的串口半边。**SWM320 的 PORT 复用是全新
// FUNMUX 机制**（与 M0 五站的 4bit/pin 引脚功能寄存器完全不同）：
//   * PORT 单例 + 每口 PORTx_SEL 2bit/pin（0 GPIO/1 模拟/2 数字 MUX）+
//     PORTx_MUX0/1 5bit/pin（FUNMUX 通道号）；官方 PORT_Init：func>100 →
//     SEL=1 + MUX=func-100，func≤99 直写 SEL；
//   * UART0 无固定引脚：FUNMUX0_UART0_RXD=100 / FUNMUX1_UART0_TXD=100
//     （MUX 通道 0）——官方无固定 UART0 引脚，**约定 PA0=RX/PA1=TX**；
//   * 时钟 SYS->CLKEN 单寄存器（GPIOA@0 / UART0@11）；
//   * 关键寄存器 UART_TypeDef（SWM320.h）：**BAUDEN@13 必须写 1**（官方
//     UART_Init：CLKEN → UART_Close（CTRL&=~EN）→ BAUDEN → BAUD）→
//     **BAUD 无 FRAC 纯整数**（SystemCoreClock/16/baud - 1，同 260 公式）；
//   * DATA 收发合一、TXIDLE@0 轮询、EN@9；8N1 = 清 DATA9b@18 / PARITY@19
//     (3bit) / STOP2b@22。
//   * 不调库函数——生成器只产四源，链不到 CSL 的 SWM320_port.c（190/201/
//     260 同款链接坑），官方 PORT_Init 逐句内联展开。

#include "cm4_swm320_profile.h"

namespace McuPack::Domain {

UartCode CM4Swm320Profile::uartCode(const UartPlan &plan) const
{
    UartCode code;
    const QString uart = plan.name;                // UART0

    // ---- mcupack_uart_baud 的函数体（CLKEN + FUNMUX 映射 + GPIO 方向 + BAUDEN + BAUD + CTRL）----
    QStringList &b = code.baudBody;
    b << QStringLiteral("    SYS->CLKEN |= %1;   /* 端口时钟（GPIOA@0 在 CLKEN 单寄存器） */")
             .arg(plan.portClockBit);
    b << QStringLiteral("    SYS->CLKEN |= %1;   /* 串口时钟（UART0@11） */").arg(plan.clockBit);
    // 官方 PORT_Init(PORTx, n, func, digit_in_en) 内联展开（FUNMUX 机制，PORT
    // 是单例：PORT->PORTx_SEL/MUX0/INEN）：UART0 RXD/TXD 的 func=100
    // （FUNMUX0_UART0_RXD / FUNMUX1_UART0_TXD）→ SEL[2n+1:2n]=1（数字 MUX）+
    // MUX0 的 5bit 段=0（通道 0）+ INEN 置位（RX 需要数字输入）。
    // PA1/PIN1 < PIN6 → MUX0 bit5-9；PA0/PIN0 → MUX0 bit0-4。
    b << QStringLiteral("    /* PORT 单例：官方 PORT_Init 内联展开——FUNMUX 通道 0（UART0 RXD/TXD=100，约定 PA0=RX/PA1=TX） */");
    b << QStringLiteral("    PORT->PORTA_SEL = (PORT->PORTA_SEL & ~(0x03u << 2)) | (1u << 2);   /* TX PA1：数字 MUX 模式 */");
    b << QStringLiteral("    PORT->PORTA_MUX0 = (PORT->PORTA_MUX0 & ~(0x1Fu << 5)) | (0u << 5);   /* TX：MUX 通道 0（UART0_TXD） */");
    b << QStringLiteral("    GPIOA->DIR |= (1u << 1);   /* TX 输出 */");
    b << QStringLiteral("    PORT->PORTA_SEL = (PORT->PORTA_SEL & ~(0x03u << 0)) | (1u << 0);   /* RX PA0：数字 MUX 模式 */");
    b << QStringLiteral("    PORT->PORTA_MUX0 = (PORT->PORTA_MUX0 & ~(0x1Fu << 0)) | (0u << 0);   /* RX：MUX 通道 0（UART0_RXD） */");
    b << QStringLiteral("    PORT->PORTA_INEN |= (1u << 0);   /* RX：数字输入开（官方 digit_in_en=1） */");
    b << QStringLiteral("    /* 关键寄存器只能在串口关闭时设置（官方 UART_Init 先 UART_Close 同款） */");
    b << QStringLiteral("    %1->CTRL &= ~UART_CTRL_EN_Msk;").arg(uart);
    // v2.178：SWM320 官方 UART_Init 实锤——波特率使能位 @13 必须写 1，且在写
    // BAUD 之前置位（同 190/260；201/211 无此位宏，勿混淆）。
    b << QStringLiteral("    %1->CTRL |= UART_CTRL_BAUDEN_Msk;   /* 官方同款：该位必须写 1 */").arg(uart);
    b << QStringLiteral("    %1->BAUD &= ~UART_BAUD_BAUD_Msk;   /* 14bit 整数分频，无 FRAC */")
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
