// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 分区布局页（可选）：多 boot / 多 app / 多参数区，含双 App OTA 预设。
// 默认单镜像（空布局）= 既有行为；用户真的要分区时才往 GenerationRequest 填。
// 规则只此一份，在 Domain::PartitionLayoutValidator —— 本页只收集与反馈，
// 生成器写盘前还会用同一套校验再挡一道。不进 SettingsStore：分区是"这个工程"
// 的决定，不是"这台机器"的偏好。

#pragma once

#include "partitions.h"

#include <QVector>
#include <QWizardPage>

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace McuPack::Ui {

class PartitionPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit PartitionPage(QWidget *parent = nullptr);

    // P2 选中器件后调用：预设与地址校验都要拿代码区（IROM1/startup）
    void setDevice(const Domain::DeviceDescriptor *device);

    // 表格现状 → 布局。空布局 = 单镜像；名字/类型/起始/大小逐行还原。
    Domain::PartitionLayout partitionLayout() const;

    bool isComplete() const override;

private:
    enum Preset { PresetSingle = 0, PresetBootAppParam = 1, PresetOta = 2 };

    void addRow(const QString &name, Domain::PartitionKind kind, quint32 start, quint32 sizeKb);
    void removeSelectedRows();
    void applyPreset(int preset);
    void setActiveImage(const QString &name);
    // 逐行还原成布局；起始地址不是合法十六进制时给出可读错误
    bool collectLayout(Domain::PartitionLayout *out, QString *error) const;
    void refreshActiveCombo();
    void refreshState();

    QTableWidget *m_table = nullptr;
    QComboBox *m_active = nullptr;
    QPushButton *m_add = nullptr;
    QPushButton *m_remove = nullptr;
    QVector<QPushButton *> m_presets;
    QLabel *m_state = nullptr;

    Domain::DeviceDescriptor m_device;
    bool m_hasDevice = false;
    bool m_layoutOk = true;
};

} // namespace McuPack::Ui
