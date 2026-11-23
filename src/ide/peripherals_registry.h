// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.110 (M2)：外设面板共享工具。原在 peripherals_panel.cpp 匿名 namespace，
// 拆 PeriphViewer 到独立 TU 后为两家共用——role 常量（constexpr 天然内部链接）
// 与两个纯工具函数搬来此处（inline，逐字搬迁零行为改动）。
// 只被一家用的 isRootIName / maxArrayOffset / mirrorArrayChildItem 仍留原文件。

#pragma once

#include <QTreeWidgetItem>

#include <QString>

namespace McuPack::Ide {

constexpr int kInameRole = Qt::UserRole + 1; // QTreeWidgetItem 上记 watch iname
constexpr int kAddressRole = Qt::UserRole + 2; // 寄存器绝对地址（不靠显示文本反解析）
constexpr int kBitOffsetRole = Qt::UserRole + 3; // 位域起始位
constexpr int kBitWidthRole = Qt::UserRole + 4;  // 位域位宽

// 位域区间显示文本（对齐原生 dock：单 bit "[19]"，多 bit "[1:0]"）
inline QString fieldBitRangeText(int offset, int width)
{
    if (width <= 1)
        return QStringLiteral("[%1]").arg(offset);
    return QStringLiteral("[%1:%2]").arg(offset + width - 1).arg(offset);
}

// 寄存器字更新时同步算位域值：(word >> bitOffset) & mask，十六进制显示。
// 解析不了（值还没回来/带注解）就保持 "—"。面板树寄存器行没有位域子行，天然跳过。
inline void updateFieldChildren(QTreeWidgetItem *regItem, const QString &wordText)
{
    if (regItem->childCount() == 0)
        return;
    bool ok = false;
    const quint64 word = wordText.toULongLong(&ok, 0);
    for (int i = 0; i < regItem->childCount(); ++i) {
        QTreeWidgetItem *fieldItem = regItem->child(i);
        if (!ok) {
            fieldItem->setText(1, QStringLiteral("—"));
            continue;
        }
        const int offset = fieldItem->data(0, kBitOffsetRole).toInt();
        const int width = qMax(1, fieldItem->data(0, kBitWidthRole).toInt());
        const quint64 mask = (width >= 64) ? ~quint64(0) : ((quint64(1) << width) - 1);
        const quint64 fieldValue = (word >> offset) & mask;
        fieldItem->setText(1, QStringLiteral("0x%1").arg(fieldValue, 0, 16));
    }
}

} // namespace McuPack::Ide
