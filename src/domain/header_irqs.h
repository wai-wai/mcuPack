// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 设备头 IRQn_Type 枚举解析。
//
// startup 向量表的符号名必须与设备头一致（SVD 的 <interrupt> 名只是相近，
// 不保证同名：F1 高密度的 TIM1_UP_IRQn 对应 SVD 名 TIM1_UP_TIM10，用户照
// 常见约定实现 TIM1_UP_IRQHandler 不会覆盖生成的弱符号）。真正的规范名在
// 设备头的 IRQn_Type 枚举里，这里把"枚举名去掉 _IRQn 后缀"按中断号取出来。
//
// 设备头靠宏分派密度（stm32f10x.h 的 STM32F10X_HD），所以分支求值必须吃
// pdsc 的 compile@define；不分派会把所有密度的 IRQ 全读进来，向量表错位。

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace McuPack::Domain::HeaderIrqs {

// 返回向量按下标 = 外设中断号（>= 0，系统异常的负数条目被跳过），
// 值是 IRQn_Type 里去掉 _IRQn 后缀的符号名；该号没有条目时为空串。
// 找不到 IRQn_Type 枚举返回空向量，并在 error 里说明原因（可为空指针）。
// 只识别 #ifdef/#ifndef/#if defined(...)/#elif defined(...)/#else/#endif；
// 其余 #if 表达式一律按 false 处理（ST 头的 "#error 请先选密度" 保护块
// 正好落进这个口径：defines 齐全时它本就该为 false）。
QStringList externalNames(const QByteArray &header, const QStringList &defines,
                          QString *error = nullptr);

} // namespace McuPack::Domain::HeaderIrqs
