// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-①：Pack 商店最小对话框（纯 Qt 控件，不碰 IDE 类型）。
//
// 布局：工具行（刷新 / 关键字过滤）→ 树列表 vendor→pack→version（大小·日期·状态）
// → 进度行（进度条 + 状态文本）→ 底部按钮（下载安装 / 手动 URL… / 从本地文件安装…）。
//
// 数据源（§6.8.1）：Keil 官方 index.pidx，缓存 <packsRoot>/store/index.pidx，
// 24h 内直接用缓存；「刷新」强制重下。离线/下不动时「手动 URL…」与
// 「从本地文件安装…」永远可用（优先级 3 的兜底）。
//
// 安装走 PackStoreTask 线程（下载+校验+落库都在后台），对话框只接线进度与结果；
// 装成功发 packsChanged()，向导 P2 据此重扫。

#pragma once

#include "installed_packs.h"
#include "pack/pack_index.h"

#include <QDialog>
#include <QVector>

class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace McuPack::App {
class SettingsStore;
class PackStoreTask;
}

namespace McuPack::Ui {

class PackStoreDialog : public QDialog
{
    Q_OBJECT

public:
    // initialFilter 非空 = 预设关键字过滤框（v2.54：更新提示的「打开商店」直达目标行）
    explicit PackStoreDialog(App::SettingsStore &settings, QWidget *parent = nullptr,
                             const QString &initialFilter = QString());

signals:
    void packsChanged();   // 有 pack 装好了：向导重扫

private:
    bool refreshIndex(bool force);
    void fillTree();
    void installFromIndex();
    void installFromUrl();
    void installFromLocalFile();
    void startTask(const QString &url, const QString &localFile, qint64 expectedSize);
    void setBusy(bool busy);

    QString statusFor(const QString &vendor, const QString &pack, const QString &version) const;

    App::SettingsStore &m_settings;
    QString m_packsRoot;
    QVector<Infra::PackIndexEntry> m_entries;
    QVector<App::InstalledPackRecord> m_installed;

    QTreeWidget *m_tree = nullptr;
    QLineEdit *m_filter = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_installBtn = nullptr;
    QPushButton *m_urlBtn = nullptr;
    QPushButton *m_localBtn = nullptr;
    App::PackStoreTask *m_task = nullptr;
};

} // namespace McuPack::Ui
