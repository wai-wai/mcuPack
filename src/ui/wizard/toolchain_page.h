// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 P4：工具链与构建。探测走 ToolchainProbeTask（M61：不在 UI 线程跑 QProcess）。

#pragma once

#include "toolchain_probe.h"

#include <QWizardPage>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace McuPack::App {
class SettingsStore;
class ToolchainProbeTask;
}

namespace McuPack::Ui {

class ToolchainPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit ToolchainPage(App::SettingsStore &settings, QWidget *parent = nullptr);
    ~ToolchainPage() override;

    QString gccDir() const;
    QString optLevelDebug() const;
    QString optLevelRelease() const;
    QString cStd() const;
    bool cppLanguage() const;             // M49：C/C++ 工程语言（true = C++ 变体）
    // v2.48 M64-①②③：Keil C/C++ 页对标的三个配置口
    QStringList userDefines() const;      // 空格分隔（宏名或 宏=值）
    QStringList userIncludeDirs() const;  // 分号分隔，相对工程根或绝对路径
    QString warnLevel() const;

    bool probed() const { return m_probed; }
    QString probeSummary() const { return m_probeSummary; }
    // A9：探测报告留一份给生成器（避免 render 内再同步起进程）
    Infra::ToolchainReport toolchainReport() const { return m_report; }

    bool isComplete() const override;

private:
    void browse();
    void connectDownload(QPushButton *download);   // v2.185：在线下载接线
    void startProbe();
    void showReport();
    void refreshState();

    QLineEdit *m_gccDir = nullptr;
    App::SettingsStore &m_settings;   // v2.185：在线下载对话框要读网络/工具根设置
    QComboBox *m_optDebug = nullptr;
    QComboBox *m_optRelease = nullptr;
    QComboBox *m_cStd = nullptr;
    QComboBox *m_language = nullptr;      // M49：C / C++
    QLineEdit *m_userDefines = nullptr;      // M64-①
    QLineEdit *m_userIncludeDirs = nullptr;  // M64-②
    QComboBox *m_warnLevel = nullptr;        // M64-③
    QLabel *m_probeState = nullptr;
    App::ToolchainProbeTask *m_task = nullptr;
    Infra::ToolchainReport m_report;  // A9
    QString m_probeSummary;
    bool m_probeOk = false;
    bool m_probed = false;
};

} // namespace McuPack::Ui
