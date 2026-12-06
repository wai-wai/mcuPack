// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "settings_page/settings_tabs.h"
#include "theme_palette.h"

#include "settings_options.h"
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

using App::TemplateCatalog;
using App::DebugOptions;
using App::EnvironmentOptions;
using App::EnvironmentSettings;
using App::GenerateOptions;
using App::GeneralOptions;
using App::LogOptions;
using App::NetworkOptions;
using App::SettingsStore;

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
    QObject::connect(browse, &QToolButton::clicked, edit, [browse, edit, directory] {
        const QString start = edit->text().isEmpty() ? QDir::homePath() : edit->text();
        // D2-L：父窗口给 browse（挂在设置页上）——nullptr 会让文件对话框不随主窗口居中
        const QString picked = directory
            ? QFileDialog::getExistingDirectory(browse, Tr::tr("选择目录"), start)
            : QFileDialog::getOpenFileName(browse, Tr::tr("选择文件"), start);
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
            item->setToolTip(spec.implementedNote.isEmpty() ? Tr::tr("本期未实现")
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

// v2.166（M41-①）：工具根探测失败提示——颜色走 statusWarning（亮/暗自适应），
// Tr::tr 源串只留纯文本，不内嵌样式（No-Giant：从 createWidget 拆出）
QString toolsRootWarnHtml()
{
    return QStringLiteral("<span style=\"color:%1\">%2</span> %3")
        .arg(McuPack::Ui::statusWarning().name(QColor::HexRgb), Tr::tr("[警告]"),
             Tr::tr("没探测到工具根：请手动选择包含 "
                    "<b>sdk/gcc-*/bin/arm-none-eabi-gcc.exe</b> 的目录"));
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

    // i18n：界面语言。挂在环境页顶部（不单开一页），切换后重启 IDE 生效。
    {
        QWidget *langRow = new QWidget(page);
        QHBoxLayout *langLayout = new QHBoxLayout(langRow);
        langLayout->setContentsMargins(0, 0, 0, 0);
        QLabel *langLabel = new QLabel(Tr::tr("界面语言（重启生效）"), langRow);
        m_language = new QComboBox(langRow);
        nameWidget(m_language, "uiLanguage");
        m_language->addItem(Tr::tr("跟随系统"), QStringLiteral("system"));
        m_language->addItem(Tr::tr("中文"), QStringLiteral("zh_CN"));
        m_language->addItem(Tr::tr("English"), QStringLiteral("en"));
        langLayout->addWidget(langLabel);
        langLayout->addWidget(m_language);
        langLayout->addStretch(1);
        root->addWidget(langRow);
    }

    QGroupBox *paths = new QGroupBox(Tr::tr("路径"), page);
    QFormLayout *form = new QFormLayout(paths);

    m_toolsRoot = new QLineEdit(paths);
    nameWidget(m_toolsRoot, "toolsRoot");
    {
        QWidget *row = new QWidget(paths);
        QHBoxLayout *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(m_toolsRoot);
        QToolButton *detect = new QToolButton(row);
        detect->setText(Tr::tr("探测"));
        detect->setToolTip(Tr::tr("在常见位置找含 sdk/gcc-* 的目录；找不到就留空手填"));
        layout->addWidget(detect);
        QToolButton *browse = new QToolButton(row);
        browse->setText(QStringLiteral("..."));
        layout->addWidget(browse);
        QObject::connect(browse, &QToolButton::clicked, m_toolsRoot, [this] {
            const QString start =
                m_toolsRoot->text().isEmpty() ? QDir::homePath() : m_toolsRoot->text();
            const QString picked = QFileDialog::getExistingDirectory(
                nullptr, Tr::tr("选择工具根目录（其下应有 sdk/ 与 packs/）"), start);
            if (!picked.isEmpty())
                m_toolsRoot->setText(QDir::toNativeSeparators(picked));
        });
        QObject::connect(detect, &QToolButton::clicked, page, [this] {
            const QString found = EnvironmentSettings::guessToolsRoot();
            if (found.isEmpty()) {
                m_report->setHtml(toolsRootWarnHtml());   // v2.166（M41-①）按主题取色
                return;
            }
            m_toolsRoot->setText(QDir::toNativeSeparators(found));
            refreshDerivedFields();
        });
        form->addRow(Tr::tr("工具根目录"), row);
    }

    m_packRoots = new QPlainTextEdit(paths);
    nameWidget(m_packRoots, "packRoots");
    m_packRoots->setPlaceholderText(
        Tr::tr("每行一个目录；留空则用 <工具根>/packs 与 <工具根>"));
    m_packRoots->setMaximumHeight(70);
    form->addRow(Tr::tr("Pack 根目录"), m_packRoots);

    m_autoScan = new QCheckBox(Tr::tr("启动时扫描根目录并建器件索引"), paths);
    nameWidget(m_autoScan, "autoScan");
    form->addRow(QString(), m_autoScan);

    m_gccDir = new QLineEdit(paths);
    nameWidget(m_gccDir, "gccDir");
    form->addRow(Tr::tr("arm-none-eabi 工具链"), pathRow(m_gccDir, true, paths));

    m_gccPrefer = new QLineEdit(paths);
    nameWidget(m_gccPrefer, "gccPrefer");
    m_gccPrefer->setPlaceholderText(
        Tr::tr("目录名里的版本，如 12.3（只用于找 sdk/gcc-<x>）"));
    form->addRow(Tr::tr("优先工具链版本"), m_gccPrefer);

    m_cmsisDir = new QLineEdit(paths);
    nameWidget(m_cmsisDir, "cmsisDir");
    form->addRow(Tr::tr("CMSIS Core 头"), pathRow(m_cmsisDir, true, paths));

    root->addWidget(paths);

    QGroupBox *tools = new QGroupBox(Tr::tr("外部工具（留空 = 自动探测 PATH）"), page);
    QFormLayout *toolsForm = new QFormLayout(tools);
    m_pyocdDir = new QLineEdit(tools);
    nameWidget(m_pyocdDir, "pyocdDir");
    toolsForm->addRow(Tr::tr("pyOCD（目录）"), pathRow(m_pyocdDir, true, tools));
    m_jlinkDir = new QLineEdit(tools);
    nameWidget(m_jlinkDir, "jlinkDir");
    toolsForm->addRow(Tr::tr("J-Link（目录）"), pathRow(m_jlinkDir, true, tools));
    m_openocdDir = new QLineEdit(tools);
    nameWidget(m_openocdDir, "openocdDir");
    toolsForm->addRow(Tr::tr("OpenOCD（目录）"), pathRow(m_openocdDir, true, tools));
    m_aria2 = new QLineEdit(tools);
    nameWidget(m_aria2, "aria2Path");
    toolsForm->addRow(Tr::tr("aria2c 路径"), pathRow(m_aria2, false, tools));
    root->addWidget(tools);

    QHBoxLayout *actions = new QHBoxLayout;
    m_diagnose = new QPushButton(Tr::tr("运行诊断"), page);
    actions->addWidget(m_diagnose);
    actions->addStretch(1);
    root->addLayout(actions);

    m_report = new QTextEdit(page);
    m_report->setReadOnly(true);
    m_report->setPlaceholderText(
        Tr::tr("点「运行诊断」：验证路径、工具链版本、pack、调试后端；"
               "红 = 缺了跑不了，黄 = 部分功能不可用"));
    m_report->setMinimumHeight(120);
    root->addWidget(m_report, 1);
    return page;
}

void PathsTab::load(SettingsStore &store)
{
    // i18n：界面语言（userData 存键，显示文本可翻译）
    const GeneralOptions general = store.general().read();
    for (int i = 0; i < m_language->count(); ++i) {
        if (m_language->itemData(i).toString() == general.language)
            m_language->setCurrentIndex(i);
    }

    // 读的是"用户显式填的"（read() 不做任何推导）。混用推导值会让 load→save 不幂等
    // （推导值被写回成显式值，脏检查永远为真）。v2.32 由 test_settings_ui 抓出，
    // v2.33 起"显式值/有效值"是两套 API（settings_options.h 顶部的说明）。
    const EnvironmentOptions opt = store.env().read();
    m_toolsRoot->setText(opt.toolsRoot);
    m_packRoots->setPlainText(opt.packRoots.join(QLatin1Char('\n')));
    m_autoScan->setChecked(opt.packAutoScan);
    m_gccDir->setText(opt.gccDir);
    m_gccPrefer->setText(opt.gccPrefer);
    m_cmsisDir->setText(opt.cmsisIncludeDir);
    m_pyocdDir->setText(opt.pyocdDir);
    m_jlinkDir->setText(opt.jlinkDir);
    m_openocdDir->setText(opt.openocdDir);
    m_aria2->setText(opt.aria2Path);
}

void PathsTab::save(SettingsStore &store) const
{
    // i18n：界面语言
    GeneralOptions general = store.general().read();
    general.language = m_language->currentData().toString();
    store.general().write(general);

    // 整组读-改-写：本页不管的字段保持原值（以后加字段不必回来改这里）
    EnvironmentOptions opt = store.env().read();
    opt.toolsRoot = m_toolsRoot->text();
    QStringList roots;
    for (const QString &line : m_packRoots->toPlainText().split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty())
            roots << trimmed;
    }
    opt.packRoots = roots;
    opt.packAutoScan = m_autoScan->isChecked();
    opt.gccDir = m_gccDir->text();
    opt.gccPrefer = m_gccPrefer->text();
    opt.cmsisIncludeDir = m_cmsisDir->text();
    opt.pyocdDir = m_pyocdDir->text();
    opt.jlinkDir = m_jlinkDir->text();
    opt.openocdDir = m_openocdDir->text();
    opt.aria2Path = m_aria2->text();
    store.env().write(opt);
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
    form->addRow(Tr::tr("默认模板"), m_template);

    m_hseMhz = new QSpinBox(page);
    nameWidget(m_hseMhz, "hseMhz");
    m_hseMhz->setRange(1, 50);
    m_hseMhz->setSuffix(QStringLiteral(" MHz"));
    form->addRow(Tr::tr("晶振 HSE"), m_hseMhz);

    m_stackKb = new QSpinBox(page);
    nameWidget(m_stackKb, "stackKb");
    m_stackKb->setRange(1, 64);
    m_stackKb->setSuffix(QStringLiteral(" KB"));
    form->addRow(Tr::tr("栈"), m_stackKb);

    m_heapKb = new QSpinBox(page);
    nameWidget(m_heapKb, "heapKb");
    m_heapKb->setRange(1, 64);
    m_heapKb->setSuffix(QStringLiteral(" KB"));
    form->addRow(Tr::tr("堆"), m_heapKb);

    m_optDebug = new QLineEdit(page);
    nameWidget(m_optDebug, "optLevelDebug");
    m_optDebug->setPlaceholderText(QStringLiteral("-O0 / -Og"));
    form->addRow(Tr::tr("调试优化等级"), m_optDebug);

    m_optRelease = new QLineEdit(page);
    nameWidget(m_optRelease, "optLevelRelease");
    m_optRelease->setPlaceholderText(QStringLiteral("-Os / -O2"));
    form->addRow(Tr::tr("发布优化等级"), m_optRelease);

    m_cStd = comboWith(page, {QStringLiteral("gnu11"), QStringLiteral("c11"),
                              QStringLiteral("gnu17")});
    nameWidget(m_cStd, "cStd");
    form->addRow(Tr::tr("C 标准"), m_cStd);

    // M49：工程语言默认值（向导里也能改，这里是新工程的默认）
    m_language = new QComboBox(page);
    nameWidget(m_language, "language");
    m_language->addItem(QStringLiteral("C"), QStringLiteral("c"));
    m_language->addItem(QStringLiteral("C++（.cpp）"), QStringLiteral("cpp"));
    form->addRow(Tr::tr("语言"), m_language);

    m_printfUart = comboWith(page, {QStringLiteral("USART1"), QStringLiteral("USART2"),
                                    QStringLiteral("USART3"), QStringLiteral("UART4"),
                                    QStringLiteral("UART5"), QStringLiteral("USART6"),
                                    QStringLiteral("-")});
    nameWidget(m_printfUart, "printfUart");
    form->addRow(Tr::tr("printf 串口"), m_printfUart);

    m_led = new QLineEdit(page);
    nameWidget(m_led, "ledPin");
    m_led->setPlaceholderText(Tr::tr("A5 / E5 / -（- 表示不点灯）"));
    form->addRow(Tr::tr("示例 LED 引脚"), m_led);

    m_autoBuild = new QCheckBox(Tr::tr("生成后立即 configure + build"), page);
    nameWidget(m_autoBuild, "autoBuild");
    form->addRow(QString(), m_autoBuild);

    m_force = new QCheckBox(Tr::tr("目标目录非空时覆盖"), page);
    nameWidget(m_force, "forceOverwrite");
    form->addRow(QString(), m_force);
    return page;
}

void GenerateTab::load(SettingsStore &store)
{
    const GenerateOptions opt = store.generate().read();
    setComboData(m_template, opt.defaultTemplate);
    m_hseMhz->setValue(static_cast<int>(opt.hseHz / 1000000));
    m_stackKb->setValue(static_cast<int>(opt.stackSize / 1024));
    m_heapKb->setValue(static_cast<int>(opt.heapSize / 1024));
    m_optDebug->setText(opt.optLevelDebug);
    m_optRelease->setText(opt.optLevelRelease);
    m_cStd->setCurrentText(opt.cStd);
    m_language->setCurrentIndex(opt.cppLanguage ? 1 : 0);
    m_printfUart->setCurrentText(opt.printfUart);
    m_led->setText(opt.ledPin);
    m_autoBuild->setChecked(opt.autoBuildAfterGenerate);
    m_force->setChecked(opt.forceOverwrite);
}

void GenerateTab::save(SettingsStore &store) const
{
    GenerateOptions opt = store.generate().read();
    opt.defaultTemplate = comboData(m_template);
    opt.hseHz = static_cast<quint32>(m_hseMhz->value()) * 1000000u;
    opt.stackSize = static_cast<quint32>(m_stackKb->value()) * 1024u;
    opt.heapSize = static_cast<quint32>(m_heapKb->value()) * 1024u;
    opt.optLevelDebug = m_optDebug->text();
    opt.optLevelRelease = m_optRelease->text();
    opt.cStd = m_cStd->currentText();
    opt.cppLanguage = comboData(m_language) == QLatin1String("cpp");
    opt.printfUart = m_printfUart->currentText();
    opt.ledPin = m_led->text();
    opt.autoBuildAfterGenerate = m_autoBuild->isChecked();
    opt.forceOverwrite = m_force->isChecked();
    store.generate().write(opt);
}

// ---------------------------------------------------------------- 子页 3：调试与烧录

QWidget *DebugTab::createWidget(QWidget *parent)
{
    QWidget *page = new QWidget(parent);
    QFormLayout *form = new QFormLayout(page);

    m_backend = comboWith(page, {QStringLiteral("pyocd"), QStringLiteral("jlink"),
                                 QStringLiteral("openocd")});
    nameWidget(m_backend, "debugBackend");
    form->addRow(Tr::tr("烧录/调试后端"), m_backend);

    m_probePref = comboWith(page, {QStringLiteral("jlink-first"), QStringLiteral("dap-first"),
                                   QStringLiteral("auto")});
    nameWidget(m_probePref, "probePreference");
    form->addRow(Tr::tr("探针优先级"), m_probePref);

    m_portBase = new QSpinBox(page);
    nameWidget(m_portBase, "portBase");
    m_portBase->setRange(1024, 65500);
    form->addRow(Tr::tr("GDB Server 起始端口"), m_portBase);

    // v2.163（§6.6.22 定盘 3）：v2.68 置灰的「调试时冻结看门狗」复选框删除——
    // M48 后固件 SystemInit 末尾已无条件注入 DBGMCU 冻结位（调试器在位才生效），
    // 该开关本就 obsolete。SettingsStore 的 debug/freezeWatchdog 键照常读写保留
    // 兼容（老 ini 的值不丢，不再有 UI 入口）。

    m_flashVerify = new QCheckBox(Tr::tr("烧录后校验（compare-sections）"), page);
    nameWidget(m_flashVerify, "flashVerify");
    form->addRow(QString(), m_flashVerify);

    m_eraseMode = comboWith(page, {QStringLiteral("sector"), QStringLiteral("chip")});
    nameWidget(m_eraseMode, "eraseMode");
    form->addRow(Tr::tr("烧录擦除（sector=区域 / chip=全芯片）"), m_eraseMode);

    m_debugTimeout = new QSpinBox(page);
    nameWidget(m_debugTimeout, "debugTimeoutSec");
    m_debugTimeout->setRange(5, 300);
    m_debugTimeout->setSuffix(Tr::tr(" 秒"));
    form->addRow(Tr::tr("只烧录超时"), m_debugTimeout);

    // C2：A8 断点武装的自动续跑——此前只能手改 ini（McuPack/Debug/
    // autoResumeAfterArm），设置页不可达。挪进 SettingsStore 调试组统一管理
    m_autoResume = new QCheckBox(Tr::tr("运行中加断点自动武装后自动续跑"), page);
    nameWidget(m_autoResume, "autoResumeAfterArm");
    m_autoResume->setToolTip(Tr::tr(
        "pyOCD 后端运行中新下的断点需要「暂停→写入闪存断点寄存器→恢复」一次"
        "（约半秒的停走闪烁）才生效。默认关：武装后保持暂停；勾上则自动恢复全速运行。"
        "仅 pyOCD 后端需要，J-Link/OpenOCD 不受影响。"));
    form->addRow(QString(), m_autoResume);
    return page;
}

void DebugTab::load(SettingsStore &store)
{
    const DebugOptions opt = store.debug().read();
    m_backend->setCurrentText(opt.backend);
    m_probePref->setCurrentText(opt.probePreference);
    m_portBase->setValue(opt.portBase);
    m_flashVerify->setChecked(opt.flashVerify);
    m_eraseMode->setCurrentText(opt.eraseMode);
    m_debugTimeout->setValue(opt.timeoutSec);
    m_autoResume->setChecked(opt.autoResumeAfterArm);
}

void DebugTab::save(SettingsStore &store) const
{
    DebugOptions opt = store.debug().read();
    opt.backend = m_backend->currentText();
    opt.probePreference = m_probePref->currentText();
    opt.portBase = m_portBase->value();
    // freezeWatchdog 无 UI 入口（v2.163 删除）：opt 从 store.read() 带出旧值，
    // 原样随 write 落回——老 ini 的值不丢（§6.6.22 兼容口径）
    opt.flashVerify = m_flashVerify->isChecked();
    opt.eraseMode = m_eraseMode->currentText();
    opt.timeoutSec = m_debugTimeout->value();
    opt.autoResumeAfterArm = m_autoResume->isChecked();
    store.debug().write(opt);
}

// ---------------------------------------------------------------- 子页 4：网络与下载

QWidget *NetworkTab::createWidget(QWidget *parent)
{
    QWidget *page = new QWidget(parent);
    QFormLayout *form = new QFormLayout(page);

    m_offline = new QCheckBox(Tr::tr("离线模式（不联网、不用镜像）"), page);
    nameWidget(m_offline, "offlineMode");
    form->addRow(QString(), m_offline);

    m_proxyMode = comboWith(page, {QStringLiteral("system"), QStringLiteral("none"),
                                   QStringLiteral("manual")});
    nameWidget(m_proxyMode, "proxyMode");
    form->addRow(Tr::tr("代理"), m_proxyMode);

    // manual 代理的主机/端口：只有选 manual 才显示（system/none 用不上）
    m_proxyHost = new QLineEdit(page);
    nameWidget(m_proxyHost, "proxyHost");
    m_proxyHost->setPlaceholderText(Tr::tr("例如 127.0.0.1"));
    form->addRow(Tr::tr("代理主机"), m_proxyHost);
    m_proxyPort = new QSpinBox(page);
    nameWidget(m_proxyPort, "proxyPort");
    m_proxyPort->setRange(0, 65535);
    m_proxyPort->setSpecialValueText(Tr::tr("未填"));
    form->addRow(Tr::tr("代理端口"), m_proxyPort);
    QFormLayout *formLayout = form;
    const auto syncProxyRows = [this, formLayout](const QString &mode) {
        const bool manual = mode == QLatin1String("manual");
        formLayout->setRowVisible(m_proxyHost, manual);
        formLayout->setRowVisible(m_proxyPort, manual);
    };
    QObject::connect(m_proxyMode, &QComboBox::currentTextChanged, page, syncProxyRows);
    syncProxyRows(m_proxyMode->currentText());

    // v2.52：加速前缀（GitHub 镜像）。套在 github.com 类 URL 前，空 = 关闭。
    m_mirror = new QLineEdit(page);
    nameWidget(m_mirror, "mirrorPrefix");
    m_mirror->setPlaceholderText(Tr::tr("例如 https://ghfast.top/（空 = 关闭）"));
    form->addRow(Tr::tr("GitHub 加速前缀"), m_mirror);

    m_concurrent = new QSpinBox(page);
    nameWidget(m_concurrent, "concurrent");
    m_concurrent->setRange(1, 16);
    form->addRow(Tr::tr("并发下载数"), m_concurrent);

    m_keepPacks = new QSpinBox(page);
    nameWidget(m_keepPacks, "keepPacksDays");
    m_keepPacks->setRange(0, 365);
    m_keepPacks->setSuffix(Tr::tr(" 天"));
    form->addRow(Tr::tr("缓存保留"), m_keepPacks);
    return page;
}

void NetworkTab::load(SettingsStore &store)
{
    const NetworkOptions opt = store.network().read();
    m_offline->setChecked(opt.offline);
    m_proxyMode->setCurrentText(opt.proxyMode);
    m_proxyHost->setText(opt.proxyHost);
    m_proxyPort->setValue(opt.proxyPort < 0 ? 0 : opt.proxyPort);
    m_mirror->setText(opt.mirrorPrefix);
    m_concurrent->setValue(opt.concurrent);
    m_keepPacks->setValue(opt.keepPacksDays);
}

void NetworkTab::save(SettingsStore &store) const
{
    NetworkOptions opt = store.network().read();
    opt.offline = m_offline->isChecked();
    opt.proxyMode = m_proxyMode->currentText();
    opt.proxyHost = m_proxyHost->text().trimmed();
    opt.proxyPort = m_proxyPort->value();
    opt.mirrorPrefix = m_mirror->text().trimmed();
    opt.concurrent = m_concurrent->value();
    opt.keepPacksDays = m_keepPacks->value();
    store.network().write(opt);
}

// ---------------------------------------------------------------- 子页 5：诊断与日志

QWidget *LogTab::createWidget(QWidget *parent)
{
    QWidget *page = new QWidget(parent);
    QFormLayout *form = new QFormLayout(page);

    m_logLevel = comboWith(page, {QStringLiteral("error"), QStringLiteral("warn"),
                                  QStringLiteral("info"), QStringLiteral("debug")});
    nameWidget(m_logLevel, "logLevel");
    form->addRow(Tr::tr("日志级别"), m_logLevel);

    m_logKeepDays = new QSpinBox(page);
    nameWidget(m_logKeepDays, "logKeepDays");
    m_logKeepDays->setRange(0, 90);
    m_logKeepDays->setSuffix(Tr::tr(" 天"));
    form->addRow(Tr::tr("日志保留"), m_logKeepDays);

    m_lastCheck = new QLabel(page);
    nameWidget(m_lastCheck, "lastDiagCheck");
    m_lastCheck->setWordWrap(true);
    form->addRow(m_lastCheck);
    return page;
}

void LogTab::load(SettingsStore &store)
{
    const LogOptions opt = store.log().read();
    m_logLevel->setCurrentText(opt.level);
    m_logKeepDays->setValue(opt.keepDays);
    m_lastCheck->setText(Tr::tr("上次自检结论：\n%1")
                             .arg(opt.lastDiagCheck.isEmpty() ? Tr::tr("（无）")
                                                              : opt.lastDiagCheck));
}

void LogTab::save(SettingsStore &store) const
{
    LogOptions opt = store.log().read();
    opt.level = m_logLevel->currentText();
    opt.keepDays = m_logKeepDays->value();
    store.log().write(opt);
}

} // namespace McuPack::Internal
