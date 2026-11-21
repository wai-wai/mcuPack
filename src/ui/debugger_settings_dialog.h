// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.99 「调试器设置…」：工程建好之后随时换调试后端/探针。写 mcupack/mcu_project.json
// 的 debug 段（唯一事实来源），已打开的 Run 配置由 menu_actions 侧 refresh() 重读。
// 探针枚举走 ProbeScanTask（同向导 P5），扫描不压 UI 线程。

#pragma once

#include "mcu_project_file.h"
#include "probe/probe_detector.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace McuPack::App {
class SettingsStore;
class ProbeScanTask;
} // namespace McuPack::App

namespace McuPack::Ui {

class DebuggerSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DebuggerSettingsDialog(App::SettingsStore &settings,
                                    const QString &projectDir, QWidget *parent = nullptr);

private slots:
    void startProbeScan();
    void applyScanResults();
    void save();

private:
    void refreshBackendHint();

    QString m_projectDir;
    App::SettingsStore &m_settings;
    QList<McuPack::Infra::ProbeBackend> m_backends;
    App::ProbeScanTask *m_scanTask = nullptr;
    App::McuProject m_data;

    QComboBox *m_backend = nullptr;
    QComboBox *m_probeKind = nullptr;
    QComboBox *m_connect = nullptr;
    QLineEdit *m_serial = nullptr;
    QComboBox *m_probeCombo = nullptr;
    QPushButton *m_scan = nullptr;
    QLabel *m_hint = nullptr;
    QLabel *m_scanStatus = nullptr;
    QPushButton *m_save = nullptr;
};

} // namespace McuPack::Ui
