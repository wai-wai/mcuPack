// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 引脚与时钟配置对话框实现（阶段四 T4.7）：纯 Qt Widgets + T4.5/T4.6 domain 纯函数。

#include "pin_clock_config_dialog.h"
#include "theme_palette.h"

#include "mcupacktr.h"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

namespace McuPack::Ui {

namespace {

const QStringList kDivisors = QStringList() << QStringLiteral("1") << QStringLiteral("2")
    << QStringLiteral("4") << QStringLiteral("8") << QStringLiteral("16")
    << QStringLiteral("64") << QStringLiteral("128") << QStringLiteral("256")
    << QStringLiteral("512");

void setDivCombo(QComboBox *combo, const QString &value)
{
    const int idx = combo->findText(value);
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void fillDivCombo(QComboBox *combo, const QStringList &values, const QString &current)
{
    combo->addItems(values);
    setDivCombo(combo, current);
}

QString mhz(quint32 hz)
{
    return QStringLiteral("%1 MHz").arg(hz / 1000000u);
}

} // namespace

PinClockConfigDialog::PinClockConfigDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(Tr::tr("引脚与时钟配置（核对用）"));
    resize(860, 520);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(buildPinsPanel());
    split->addWidget(buildClockPanel());
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 1);

    auto *root = new QVBoxLayout(this);
    root->addWidget(split);
    auto *note = new QLabel(Tr::tr("本对话框做数据驱动配置与合法性核对；生成的工程仍以向导模板与档案为准。"), this);
    note->setObjectName(QStringLiteral("mcupackConfigNote"));
    note->setStyleSheet(statusStyle(statusNote()));
    note->setWordWrap(true);
    root->addWidget(note);

    setPinAssignments(QVector<Domain::PinAssignment>());
    setFamily(QStringLiteral("F1"));
    onClockChanged();
}

QWidget *PinClockConfigDialog::buildPinsPanel()
{
    auto *box = new QGroupBox(Tr::tr("引脚分配"), this);
    box->setObjectName(QStringLiteral("mcupackPinGroup"));
    auto *lay = new QVBoxLayout(box);

    m_pinTable = new QTableWidget(0, 4, box);
    m_pinTable->setObjectName(QStringLiteral("mcupackPinTable"));
    m_pinTable->setHorizontalHeaderLabels({Tr::tr("端口"), Tr::tr("引脚"), Tr::tr("功能"), Tr::tr("AF")});
    m_pinTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_pinTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    lay->addWidget(m_pinTable);

    auto *buttons = new QHBoxLayout();
    m_addPin = new QPushButton(Tr::tr("添加引脚"), box);
    m_addPin->setObjectName(QStringLiteral("mcupackAddPin"));
    m_removePin = new QPushButton(Tr::tr("删除选中"), box);
    m_removePin->setObjectName(QStringLiteral("mcupackRemovePin"));
    buttons->addWidget(m_addPin);
    buttons->addWidget(m_removePin);
    buttons->addStretch();
    lay->addLayout(buttons);

    m_pinStatus = new QLabel(Tr::tr("无冲突"), box);
    m_pinStatus->setObjectName(QStringLiteral("mcupackPinStatus"));
    m_pinStatus->setWordWrap(true);
    m_pinStatus->setStyleSheet(statusStyle(statusSuccess()));
    lay->addWidget(m_pinStatus);

    connect(m_pinTable, &QTableWidget::cellChanged, this, &PinClockConfigDialog::onPinsChanged);
    connect(m_addPin, &QPushButton::clicked, this, &PinClockConfigDialog::onAddPin);
    connect(m_removePin, &QPushButton::clicked, this, &PinClockConfigDialog::onRemovePin);
    return box;
}

