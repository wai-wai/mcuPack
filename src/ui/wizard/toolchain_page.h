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

namespace McuPack::App {
class SettingsStore;
class ToolchainProbeTask;
}

namespace McuPack::Ui {

class ToolchainPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit ToolchainPage(const App::SettingsStore &settings, QWidget *parent = nullptr);
    ~ToolchainPage() override;

    QString gccDir() const;
    QString optLevelDebug() const;
    QString optLevelRelease() const;
    QString cStd() const;

    bool probed() const { return m_probed; }
    bool probeOk() const { return m_probeOk; }
    QString probeSummary() const { return m_probeSummary; }

    bool isComplete() const override;

private:
    void browse();
    void startProbe();
    void showReport();
    void refreshState();

    QLineEdit *m_gccDir = nullptr;
    QComboBox *m_optDebug = nullptr;
    QComboBox *m_optRelease = nullptr;
    QComboBox *m_cStd = nullptr;
    QLabel *m_probeState = nullptr;
    App::ToolchainProbeTask *m_task = nullptr;
    QString m_probeSummary;
    bool m_probeOk = false;
    bool m_probed = false;
};

} // namespace McuPack::Ui
