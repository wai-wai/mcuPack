// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupack_options_page.h"

#include "environment_check.h"
#include "environment_check_task.h"
#include "settings_store.h"
#include "template_catalog.h"

#include <utils/filepath.h>
#include <utils/id.h>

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
#include <QPointer>
#include <QSettings>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

namespace McuPack::Internal {

using App::CheckLevel;
using App::EnvironmentCheck;
using App::EnvironmentReport;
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
        const QString picked = directory ? QFileDialog::getExistingDirectory(nullptr, QStringLiteral("选择目录"), start)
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
        QStandardItem *item = new QStandardItem(
            QStringLiteral("%1（%2）").arg(spec.id, spec.displayName));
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

QString levelColor(CheckLevel level)
{
    switch (level) {
    case CheckLevel::Ok:
        return QStringLiteral("#1a7f37");
    case CheckLevel::Warn:
        return QStringLiteral("#9a6700");
    case CheckLevel::Error:
        return QStringLiteral("#cf222e");
    }
    return QString();
}

} // namespace

// =============================================================================
// 设置页控件
// =============================================================================
class McuPackOptionsWidget : public Core::IOptionsPageWidget
{
public:
    explicit McuPackOptionsWidget(SettingsStore *store);

    void apply() override;
    void cancel() override;
    bool isDirty() const override;

private:
    QWidget *buildPathsTab();
    QWidget *buildGenerateTab();
    QWidget *buildDebugTab();
    QWidget *buildNetworkTab();
    QWidget *buildLogTab();

    void loadFromStore();
    void pushToStore(SettingsStore &target) const;
    void refreshDerivedFields();   // 工具根一改，把还空着的 gcc/头文件/pack 根就地填上
    void runDiagnostics();
    void renderReport(const EnvironmentReport &report);

    SettingsStore *m_store;
    QByteArray m_snapshot;

    // 子页 1
    QLineEdit *m_toolsRoot = nullptr;
    QPlainTextEdit *m_packRoots = nullptr;    QCheckBox *m_autoScan = nullptr;
    QLineEdit *m_gccDir = nullptr;
    QLineEdit *m_gccPrefer = nullptr;
    QLineEdit *m_cmsisDir = nullptr;
    QLineEdit *m_pyocdDir = nullptr;
    QLineEdit *m_jlinkDir = nullptr;
    QLineEdit *m_openocdDir = nullptr;
    QLineEdit *m_aria2 = nullptr;
    QTextEdit *m_diagReport = nullptr;
    QPointer<App::EnvironmentCheckTask> m_diagTask;   // M61：诊断在 worker 线程，防重入

    // 子页 2
    QComboBox *m_template = nullptr;
    QSpinBox *m_hseMhz = nullptr;
    QSpinBox *m_stackKb = nullptr;
    QSpinBox *m_heapKb = nullptr;
    QLineEdit *m_optDebug = nullptr;
    QLineEdit *m_optRelease = nullptr;
    QComboBox *m_cStd = nullptr;
    QComboBox *m_printfUart = nullptr;
    QLineEdit *m_led = nullptr;
    QCheckBox *m_autoBuild = nullptr;
    QCheckBox *m_force = nullptr;

    // 子页 3
    QComboBox *m_backend = nullptr;
    QComboBox *m_probePref = nullptr;
    QSpinBox *m_portBase = nullptr;
    QCheckBox *m_freezeWatchdog = nullptr;
    QCheckBox *m_flashVerify = nullptr;
    QSpinBox *m_debugTimeout = nullptr;

    // 子页 4
    QCheckBox *m_offline = nullptr;
    QComboBox *m_proxyMode = nullptr;
    QComboBox *m_mirror = nullptr;
    QSpinBox *m_concurrent = nullptr;
    QSpinBox *m_keepPacks = nullptr;

    // 子页 5
    QComboBox *m_logLevel = nullptr;
    QSpinBox *m_logKeepDays = nullptr;
};

