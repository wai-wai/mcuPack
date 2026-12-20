// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.7 / D2：引脚与时钟配置对话框（图形配置的可离线验证切片）。
//
// 完整 CubeMX（芯片封装图拖拽 / 时钟树框图连线 / 回填生成器）属 B 类大体量，
// 本对话框交付其中"数据驱动配置 + 实时校验反馈"这一段：
//   * 引脚表：增删行编辑 PinAssignment（端口/引脚/功能/AF），每次改动实时调用
//     T4.5 domain/pin_conflict::detectPinConflicts 显示冲突；
//   * 时钟面板：选家族（F1/F4）、填 HSE/PLL/分频，实时调用 T4.6
//     domain/clock_tree::computeClockTree 显示四级频率与合法性错误。
// 纯 Qt Widgets，不 include IDE、不碰 QSettings（ui 层纪律，见 test_layering）。
// 所有控件设 objectName，供 offscreen 真控件测试从外部查找。

#pragma once

#include <QDialog>
#include <QVector>

#include "clock_tree.h"
#include "pin_conflict.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace McuPack::Ui {

class PinClockConfigDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PinClockConfigDialog(QWidget *parent = nullptr);

    // ---- 引脚表（测试/外部驱动）----
    void setPinAssignments(const QVector<Domain::PinAssignment> &rows);
    QVector<Domain::PinAssignment> pinAssignments() const;
    QVector<Domain::PinConflict> pinConflicts() const;

    // ---- 时钟树（测试/外部驱动）----
    void setFamily(const QString &label);            // "F1" / "F4"
    QString family() const;
    void setClockInput(const Domain::ClockInput &in);
    Domain::ClockInput clockInput() const;
    Domain::ClockTreeResult clockResult() const;

private slots:
    void onPinsChanged();
    void onAddPin();
    void onRemovePin();
    void onClockChanged();

private:
    QWidget *buildPinsPanel();
    QWidget *buildClockPanel();
    void refreshPins();
    void refreshClock();
    void addPinRow(const Domain::PinAssignment &row);
    Domain::PinAssignment pinRowAt(int row) const;

    QTableWidget *m_pinTable = nullptr;
    QLabel *m_pinStatus = nullptr;
    QPushButton *m_addPin = nullptr;
    QPushButton *m_removePin = nullptr;

    QComboBox *m_family = nullptr;
    QSpinBox *m_hse = nullptr;
    QSpinBox *m_mul = nullptr;      // F1 用
    QSpinBox *m_pllM = nullptr;     // F4 用
    QSpinBox *m_pllN = nullptr;
    QSpinBox *m_pllP = nullptr;
    QComboBox *m_ahbDiv = nullptr;
    QComboBox *m_apb1Div = nullptr;
    QComboBox *m_apb2Div = nullptr;
    QLabel *m_clockStatus = nullptr;

    QVector<Domain::PinConflict> m_pinConflicts;
    Domain::ClockTreeResult m_clockResult;
};

} // namespace McuPack::Ui
