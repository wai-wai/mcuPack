// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段五 T5.2：IAR/DLIB 方言的 syscalls retarget（从 project_renderer.cpp 拆出，
// 保持 Gcc/newlib 与 AC6/armlib 路径逐字节零回归，同时守住主文件 800 行护栏）。
//
// IAR DLIB 与 newlib/armlib 的差异（EWARM 8.32 实测）：
//   * printf 最终调 __write(handle, buf, len)，不是 newlib 的 _write 也不是 armlib 的 fputc；
//   * 堆由 --dlib_config normal 提供的 DLIB 管理，不自定义 _sbrk；
//   * 不 include sys/stat.h（那是 newlib 专有）。

#include "project_renderer.h"

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App::ProjectRenderer {
namespace {

const QString kCrLf = QStringLiteral("\r\n");

} // namespace

QString systemClockSourceIar(const QString &systemClockSrc)
{
    // IAR 的 --require_prototypes 要求函数"定义"前先有原型。档案生成的 system_clock.c
    // 三个函数只有定义；Gcc/AC6 不受此开关影响，故只在此方言补。
    // 扫描形如 `void SystemInit(void)` / `uint32_t foo(uint32_t x)` 的定义行
    // （以 `)` 结尾、无 `;`、非预处理行、非注释），抽原型插到第一个空行之后。
    QStringList lines = systemClockSrc.split(QLatin1Char('\n'));
    QStringList protos;
    QRegularExpression defRe(QStringLiteral("^\\s*([A-Za-z_]\\w*(?:\\s*\\*\\s*)*)\\s+([A-Za-z_]\\w*)\\s*\\(([^;{}]*)\\)\\s*$"));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('/'))
            || trimmed.startsWith(QLatin1String("#")))
            continue;
        QRegularExpressionMatch m = defRe.match(line);
        if (!m.hasMatch())
            continue;
        const QString ret = m.captured(1).trimmed().remove(QLatin1Char(' '));
        const QString name = m.captured(2);
        const QString args = m.captured(3).trimmed();
        protos << QStringLiteral("%1 %2(%3);").arg(ret, name, args);
    }
    if (protos.isEmpty())
        return systemClockSrc;  // 档案若改了形态，不硬改
    // 插到第一个空行之后（include 区结束处）。
    int insertAt = -1;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).trimmed().isEmpty()) {
            insertAt = i + 1;
            break;
        }
    }
    if (insertAt < 0)
        insertAt = 0;
    for (int i = 0; i < protos.size(); ++i)
        lines.insert(insertAt + i, protos.at(i));
    return lines.join(QLatin1Char('\n'));
}

QStringList iarPostBuildLines(const QString &indent, const QString &targetExpr,
                              const QString &baseExpr)
{
    // ielftool 一次只出一种格式，须两次调用（实测 --ihex 与 --bin 不能合并）。
    // targetExpr/baseExpr 都是已拼好的 CMake 表达式（"${t}" / "$<TARGET_FILE_BASE_NAME:${t}>"）。
    return {
        indent + QStringLiteral("add_custom_command(TARGET ") + targetExpr
            + QStringLiteral(" POST_BUILD"),
        indent + QStringLiteral("    COMMAND ${MCU_IELFTOOL} $<TARGET_FILE:") + targetExpr
            + QStringLiteral("> --ihex ${CMAKE_CURRENT_BINARY_DIR}/") + baseExpr
            + QStringLiteral(".hex"),
        indent + QStringLiteral("    COMMAND ${MCU_IELFTOOL} $<TARGET_FILE:") + targetExpr
            + QStringLiteral("> --bin ${CMAKE_CURRENT_BINARY_DIR}/") + baseExpr
            + QStringLiteral(".bin"),
        indent + QStringLiteral("    COMMENT \"IAR ielftool 生成 hex/bin\")"),
    };
}

