// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settings_page/settings_tabs.h"

#include "settings_store.h"
#include "template_catalog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

namespace McuPack::Internal {

using App::SettingsStore;
using App::TemplateCatalog;

namespace {

// 行编辑 + "浏览" 按钮
QWidget *pathRow(QLineEdit *edit, bool directory, QWidget *parent)
{
    QWidget *row = new QWidget(parent);
    QHBoxLayout *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(edit);
    QToolButton *browse = new QToolButton(row);
    browse->setText(QStringLiteral("..."));
    layout->addWidget(browse);
    QObject::connect(browse, &QToolButton::clicked, edit, [edit, directory] {
        const QString start = edit->text().isEmpty() ? QDir::homePath() : edit->text();
        const QString picked = directory
            ? QFileDialog::getExistingDirectory(nullptr, QStringLiteral("选择目录"), start)
            : QFileDialog::getOpenFileName(nullptr, QStringLiteral("选择文件"), start);
        if (!picked.isEmpty())
            edit->setText(QDir::toNativeSeparators(picked));
    });
    return row;
}

QComboBox *comboWith(QWidget *parent, const QStringList &items)
{
    QComboBox *combo = new QComboBox(parent);
    combo->addItems(items);
    return combo;
}

// 模板下拉：未实现的条目置灰（§6.13.3 P3 的"未实现给原因"）
QComboBox *templateCombo(QWidget *parent)
{
    QComboBox *combo = new QComboBox(parent);
    QStandardItemModel *model = new QStandardItemModel(combo);
    for (const App::TemplateSpec &spec : TemplateCatalog::all()) {
        QStandardItem *item =
            new QStandardItem(QStringLiteral("%1（%2）").arg(spec.id, spec.displayName));
        item->setData(spec.id, Qt::UserRole);
        if (!spec.implemented) {
            item->setEnabled(false);
            item->setToolTip(spec.implementedNote.isEmpty() ? QStringLiteral("本期未实现")
                                                            : spec.implementedNote);
        }
        model->appendRow(item);
    }
    combo->setModel(model);
    return combo;
}

void setComboData(QComboBox *combo, const QString &value)
{
    for (int i = 0; i < combo->count(); ++i) {
        const QVariant data = combo->itemData(i, Qt::UserRole);
        const QString key = data.isValid() ? data.toString() : combo->itemText(i);
        if (key == value) {
            combo->setCurrentIndex(i);
            return;
        }
    }
}

QString comboData(const QComboBox *combo)
{
    const QVariant data = combo->currentData(Qt::UserRole);
    return data.isValid() ? data.toString() : combo->currentText();
}

// 测试要能按名字拿到控件（否则只能靠"点一下看看"，而这里没有 GUI 自动化）
void nameWidget(QWidget *w, const char *name)
{
    w->setObjectName(QLatin1String(name));
}

} // namespace

QWidget *SettingsTab::widget(QWidget *parent)
{
    if (!m_widget)
        m_widget = createWidget(parent);
    return m_widget;
}

// ---------------------------------------------------------------- 子页 1：环境与路径

QWidget *PathsTab::createWidget(QWidget *parent)
{
    QWidget *page = new QWidget(parent);
    QVBoxLayout *root = new QVBoxLayout(page);

    QGroupBox *paths = new QGroupBox(QStringLiteral("路径"), page);
    QFormLayout *form = new QFormLayout(paths);

    m_toolsRoot = new QLineEdit(paths);
    nameWidget(m_toolsRoot, "toolsRoot");
    {
        QWidget *row = new QWidget(paths);
        QHBoxLayout *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(m_toolsRoot);
        QToolButton *detect = new QToolButton(row);
        detect->setText(QStringLiteral("探测"));
        detect->setToolTip(QStringLiteral("在常见位置找含 sdk/gcc-* 的目录；找不到就留空手填"));
        layout->addWidget(detect);
        QToolButton *browse = new QToolButton(row);
        browse->setText(QStringLiteral("..."));
        layout->addWidget(browse);
        QObject::connect(browse, &QToolButton::clicked, m_toolsRoot, [this] {
            const QString start =
                m_toolsRoot->text().isEmpty() ? QDir::homePath() : m_toolsRoot->text();
            const QString picked = QFileDialog::getExistingDirectory(
                nullptr, QStringLiteral("选择工具根目录（其下应有 sdk/ 与 packs/）"), start);
            if (!picked.isEmpty())
                m_toolsRoot->setText(QDir::toNativeSeparators(picked));
        });
        QObject::connect(detect, &QToolButton::clicked, page, [this] {
            const QString found = SettingsStore::guessToolsRoot();
            if (found.isEmpty()) {
                m_report->setHtml(QStringLiteral(
                    "<span style=\"color:#9a6700\">[警告]</span> 没探测到工具根："
                    "请手动选择包含 <b>sdk/gcc-*/bin/arm-none-eabi-gcc.exe</b> 的目录"));
                return;
            }
            m_toolsRoot->setText(QDir::toNativeSeparators(found));
            refreshDerivedFields();
        });
        form->addRow(QStringLiteral("工具根目录"), row);
    }

    m_packRoots = new QPlainTextEdit(paths);
    nameWidget(m_packRoots, "packRoots");
    m_packRoots->setPlaceholderText(
        QStringLiteral("每行一个目录；留空则用 <工具根>/packs 与 <工具根>"));
    m_packRoots->setMaximumHeight(70);
    form->addRow(QStringLiteral("Pack 根目录"), m_packRoots);

    m_autoScan = new QCheckBox(QStringLiteral("启动时扫描根目录并建器件索引"), paths);
    nameWidget(m_autoScan, "autoScan");
    form->addRow(QString(), m_autoScan);

    m_gccDir = new QLineEdit(paths);
    nameWidget(m_gccDir, "gccDir");
    form->addRow(QStringLiteral("arm-none-eabi 工具链"), pathRow(m_gccDir, true, paths));

    m_gccPrefer = new QLineEdit(paths);
    nameWidget(m_gccPrefer, "gccPrefer");
    m_gccPrefer->setPlaceholderText(
        QStringLiteral("目录名里的版本，如 12.3（只用于找 sdk/gcc-<x>）"));
    form->addRow(QStringLiteral("优先工具链版本"), m_gccPrefer);

    m_cmsisDir = new QLineEdit(paths);
    nameWidget(m_cmsisDir, "cmsisDir");
    form->addRow(QStringLiteral("CMSIS Core 头"), pathRow(m_cmsisDir, true, paths));

    root->addWidget(paths);

    QGroupBox *tools = new QGroupBox(QStringLiteral("外部工具（留空 = 自动探测 PATH）"), page);
    QFormLayout *toolsForm = new QFormLayout(tools);
    m_pyocdDir = new QLineEdit(tools);
    nameWidget(m_pyocdDir, "pyocdDir");
    toolsForm->addRow(QStringLiteral("pyOCD（目录）"), pathRow(m_pyocdDir, true, tools));
    m_jlinkDir = new QLineEdit(tools);
    nameWidget(m_jlinkDir, "jlinkDir");
    toolsForm->addRow(QStringLiteral("J-Link（目录）"), pathRow(m_jlinkDir, true, tools));
    m_openocdDir = new QLineEdit(tools);
    nameWidget(m_openocdDir, "openocdDir");
    toolsForm->addRow(QStringLiteral("OpenOCD（目录）"), pathRow(m_openocdDir, true, tools));
    m_aria2 = new QLineEdit(tools);
    nameWidget(m_aria2, "aria2Path");
    toolsForm->addRow(QStringLiteral("aria2c 路径"), pathRow(m_aria2, false, tools));
    root->addWidget(tools);

    QHBoxLayout *actions = new QHBoxLayout;
    m_diagnose = new QPushButton(QStringLiteral("运行诊断"), page);
    actions->addWidget(m_diagnose);
    actions->addStretch(1);
    root->addLayout(actions);

    m_report = new QTextEdit(page);
    m_report->setReadOnly(true);
    m_report->setPlaceholderText(
        QStringLiteral("点「运行诊断」：验证路径、工具链版本、pack、调试后端；"
                       "红 = 缺了跑不了，黄 = 部分功能不可用"));
    m_report->setMinimumHeight(120);
    root->addWidget(m_report, 1);
    return page;
}

void PathsTab::load(const SettingsStore &store)
{
    // 用 *Raw：页面显示"用户显式填的"，不显示推导值。混用会让 load→save 不幂等
    // （推导值被写回成显式值，脏检查永远为真）。v2.32 由 test_settings_ui 抓出。
    m_toolsRoot->setText(store.toolsRootRaw());
    m_packRoots->setPlainText(store.packRootsRaw().join(QLatin1Char('\n')));
    m_autoScan->setChecked(store.packAutoScan());
    m_gccDir->setText(store.gccDirRaw());
    m_gccPrefer->setText(store.gccPrefer());
    m_cmsisDir->setText(store.cmsisIncludeDirRaw());
    m_pyocdDir->setText(store.pyocdDir());
    m_jlinkDir->setText(store.jlinkDir());
    m_openocdDir->setText(store.openocdDir());
    m_aria2->setText(store.aria2Path());
}

void PathsTab::save(SettingsStore &store) const
{
    store.setToolsRoot(m_toolsRoot->text());
    QStringList roots;
    for (const QString &line : m_packRoots->toPlainText().split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty())
            roots << trimmed;
    }
    store.setPackRoots(roots);
    store.setPackAutoScan(m_autoScan->isChecked());
    store.setGccDir(m_gccDir->text());
    store.setGccPrefer(m_gccPrefer->text());
    store.setCmsisIncludeDir(m_cmsisDir->text());
    store.setPyocdDir(m_pyocdDir->text());
    store.setJlinkDir(m_jlinkDir->text());
    store.setOpenocdDir(m_openocdDir->text());
    store.setAria2Path(m_aria2->text());
}

