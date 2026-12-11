// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "theme_palette.h"
#include "wizard/toolchain_page.h"

#include "project_renderer.h"
#include "settings_store.h"
#include "toolchain_probe_task.h"
#include "wizard/gcc_download_dialog.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QThread>
#include <QVBoxLayout>

namespace McuPack::Ui {

ToolchainPage::ToolchainPage(App::SettingsStore &settings, QWidget *parent)
    : QWizardPage(parent)
    , m_settings(settings)
{
    setTitle(tr("P4 · 工具链与构建"));
    setSubTitle(tr("gcc 目录决定 preset 里的 MCU_GCC_DIR；探测只读（跑 --version，不改任何文件）。"));

    m_gccDir = new QLineEdit(this);
    m_gccDir->setText(QDir::toNativeSeparators(settings.env().gccDir()));
    m_gccDir->setPlaceholderText(tr("例如 D:\\tools\\sdk\\gcc-12.3（或留空用扫描）"));

    QPushButton *browse = new QPushButton(tr("浏览…"), this);
    // v2.185：不知道去哪下/不会选版本的用户走在线下载（内置加速镜像 + 已验证版本）
    QPushButton *download = new QPushButton(tr("在线下载…"), this);
    download->setObjectName(QStringLiteral("gccOnlineDownload"));
    download->setToolTip(tr("内置 GitHub 加速镜像，下载已验证的 xpack arm-none-eabi-gcc 并自动解压回填"));
    QPushButton *probe = new QPushButton(tr("探测"), this);
    probe->setToolTip(tr("在后台跑 arm-none-eabi-gcc --version 等检查，不阻塞界面"));

    QHBoxLayout *gccRow = new QHBoxLayout;
    gccRow->addWidget(m_gccDir, 1);
    gccRow->addWidget(browse);
    gccRow->addWidget(download);
    gccRow->addWidget(probe);

    m_optDebug = new QComboBox(this);
    m_optDebug->setEditable(true);
    m_optDebug->addItems({QStringLiteral("-O0"), QStringLiteral("-Og"), QStringLiteral("-O1"),
                          QStringLiteral("-O2"), QStringLiteral("-Os"), QStringLiteral("-O3")});
    m_optDebug->setCurrentText(settings.generate().read().optLevelDebug);

    m_optRelease = new QComboBox(this);
    m_optRelease->setEditable(true);
    m_optRelease->addItems({QStringLiteral("-Os"), QStringLiteral("-O2"), QStringLiteral("-O3"),
                            QStringLiteral("-O1"), QStringLiteral("-O0")});
    m_optRelease->setCurrentText(settings.generate().read().optLevelRelease);

    m_cStd = new QComboBox(this);
    m_cStd->addItems({QStringLiteral("gnu11"), QStringLiteral("c11"), QStringLiteral("gnu17"),
                      QStringLiteral("c17")});
    m_cStd->setCurrentText(settings.generate().read().cStd);

    // M49：工程语言。C++ 变体 = main 换 .cpp、链接跑 __libc_init_array（静态构造）；
    // C++ 标准钉 gnu++17、-fno-exceptions -fno-rtti（工具链文件），不在这里加开关。
    m_language = new QComboBox(this);
    m_language->addItem(tr("C"), QStringLiteral("c"));
    m_language->addItem(tr("C++（.cpp，静态构造生效）"), QStringLiteral("cpp"));
    m_language->setCurrentIndex(
        settings.generate().read().cppLanguage ? 1 : 0);

    // v2.48 M64-①：用户全局宏（Keil C/C++ → Define）。空格分隔，宏名或 宏=值。
    m_userDefines = new QLineEdit(this);
    m_userDefines->setPlaceholderText(tr("可选，空格分隔，如：BOOTLOADER APP_VERSION=2"));
    // A10：源头上过滤，非法 token 不进 GenerationRequest；生成器/渲染器还有两道。
    m_userDefines->setToolTip(tr("只允许标识符或 NAME=VALUE；含引号、括号、$、分号、"
                                 "空白或换行的项会被忽略（防止注入 CMakeLists）。"));

    // M64-②：用户头目录（Keil Include Paths）。分号分隔，相对工程根或绝对路径。
    m_userIncludeDirs = new QLineEdit(this);
    m_userIncludeDirs->setPlaceholderText(
        tr("可选，分号分隔，如：src/user;D:/libs/middleware/include"));
    m_userIncludeDirs->setToolTip(tr("支持中文/空格与绝对路径；含引号、$、分号或"
                                     "换行的目录会被忽略（防止注入 CMakeLists）。"));

    // M64-③：警告等级。默认「全部」= v2.47 之前的行为（-Wall -Wextra）。
    m_warnLevel = new QComboBox(this);
    m_warnLevel->addItem(tr("无（-W 不开）"), QStringLiteral("none"));
    m_warnLevel->addItem(tr("默认（-Wall）"), QStringLiteral("normal"));
    m_warnLevel->addItem(tr("全部（-Wall -Wextra）"), QStringLiteral("all"));
    m_warnLevel->addItem(tr("全部 + 警告即错误（-Werror）"), QStringLiteral("werror"));
    m_warnLevel->setCurrentIndex(2);

    m_probeState = new QLabel(this);
    m_probeState->setWordWrap(true);
    m_probeState->setText(tr("还没探测。生成器会自己再探一次（同一份 ToolchainProbe），"
                             "这里只是让你早点看到红黄绿。"));
    // v2.185：版本指引——不知道配哪个 gcc 的人最常问的就是这句
    QLabel *versionHint = new QLabel(
        tr("💡 用哪个版本？推荐 xpack arm-none-eabi-gcc 12.3.1 或 10.3.1（均已真机验证）。"
           "gcc 目录须包含 bin/arm-none-eabi-gcc.exe；没有 gcc 时点「在线下载…」"
           "（内置 GitHub 加速镜像，装完自动回填）。"),
        this);
    versionHint->setWordWrap(true);
    versionHint->setStyleSheet(statusStyle(statusNote()));

    QFormLayout *form = new QFormLayout;
    form->addRow(tr("gcc 目录："), gccRow);
    form->addRow(tr("debug 优化："), m_optDebug);
    form->addRow(tr("release 优化："), m_optRelease);
    form->addRow(tr("C 标准："), m_cStd);
    form->addRow(tr("语言："), m_language);
    form->addRow(tr("用户宏："), m_userDefines);
    form->addRow(tr("头目录："), m_userIncludeDirs);
    form->addRow(tr("警告等级："), m_warnLevel);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(form);
    root->addWidget(versionHint);
    root->addWidget(m_probeState);
    root->addStretch(1);

    QLabel *note = new QLabel(
        tr("生成后由 IDE 打开 CMakeLists.txt；「生成后立即构建」尚未接线（P0-3 与调试/构建一起做）。"),
        this);
    note->setWordWrap(true);
    note->setStyleSheet(statusStyle(statusNote()));
    root->addWidget(note);

    connect(browse, &QPushButton::clicked, this, &ToolchainPage::browse);
    connect(probe, &QPushButton::clicked, this, &ToolchainPage::startProbe);
    connectDownload(download);
    connect(m_gccDir, &QLineEdit::textChanged, this, [this] {
        m_probed = false;
        m_probeOk = false;
        m_report = Infra::ToolchainReport();
        m_probeSummary.clear();
        m_probeState->setText(tr("路径变了，需要重新探测。"));
        refreshState();
    });

    refreshState();
}

ToolchainPage::~ToolchainPage()
{
    if (m_task) {
        m_task->disconnect(this);
        delete m_task;   // 析构里 stopThread
        m_task = nullptr;
    }
}

QString ToolchainPage::gccDir() const
{
    return m_gccDir->text().trimmed();
}

QString ToolchainPage::optLevelDebug() const
{
    return m_optDebug->currentText().trimmed();
}

QString ToolchainPage::optLevelRelease() const
{
    return m_optRelease->currentText().trimmed();
}

QString ToolchainPage::cStd() const
{
    return m_cStd->currentText().trimmed();
}

bool ToolchainPage::cppLanguage() const
{
    return m_language->currentData().toString() == QLatin1String("cpp");
}

QStringList ToolchainPage::userDefines() const
{
    QStringList out;
    for (const QString &s : m_userDefines->text().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (App::ProjectRenderer::isSafeCMakeDefine(s))
            out << s;
    }
    return out;
}

QStringList ToolchainPage::userIncludeDirs() const
{
    QStringList out;
    for (const QString &s : m_userIncludeDirs->text().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        if (App::ProjectRenderer::isSafeCMakeDir(s))
            out << s;
    }
    return out;
}

QString ToolchainPage::warnLevel() const
{
    return m_warnLevel->currentData().toString();
}

bool ToolchainPage::isComplete() const
{
    const QString dir = gccDir();
    if (dir.isEmpty())
        return false;
    return QFileInfo(QDir(dir).filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe"))).isFile();
}

void ToolchainPage::browse()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("选择 ARM GNU 工具链根目录（其下有 bin/）"), gccDir());
    if (!dir.isEmpty())
        m_gccDir->setText(QDir::toNativeSeparators(dir));
}

