// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段五 T5.1：AC6/armlib 方言的渲染片段。
// 从 project_renderer.cpp 拆出，保持 Gcc/newlib 路径逐字节零回归，
// 同时让主渲染文件回到 800 行护栏内（§4.3，只拆不加基线）。

#include "project_renderer.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App::ProjectRenderer {
namespace {

const QString kCrLf = QStringLiteral("\r\n");

} // namespace

// syscalls.c：armlib retarget —— 去掉 newlib 专有的 sys/stat.h 与 _write/_sbrk 族，
// 改为 fputc（printf 输出）走档案给的串口发送循环。堆由 armlib 的 ARM_LIB_HEAP 管理，
// 不需要自定义 _sbrk。
QString syscallsSourceAc6(const Domain::ICoreProfile &profile,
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
    out << QStringLiteral(" * syscalls.c —— armlib retarget（AC6 方言），请勿手改");
    if (!disabled)
        out << QStringLiteral(" * printf 的 fputc 走 %1（TX=%2%3 / RX=%2%4）")
                   .arg(plan->name, plan->port).arg(plan->txPin).arg(plan->rxPin);
    else
        out << QStringLiteral(" * printf 输出已关闭——fputc 直接返回字符，不碰硬件");
    out << QStringLiteral(" * 堆由 scatter 的 ARM_LIB_HEAP 提供；.data/.bss 由 armlib __main 初始化。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include <stdint.h>");
    out << QString();
    out << QStringLiteral("extern uint32_t SystemCoreClock;");
    out << QString();
    out << QStringLiteral("void mcupack_uart_baud(uint32_t baud)");
    out << QStringLiteral("{");
    if (disabled)
        out << QStringLiteral("    (void)baud;");
    else
        out << code.baudBody;
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* armlib：printf 最终调用 fputc 逐字符输出 */");
    out << QStringLiteral("struct __FILE { int handle; };");
    out << QStringLiteral("int fputc(int ch, struct __FILE *f)");
    out << QStringLiteral("{");
    out << QStringLiteral("    (void)f;");
    if (disabled) {
        out << QStringLiteral("    return ch;   /* printf 输出关闭 */");
    } else {
        // 直接复用档案 writeBody：用一个单字节缓冲区冒充 _write 的 ptr/len，
        // 不给任何 MCU 寄存器名留硬编码（SWM/GD32/ST 等家族一律通用）。
        out << QStringLiteral("    const unsigned char txBuf[1] = { (unsigned char)ch };");
        out << QStringLiteral("    const unsigned char *ptr = txBuf;");
        out << QStringLiteral("    const int txLen = 1;");
        out << ProjectRenderer::uartWriteLoopBody(code, QStringLiteral("txLen"));
        out << QStringLiteral("    return ch;");
    }
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

QString systemClockSourceAc6(const QString &systemClockSrc, const QString &activeRegion)
{
    // 档案生成的声明形如 `extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */`。
    // AC6 下改成 asm 标签绑定到 scatter 的 `Image$$<region>$$Base`（其值为向量表基址）。
    const QString oldDecl = QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE;");
    const QString region = activeRegion.isEmpty() ? QStringLiteral("ER_IROM1") : activeRegion;
    const QString newDecl = QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE __asm(\"Image$$%1$$Base\");")
                                .arg(region);
    if (!systemClockSrc.contains(oldDecl))
        return systemClockSrc;   // 档案若改了声明形态，不硬改，留原样
    QString out = systemClockSrc;
    out.replace(oldDecl, newDecl);
    // 尾注释里的“链接脚本符号”在 AC6 下由 scatter 提供，更新措辞避免误导。
    out.replace(QStringLiteral("/* 链接脚本符号，非变量 */"),
                QStringLiteral("/* scatter 执行区基址符号，非变量 */"));
    return out;
}

} // namespace McuPack::App::ProjectRenderer