void PathsTab::refreshDerivedFields()
{
    // 只填空着的，不覆盖用户手填的值
    const QString roots = m_toolsRoot->text().trimmed();
    if (roots.isEmpty())
        return;
    const QDir toolsDir(roots);

    if (m_gccDir->text().trimmed().isEmpty()) {
        // 候选顺序与 SettingsStore::gccDir() 的推导保持一致：sdk/gcc-<prefer> 最优先。
        // v2.32 之前这里只在 <toolsRoot>/gcc-* 下找，而实际布局是 <toolsRoot>/sdk/gcc-12.3，
        // 于是按了「探测」什么都不填 —— 这条是 test_settings_ui 用真目录树抓出来的。
        const QString prefer = m_gccPrefer->text().trimmed();
        QStringList rels;
        if (!prefer.isEmpty()) {
            rels << QStringLiteral("sdk/gcc-%1").arg(prefer);
            rels << QStringLiteral("sdk/%1").arg(prefer);
        }
        for (const QString &parent : {QStringLiteral("sdk"), QString()}) {
            const QDir listing(parent.isEmpty() ? roots : toolsDir.filePath(parent));
            const QStringList names =
                listing.entryList({QStringLiteral("gcc-*")}, QDir::Dirs | QDir::NoDotAndDotDot,
                                  QDir::Name);
            for (const QString &name : names)
                rels << (parent.isEmpty() ? name : parent + QLatin1Char('/') + name);
        }
        for (const QString &rel : rels) {
            const QDir subDir(toolsDir.filePath(rel));
            if (QFile::exists(subDir.filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe")))) {
                m_gccDir->setText(subDir.absolutePath());
                break;
            }
        }
    }

    if (m_cmsisDir->text().trimmed().isEmpty()) {
        const QString include = toolsDir.filePath(QStringLiteral("sdk/cmsis/Include"));
        if (QFile::exists(include + QStringLiteral("/core_cm3.h")))
            m_cmsisDir->setText(include);
    }

    if (m_packRoots->toPlainText().trimmed().isEmpty()) {
        QStringList packs;
        for (const QString &sub : {QStringLiteral("packs"), QString(), QStringLiteral("Pack")}) {
            const QString candidate = sub.isEmpty() ? roots : toolsDir.filePath(sub);
            if (QDir(candidate).exists())
                packs << QDir(candidate).absolutePath();
        }
        if (!packs.isEmpty())
            m_packRoots->setPlainText(packs.join(QLatin1Char('\n')));
    }
}

// ---------------------------------------------------------------- 子页 2：生成默认

QWidget *GenerateTab::createWidget(QWidget *parent)
{
    QWidget *page = new QWidget(parent);
    QFormLayout *form = new QFormLayout(page);

    m_template = templateCombo(page);
    nameWidget(m_template, "defaultTemplate");
    form->addRow(QStringLiteral("默认模板"), m_template);

    m_hseMhz = new QSpinBox(page);
    nameWidget(m_hseMhz, "hseMhz");
    m_hseMhz->setRange(1, 50);
    m_hseMhz->setSuffix(QStringLiteral(" MHz"));
    form->addRow(QStringLiteral("晶振 HSE"), m_hseMhz);

    m_stackKb = new QSpinBox(page);
    nameWidget(m_stackKb, "stackKb");
    m_stackKb->setRange(1, 64);
    m_stackKb->setSuffix(QStringLiteral(" KB"));
    form->addRow(QStringLiteral("栈"), m_stackKb);

    m_heapKb = new QSpinBox(page);
    nameWidget(m_heapKb, "heapKb");
    m_heapKb->setRange(1, 64);
    m_heapKb->setSuffix(QStringLiteral(" KB"));
    form->addRow(QStringLiteral("堆"), m_heapKb);

    m_optDebug = new QLineEdit(page);
    nameWidget(m_optDebug, "optLevelDebug");
    m_optDebug->setPlaceholderText(QStringLiteral("-O0 / -Og"));
    form->addRow(QStringLiteral("调试优化等级"), m_optDebug);

    m_optRelease = new QLineEdit(page);
    nameWidget(m_optRelease, "optLevelRelease");
    m_optRelease->setPlaceholderText(QStringLiteral("-Os / -O2"));
    form->addRow(QStringLiteral("发布优化等级"), m_optRelease);

    m_cStd = comboWith(page, {QStringLiteral("gnu11"), QStringLiteral("c11"),
                              QStringLiteral("gnu17")});
    nameWidget(m_cStd, "cStd");
    form->addRow(QStringLiteral("C 标准"), m_cStd);

    m_printfUart = comboWith(page, {QStringLiteral("USART1"), QStringLiteral("USART2"),
                                    QStringLiteral("USART3"), QStringLiteral("UART4"),
                                    QStringLiteral("UART5"), QStringLiteral("USART6"),
                                    QStringLiteral("-")});
    nameWidget(m_printfUart, "printfUart");
    form->addRow(QStringLiteral("printf 串口"), m_printfUart);

    m_led = new QLineEdit(page);
    nameWidget(m_led, "ledPin");
    m_led->setPlaceholderText(QStringLiteral("A5 / E5 / -（- 表示不点灯）"));
    form->addRow(QStringLiteral("示例 LED 引脚"), m_led);

    m_autoBuild = new QCheckBox(QStringLiteral("生成后立即 configure + build"), page);
    nameWidget(m_autoBuild, "autoBuild");
    form->addRow(QString(), m_autoBuild);

    m_force = new QCheckBox(QStringLiteral("目标目录非空时覆盖"), page);
    nameWidget(m_force, "forceOverwrite");
    form->addRow(QString(), m_force);
    return page;
}

void GenerateTab::load(const SettingsStore &store)
{
    setComboData(m_template, store.defaultTemplate());
    m_hseMhz->setValue(static_cast<int>(store.hseHz() / 1000000));
    m_stackKb->setValue(static_cast<int>(store.stackSize() / 1024));
    m_heapKb->setValue(static_cast<int>(store.heapSize() / 1024));
    m_optDebug->setText(store.optLevelDebug());
    m_optRelease->setText(store.optLevelRelease());
    m_cStd->setCurrentText(store.cStd());
    m_printfUart->setCurrentText(store.printfUart());
    m_led->setText(store.ledPin());
    m_autoBuild->setChecked(store.autoBuildAfterGenerate());
    m_force->setChecked(store.forceOverwrite());
}

void GenerateTab::save(SettingsStore &store) const
{
    store.setDefaultTemplate(comboData(m_template));
    store.setHseHz(static_cast<quint32>(m_hseMhz->value()) * 1000000u);
    store.setStackSize(static_cast<quint32>(m_stackKb->value()) * 1024u);
    store.setHeapSize(static_cast<quint32>(m_heapKb->value()) * 1024u);
    store.setOptLevelDebug(m_optDebug->text());
    store.setOptLevelRelease(m_optRelease->text());
    store.setCStd(m_cStd->currentText());
    store.setPrintfUart(m_printfUart->currentText());
    store.setLedPin(m_led->text());
    store.setAutoBuildAfterGenerate(m_autoBuild->isChecked());
    store.setForceOverwrite(m_force->isChecked());
}

// ---------------------------------------------------------------- 子页 3：调试与烧录

QWidget *DebugTab::createWidget(QWidget *parent)
{
    QWidget *page = new QWidget(parent);
    QFormLayout *form = new QFormLayout(page);

    m_backend = comboWith(page, {QStringLiteral("pyocd"), QStringLiteral("jlink"),
                                 QStringLiteral("openocd")});
    nameWidget(m_backend, "debugBackend");
    form->addRow(QStringLiteral("烧录/调试后端"), m_backend);

    m_probePref = comboWith(page, {QStringLiteral("jlink-first"), QStringLiteral("dap-first"),
                                   QStringLiteral("auto")});
    nameWidget(m_probePref, "probePreference");
    form->addRow(QStringLiteral("探针优先级"), m_probePref);

    m_portBase = new QSpinBox(page);
    nameWidget(m_portBase, "portBase");
    m_portBase->setRange(1024, 65500);
    form->addRow(QStringLiteral("GDB Server 起始端口"), m_portBase);

    m_freezeWatchdog = new QCheckBox(QStringLiteral("调试时冻结看门狗（IWDG）"), page);
    nameWidget(m_freezeWatchdog, "freezeWatchdog");
    form->addRow(QString(), m_freezeWatchdog);

    m_flashVerify = new QCheckBox(QStringLiteral("烧录后校验（compare-sections）"), page);
    nameWidget(m_flashVerify, "flashVerify");
    form->addRow(QString(), m_flashVerify);

    m_debugTimeout = new QSpinBox(page);
    nameWidget(m_debugTimeout, "debugTimeoutSec");
    m_debugTimeout->setRange(5, 300);
    m_debugTimeout->setSuffix(QStringLiteral(" 秒"));
    form->addRow(QStringLiteral("只烧录超时"), m_debugTimeout);
    return page;
}

void DebugTab::load(const SettingsStore &store)
{
    m_backend->setCurrentText(store.debugBackend());
    m_probePref->setCurrentText(store.probePreference());
    m_portBase->setValue(store.portBase());
    m_freezeWatchdog->setChecked(store.freezeWatchdog());
    m_flashVerify->setChecked(store.flashVerify());
    m_debugTimeout->setValue(store.debugTimeoutSec());
}

void DebugTab::save(SettingsStore &store) const
{
    store.setDebugBackend(m_backend->currentText());
    store.setProbePreference(m_probePref->currentText());
    store.setPortBase(m_portBase->value());
    store.setFreezeWatchdog(m_freezeWatchdog->isChecked());
    store.setFlashVerify(m_flashVerify->isChecked());
    store.setDebugTimeoutSec(m_debugTimeout->value());
}

// ---------------------------------------------------------------- 子页 4：网络与下载

QWidget *NetworkTab::createWidget(QWidget *parent)
{
    QWidget *page = new QWidget(parent);
    QFormLayout *form = new QFormLayout(page);

    m_offline = new QCheckBox(QStringLiteral("离线模式（不联网、不用镜像）"), page);
    nameWidget(m_offline, "offlineMode");
    form->addRow(QString(), m_offline);

    m_proxyMode = comboWith(page, {QStringLiteral("system"), QStringLiteral("none"),
                                   QStringLiteral("manual")});
    nameWidget(m_proxyMode, "proxyMode");
    form->addRow(QStringLiteral("代理"), m_proxyMode);

    m_mirror = comboWith(page, {QStringLiteral("auto"), QStringLiteral("official"),
                                QStringLiteral("github-mirror"), QStringLiteral("manual")});
    nameWidget(m_mirror, "mirror");
    form->addRow(QStringLiteral("下载镜像策略"), m_mirror);

    m_concurrent = new QSpinBox(page);
    nameWidget(m_concurrent, "concurrent");
    m_concurrent->setRange(1, 16);
    form->addRow(QStringLiteral("并发下载数"), m_concurrent);

    m_keepPacks = new QSpinBox(page);
    nameWidget(m_keepPacks, "keepPacksDays");
    m_keepPacks->setRange(0, 365);
    m_keepPacks->setSuffix(QStringLiteral(" 天"));
    form->addRow(QStringLiteral("缓存保留"), m_keepPacks);
    return page;
}

void NetworkTab::load(const SettingsStore &store)
{
    m_offline->setChecked(store.offlineMode());
    m_proxyMode->setCurrentText(store.proxyMode());
    m_mirror->setCurrentText(store.mirror());
    m_concurrent->setValue(store.concurrent());
    m_keepPacks->setValue(store.keepPacksDays());
}

void NetworkTab::save(SettingsStore &store) const
{
    store.setOfflineMode(m_offline->isChecked());
    store.setProxyMode(m_proxyMode->currentText());
    store.setMirror(m_mirror->currentText());
    store.setConcurrent(m_concurrent->value());
    store.setKeepPacksDays(m_keepPacks->value());
}

// ---------------------------------------------------------------- 子页 5：诊断与日志

QWidget *LogTab::createWidget(QWidget *parent)
{
    QWidget *page = new QWidget(parent);
    QFormLayout *form = new QFormLayout(page);

    m_logLevel = comboWith(page, {QStringLiteral("error"), QStringLiteral("warn"),
                                  QStringLiteral("info"), QStringLiteral("debug")});
    nameWidget(m_logLevel, "logLevel");
    form->addRow(QStringLiteral("日志级别"), m_logLevel);

    m_logKeepDays = new QSpinBox(page);
    nameWidget(m_logKeepDays, "logKeepDays");
    m_logKeepDays->setRange(0, 90);
    m_logKeepDays->setSuffix(QStringLiteral(" 天"));
    form->addRow(QStringLiteral("日志保留"), m_logKeepDays);

    m_lastCheck = new QLabel(page);
    nameWidget(m_lastCheck, "lastDiagCheck");
    m_lastCheck->setWordWrap(true);
    form->addRow(m_lastCheck);
    return page;
}

void LogTab::load(const SettingsStore &store)
{
    m_logLevel->setCurrentText(store.logLevel());
    m_logKeepDays->setValue(store.logKeepDays());
    const QString last = store.lastDiagCheck();
    m_lastCheck->setText(QStringLiteral("上次自检结论：\n%1")
                             .arg(last.isEmpty() ? QStringLiteral("（无）") : last));
}

void LogTab::save(SettingsStore &store) const
{
    store.setLogLevel(m_logLevel->currentText());
    store.setLogKeepDays(m_logKeepDays->value());
}

} // namespace McuPack::Internal