QWidget *PinClockConfigDialog::buildClockPanel()
{
    auto *box = new QGroupBox(Tr::tr("时钟树"), this);
    box->setObjectName(QStringLiteral("mcupackClockGroup"));
    auto *form = new QFormLayout(box);

    m_family = new QComboBox(box);
    m_family->setObjectName(QStringLiteral("mcupackFamilyCombo"));
    m_family->addItems({QStringLiteral("F1"), QStringLiteral("F4")});
    form->addRow(Tr::tr("家族"), m_family);

    m_hse = new QSpinBox(box);
    m_hse->setObjectName(QStringLiteral("mcupackHseSpin"));
    m_hse->setRange(1, 50000);
    m_hse->setSuffix(Tr::tr(" MHz"));
    m_hse->setValue(8);
    form->addRow(Tr::tr("HSE"), m_hse);

    m_mul = new QSpinBox(box);
    m_mul->setObjectName(QStringLiteral("mcupackMulSpin"));
    m_mul->setRange(0, 32);
    m_mul->setValue(9);
    form->addRow(Tr::tr("PLL 倍数（F1）"), m_mul);

    auto *mnp = new QHBoxLayout();
    m_pllM = new QSpinBox(box);
    m_pllM->setObjectName(QStringLiteral("mcupackPllMSpin"));
    m_pllM->setRange(0, 64);
    m_pllM->setValue(4);
    m_pllN = new QSpinBox(box);
    m_pllN->setObjectName(QStringLiteral("mcupackPllNSpin"));
    m_pllN->setRange(0, 500);
    m_pllN->setValue(168);
    m_pllP = new QSpinBox(box);
    m_pllP->setObjectName(QStringLiteral("mcupackPllPSpin"));
    m_pllP->setRange(0, 16);
    m_pllP->setValue(2);
    for (QSpinBox *s : {m_pllM, m_pllN, m_pllP}) {
        s->setToolTip(Tr::tr("M / N / P"));
        mnp->addWidget(s);
    }
    form->addRow(Tr::tr("M / N / P（F4）"), mnp);

    m_ahbDiv = new QComboBox(box);
    m_ahbDiv->setObjectName(QStringLiteral("mcupackAhbCombo"));
    fillDivCombo(m_ahbDiv, kDivisors, QStringLiteral("1"));
    form->addRow(Tr::tr("AHB 分频"), m_ahbDiv);

    m_apb1Div = new QComboBox(box);
    m_apb1Div->setObjectName(QStringLiteral("mcupackApb1Combo"));
    fillDivCombo(m_apb1Div, kDivisors, QStringLiteral("2"));
    form->addRow(Tr::tr("APB1 分频"), m_apb1Div);

    m_apb2Div = new QComboBox(box);
    m_apb2Div->setObjectName(QStringLiteral("mcupackApb2Combo"));
    fillDivCombo(m_apb2Div, kDivisors, QStringLiteral("1"));
    form->addRow(Tr::tr("APB2 分频"), m_apb2Div);

    m_clockStatus = new QLabel(box);
    m_clockStatus->setObjectName(QStringLiteral("mcupackClockStatus"));
    m_clockStatus->setWordWrap(true);
    form->addRow(m_clockStatus);

    connect(m_family, &QComboBox::currentTextChanged, this, &PinClockConfigDialog::onClockChanged);
    for (QSpinBox *s : {m_hse, m_mul, m_pllM, m_pllN, m_pllP})
        connect(s, qOverload<int>(&QSpinBox::valueChanged), this, &PinClockConfigDialog::onClockChanged);
    for (QComboBox *c : {m_ahbDiv, m_apb1Div, m_apb2Div})
        connect(c, &QComboBox::currentTextChanged, this, &PinClockConfigDialog::onClockChanged);
    return box;
}

void PinClockConfigDialog::onPinsChanged()
{
    refreshPins();
}

void PinClockConfigDialog::onAddPin()
{
    addPinRow(Domain::PinAssignment{});
    refreshPins();
}

void PinClockConfigDialog::onRemovePin()
{
    const int row = m_pinTable->currentRow();
    if (row >= 0)
        m_pinTable->removeRow(row);
    refreshPins();
}

void PinClockConfigDialog::addPinRow(const Domain::PinAssignment &row)
{
    const int r = m_pinTable->rowCount();
    m_pinTable->insertRow(r);
    m_pinTable->setItem(r, 0, new QTableWidgetItem(row.port));
    m_pinTable->setItem(r, 1, new QTableWidgetItem(QString::number(row.pin)));
    m_pinTable->setItem(r, 2, new QTableWidgetItem(row.function));
    m_pinTable->setItem(r, 3, new QTableWidgetItem(QString::number(row.af)));
}

Domain::PinAssignment PinClockConfigDialog::pinRowAt(int row) const
{
    Domain::PinAssignment a;
    auto *c0 = m_pinTable->item(row, 0);
    auto *c1 = m_pinTable->item(row, 1);
    auto *c2 = m_pinTable->item(row, 2);
    auto *c3 = m_pinTable->item(row, 3);
    a.port = c0 ? c0->text() : QString();
    a.pin = c1 ? c1->text().toInt() : -1;
    a.function = c2 ? c2->text() : QString();
    a.af = c3 ? c3->text().toUInt() : 0u;
    return a;
}

void PinClockConfigDialog::setPinAssignments(const QVector<Domain::PinAssignment> &rows)
{
    QSignalBlocker blocker(m_pinTable);
    m_pinTable->setRowCount(0);
    for (const Domain::PinAssignment &a : rows)
        addPinRow(a);
    refreshPins();
}

QVector<Domain::PinAssignment> PinClockConfigDialog::pinAssignments() const
{
    QVector<Domain::PinAssignment> out;
    out.reserve(m_pinTable->rowCount());
    for (int r = 0; r < m_pinTable->rowCount(); ++r)
        out.append(pinRowAt(r));
    return out;
}

QVector<Domain::PinConflict> PinClockConfigDialog::pinConflicts() const
{
    return m_pinConflicts;
}

void PinClockConfigDialog::refreshPins()
{
    m_pinConflicts = Domain::detectPinConflicts(pinAssignments());
    if (m_pinConflicts.isEmpty()) {
        m_pinStatus->setText(Tr::tr("无冲突（%1 根引脚）").arg(m_pinTable->rowCount()));
        m_pinStatus->setStyleSheet(statusStyle(statusSuccess()));
        return;
    }
    QStringList lines;
    for (const Domain::PinConflict &c : m_pinConflicts)
        lines << Domain::describeConflict(c);
    m_pinStatus->setText(Tr::tr("检测到 %1 处冲突：\n%2").arg(m_pinConflicts.size()).arg(lines.join(QLatin1Char('\n'))));
    m_pinStatus->setStyleSheet(statusStyle(statusError()));
}

