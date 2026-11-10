// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 P5：调试与烧录。本页只收集参数并写进 mcu_project.json（消费留给 P0-3），
// 不做假开关：后端可执行不存在时如实标黄，但允许先生成工程。

#pragma once

#include <QWizardPage>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Ui {

class DebugPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit DebugPage(const App::SettingsStore &settings, QWidget *parent = nullptr);

    QString backend() const;          // pyocd / jlink / openocd
    QString probeSerial() const;      // 空 = 自动选
    int portBase() const;
    bool freezeWatchdog() const;
    bool flashVerify() const;
    int debugTimeoutSec() const;

    bool isComplete() const override;

private:
    void refreshState();
    void refreshBackendHint();

    QComboBox *m_backend = nullptr;
    QLineEdit *m_serial = nullptr;
    QSpinBox *m_port = nullptr;
    QSpinBox *m_timeout = nullptr;
    QCheckBox *m_freeze = nullptr;
    QCheckBox *m_verify = nullptr;
    QLabel *m_hint = nullptr;

    QString m_pyocdDir;
    QString m_jlinkDir;
    QString m_openocdDir;
};

} // namespace McuPack::Ui
