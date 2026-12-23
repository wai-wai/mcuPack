// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 串口发送循环的方言复用（IAR FreeRTOS 三内核真编译门暴露的缺陷修复）：
// GCC 的 _write、AC6 的 fputc、IAR 的 __write 共用档案 UartCode::writeBody，
// 方言渲染器不再硬编码 `->SR & USART_SR_TXE` / `->DR` 这类 ST 系寄存器名
// （SWM 用 CTRL/TXIDLE_Msk + DATA，GD32 用 USART_STAT/... 函数宏，等等）。

#include "project_renderer.h"

namespace McuPack::App::ProjectRenderer {

QString uartWriteLoopBody(const Domain::UartCode &code, const QString &lenExpr)
{
    QStringList out;
    for (const QString &line : code.writeBody) {
        // 档案 writeBody 的循环头统一为 `for (int i = 0; i < len; ++i)`；
        // 方言入口把长度放进 int 局部变量，避免与 size_t 混比。
        QString patched = line;
        patched.replace(QStringLiteral("i < len"),
                        QStringLiteral("i < ") + lenExpr);
        out << patched;
    }
    return out.join(crlf());
}

} // namespace McuPack::App::ProjectRenderer
