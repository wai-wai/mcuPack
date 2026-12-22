// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §9 P4 收尾（v2.183）：简易 Pack 管理器——已装 pack 列表 / 禁用启用 / 删除版本 /
// 与 installed.json 登记簿对账。P4 校正行遗留项的最小闭环；商店（PackStoreDialog）
// 管"装"，这里管"装完之后"。
//
// 禁用语义：版本目录里放 marker 文件 `.mcupack-disabled`，PackLocator 扫描跳过
// 带标记的版本目录（向导搜不到、器件解析不可用），磁盘内容原样保留——比改名/搬移
// 安全，也天然可逆。管理器自己枚举磁盘目录，不受该过滤影响，禁用的照样列出。

#pragma once

#include <QDialog>

class QLabel;
class QPushButton;
class QTableWidget;

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Ui {

class PackManagerDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PackManagerDialog(App::SettingsStore &settings, QWidget *parent = nullptr);

private slots:
    void refreshTable();
    void toggleDisabled();
    void removeVersion();
    void openPackDir();

private:
    // 当前选中行在磁盘上的版本目录；未选中返回空
    QString selectedPackDir() const;
    // 选中态驱动三个操作按钮的启用与「禁用/启用」文案（刷新表格与选中变化时同步）
    void syncActionButtons();

    App::SettingsStore &m_settings;
    QString m_packsRoot;
    QLabel *m_rootLabel = nullptr;
    QTableWidget *m_table = nullptr;
    QPushButton *m_toggleBtn = nullptr;
    QPushButton *m_removeBtn = nullptr;
    QPushButton *m_openBtn = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QLabel *m_hint = nullptr;
};

} // namespace McuPack::Ui
