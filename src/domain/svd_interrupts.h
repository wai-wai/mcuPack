// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.6.1 / M53：从 SVD 抽中断向量表 —— 生成 startup.c 的向量表必须来自器件事实，
// 不能按型号写死（F103 67 个中断、F407 82 个）。这里只做“中断名 + 序号”这一件事，
// 寄存器结构由 M45 的 SVD 面板另走一条（那条要处理 derivedFrom / cluster，成本高得多）。
//
// 约束：纯函数、无 QObject、无 IDE 依赖。

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

namespace McuPack::Domain {

struct InterruptEntry
{
    QString name;      // FSMC / USART1 / TIM2 ...
    int number = -1;   // 中断序号（0 对应 WWDG，见 stm32f10x.h 的 IRQn_Type）
};

class SvdInterrupts
{
public:
    // name 与 number 都缺的条目直接丢弃；同一 number 重复时保留第一个（SVD 里偶有别名）
    static QVector<InterruptEntry> parse(const QByteArray &svd, QString *error = nullptr);

    // 生成向量表用：按 number 排好的名字数组，空洞留空串（调用方填 Default_Handler）
    static QVector<QString> vectorNames(const QVector<InterruptEntry> &entries,
                                        int *peripheralCount = nullptr);
};

} // namespace McuPack::Domain