McuPackOptionsWidget::McuPackOptionsWidget(SettingsStore *store)
    : Core::IOptionsPageWidget()
    , m_store(store)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    QTabWidget *tabs = new QTabWidget(this);
    tabs->addTab(buildPathsTab(), QStringLiteral("环境与路径"));
    tabs->addTab(buildGenerateTab(), QStringLiteral("生成默认"));
    tabs->addTab(buildDebugTab(), QStringLiteral("调试与烧录"));
    tabs->addTab(buildNetworkTab(), QStringLiteral("网络与下载"));
    tabs->addTab(buildLogTab(), QStringLiteral("诊断与日志"));
    layout->addWidget(tabs);

    loadFromStore();
    m_snapshot = m_store ? m_store->snapshot() : QByteArray();
    setDirtyChecker([this] { return isDirty(); });
}

QWidget *McuPackOptionsWidget::buildPathsTab()
{
    QWidget *page = new QWidget;
    QVBoxLayout *root = new QVBoxLayout(page);

    QGroupBox *paths = new QGroupBox(QStringLiteral("路径"), page);
    QFormLayout *form = new QFormLayout(paths);

    m_toolsRoot = new QLineEdit(paths);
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
        connect(browse, &QToolButton::clicked, m_toolsRoot, [this] {
            const QString start = m_toolsRoot->text().isEmpty() ? QDir::homePath() : m_toolsRoot->text();
            const QString picked = QFileDialog::getExistingDirectory(
                nullptr, QStringLiteral("选择工具根目录（其下应有 sdk/ 与 packs/）"), start);
            if (!picked.isEmpty())
                m_toolsRoot->setText(QDir::toNativeSeparators(picked));
        });
        connect(detect, &QToolButton::clicked, this, [this] {
            const QString found = SettingsStore::guessToolsRoot();
            if (found.isEmpty()) {
                m_diagReport->setHtml(QStringLiteral(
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
    m_packRoots->setPlaceholderText(QStringLiteral("每行一个目录；留空则用 <工具根>/packs 与 <工具根>"));
    m_packRoots->setMaximumHeight(70);
    form->addRow(QStringLiteral("Pack 根目录"), m_packRoots);

    m_autoScan = new QCheckBox(QStringLiteral("启动时扫描根目录并建器件索引"), paths);
    form->addRow(QString(), m_autoScan);

    m_gccDir = new QLineEdit(paths);
    form->addRow(QStringLiteral("arm-none-eabi 工具链"), pathRow(m_gccDir, true, paths));

    m_gccPrefer = new QLineEdit(paths);
    m_gccPrefer->setPlaceholderText(QStringLiteral("目录名里的版本，如 12.3（只用于找 sdk/gcc-<x>）"));
    form->addRow(QStringLiteral("优先工具链版本"), m_gccPrefer);

    m_cmsisDir = new QLineEdit(paths);
    form->addRow(QStringLiteral("CMSIS Core 头"), pathRow(m_cmsisDir, true, paths));

    root->addWidget(paths);

    QGroupBox *tools = new QGroupBox(QStringLiteral("外部工具（留空 = 自动探测 PATH）"), page);
    QFormLayout *toolsForm = new QFormLayout(tools);
    m_pyocdDir = new QLineEdit(tools);
    toolsForm->addRow(QStringLiteral("pyOCD（目录）"), pathRow(m_pyocdDir, true, tools));
    m_jlinkDir = new QLineEdit(tools);
    toolsForm->addRow(QStringLiteral("J-Link（目录）"), pathRow(m_jlinkDir, true, tools));
    m_openocdDir = new QLineEdit(tools);
    toolsForm->addRow(QStringLiteral("OpenOCD（目录）"), pathRow(m_openocdDir, true, tools));
    m_aria2 = new QLineEdit(tools);
    toolsForm->addRow(QStringLiteral("aria2c 路径"), pathRow(m_aria2, false, tools));
    root->addWidget(tools);

    QHBoxLayout *actions = new QHBoxLayout;
    QPushButton *diagnose = new QPushButton(QStringLiteral("运行诊断"), page);
    actions->addWidget(diagnose);
    actions->addStretch(1);
    root->addLayout(actions);
    connect(diagnose, &QPushButton::clicked, this, [this] { runDiagnostics(); });

    m_diagReport = new QTextEdit(page);
    m_diagReport->setReadOnly(true);
    m_diagReport->setPlaceholderText(
        QStringLiteral("点「运行诊断」：验证路径、工具链版本、pack、调试后端；"
                       "红 = 缺了跑不了，黄 = 部分功能不可用"));
    m_diagReport->setMinimumHeight(120);
    root->addWidget(m_diagReport, 1);
    return page;
}

QWidget *McuPackOptionsWidget::buildGenerateTab()
{
    QWidget *page = new QWidget;
    QFormLayout *form = new QFormLayout(page);

    m_template = templateCombo(page);
    form->addRow(QStringLiteral("默认模板"), m_template);

    m_hseMhz = new QSpinBox(page);
    m_hseMhz->setRange(1, 50);
    m_hseMhz->setSuffix(QStringLiteral(" MHz"));
    form->addRow(QStringLiteral("晶振 HSE"), m_hseMhz);

    m_stackKb = new QSpinBox(page);
    m_stackKb->setRange(1, 64);
    m_stackKb->setSuffix(QStringLiteral(" KB"));
    form->addRow(QStringLiteral("栈"), m_stackKb);

    m_heapKb = new QSpinBox(page);
    m_heapKb->setRange(1, 64);
    m_heapKb->setSuffix(QStringLiteral(" KB"));
    form->addRow(QStringLiteral("堆"), m_heapKb);

    m_optDebug = new QLineEdit(page);
    m_optDebug->setPlaceholderText(QStringLiteral("-O0 / -Og"));
    form->addRow(QStringLiteral("调试优化等级"), m_optDebug);

    m_optRelease = new QLineEdit(page);
    m_optRelease->setPlaceholderText(QStringLiteral("-Os / -O2"));
    form->addRow(QStringLiteral("发布优化等级"), m_optRelease);

    m_cStd = comboWith(page, {QStringLiteral("gnu11"), QStringLiteral("c11"),
                              QStringLiteral("gnu17")});
    form->addRow(QStringLiteral("C 标准"), m_cStd);

    m_printfUart = comboWith(page, {QStringLiteral("USART1"), QStringLiteral("USART2"),
                                    QStringLiteral("USART3"), QStringLiteral("UART4"),
                                    QStringLiteral("UART5"), QStringLiteral("USART6"),
                                    QStringLiteral("-")});
    form->addRow(QStringLiteral("printf 串口"), m_printfUart);

    m_led = new QLineEdit(page);
    m_led->setPlaceholderText(QStringLiteral("A5 / E5 / -（- 表示不点灯）"));
    form->addRow(QStringLiteral("示例 LED 引脚"), m_led);

    m_autoBuild = new QCheckBox(QStringLiteral("生成后立即 configure + build"), page);
    form->addRow(QString(), m_autoBuild);

    m_force = new QCheckBox(QStringLiteral("目标目录非空时覆盖"), page);
    form->addRow(QString(), m_force);
    return page;
}

QWidget *McuPackOptionsWidget::buildDebugTab()
{
    QWidget *page = new QWidget;
    QFormLayout *form = new QFormLayout(page);

    m_backend = comboWith(page, {QStringLiteral("pyocd"), QStringLiteral("jlink"),
                                 QStringLiteral("openocd")});
    form->addRow(QStringLiteral("烧录/调试后端"), m_backend);

    m_probePref = comboWith(page, {QStringLiteral("jlink-first"),
                                   QStringLiteral("dap-first"), QStringLiteral("auto")});
    form->addRow(QStringLiteral("探针优先级"), m_probePref);

    m_portBase = new QSpinBox(page);
    m_portBase->setRange(1024, 65500);
    form->addRow(QStringLiteral("GDB Server 起始端口"), m_portBase);

    m_freezeWatchdog = new QCheckBox(QStringLiteral("调试时冻结看门狗（IWDG）"), page);
    form->addRow(QString(), m_freezeWatchdog);

    m_flashVerify = new QCheckBox(QStringLiteral("烧录后校验（compare-sections）"), page);
    form->addRow(QString(), m_flashVerify);

    m_debugTimeout = new QSpinBox(page);
    m_debugTimeout->setRange(5, 300);
    m_debugTimeout->setSuffix(QStringLiteral(" 秒"));
    form->addRow(QStringLiteral("只烧录超时"), m_debugTimeout);
    return page;
}

QWidget *McuPackOptionsWidget::buildNetworkTab()
{
    QWidget *page = new QWidget;
    QFormLayout *form = new QFormLayout(page);

    m_offline = new QCheckBox(QStringLiteral("离线模式（不联网、不用镜像）"), page);
    form->addRow(QString(), m_offline);

    m_proxyMode = comboWith(page, {QStringLiteral("system"), QStringLiteral("none"),
                                   QStringLiteral("manual")});
    form->addRow(QStringLiteral("代理"), m_proxyMode);

    m_mirror = comboWith(page, {QStringLiteral("auto"), QStringLiteral("official"),
                               QStringLiteral("github-mirror"), QStringLiteral("manual")});
    form->addRow(QStringLiteral("下载镜像策略"), m_mirror);

    m_concurrent = new QSpinBox(page);
    m_concurrent->setRange(1, 16);
    form->addRow(QStringLiteral("并发下载数"), m_concurrent);

    m_keepPacks = new QSpinBox(page);
    m_keepPacks->setRange(0, 365);
    m_keepPacks->setSuffix(QStringLiteral(" 天"));
    form->addRow(QStringLiteral("缓存保留"), m_keepPacks);
    return page;
}

QWidget *McuPackOptionsWidget::buildLogTab()
{
    QWidget *page = new QWidget;
    QFormLayout *form = new QFormLayout(page);

    m_logLevel = comboWith(page, {QStringLiteral("error"), QStringLiteral("warn"),
                                  QStringLiteral("info"), QStringLiteral("debug")});
    form->addRow(QStringLiteral("日志级别"), m_logLevel);

    m_logKeepDays = new QSpinBox(page);
    m_logKeepDays->setRange(0, 90);
    m_logKeepDays->setSuffix(QStringLiteral(" 天"));
    form->addRow(QStringLiteral("日志保留"), m_logKeepDays);

    QLabel *hint = new QLabel(
        QStringLiteral("上次自检结论：\n%1").arg(
            m_store ? m_store->lastDiagCheck() : QStringLiteral("（无）")),
        page);
    hint->setWordWrap(true);
    form->addRow(hint);
    return page;
}

void McuPackOptionsWidget::loadFromStore()
{
    if (!m_store)
        return;

    m_toolsRoot->setText(QDir::toNativeSeparators(m_store->toolsRoot()));
    m_packRoots->setPlainText(m_store->packRoots().join(QLatin1Char('\n')));
    m_autoScan->setChecked(m_store->packAutoScan());
    m_gccDir->setText(QDir::toNativeSeparators(m_store->gccDir()));
    m_gccPrefer->setText(m_store->gccPrefer());
    m_cmsisDir->setText(QDir::toNativeSeparators(m_store->cmsisIncludeDir()));
    m_pyocdDir->setText(QDir::toNativeSeparators(m_store->pyocdDir()));
    m_jlinkDir->setText(QDir::toNativeSeparators(m_store->jlinkDir()));
    m_openocdDir->setText(QDir::toNativeSeparators(m_store->openocdDir()));
    m_aria2->setText(QDir::toNativeSeparators(m_store->aria2Path()));

    setComboData(m_template, m_store->defaultTemplate());
    m_hseMhz->setValue(static_cast<int>(m_store->hseHz() / 1000000));
    m_stackKb->setValue(static_cast<int>(m_store->stackSize() / 1024));
    m_heapKb->setValue(static_cast<int>(m_store->heapSize() / 1024));
    m_optDebug->setText(m_store->optLevelDebug());
    m_optRelease->setText(m_store->optLevelRelease());
    m_cStd->setCurrentText(m_store->cStd());
    m_printfUart->setCurrentText(m_store->printfUart());
    m_led->setText(m_store->ledPin());
    m_autoBuild->setChecked(m_store->autoBuildAfterGenerate());
    m_force->setChecked(m_store->forceOverwrite());

    m_backend->setCurrentText(m_store->debugBackend());
    m_probePref->setCurrentText(m_store->probePreference());
    m_portBase->setValue(m_store->portBase());
    m_freezeWatchdog->setChecked(m_store->freezeWatchdog());
    m_flashVerify->setChecked(m_store->flashVerify());
    m_debugTimeout->setValue(m_store->debugTimeoutSec());

    m_offline->setChecked(m_store->offlineMode());
    m_proxyMode->setCurrentText(m_store->proxyMode());
    m_mirror->setCurrentText(m_store->mirror());
    m_concurrent->setValue(m_store->concurrent());
    m_keepPacks->setValue(m_store->keepPacksDays());

    m_logLevel->setCurrentText(m_store->logLevel());
    m_logKeepDays->setValue(m_store->logKeepDays());
}

void McuPackOptionsWidget::pushToStore(SettingsStore &target) const
{
    target.setToolsRoot(m_toolsRoot->text());
    QStringList roots;
    for (const QString &line : m_packRoots->toPlainText().split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty())
            roots << trimmed;
    }
    target.setPackRoots(roots);
    target.setPackAutoScan(m_autoScan->isChecked());
    target.setGccDir(m_gccDir->text());
    target.setGccPrefer(m_gccPrefer->text());
    target.setCmsisIncludeDir(m_cmsisDir->text());
    target.setPyocdDir(m_pyocdDir->text());
    target.setJlinkDir(m_jlinkDir->text());
    target.setOpenocdDir(m_openocdDir->text());
    target.setAria2Path(m_aria2->text());

    target.setDefaultTemplate(comboData(m_template));
    target.setHseHz(static_cast<quint32>(m_hseMhz->value()) * 1000000u);
    target.setStackSize(static_cast<quint32>(m_stackKb->value()) * 1024u);
    target.setHeapSize(static_cast<quint32>(m_heapKb->value()) * 1024u);
    target.setOptLevelDebug(m_optDebug->text());
    target.setOptLevelRelease(m_optRelease->text());
    target.setCStd(m_cStd->currentText());
    target.setPrintfUart(m_printfUart->currentText());
    target.setLedPin(m_led->text());
    target.setAutoBuildAfterGenerate(m_autoBuild->isChecked());
    target.setForceOverwrite(m_force->isChecked());

    target.setDebugBackend(m_backend->currentText());
    target.setProbePreference(m_probePref->currentText());
    target.setPortBase(m_portBase->value());
    target.setFreezeWatchdog(m_freezeWatchdog->isChecked());
    target.setFlashVerify(m_flashVerify->isChecked());
    target.setDebugTimeoutSec(m_debugTimeout->value());

    target.setOfflineMode(m_offline->isChecked());
    target.setProxyMode(m_proxyMode->currentText());
    target.setMirror(m_mirror->currentText());
    target.setConcurrent(m_concurrent->value());
    target.setKeepPacksDays(m_keepPacks->value());

    target.setLogLevel(m_logLevel->currentText());
    target.setLogKeepDays(m_logKeepDays->value());
}

void McuPackOptionsWidget::apply()
{
    if (!m_store)
        return;
    pushToStore(*m_store);
    m_store->sync();
    m_snapshot = m_store->snapshot();
}

void McuPackOptionsWidget::cancel()
{
    loadFromStore();
    m_snapshot = m_store ? m_store->snapshot() : QByteArray();
}

bool McuPackOptionsWidget::isDirty() const
{
    if (!m_store)
        return false;
    // 逐键比较：先把界面值灌进临时存储，再和已生效快照对比
    QTemporaryDir dir;
    if (!dir.isValid())
        return false;
    QSettings scratch(QDir(dir.path()).filePath(QStringLiteral("probe.ini")), QSettings::IniFormat);
    SettingsStore tmp(&scratch);
    pushToStore(tmp);
    return tmp.snapshot() != m_snapshot;
}

void McuPackOptionsWidget::refreshDerivedFields()
{
    // 工具根一变，就把它下面能唯一确定的三个位置就地填上（只填空着的，不覆盖用户手填的值）
    const QString roots = m_toolsRoot->text().trimmed();
    if (roots.isEmpty())
        return;
    const QDir toolsDir(roots);

    if (m_gccDir->text().trimmed().isEmpty()) {
        // 优先用「优先工具链版本」指向的目录名；没有再取排序最大（目录名 gcc-12.3 < gcc-15.2 字典序已成立）
        const QString prefer = m_gccPrefer->text().trimmed();
        QStringList candidates;
        if (!prefer.isEmpty()) {
            candidates << QStringLiteral("gcc-%1").arg(prefer);
            candidates << prefer;
        }
        const QStringList allGcc = toolsDir.entryList({QStringLiteral("gcc-*")}, QDir::Dirs | QDir::NoDotAndDotDot,
                                                      QDir::Name);
        for (const QString &name : allGcc) {
            if (!candidates.contains(name))
                candidates << name;
        }
        for (const QString &sub : candidates) {
            const QString binDir = toolsDir.filePath(sub + QStringLiteral("/bin"));
            if (QFile::exists(binDir + QStringLiteral("/arm-none-eabi-gcc.exe"))) {
                m_gccDir->setText(QDir::toNativeSeparators(toolsDir.filePath(sub)));
                break;
            }
        }
    }

    if (m_cmsisDir->text().trimmed().isEmpty()) {
        const QString include = toolsDir.filePath(QStringLiteral("sdk/cmsis/Include"));
        if (QFile::exists(include + QStringLiteral("/core_cm3.h")))
            m_cmsisDir->setText(QDir::toNativeSeparators(include));
    }

    if (m_packRoots->toPlainText().trimmed().isEmpty()) {
        QStringList roots2;
        for (const QString &sub : {QStringLiteral("packs"), QString(), QStringLiteral("Pack")}) {
            const QString candidate = sub.isEmpty() ? roots : toolsDir.filePath(sub);
            if (QDir(candidate).exists())
                roots2 << QDir::toNativeSeparators(candidate);
        }
        if (!roots2.isEmpty())
            m_packRoots->setPlainText(roots2.join(QLatin1Char('\n')));
    }
}

void McuPackOptionsWidget::renderReport(const EnvironmentReport &report)
{
    QString html;
    for (const App::CheckItem &item : report.items) {
        html += QStringLiteral("<span style=\"color:%1\">[%2]</span> %3：%4<br>")
                    .arg(levelColor(item.level), item.levelText(), item.label.toHtmlEscaped(),
                         item.detail.toHtmlEscaped());
    }
    html += QStringLiteral("<br><b>%1</b>").arg(report.ok()
                                                    ? QStringLiteral("可以生成工程")
                                                    : QStringLiteral("先修掉错误项再生成"));
    m_diagReport->setHtml(html);
    m_store->setLastDiagCheck(report.toPlainText());
}

void McuPackOptionsWidget::runDiagnostics()
{
    if (!m_store)
        return;
    // 诊断会跑一堆 QProcess（gcc --version、pyocd list、探针枚举、aria2 -v），
    // 网络盘或杀毒拦截时单条就能卡几秒。所以这里和菜单入口一样走 worker 线程，
    // 不在 UI 线程里同步跑 —— 这是 v2.27 审计第 8 条点名的那处。
    if (m_diagTask) {
        m_diagReport->setPlainText(QStringLiteral("上一次诊断还在进行，请稍等…"));
        return;
    }

    // 用界面上的"待生效值"诊断，不污染真实设置
    QTemporaryDir dir;
    if (!dir.isValid())
        return;
    QSettings scratch(QDir(dir.path()).filePath(QStringLiteral("diagnose.ini")), QSettings::IniFormat);
    SettingsStore pending(&scratch);
    pushToStore(pending);

    // 快照必须在主线程取：SettingsStore 背后是 QSettings，跨线程没有保证。
    // 之后线程里只碰文件系统与 QProcess（EnvironmentRequest 是纯数据）。
    const App::EnvironmentRequest request = App::EnvironmentRequest::from(pending);
    auto *task = new App::EnvironmentCheckTask(request, this);
    m_diagTask = task;
    m_diagReport->setPlainText(QStringLiteral("诊断中…"));
    connect(task, &QThread::finished, this, [this, task] {
        renderReport(task->report());
        if (m_diagTask == task)
            m_diagTask = nullptr;
        task->deleteLater();
    });
    task->start();
}

// =============================================================================
// 选项页
// =============================================================================
McuPackOptionsPage::McuPackOptionsPage(SettingsStore *store)
    : Core::IOptionsPage(true)
    , m_store(store)
{
    const Utils::Id category = Utils::Id::fromString(QStringLiteral("McuPack.Environment"));
    Core::IOptionsPage::registerCategory(
        category, QStringLiteral("MCU Pack"), Utils::FilePath());

    setId(Utils::Id::fromString(QStringLiteral("McuPack.Settings")));
    setDisplayName(QStringLiteral("MCU Pack"));
    setCategory(category);
    setWidgetCreator([this] { return new McuPackOptionsWidget(m_store); });
    setFixedKeywords({QStringLiteral("mcu"), QStringLiteral("pack"), QStringLiteral("cmsis"),
                      QStringLiteral("arm"), QStringLiteral("gcc"), QStringLiteral("pyocd")});
}

McuPackOptionsPage::~McuPackOptionsPage() = default;

} // namespace McuPack::Internal
