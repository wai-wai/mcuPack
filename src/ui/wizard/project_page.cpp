// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "theme_palette.h"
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

namespace {

// M50：中文路径下 ninja/gcc 偶发失败、超长路径会撞 MAX_PATH——
// 这些问题在向导里就拦下来，别让用户生成完才发现编译不过。
struct PathIssue
{
    bool blocking = false;
    QString text;        // 非空 = 要给用户看的话
};

PathIssue checkOutputPath(const QString &out)
{
    PathIssue issue;

    // 阻断类问题全部先判完再落非阻断提示——否则提前 return 的提示会吞掉
    // 后面的 blocking（旧顺序 >150 提示在空格阻断之前，150~200 字符且含空格
    // 的路径只会看到"偏长"提示、空格阻断被吞）。
    for (const QString &seg : out.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (seg.endsWith(QLatin1Char(' ')) || seg.endsWith(QLatin1Char('.'))) {
            issue.blocking = true;
            issue.text = Tr::tr("目录名「%1」以空格或点结尾：Windows 会把它剥掉，"
                                "构建时路径就对不上了。").arg(seg);
            return issue;
        }
    }

    if (out.size() > 200) {
        issue.blocking = true;
            issue.text = Tr::tr("路径 %1 个字符，太长：构建产物会再加深几层，"
                                "会撞 Windows 260 字符上限。请换更短的目录。")
                         .arg(out.size());
        return issue;
    }

    if (out.contains(QLatin1Char(' '))) {
        // 用户定盘（2026-11-21）：禁止空格路径。烧录链路已做转义（v2.101 A6），
        // 但 ninja/CMake/外部工具链对空格路径仍有零星兼容面，不赌。
        issue.blocking = true;
        issue.text = Tr::tr("路径含空格：工具链对空格路径支持不完整，请换不含空格的"
                            "目录，例如 C:\\mcupack-projects。");
        return issue;
    }

    if (out.size() > 150) {
        issue.text = Tr::tr("路径偏长（%1 个字符），建议换短一些的目录。").arg(out.size());
        return issue;
    }

    // v2.156（B11 关满，真机批次三 v2.155 实证）：非 ASCII 降级为非阻断提示——
    // "中文 工程/中文F103" 生成 → gcc/ninja 构建 → pyocd/gdb 烧录停 main 全链路
    // 真机通过，原"偶发失败"阻断失去依据。空格阻断是用户定盘，维持不动。
    for (const QChar c : out) {
        if (c.unicode() > 127) {
            issue.text = Tr::tr("路径含非 ASCII 字符：中文路径已真机验证全链路可用，"
                                "不拦；若个别工具链偶发编码问题，可换纯英文目录。");
            return issue;
        }
    }

    return issue;
}

} // namespace

ProjectPage::ProjectPage(App::SettingsStore &settings, QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("P1 · 工程"));
    setSubTitle(tr("工程名与目录。留空则用器件名小写；目标目录已有文件时需要显式勾选覆盖。"));

    m_defaultOverwrite = settings.generate().read().forceOverwrite;

    m_name = new QLineEdit(this);
    m_name->setPlaceholderText(tr("例如 stm32f103ze-blink"));
    m_name->setObjectName(QStringLiteral("projectNameField"));

    m_dir = new QLineEdit(this);
    m_dir->setObjectName(QStringLiteral("projectDirField"));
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
    m_state->setObjectName(QStringLiteral("projectState"));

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
    const PathIssue issue = checkOutputPath(out);
    if (issue.blocking)
        return false;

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
    QString warning;
    bool ok = isComplete();

    const QString out = outputDir();
    if (!out.isEmpty()) {
        const PathIssue issue = checkOutputPath(out);
        if (issue.blocking) {
            text = issue.text;
        } else if (!issue.text.isEmpty()) {
            warning = issue.text;   // 不拦，但要让人看见
        }
    }

    if (text.isEmpty()) {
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
    }

    if (!warning.isEmpty())
        text += QStringLiteral("\n⚠ %1").arg(warning);

    m_state->setText(text);
    m_state->setStyleSheet(ok ? (warning.isEmpty() ? QString()
                                                   : statusStyle(statusWarning()))
                              : statusStyle(statusError()));
    emit completeChanged();
}

} // namespace McuPack::Ui
