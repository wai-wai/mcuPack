// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 P2（v2.39 重构）：不再按 pack 展示 —— 用户认识的是芯片不是包。
// 界面 = 厂家·系列下拉 + 器件搜索 + 器件列表 + 事实卡；非芯片包（CMSIS 模板核、
// LVGL/FreeRTOS 等中间件包）在 app 层聚合时过滤，不出现在本页。
// 扫描/聚合都用 worker 线程（PackScanTask + ChipCatalogTask，M61 纪律）。

#pragma once

#include "pack/pack_locator.h"
#include "use_cases/chip_catalog.h"

#include <QWizardPage>
#include <QVector>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTextBrowser;

namespace McuPack::App {
class SettingsStore;
class PackScanTask;
class ChipCatalogTask;
}

namespace McuPack::Ui {
class PackStoreDialog;

class PackDevicePage : public QWizardPage
{
    Q_OBJECT

public:
    explicit PackDevicePage(App::SettingsStore &settings, QWidget *parent = nullptr);
    ~PackDevicePage() override;

    QString packPath() const;
    QString deviceName() const;      // 用户选中的名字（Dname 或订购型号）
    const Domain::DeviceDescriptor *device() const { return m_device; }

    bool isComplete() const override;

signals:
    void deviceChanged(const Domain::DeviceDescriptor *device);

private:
    void startScan();
    void startCatalog(const QStringList &packPaths);
    void fillSeries();
    void fillDevices();
    void showFacts();
    void renderFacts();   // v2.168（M39）：事实卡渲染（含多来源下拉），showFacts 收护栏
    void refreshState();

    QStringList m_roots;
    App::SettingsStore &m_settings;   // v2.51：Pack 商店要读网络设置
    QVector<Infra::PackEntry> m_packs;
    App::ChipCatalog m_catalog;

    QComboBox *m_seriesCombo = nullptr;
    QLineEdit *m_search = nullptr;
    QListWidget *m_devices = nullptr;
    QTextBrowser *m_facts = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_storeBtn = nullptr;   // v2.51 M69-①：在线下载（Pack 商店）入口
    QComboBox *m_sourceCombo = nullptr;  // v2.168 M39：多来源手选（单来源隐藏）
    App::PackScanTask *m_task = nullptr;
    App::ChipCatalogTask *m_catalogTask = nullptr;
    // 指向 m_catalog 内的条目：m_catalog 在 fillSeries 后不再变，指针稳定
    const App::ChipEntry *m_entry = nullptr;      // 当前生效来源（胜者或其备选）
    const App::ChipEntry *m_winner = nullptr;     // v2.168 M39：列表条目锚，来源切换的参照
    int m_sourceIdx = 0;                          // 0=聚合默认，>0 = winner->alternatives[i-1]
    const Domain::DeviceDescriptor *m_device = nullptr;
};

} // namespace McuPack::Ui
