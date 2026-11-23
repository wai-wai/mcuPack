// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "peripherals_panel.h"
#include "peripherals_registry.h"
#include "peripherals_viewer.h"

#include <coreplugin/icore.h>
#include <debugger/debuggerengine.h>
#include <debugger/debuggerinternalconstants.h>
#include <debugger/debuggerprotocol.h>
#include <debugger/watchhandler.h>

#include <QAbstractItemModel>
#include <QHeaderView>
#include <QVBoxLayout>
#include <utils/qtcsettings.h>

namespace McuPack::Ide {

namespace {

// 人工数组子行 "[k]" → parent 下 (地址-base)/4 == k 的寄存器条目，回填值。
// 面板树和单外设独立窗口共用（外设面板 (地址-base)/4 == k 的寄存器条目）
void mirrorArrayChildItem(QTreeWidgetItem *parent, quint64 base,
                          const QModelIndex &nameIdx, const QModelIndex &valueIdx)
{
    const QString name = nameIdx.data(Qt::DisplayRole).toString();
    if (!name.startsWith(QLatin1Char('[')) || !name.endsWith(QLatin1Char(']')))
        return;
    bool ok = false;
    const int k = name.mid(1, name.size() - 2).toInt(&ok);
    if (!ok || k < 0)
        return;
    const QString value = valueIdx.data(Qt::DisplayRole).toString();
    if (value.isEmpty())
        return;
    for (int i = 0; i < parent->childCount(); ++i) {
        QTreeWidgetItem *regItem = parent->child(i);
        const quint64 addr = regItem->data(0, kAddressRole).value<qulonglong>();
        if (addr >= base && addr % 4 == 0 && (addr - base) / 4 == quint64(k)) {
            regItem->setText(1, value);
            updateFieldChildren(regItem, value);
            return;
        }
    }
}

} // namespace

PeriphViewer::PeriphViewer(const App::SvdPeripheral &periph, QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::WindowStaysOnTopHint)
{
    setFocusPolicy(Qt::NoFocus);
    const QString base = QStringLiteral("0x%1")
                             .arg(periph.baseAddress, 8, 16, QLatin1Char('0'))
                             .toUpper();
    setWindowTitle(Tr::tr("%1 — 外设寄存器（%2）").arg(periph.name, base));
    m_settingsKey = QStringLiteral("McuPack/PeriphViewer/%1/Geometry").arg(periph.name);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({tr("名称"), tr("值"), tr("地址")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_tree->setAlternatingRowColors(true);
    m_base = periph.baseAddress;
    for (const App::SvdRegister &reg : periph.registers) {
        auto *regItem = new QTreeWidgetItem(m_tree);
        regItem->setText(0, reg.name);
        regItem->setText(1, tr("—"));
        regItem->setText(2, QStringLiteral("0x%1")
                               .arg(reg.address, 8, 16, QLatin1Char('0')).toUpper());
        regItem->setData(0, kAddressRole, QVariant::fromValue<qulonglong>(reg.address));
        if (!reg.access.isEmpty())
            regItem->setToolTip(0, tr("访问：%1").arg(reg.access));
        // 有位域的寄存器可展开（有子行才出箭头），无位域的保持叶子
        for (const App::SvdField &field : reg.fields) {
            auto *fieldItem = new QTreeWidgetItem(regItem);
            fieldItem->setText(0, field.name);
            fieldItem->setText(1, tr("—"));
            fieldItem->setText(2, fieldBitRangeText(field.bitOffset, field.bitWidth));
            fieldItem->setData(0, kBitOffsetRole, field.bitOffset);
            fieldItem->setData(0, kBitWidthRole, field.bitWidth);
            fieldItem->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
        }
        if (reg.fields.isEmpty())
            regItem->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
    }
    layout->addWidget(m_tree);
    adjustSize();
    resize(qMax(width(), 340), qMin(height(), 480));
}

void PeriphViewer::syncFromModel(Debugger::Internal::WatchHandler *handler)
{
    if (!handler || m_iname.isEmpty())
        return;
    const QAbstractItemModel *model = handler->model();
    for (int r = 0; r < model->rowCount(); ++r) {
        const QModelIndex root = model->index(r, 0);
        if (root.data(Debugger::LocalsINameRole).toString() != QLatin1String("watch"))
            continue;
        for (int row = 0; row < model->rowCount(root); ++row) {
            const QModelIndex child = model->index(row, 0, root);
            if (child.data(Debugger::LocalsINameRole).toString() != m_iname)
                continue;
            const QAbstractItemModel *m = child.model();
            for (int k = 0; k < m->rowCount(child); ++k) {
                mirrorArrayChildItem(m_tree->invisibleRootItem(), m_base,
                                     m->index(k, 0, child),
                                     m->index(k, Debugger::Internal::WatchModelBase::ValueColumn,
                                              child));
            }
        }
    }
}

void PeriphViewer::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_positioned) {
        m_positioned = true;
        // 位置记忆：每个外设窗口按外设名存取；没存过才用面板给的级联位置
        const QByteArray geo = Core::ICore::settings()
                                   ->value(Utils::keyFromString(m_settingsKey))
                                   .toByteArray();
        if (!geo.isEmpty()) {
            const bool ok = restoreGeometry(geo);
            appendWindowLog(Tr::tr("查看窗口还原 %1：geo=%2 结果=%3 pos=%4,%5")
                                .arg(windowTitle(), QString::number(geo.size()),
                                     QString::number(ok), QString::number(x()),
                                     QString::number(y())));
        } else {
            appendWindowLog(Tr::tr("查看窗口 %1：无保存数据，用级联位置")
                                .arg(windowTitle()));
        }
    }
}

void PeriphViewer::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    saveWindowGeometry();
}

void PeriphViewer::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    saveWindowGeometry();
}

void PeriphViewer::closeEvent(QCloseEvent *event)
{
    saveWindowGeometry();
    QWidget::closeEvent(event);
    if (onClosed)
        onClosed();
}

void PeriphViewer::saveWindowGeometry()
{
    if (!isVisible())
        return;
    Core::ICore::settings()->setValue(Utils::keyFromString(m_settingsKey),
                                      saveGeometry());
}

} // namespace McuPack::Ide
