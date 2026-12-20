// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.6 / D2：时钟树计算纯函数（图形配置时钟树可视化的地基数据规则）。
//
// 现状：时钟知识散在各家族 *_clock.cpp 的 systemClockSource() 里——F1 的
// HSE×(2~16)→72MHz、F4 的 HSE÷M×N÷P→168MHz、APB1/APB2 分频与上限，全部
// 硬编码在 C 代码生成函数中，无法在生成前校验"这套参数合不合法"。
// 本文件把计算与校验抽成 domain 纯函数：给参数 + 家族规则，返回各级频率与
// 错误清单；不改任何现有 *_clock.cpp（生成代码逐字保留，零回归）。
//
// 纪律：
//   * 家族规则是**纯数据**（ClockLimits），由 f1ClockLimits()/f4ClockLimits()
//     给出，事实取自现有档案实现，不凭印象；调用方也可传自定义规则；
//   * 纯函数：无 IO、无 IDE、无全局变量；溢出用 quint64 中间量防住；
//   * 接线到图形 UI 属 T4.7（B 类，另立专项）。

#pragma once

#include <QString>
#include <QStringList>

namespace McuPack::Domain {

// PLL 形态：F1 单倍频（HSE×Mul）/ F4 M-N-P（HSE÷M×N÷P）。
enum class PllKind
{
    Mul,  // F1：sysclk = hse × pllMul
    MNP,  // F4：vco = hse ÷ M × N，sysclk = vco ÷ P
};

// 一次时钟树计算输入。未使用的字段填 0（Mul 形态忽略 M/N/P，MNP 忽略 Mul）。
struct ClockInput
{
    quint32 hseHz = 0;     // 外部晶振频率（Hz）；0 = 非法（本函数只算 HSE→PLL 形态）
    quint32 pllMul = 0;    // Mul 形态倍频
    quint32 pllM = 0;      // MNP 形态：M（2~63）
    quint32 pllN = 0;      // MNP 形态：N（50~432）
    quint32 pllP = 0;      // MNP 形态：P（2/4/6/8）
    quint32 ahbDiv = 1;    // AHB 分频（1/2/4/8/16/64/128/256/512）
    quint32 apb1Div = 1;   // APB1 分频（1/2/4/8/16）
    quint32 apb2Div = 1;   // APB2 分频（1/2/4/8/16）
};

// 家族规则（纯数据）。数值来源见 clock_tree.cpp 的 f1/f4 工厂注释。
struct ClockLimits
{
    QString label;             // "F1" / "F4" / 自定义
    PllKind pllKind = PllKind::Mul;
    quint32 maxSysclkHz = 0;   // SYSCLK 上限
    quint32 maxPclk1Hz = 0;    // APB1 外设时钟上限
    quint32 maxPclk2Hz = 0;    // APB2 外设时钟上限
    quint32 mulMin = 0;        // Mul 形态倍频下限
    quint32 mulMax = 0;        // Mul 形态倍频上限
    quint32 mMin = 0;          // MNP 形态 M 下限
    quint32 mMax = 0;
    quint32 nMin = 0;
    quint32 nMax = 0;
    quint32 vcoMinHz = 0;      // VCO 输出下限
    quint32 vcoMaxHz = 0;
    quint32 vcoInMinHz = 0;    // VCO 输入下限（F4 推荐 1~2 MHz）
    quint32 vcoInMaxHz = 0;
};

// 计算结果。valid = errors.isEmpty()；各级频率在非法时仍给出已算出的值（便于 UI 显示）。
struct ClockTreeResult
{
    bool valid = false;
    quint32 sysclkHz = 0;
    quint32 hclkHz = 0;
    quint32 pclk1Hz = 0;
    quint32 pclk2Hz = 0;
    quint32 tim2ClkHz = 0;   // APB1 定时器：分频=1 → PCLK1，否则 ×2
    quint32 tim1ClkHz = 0;   // APB2 定时器：分频=1 → PCLK2，否则 ×2
    QStringList errors;
};

// 家族规则工厂：事实取自 cm3_f1_clock.cpp / cm4_f4_clock.cpp。
ClockLimits f1ClockLimits();
ClockLimits f4ClockLimits();

// 分分频合法性（STM32F1/F4 的 HPRE/PPRE 编码集合）。
bool isValidAhbDiv(quint32 div);
bool isValidApbDiv(quint32 div);

// 纯计算 + 合法性校验。无 IO，不修改任何输入。
ClockTreeResult computeClockTree(const ClockInput &in, const ClockLimits &limits);

// 人话描述（供 UI/日志/CLI 显示）：含四级频率、定时器时钟与错误数。
QString describeClockTree(const ClockTreeResult &r);

} // namespace McuPack::Domain
