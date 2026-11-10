// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wizard/project_page.h"

#include "settings_store.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace McuPack::Ui {

ProjectPage::ProjectPage(App::SettingsStore &settings, QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("P1 · 工程"));
    setSubTitle(tr("工程名与目录。留空则用器件名小写；目标目录已有文件时需要显式勾选覆盖。"));

    m_defaultOverwrite = settings.generate().read().forceOverwrite;

    m_name = new QLineEdit(this);
    m_name->setPlaceholderText(tr("例如 stm32f103ze-blink"));

    m_dir = new QLineEdit(this);
    QPushButton *browse = new QPushButton(tr("浏览…"), this);
    QHBoxLayout *dirRow = new QHBoxLayout;
    dirRow->addWidget(m_dir, 1);
    dirRow->addWidget(browse);

    m_overwrite = new QCheckBox(tr("目标目录已有文件时覆盖"), this);
    m_overwrite->setChecked(m_defaultOverwrite);

    QPushButton *defaults = new QPushButton(tr("全部用默认"), this);
    defaults->setToolTip(tr("工程名留空（用器件名）、目录用文档目录、参数取设置页默认值"));

    m_state = new QLabel(this);
    m_state->setWordWrap(true);

    QFormLayout *form = new QFormLayout;
    form->addRow(tr("工程名："), m_name);
    form->addRow(tr("目录："), dirRow);
    form->addRow(QString(), m_overwrite);

    QHBoxLayout *bottom = new QHBoxLayout;
    bottom->addWidget(defaults);
    bottom->addStretch(1);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(form);
    root->addLayout(bottom);
    root->addWidget(m_state);
    root->addStretch(1);

    // 默认目录：文档目录（不写死盘符，D27）
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    m_dir->setText(QDir::toNativeSeparators(docs.isEmpty() ? QDir::homePath() : docs));

    connect(browse, &QPushButton::clicked, this, &ProjectPage::browse);
    connect(defaults, &QPushButton::clicked, this, &ProjectPage::resetToDefaults);
    connect(m_name, &QLineEdit::textChanged, this, &ProjectPage::refreshState);
    connect(m_dir, &QLineEdit::textChanged, this, &ProjectPage::refreshState);
    connect(m_overwrite, &QCheckBox::toggled, this, &ProjectPage::refreshState);

    refreshState();
}

QString ProjectPage::projectName() const
{
    return m_name->text().trimmed();
}

QString ProjectPage::baseDirectory() const
{
    return QDir::fromNativeSeparators(m_dir->text().trimmed());
}

QString ProjectPage::outputDir() const
{
    const QString base = baseDirectory();
    const QString name = projectName();
    if (base.isEmpty())
        return {};
    if (name.isEmpty())
        return base;
    return QDir(base).filePath(name);
}

bool ProjectPage::overwrite() const
{
    return m_overwrite->isChecked();
}

bool ProjectPage::isComplete() const
{
    const QString name = projectName();
    if (name.isEmpty())
        return true;   // 允许留空：生成器用器件名

    // Windows 文件名非法字符 + 路径分隔符
    for (const QChar c : name) {
        if (QStringLiteral("\\/:*?\"<>|").contains(c))
            return false;
    }

    const QString base = baseDirectory();
    if (base.isEmpty())
        return false;
    const QFileInfo baseInfo(base);
    if (!baseInfo.isDir() || !baseInfo.isWritable())
        return false;

    const QString out = outputDir();
    if (!out.isEmpty() && QFileInfo::exists(out)) {
        const QDir dir(out);
        const bool nonEmpty = !dir.isEmpty();
        if (nonEmpty && !overwrite())
            return false;
    }
    return true;
}

void ProjectPage::browse()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("选择工程目录"), baseDirectory(),
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!dir.isEmpty())
        m_dir->setText(QDir::toNativeSeparators(dir));
}

void ProjectPage::resetToDefaults()
{
    m_name->clear();                    // 空 = 用器件名（P2 选定后才确定）
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    m_dir->setText(QDir::toNativeSeparators(docs.isEmpty() ? QDir::homePath() : docs));
    m_overwrite->setChecked(m_defaultOverwrite);
    refreshState();
}

void ProjectPage::refreshState()
{
    QString text;
    bool ok = isComplete();

    if (projectName().isEmpty()) {
        text = tr("工程名留空 → 生成时用器件名小写。");
    } else if (!isComplete() && !baseDirectory().isEmpty()
               && !QFileInfo(baseDirectory()).isDir()) {
        text = tr("目录不存在或不可写：%1").arg(baseDirectory());
    } else if (!isComplete() && QFileInfo::exists(outputDir())) {
        text = tr("目标目录已有文件：%1（勾选“覆盖”才能继续）").arg(QDir::toNativeSeparators(outputDir()));
    } else {
        text = tr("将创建：%1").arg(QDir::toNativeSeparators(outputDir()));
    }

    m_state->setText(text);
    m_state->setStyleSheet(ok ? QString() : QStringLiteral("color:#c0392b;"));
    emit completeChanged();
}

} // namespace McuPack::Ui
