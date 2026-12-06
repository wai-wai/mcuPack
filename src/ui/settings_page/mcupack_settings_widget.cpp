// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 设置页的组装与诊断（v2.32：五个子页各自独立成类之后，这里只剩汇总）。
//
// 分层纪律不变：
//   * 只做"绑字段 + 校验 + 写回 SettingsStore"，不拼 CMake 文本、不写工程文件。
//   * 所有键读写都经 App::SettingsStore，页面里不出现 QSettings / 键名。
//   * 诊断按钮不写真实设置：先把界面上的待生效值灌进临时存储，再跑用例 ——
//     否则"改完还没 Apply 就想诊断"会拿到旧结论。

#include "mcupacktr.h"
#include "settings_page/mcupack_settings_widget.h"

#include "environment_check.h"
#include "environment_check_task.h"
#include "settings_scratch.h"
#include "settings_store.h"
#include "settings_page/settings_tabs.h"
#include "theme_palette.h"

#include <QPushButton>
#include <QTabWidget>
#include <QTextEdit>
#include <QThread>
#include <QVBoxLayout>

namespace McuPack::Internal {

namespace {

QString levelColor(App::CheckLevel level)
{
    // v2.166（M41-①）：走 uiTheme（亮/暗主题自适应）——亮色档与历史 GitHub
    // 亮色三件（#1a7f37/#9a6700/#cf222e）略有差异，统一到全插件同一语义色
    switch (level) {
    case App::CheckLevel::Ok:
        return McuPack::Ui::statusSuccess().name(QColor::HexRgb);
    case App::CheckLevel::Warn:
        return McuPack::Ui::statusWarning().name(QColor::HexRgb);
    case App::CheckLevel::Error:
        return McuPack::Ui::statusError().name(QColor::HexRgb);
    }
    return QString();
}

} // namespace

McuPackSettingsWidget::McuPackSettingsWidget(SettingsStore *store, QWidget *parent)
    : QWidget(parent)
    , m_store(store)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    QTabWidget *tabs = new QTabWidget(this);
    m_pathsTab = new PathsTab;
    m_generateTab = new GenerateTab;
    m_debugTab = new DebugTab;
    m_networkTab = new NetworkTab;
    m_logTab = new LogTab;

    tabs->addTab(m_pathsTab->widget(tabs), Tr::tr("环境与路径"));
    tabs->addTab(m_generateTab->widget(tabs), Tr::tr("生成默认"));
    tabs->addTab(m_debugTab->widget(tabs), Tr::tr("调试与烧录"));
    tabs->addTab(m_networkTab->widget(tabs), Tr::tr("网络与下载"));
    tabs->addTab(m_logTab->widget(tabs), Tr::tr("诊断与日志"));
    layout->addWidget(tabs);

    // 诊断按钮在子页 1 里，但"待生效值"要跨五个子页，所以逻辑留在本类
    connect(m_pathsTab->diagnoseButton(), &QPushButton::clicked, this,
            [this] { runDiagnostics(); });

    loadFromStore();
    m_snapshot = interfaceSnapshot();
}

// D8：五个 tab 对象不是 QObject，不 delete 就是每开一次选项框泄 5 个
McuPackSettingsWidget::~McuPackSettingsWidget()
{
    delete m_pathsTab;
    delete m_generateTab;
    delete m_debugTab;
    delete m_networkTab;
    delete m_logTab;
}

void McuPackSettingsWidget::loadFromStore()
{
    if (!m_store)
        return;
    m_pathsTab->load(*m_store);
    m_generateTab->load(*m_store);
    m_debugTab->load(*m_store);
    m_networkTab->load(*m_store);
    m_logTab->load(*m_store);
}

void McuPackSettingsWidget::saveTo(SettingsStore &target) const
{
    m_pathsTab->save(target);
    m_generateTab->save(target);
    m_debugTab->save(target);
    m_networkTab->save(target);
    m_logTab->save(target);
}

QByteArray McuPackSettingsWidget::interfaceSnapshot() const
{
    App::ScratchSettingsStore scratch;
    saveTo(scratch.store());
    return scratch.store().snapshot();
}

void McuPackSettingsWidget::applyToStore()
{
    if (!m_store)
        return;
    saveTo(*m_store);
    m_store->sync();
    m_snapshot = interfaceSnapshot();
}

void McuPackSettingsWidget::revert()
{
    loadFromStore();
    m_snapshot = interfaceSnapshot();
}

bool McuPackSettingsWidget::isDirtyNow() const
{
    if (!m_store)
        return false;
    // 逐键比较：先把界面值灌进临时存储，再和已生效快照对比。
    // 临时存储由 app 层给（内存后端），本层不认识 QSettings，也不用建临时目录。
    return interfaceSnapshot() != m_snapshot;
}

void McuPackSettingsWidget::renderReport(const SelfCheckOutcome &outcome)
{
    QString html;
    for (const App::CheckItem &item : outcome.report.items) {
        html += QStringLiteral("<span style=\"color:%1\">[%2]</span> %3：%4<br>")
                    .arg(levelColor(item.level), item.levelText(), item.label.toHtmlEscaped(),
                         item.detail.toHtmlEscaped());
    }
    // 结论句由用例给出，页面不再自己拼"可以生成工程/先修掉错误项"
    html += QStringLiteral("<br><b>%1</b>").arg(outcome.headline.toHtmlEscaped());
    m_pathsTab->reportView()->setHtml(html);
    if (m_store) {
        // lastDiagCheck 归"诊断与日志"组；整组读-改-写，别的字段不动
        App::LogOptions log = m_store->log().read();
        log.lastDiagCheck = outcome.plainText;
        m_store->log().write(log);
    }
}

void McuPackSettingsWidget::runDiagnostics()
{
    if (!m_store)
        return;
    // 诊断会跑一堆 QProcess（gcc --version、pyocd list、探针枚举、aria2 -v），
    // 网络盘或杀毒拦截时单条就能卡几秒。所以这里和菜单入口一样走 worker 线程，
    // 不在 UI 线程里同步跑 —— 这是 v2.27 审计第 8 条点名的那处。
    if (m_diagTask) {
        m_pathsTab->reportView()->setPlainText(Tr::tr("上一次诊断还在进行，请稍等…"));
        return;
    }

    // 用界面上的"待生效值"诊断，不污染真实设置
    App::ScratchSettingsStore scratch;
    saveTo(scratch.store());

    // 快照必须在主线程取：SettingsStore 背后是 QSettings，跨线程没有保证。
    // 之后线程里只碰文件系统与 QProcess（EnvironmentRequest 是纯数据）。
    const App::EnvironmentRequest request = App::EnvironmentRequest::from(scratch.store());
    auto *task = new App::EnvironmentCheckTask(request, this);
    m_diagTask = task;
    m_pathsTab->reportView()->setPlainText(Tr::tr("诊断中…"));
    connect(task, &QThread::finished, this, [this, task] {
        renderReport(task->outcome());
        if (m_diagTask == task)
            m_diagTask = nullptr;
        task->deleteLater();
    });
    task->start();
}

} // namespace McuPack::Internal
