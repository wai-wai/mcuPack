// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.4 M69-②：工具链下载中心 UI。清单与判定在 app/tool_catalog，本类只编排：
// 查询最新版（GitHub Releases API）→ 选行下载（降级链引擎）→ zip 解压进
// tools/sdk → 状态列刷新。取不到联网数据整页降级「手动安装」模式，不报错不阻塞。

#pragma once

#include <QDialog>
#include <QHash>
#include <QUrl>

#include "tool_catalog.h"

class QProgressBar;
class QPushButton;
class QTableWidget;
class QLabel;

namespace McuPack::App {
class SettingsStore;
struct ReleaseInfo;
struct ToolDef;
} // namespace McuPack::App

namespace McuPack::Internal {

class ToolCenterDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ToolCenterDialog(App::SettingsStore *store, QWidget *parent = nullptr);

private slots:
    void queryLatest();
    void downloadInstall();
    void installFromLocalFile();
    void openHomepage();

private:
    void fillLocalColumn();
    bool extractZipToSdk(const QString &zipPath, QString *error);
    // 下载 URL → destPath：大包 + aria2 在位走 aria2，失败静默回退 Qt 原生（§6.8.6）
    QString downloadFile(const QUrl &url, const QString &destPath, qint64 expectedSize);

    App::SettingsStore *m_store = nullptr;
    QTableWidget *m_table = nullptr;
    QPushButton *m_queryBtn = nullptr;
    QPushButton *m_installBtn = nullptr;
    QPushButton *m_localBtn = nullptr;
    QPushButton *m_homeBtn = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_status = nullptr;
    QHash<int, App::ReleaseInfo> m_releases;   // 行号 → 最新版本信息（error 非空 = 查询失败）
};

} // namespace McuPack::Internal