void PinClockConfigDialog::onClockChanged()
{
    refreshClock();
}

void PinClockConfigDialog::refreshClock()
{
    const bool isF1 = family() == QStringLiteral("F1");
    m_mul->setEnabled(isF1);
    m_pllM->setEnabled(!isF1);
    m_pllN->setEnabled(!isF1);
    m_pllP->setEnabled(!isF1);

    const Domain::ClockLimits limits = isF1 ? Domain::f1ClockLimits() : Domain::f4ClockLimits();
    m_clockResult = Domain::computeClockTree(clockInput(), limits);
    if (m_clockResult.valid) {
        m_clockStatus->setText(Tr::tr("%1\nSYSCLK %2 · HCLK %3 · PCLK1 %4 · PCLK2 %5\nTIM2 %6 · TIM1 %7")
            .arg(limits.label, mhz(m_clockResult.sysclkHz), mhz(m_clockResult.hclkHz),
                 mhz(m_clockResult.pclk1Hz), mhz(m_clockResult.pclk2Hz),
                 mhz(m_clockResult.tim2ClkHz), mhz(m_clockResult.tim1ClkHz)));
        m_clockStatus->setStyleSheet(statusStyle(statusSuccess()));
    } else {
        m_clockStatus->setText(Tr::tr("参数非法：\n%1").arg(m_clockResult.errors.join(QLatin1Char('\n'))));
        m_clockStatus->setStyleSheet(statusStyle(statusError()));
    }
}

void PinClockConfigDialog::setFamily(const QString &label)
{
    const int idx = m_family->findText(label);
    m_family->setCurrentIndex(idx >= 0 ? idx : 0);
    // 家族分频结构不同（F1 APB1=÷2/APB2=÷1；F4 APB1=÷4/APB2=÷2），
    // 切家族 = 按档案默认档重置整套 PLL/分频，避免沿用上一家族的非法的分频。
    const bool isF1 = family() == QStringLiteral("F1");
    const QSignalBlocker b1(m_mul), b2(m_pllM), b3(m_pllN), b4(m_pllP);
    const QSignalBlocker b5(m_ahbDiv), b6(m_apb1Div), b7(m_apb2Div);
    m_mul->setValue(isF1 ? 9 : 0);
    m_pllM->setValue(isF1 ? 0 : 4);
    m_pllN->setValue(isF1 ? 0 : 168);
    m_pllP->setValue(isF1 ? 0 : 2);
    setDivCombo(m_ahbDiv, QStringLiteral("1"));
    setDivCombo(m_apb1Div, isF1 ? QStringLiteral("2") : QStringLiteral("4"));
    setDivCombo(m_apb2Div, isF1 ? QStringLiteral("1") : QStringLiteral("2"));
    refreshClock();
}

QString PinClockConfigDialog::family() const
{
    return m_family->currentText();
}

void PinClockConfigDialog::setClockInput(const Domain::ClockInput &in)
{
    // 逐个阻断信号：setValue 中间态不该触发多次 refreshClock（纯性能，结果幂等）。
    const QSignalBlocker b1(m_hse), b2(m_mul), b3(m_pllM), b4(m_pllN), b5(m_pllP);
    const QSignalBlocker b6(m_ahbDiv), b7(m_apb1Div), b8(m_apb2Div);
    m_hse->setValue(static_cast<int>(in.hseHz / 1000000u));
    m_mul->setValue(static_cast<int>(in.pllMul));
    m_pllM->setValue(static_cast<int>(in.pllM));
    m_pllN->setValue(static_cast<int>(in.pllN));
    m_pllP->setValue(static_cast<int>(in.pllP));
    setDivCombo(m_ahbDiv, QString::number(in.ahbDiv));
    setDivCombo(m_apb1Div, QString::number(in.apb1Div));
    setDivCombo(m_apb2Div, QString::number(in.apb2Div));
    refreshClock();
}

Domain::ClockInput PinClockConfigDialog::clockInput() const
{
    Domain::ClockInput in;
    in.hseHz = static_cast<quint32>(m_hse->value()) * 1000000u;
    in.pllMul = static_cast<quint32>(m_mul->value());
    in.pllM = static_cast<quint32>(m_pllM->value());
    in.pllN = static_cast<quint32>(m_pllN->value());
    in.pllP = static_cast<quint32>(m_pllP->value());
    in.ahbDiv = m_ahbDiv->currentText().toUInt();
    in.apb1Div = m_apb1Div->currentText().toUInt();
    in.apb2Div = m_apb2Div->currentText().toUInt();
    return in;
}

Domain::ClockTreeResult PinClockConfigDialog::clockResult() const
{
    return m_clockResult;
}

} // namespace McuPack::Ui
