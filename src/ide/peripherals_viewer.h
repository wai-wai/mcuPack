// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.110 (M2)：单外设独立寄存器窗口。从 peripherals_panel.cpp 逐字搬出，
// 值经观察通道 [k] 子项镜像。Q_OBJECT 随之进 .h（AUTOMOC 生成
// moc_peripherals_viewer.cpp，不再靠 peripherals_panel.moc 回引）。

#pragma once

#include "svd_parser.h"

#include <QCloseEvent>
#include <QMoveEvent>
#include <QResizeEvent>
#include <QShowEvent>
#include <QString>
#include <QTreeWidget>
#include <QWidget>

#include <functional>

namespace Debugger::Internal {
class WatchHandler;
} // namespace Debugger::Internal

namespace McuPack::Ide {

// 单外设独立寄存器窗口：勾选外设即弹一个，标题带外设名（要求：必须看得出
// 打开的是哪个外设 + 任意多窗口并存）。值经观察通道 [k] 子项镜像
class PeriphViewer final : public QWidget
{
    Q_OBJECT   // tr() 的 context 落到本类（i18n：无 Q_OBJECT 时 context 是 QObject）

public:
    PeriphViewer(const App::SvdPeripheral &periph, QWidget *parent = nullptr);

    void setIname(const QString &iname) { m_iname = iname; }
    QString iname() const { return m_iname; }

    std::function<void()> onClosed;   // 用户点窗口关闭钮 → 取消勾选 = 关闭外设

    // 把 watch 行（m_iname 对应的人工数组）的 [k] 子项值镜像进寄存器表
    void syncFromModel(Debugger::Internal::WatchHandler *handler);

protected:
    void showEvent(QShowEvent *event) override;
    void moveEvent(QMoveEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void saveWindowGeometry();

    QTreeWidget *m_tree = nullptr;
    quint64 m_base = 0;
    QString m_iname;
    QString m_settingsKey;
    bool m_positioned = false;
};

} // namespace McuPack::Ide