// v2.185：在线下载对话框（版本/镜像内置，装完自动回填 gcc 目录）。
// 独立成方法：构造函数踩 120 行函数护栏，这坨接线搬出来。
void ToolchainPage::connectDownload(QPushButton *download)
{
    connect(download, &QPushButton::clicked, this, [this] {
        GccDownloadDialog dlg(m_settings, this);
        connect(&dlg, &GccDownloadDialog::gccDirChosen, this, [this](const QString &dir) {
            m_gccDir->setText(dir);   // 触发 textChanged → 自动重探
        });
        dlg.exec();
    });
}

void ToolchainPage::startProbe()
{
    if (m_task) {
        m_probeState->setText(tr("上一次探测还在进行，请稍等。"));
        return;
    }
    if (gccDir().isEmpty()) {
        m_probeState->setText(tr("先填 gcc 目录。"));
        return;
    }

    m_probeState->setText(tr("探测中…（后台线程）"));
    m_task = new App::ToolchainProbeTask(gccDir(), this);
    connect(m_task, &QThread::finished, this, [this] {
        if (!m_task)
            return;
        const Infra::ToolchainReport report = m_task->report();
        m_report = report;
        m_probeOk = report.ok;
        m_probed = true;

        QStringList lines;
        lines << tr("编译版本：%1").arg(report.compilerVersion.isEmpty() ? tr("(未取到)")
                                                                          : report.compilerVersion);
        lines << tr("target：%1").arg(report.targetTriple.isEmpty() ? tr("(未取到)")
                                                                     : report.targetTriple);
        if (!report.missingPrograms.isEmpty())
            lines << tr("缺程序：%1").arg(report.missingPrograms.join(QStringLiteral(", ")));
        if (!report.missing.isEmpty())
            lines << tr("缺能力：%1").arg(report.missing.join(QStringLiteral(", ")));
        if (!report.degradations.isEmpty())
            lines << tr("降级：%1").arg(report.degradations.join(QStringLiteral("; ")));
        m_probeSummary = lines.join(QLatin1Char('\n'));

        m_task->deleteLater();
        m_task = nullptr;
        showReport();
    });
    m_task->start();
    refreshState();
}

void ToolchainPage::showReport()
{
    const bool ok = m_probeOk;
    m_probeState->setText((ok ? tr("🟢 可用：") : tr("🔴 不可用：")) + QStringLiteral("\n")
                          + m_probeSummary);
    m_probeState->setStyleSheet(ok ? statusStyle(statusSuccess())
                                   : statusStyle(statusError()));
    refreshState();
}

void ToolchainPage::refreshState()
{
    emit completeChanged();
}

} // namespace McuPack::Ui
