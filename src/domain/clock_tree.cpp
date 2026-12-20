// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 时钟树计算实现（阶段四 T4.6）：纯函数，无 IO、无进程、无 IDE 依赖。

#include "clock_tree.h"

#include <QtGlobal>
#include <limits>

namespace McuPack::Domain {

namespace {

constexpr quint32 kMhz = 1000000u;

// 检查 quint64 中间量能否安全落回 quint32（溢出即报错，不静默截断）。
bool fitsU32(quint64 v, quint32 *out)
{
    if (v > std::numeric_limits<quint32>::max())
        return false;
    *out = static_cast<quint32>(v);
    return true;
}

} // namespace

ClockLimits f1ClockLimits()
{
    // 事实来自 cm3_f1_clock.cpp：HSE 直接进 PLL（PLLXTPRE=0），倍数 2~16，
    // 目标 72 MHz；AHB=÷1、APB2=÷1、APB1=÷2（HCLK=72/PCLK2=72/PCLK1=36）。
    ClockLimits l;
    l.label = QStringLiteral("F1");
    l.pllKind = PllKind::Mul;
    l.maxSysclkHz = 72000000u;
    l.maxPclk1Hz = 36000000u;    // F1 APB1 上限 36 MHz
    l.maxPclk2Hz = 72000000u;
    l.mulMin = 2u;
    l.mulMax = 16u;
    return l;
}

ClockLimits f4ClockLimits()
{
    // 事实来自 cm4_f4_clock.cpp：VCO 输出固定 336 MHz、P=2 → 168 MHz；
    // M 2~63、N 50~432、VCO 192~432 MHz；VCO 输入优先 2 MHz 否则 1 MHz；
    // AHB=÷1、APB2=÷2（84 MHz）、APB1=÷4（42 MHz）。
    ClockLimits l;
    l.label = QStringLiteral("F4");
    l.pllKind = PllKind::MNP;
    l.maxSysclkHz = 168000000u;
    l.maxPclk1Hz = 42000000u;    // F4 APB1 上限 42 MHz
    l.maxPclk2Hz = 84000000u;    // F4 APB2 上限 84 MHz
    l.mMin = 2u;
    l.mMax = 63u;
    l.nMin = 50u;
    l.nMax = 432u;
    l.vcoMinHz = 192u * kMhz;
    l.vcoMaxHz = 432u * kMhz;
    l.vcoInMinHz = 1u * kMhz;
    l.vcoInMaxHz = 2u * kMhz;
    return l;
}

bool isValidAhbDiv(quint32 div)
{
    switch (div) {
    case 1u: case 2u: case 4u: case 8u: case 16u:
    case 64u: case 128u: case 256u: case 512u:
        return true;
    default:
        return false;
    }
}

bool isValidApbDiv(quint32 div)
{
    switch (div) {
    case 1u: case 2u: case 4u: case 8u: case 16u:
        return true;
    default:
        return false;
    }
}

ClockTreeResult computeClockTree(const ClockInput &in, const ClockLimits &limits)
{
    ClockTreeResult r;

    if (in.hseHz == 0u)
        r.errors << QStringLiteral("HSE 频率不能为 0（本函数只算 HSE→PLL 形态）");
    if (!isValidAhbDiv(in.ahbDiv))
        r.errors << QStringLiteral("AHB 分频 %1 非法（仅 1/2/4/8/16/64/128/256/512）").arg(in.ahbDiv);
    if (!isValidApbDiv(in.apb1Div))
        r.errors << QStringLiteral("APB1 分频 %1 非法（仅 1/2/4/8/16）").arg(in.apb1Div);
    if (!isValidApbDiv(in.apb2Div))
        r.errors << QStringLiteral("APB2 分频 %1 非法（仅 1/2/4/8/16）").arg(in.apb2Div);

    // PLL 形态：先算 VCO/SYSCLK，越界与溢出都记错误，但继续算完下级频率。
    quint32 sysclk = 0u;
    if (limits.pllKind == PllKind::Mul) {
        if (in.pllMul < limits.mulMin || in.pllMul > limits.mulMax) {
            r.errors << QStringLiteral("PLL 倍数 %1 越界（%2~%3）")
                            .arg(in.pllMul).arg(limits.mulMin).arg(limits.mulMax);
        } else if (!fitsU32(quint64(in.hseHz) * in.pllMul, &sysclk)) {
            r.errors << QStringLiteral("HSE×PLL 溢出 32 位");
        }
    } else {
        bool pValid = in.pllP == 2u || in.pllP == 4u || in.pllP == 6u || in.pllP == 8u;
        if (!pValid)
            r.errors << QStringLiteral("PLL P=%1 非法（仅 2/4/6/8）").arg(in.pllP);
        if (in.pllM < limits.mMin || in.pllM > limits.mMax)
            r.errors << QStringLiteral("PLL M=%1 越界（%2~%3）")
                            .arg(in.pllM).arg(limits.mMin).arg(limits.mMax);
        if (in.pllN < limits.nMin || in.pllN > limits.nMax)
            r.errors << QStringLiteral("PLL N=%1 越界（%2~%3）")
                            .arg(in.pllN).arg(limits.nMin).arg(limits.nMax);

        quint32 vcoIn = 0u, vcoOut = 0u;
        if (in.pllM != 0u)
            fitsU32(quint64(in.hseHz) / in.pllM, &vcoIn);
        if (vcoIn < limits.vcoInMinHz || vcoIn > limits.vcoInMaxHz)
            r.errors << QStringLiteral("VCO 输入 %1 MHz 越界（%2~%3 MHz）")
                            .arg(vcoIn / kMhz).arg(limits.vcoInMinHz / kMhz)
                            .arg(limits.vcoInMaxHz / kMhz);
        if (!fitsU32(quint64(vcoIn) * in.pllN, &vcoOut)) {
            r.errors << QStringLiteral("VCO 输出溢出 32 位");
        } else if (vcoOut < limits.vcoMinHz || vcoOut > limits.vcoMaxHz) {
            r.errors << QStringLiteral("VCO 输出 %1 MHz 越界（%2~%3 MHz）")
                            .arg(vcoOut / kMhz).arg(limits.vcoMinHz / kMhz)
                            .arg(limits.vcoMaxHz / kMhz);
        }
        if (pValid && in.pllP != 0u)
            sysclk = vcoOut / in.pllP;
    }

    if (limits.maxSysclkHz != 0u && sysclk > limits.maxSysclkHz)
        r.errors << QStringLiteral("SYSCLK %1 MHz 超过 %2 上限 %3 MHz")
                        .arg(sysclk / kMhz).arg(limits.label).arg(limits.maxSysclkHz / kMhz);

    // 分频链：HCLK → PCLK1/PCLK2 → TIMxCLK。非法分频（含 0）已记错误，
    // 这里跳过除法避免除零崩溃；该级频率保持 0，便于 UI 显示"算不出"。
    r.sysclkHz = sysclk;
    r.hclkHz = isValidAhbDiv(in.ahbDiv) ? sysclk / in.ahbDiv : 0u;
    r.pclk1Hz = isValidApbDiv(in.apb1Div) ? r.hclkHz / in.apb1Div : 0u;
    r.pclk2Hz = isValidApbDiv(in.apb2Div) ? r.hclkHz / in.apb2Div : 0u;
    // STM32 通用：APB 预分频=1 → TIM 时钟 = PCLK；否则 ×2。
    const quint64 tim1 = quint64(r.pclk2Hz) * (in.apb2Div == 1u ? 1u : 2u);
    const quint64 tim2 = quint64(r.pclk1Hz) * (in.apb1Div == 1u ? 1u : 2u);
    fitsU32(tim1, &r.tim1ClkHz);
    fitsU32(tim2, &r.tim2ClkHz);

    if (limits.maxPclk1Hz != 0u && r.pclk1Hz > limits.maxPclk1Hz)
        r.errors << QStringLiteral("PCLK1 %1 MHz 超过 %2 MHz 上限")
                        .arg(r.pclk1Hz / kMhz).arg(limits.maxPclk1Hz / kMhz);
    if (limits.maxPclk2Hz != 0u && r.pclk2Hz > limits.maxPclk2Hz)
        r.errors << QStringLiteral("PCLK2 %1 MHz 超过 %2 MHz 上限")
                        .arg(r.pclk2Hz / kMhz).arg(limits.maxPclk2Hz / kMhz);

    r.valid = r.errors.isEmpty();
    return r;
}

QString describeClockTree(const ClockTreeResult &r)
{
    const QString head = QStringLiteral("SYSCLK %1 MHz / HCLK %2 MHz / PCLK1 %3 MHz / PCLK2 %4 MHz "
                                        "(TIM2 %5 MHz, TIM1 %6 MHz)")
                             .arg(r.sysclkHz / kMhz).arg(r.hclkHz / kMhz)
                             .arg(r.pclk1Hz / kMhz).arg(r.pclk2Hz / kMhz)
                             .arg(r.tim2ClkHz / kMhz).arg(r.tim1ClkHz / kMhz);
    return r.valid ? head : head + QStringLiteral(" — 非法：%1").arg(r.errors.join(QStringLiteral("；")));
}

} // namespace McuPack::Domain
