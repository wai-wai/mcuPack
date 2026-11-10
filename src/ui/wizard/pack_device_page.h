// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 P2：pack 下拉 + 器件搜索 + 器件列表 + 事实卡。
// 扫描用 PackScanTask（M61：不在 UI 线程递归扫目录/解包）。

#pragma once

#include "pack/pack_locator.h"

#include <QWizardPage>
#include <QVector>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QTextBrowser;

namespace McuPack::App {
class SettingsStore;
class PackScanTask;
}

namespace McuPack::Ui {

class PackDevicePage : public QWizardPage
{
    Q_OBJECT

public:
    explicit PackDevicePage(const App::SettingsStore &settings, QWidget *parent = nullptr);
    ~PackDevicePage() override;

    QString packPath() const;
    QString deviceName() const;      // 用户选中的名字（Dname 或订购型号）
    const Domain::DeviceDescriptor *device() const { return m_device; }

    bool isComplete() const override;

signals:
    void deviceChanged(const Domain::DeviceDescriptor *device);

private:
    void startScan();
    void fillPacks();
    void fillDevices();
    void showFacts();
    void refreshState();

    QStringList m_roots;
    Infra::PackLocator m_locator;
    QVector<Infra::PackEntry> m_packs;

    QComboBox *m_packCombo = nullptr;
    QLineEdit *m_search = nullptr;
    QListWidget *m_devices = nullptr;
    QTextBrowser *m_facts = nullptr;
    QLabel *m_status = nullptr;
    App::PackScanTask *m_task = nullptr;
    const Domain::DeviceDescriptor *m_device = nullptr;
};

} // namespace McuPack::Ui
