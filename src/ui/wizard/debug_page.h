// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 P5：调试与烧录。本页只收集参数并写进 mcu_project.json（消费留给 P0-3），
// 不做假开关：后端可执行不存在时如实标黄，但允许先生成工程。
//
// M47/D30：探针这里给「探测探针」按钮——异步扫（ProbeScanTask，不卡 UI），
// 扫完按 probePreference + 记忆的序列号自动预选（默认零点击），
// 序列号仍然可手改；选中的序列号会写回设置的 debug/lastProbeSerial。

#pragma once

#include <QWizardPage>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace McuPack::App {
class SettingsStore;
class ProbeScanTask;
}

namespace McuPack::Infra {
struct ProbeBackend;
struct ProbeInfo;
}

namespace McuPack::Ui {

class DebugPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit DebugPage(App::SettingsStore &settings, QWidget *parent = nullptr);
    ~DebugPage() override;

    QString backend() const;          // pyocd / jlink / openocd
    QString probeSerial() const;      // 空 = 自动选
    QString connectMode() const;      // auto / under-reset / pre-reset（M47）
    QString eraseMode() const;        // sector（区域擦除）/ chip（全芯片擦除）
    int portBase() const;
    bool freezeWatchdog() const;
    bool flashVerify() const;
    int debugTimeoutSec() const;

    bool isComplete() const override;

private:
    void refreshState();
    void refreshBackendHint();
    void startProbeScan();
    void adoptProbe(const Infra::ProbeInfo &probe, const QString &reason);

    QComboBox *m_backend = nullptr;
    QLineEdit *m_serial = nullptr;
    QComboBox *m_probeCombo = nullptr;
    QComboBox *m_connect = nullptr;
    QComboBox *m_erase = nullptr;
    QSpinBox *m_port = nullptr;
    QSpinBox *m_timeout = nullptr;
    QCheckBox *m_freeze = nullptr;
    QCheckBox *m_verify = nullptr;
    QPushButton *m_scan = nullptr;
    QLabel *m_hint = nullptr;
    QLabel *m_scanStatus = nullptr;

    App::SettingsStore &m_settings;
    App::ProbeScanTask *m_scanTask = nullptr;
    QList<Infra::ProbeBackend> m_backends;
    QString m_pyocdDir;
    QString m_jlinkDir;
    QString m_openocdDir;
};

} // namespace McuPack::Ui
