// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.3 P1：工程名、目录、覆盖开关。
// 本页只收集字段与做本地校验，不写文件（生成动作永远只经 ProjectGenerator）。

#pragma once

#include <QWizardPage>

class QCheckBox;
class QLabel;
class QLineEdit;

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Ui {

class ProjectPage : public QWizardPage
{
    Q_OBJECT

public:
    explicit ProjectPage(const App::SettingsStore &settings, QWidget *parent = nullptr);

    QString projectName() const;
    QString baseDirectory() const;
    QString outputDir() const;      // base + projectName
    bool overwrite() const;

    bool isComplete() const override;

private:
    void browse();
    void resetToDefaults();
    void refreshState();

    QLineEdit *m_name = nullptr;
    QLineEdit *m_dir = nullptr;
    QCheckBox *m_overwrite = nullptr;
    QLabel *m_state = nullptr;
    bool m_defaultOverwrite = false;
};

} // namespace McuPack::Ui