QString syscallsSourceIar(const Domain::ICoreProfile &profile,
                          const QString &deviceHeader, const QString &uartName,
                          QStringList *warnings)
{
    const QVector<Domain::UartPlan> plans = profile.uartPlans();
    const QString defaultUart = plans.isEmpty() ? QString() : plans.first().name;
    const QString requested = uartName.trimmed().isEmpty() ? defaultUart : uartName.trimmed();
    const bool disabled = requested == QLatin1String("-") || plans.isEmpty();
    const Domain::UartPlan *plan = nullptr;
    if (!disabled) {
        for (const Domain::UartPlan &p : plans) {
            if (requested.compare(p.name, Qt::CaseInsensitive) == 0) {
                plan = &p;
                break;
            }
        }
        if (!plan) {
            if (warnings)
                *warnings << QStringLiteral("printfUart=%1 不支持，已回退 %2").arg(requested, defaultUart);
            plan = &plans.first();
        }
    }
    const Domain::UartCode code = disabled ? Domain::UartCode{} : profile.uartCode(*plan);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * syscalls.c —— IAR DLIB retarget（IAR 方言），请勿手改");
    if (!disabled)
        out << QStringLiteral(" * printf 的 __write 走 %1（TX=%2%3 / RX=%2%4）")
                   .arg(plan->name, plan->port).arg(plan->txPin).arg(plan->rxPin);
    else
        out << QStringLiteral(" * printf 输出已关闭——__write 直接返回 len，不碰硬件");
    out << QStringLiteral(" * 堆由 DLIB（--dlib_config normal）提供，不自定义 sbrk；");
    out << QStringLiteral(" * 不依赖 newlib 专有的 stat 头。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include <stddef.h>");
    out << QString();
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QString();
    out << QStringLiteral("/* IAR --require_prototypes：定义前先给原型 */");
    out << QStringLiteral("void mcupack_uart_baud(uint32_t baud);");
    out << QStringLiteral("size_t __write(int handle, const unsigned char *ptr, size_t len);");
    out << QString();
    out << QStringLiteral("void mcupack_uart_baud(uint32_t baud)");
    out << QStringLiteral("{");
    if (disabled)
        out << QStringLiteral("    (void)baud;");
    else
        out << code.baudBody;
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* IAR DLIB：printf/fputs 最终调用 __write(handle=1=stdout) */");
    out << QStringLiteral("size_t __write(int handle, const unsigned char *ptr, size_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (handle != 1) {");
    out << QStringLiteral("        return len;   /* 只重定向 stdout，其余流吞掉 */");
    out << QStringLiteral("    }");
    if (disabled) {
        out << QStringLiteral("    (void)ptr;");
        out << QStringLiteral("    return len;   /* printf 输出关闭 */");
    } else {
        // 从档案 writeBody 提取状态/数据寄存器与 TX 标志，生成逐字符发送循环。
        QString statusReg = QStringLiteral("%1->SR").arg(plan->name);
        QString dataReg = QStringLiteral("%1->DR").arg(plan->name);
        QString txFlag = QStringLiteral("USART_SR_TXE");
        for (const QString &line : code.writeBody) {
            QRegularExpression sr(QStringLiteral("(\\w+->SR)\\s*&\\s*(\\w+)"));
            QRegularExpression dr(QStringLiteral("(\\w+->DR)\\s*="));
            auto m = sr.match(line);
            if (m.hasMatch()) {
                statusReg = m.captured(1);
                txFlag = m.captured(2);
            }
            m = dr.match(line);
            if (m.hasMatch())
                dataReg = m.captured(1);
        }
        out << QStringLiteral("    for (size_t i = 0; i < len; ++i) {");
        out << QStringLiteral("        while ((%1 & %2) == 0u) {").arg(statusReg, txFlag);
        out << QStringLiteral("        }");
        out << QStringLiteral("        %1 = (uint8_t)ptr[i];").arg(dataReg);
        out << QStringLiteral("    }");
        out << QStringLiteral("    return len;");
    }
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
