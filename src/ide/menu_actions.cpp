// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "menu_actions.h"

#include "mcupacktr.h"
#include "pack_report.h"
#include "peripherals_panel.h"

#include "generation_defaults.h"
#include "environment_check.h"
#include "environment_check_task.h"
#include "adjust_partitions_dialog.h"
#include "upgrade_partitions_dialog.h"
#include "regenerate_preview_dialog.h"
#include "use_cases/regenerate_project.h"
#include "ota_update_dialog.h"
#include "debugger_settings_dialog.h"
#include "mcurunconfiguration.h"
#include "pack_parse_task.h"
#include "regenerate_plan_task.h"
#include "settings_store.h"
#include "thread_stop.h"
#include "mcupack_version.h"
#include "diagnostic_bundle.h"
#include "error_codes.h"
#include "setup_log.h"
#include "tool_center_dialog.h"
#include "pin_clock_config_dialog.h"
#include "pack_updates_dialog.h"
#include "pack_manager_dialog.h"
#include "use_cases/check_pack_updates.h"

#include "wizard_factory/wizard_factory_adapter.h"

#include <coreplugin/actionmanager/actioncontainer.h>
#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/coreconstants.h>
#include <coreplugin/icore.h>

#include <projectexplorer/project.h>
#include <projectexplorer/projecttree.h>
#include <projectexplorer/target.h>
#include <projectexplorer/buildconfiguration.h>

#include <utils/id.h>

#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
#include <QSaveFile>
#include <QSysInfo>
#include <QThread>

namespace McuPack::Internal {

MenuActions::MenuActions(App::SettingsStore *settings, WizardFactoryAdapter *wizard,
                         QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_wizard(wizard)
{}

MenuActions::~MenuActions()
{
    // R-P2 兜底：正常退出路径 aboutToShutdown / 插件析构都会先调 stopTasks()，
    // 但本对象若在任务运行中被销毁，成员任务作为子对象随裸析构被 delete——
    // 线程还在 run() 里就是 qFatal（thread_stop.h 头注）。这里再停一次；
    // stopThread 幂等（空指针 / 已结束直接返回）。
    // 同时收忙等待光标：setOverrideCursor 只在 finished 回调里还原，若对象
    // 先于回调销毁（排队信号随接收者丢弃），光标就永久停在转圈——按仍在跑的
    // 任务数逐个还原（每个任务启动时各压了一层 override）。
    stopTasks();
    const int pendingRestores = (m_diagTask ? 1 : 0) + (m_parseTask ? 1 : 0)
                                + (m_regenTask ? 1 : 0);
    for (int i = 0; i < pendingRestores; ++i)
        QApplication::restoreOverrideCursor();
}

void MenuActions::stopTasks()
{
    // v2.130（审核 #3）：先给任务都发打断、再逐个收尾。此前串行 stopThread
    // 的最坏路径是 2×(20+2)s：第一个任务吃满 20s wait + 2s terminate 兜底后，
    // 第二个任务才开始收尾。并行发打断后任务体同时开始退出，总时长
    // ≈ 最慢一个。requestInterruption 幂等，stopThread 里的 isFinished 短路
    // 与重复打断都不受影响；#1（v2.128）修复后任务体打断响应都快，
    // wait 吃满只是理论最坏路径。
    if (m_diagTask)
        m_diagTask->requestInterruption();
    if (m_parseTask)
        m_parseTask->requestInterruption();
    if (m_regenTask)
        m_regenTask->requestInterruption();   // 纯计算不查打断位，等 stopThread 兜底
    App::stopThread(m_diagTask);
    App::stopThread(m_parseTask);
    App::stopThread(m_regenTask);
}

void MenuActions::registerActions()
{
    const Utils::Id menuId = "McuPack.Menu";

    Core::ActionContainer *menu = Core::ActionManager::createMenu(menuId);
    menu->menu()->setTitle(Tr::tr("&MCU Pack"));
    Core::ActionManager::actionContainer(Core::Constants::M_TOOLS)->addMenu(menu);

    // 必须用全局 context：绑到自定义 context（如 "McuPack.MainView"）而该 context
    // 从未 activate()，动作会永久处于 disabled，连父菜单都会显示成灰色。
    Core::ActionBuilder newProject(this, "McuPack.NewProject");
    newProject.setText(Tr::tr("新建 MCU Pack 工程…"));
    newProject.setContext(Core::Context(Core::Constants::C_GLOBAL));
    newProject.addToContainer(menuId);
    newProject.addOnTriggered(this, [this] {
        if (!m_wizard)
            return;
        m_wizard->runWizard(Utils::FilePath::fromString(QDir::homePath()),
                            Utils::Id(), QVariantMap(), true);
    });

    Core::ActionBuilder selfCheck(this, "McuPack.SelfCheck");
    selfCheck.setText(Tr::tr("环境诊断"));
    selfCheck.setContext(Core::Context(Core::Constants::C_GLOBAL));
    selfCheck.addToContainer(menuId);
    selfCheck.addOnTriggered(this, [this] { runSelfCheck(); });

    Core::ActionBuilder openSettings(this, "McuPack.OpenSettings");
    openSettings.setText(Tr::tr("设置…"));
    openSettings.setContext(Core::Context(Core::Constants::C_GLOBAL));
    openSettings.addToContainer(menuId);
    openSettings.addOnTriggered(this, [] {
        Core::ICore::showSettings(Utils::Id::fromString(QStringLiteral("McuPack.Environment")),
                                  Utils::Id::fromString(QStringLiteral("McuPack.Settings")));
    });

    // v2.99 用户口径：「在工程中以后我怎么改调试器？这个需要有明确的设置入口」——
    // Run 页的 aspect 表单入口太隐蔽，给一个菜单直达的对话框；写 json 后
    // 让会话里已打开的 McuRunConfiguration 重读，F5 立即生效
    Core::ActionBuilder debuggerSettings(this, "McuPack.DebuggerSettings");
    debuggerSettings.setText(Tr::tr("调试器设置…（后端/探针）"));
    debuggerSettings.setContext(Core::Context(Core::Constants::C_GLOBAL));
    debuggerSettings.addToContainer(menuId);
    debuggerSettings.addOnTriggered(this, [this] {
        const ProjectExplorer::Project *project = ProjectExplorer::ProjectTree::currentProject();
        if (!project) {
            QMessageBox::information(Core::ICore::dialogParent(), Tr::tr("调试器设置"),
                                     Tr::tr("先打开一个 McuPack 工程（工程目录里有 mcupack/mcu_project.json）。"));
            return;
        }
        Ui::DebuggerSettingsDialog dialog(*m_settings,
                                      project->projectDirectory().toFSPathString(),
                                      Core::ICore::dialogParent());
        // v2.128：exec 前先冲掉 Run 页未落盘的防抖键入。对话框构造时读 json 填表，
        // 若带着旧值进对话框，Save 的重读合并会以框里的旧值覆盖刚在 Run 页改的键入。
        for (const ProjectExplorer::Target *target : project->targets()) {
            for (const ProjectExplorer::BuildConfiguration *bc : target->buildConfigurations()) {
                for (ProjectExplorer::RunConfiguration *rc : bc->runConfigurations()) {
                    if (auto *mrc = qobject_cast<McuRunConfiguration *>(rc))
                        mrc->flushPendingWrite();
                }
            }
        }
        if (dialog.exec() != QDialog::Accepted)
            return;
        for (const ProjectExplorer::Target *target : project->targets()) {
            for (const ProjectExplorer::BuildConfiguration *bc : target->buildConfigurations()) {
                for (ProjectExplorer::RunConfiguration *rc : bc->runConfigurations()) {
                    if (auto *mrc = qobject_cast<McuRunConfiguration *>(rc))
                        mrc->refresh();
                }
            }
        }
    });

    Core::ActionBuilder parsePack(this, "McuPack.ParsePack");
    parsePack.setText(Tr::tr("解析 Pack"));
    parsePack.setContext(Core::Context(Core::Constants::C_GLOBAL));
    parsePack.addToContainer(menuId);
    parsePack.addOnTriggered(this, [this] { parseSelectedPack(); });

    // §6.8.4 M69-②：工具链下载中心（不捆绑、在线取官方最新版，离线降级手动模式）
    Core::ActionBuilder toolCenter(this, "McuPack.ToolCenter");
    toolCenter.setText(Tr::tr("工具链下载中心…"));
    toolCenter.setContext(Core::Context(Core::Constants::C_GLOBAL));
    toolCenter.addToContainer(menuId);
    toolCenter.addOnTriggered(this, [this] {
        ToolCenterDialog dialog(m_settings, Core::ICore::dialogParent());
        dialog.exec();
    });

    // 阶段四 T4.7：引脚与时钟配置（核对用）——纯 Qt 对话框，数据驱动 + 实时校验。
    // 完整 CubeMX 封装图/连线属 B 类，本入口只给可核对的配置面板。
    Core::ActionBuilder pinClockConfig(this, "McuPack.PinClockConfig");
    pinClockConfig.setText(Tr::tr("引脚与时钟配置（核对）…"));
    pinClockConfig.setContext(Core::Context(Core::Constants::C_GLOBAL));
    pinClockConfig.addToContainer(menuId);
    pinClockConfig.addOnTriggered(this, [] {
        Ui::PinClockConfigDialog dialog(Core::ICore::dialogParent());
        dialog.exec();
    });

    // §6.8.7 M70-①：已装 pack 更新提示（只对账本地缓存，不碰网络；仅提示不自动装）
    Core::ActionBuilder packUpdates(this, "McuPack.CheckPackUpdates");
    packUpdates.setText(Tr::tr("检查 Pack 更新…"));
    packUpdates.setContext(Core::Context(Core::Constants::C_GLOBAL));
    packUpdates.addToContainer(menuId);
    packUpdates.addOnTriggered(this, [this] { checkPackUpdates(); });

    // v2.183（§9 P4 收尾）：简易 Pack 管理器——列表/禁用启用/删除/登记簿对账
    Core::ActionBuilder packManager(this, "McuPack.PackManager");
    packManager.setText(Tr::tr("Pack 管理器…"));
    packManager.setContext(Core::Context(Core::Constants::C_GLOBAL));
    packManager.addToContainer(menuId);
    packManager.addOnTriggered(this, [this] {
        Ui::PackManagerDialog dialog(*m_settings, Core::ICore::dialogParent());
        dialog.exec();
    });

    // §6.4.5 尾定盘（v2.56 M70-③）：OTA 第一期——经调试探针的 A/B 槽更新
    Core::ActionBuilder otaUpdate(this, "McuPack.OtaUpdate");
    otaUpdate.setText(Tr::tr("OTA：更新备用槽…"));
    otaUpdate.setContext(Core::Context(Core::Constants::C_GLOBAL));
    otaUpdate.addToContainer(menuId);
    otaUpdate.addOnTriggered(this, [] {
        // 工程目录预填当前工程；没开工程就留空，对话框里自己浏览
        QString projectDir;
        if (const ProjectExplorer::Project *project = ProjectExplorer::ProjectTree::currentProject())
            projectDir = project->projectDirectory().toFSPathString();
        OtaUpdateDialog dialog(projectDir, Core::ICore::dialogParent());
        dialog.exec();
    });

    // §6.4.5 M70-⑤ 收尾（v2.61 ⑦）：已有工程可视化调整分区几何（只重写生成物，
    // 用户代码零接触；结构变化引导重新生成）
    Core::ActionBuilder adjustPartitions(this, "McuPack.AdjustPartitions");
    adjustPartitions.setText(Tr::tr("调整分区…"));
    adjustPartitions.setContext(Core::Context(Core::Constants::C_GLOBAL));
    adjustPartitions.addToContainer(menuId);
    adjustPartitions.addOnTriggered(this, [] {
        const ProjectExplorer::Project *project = ProjectExplorer::ProjectTree::currentProject();
        if (!project) {
            QMessageBox::information(Core::ICore::dialogParent(), Tr::tr("调整分区"),
                                     Tr::tr("先打开一个 McuPack 工程（生成过的工程目录里有 mcupack/mcu_project.json）。"));
            return;
        }
        AdjustPartitionsDialog dialog(project->projectDirectory().toFSPathString(),
                                      Core::ICore::dialogParent());
        dialog.exec();
    });

    // Trae 需求⑦：单 App → Boot+双 App 结构升级。刻意独立入口，不放开上面的结构锁，
    // 也不复用 AdjustPartitionsDialog（那边对无 src/partitions.c 的单 App 工程直接禁用）。
    Core::ActionBuilder upgradePartitions(this, "McuPack.UpgradePartitions");
    upgradePartitions.setText(Tr::tr("升级为 Boot + 双 App…"));
    upgradePartitions.setContext(Core::Context(Core::Constants::C_GLOBAL));
    upgradePartitions.addToContainer(menuId);
    upgradePartitions.addOnTriggered(this, [] {
        const ProjectExplorer::Project *project = ProjectExplorer::ProjectTree::currentProject();
        if (!project) {
            QMessageBox::information(Core::ICore::dialogParent(), Tr::tr("结构升级"),
                                     Tr::tr("先打开一个 McuPack 生成的单 App 工程（工程目录里有 mcupack/mcu_project.json）。"));
            return;
        }
        UpgradePartitionsDialog dialog(project->projectDirectory().toFSPathString(),
                                      Core::ICore::dialogParent());
        dialog.exec();
    });

    // v2.125（M4-1）：再生成已有工程——读 mcu_project.json 回填、算 diff、预览确认后
    // 只覆盖生成物（USER CODE 保护区与用户代码零接触）。本机环境从设置页推导。
    Core::ActionBuilder regenerate(this, "McuPack.RegenerateProject");
    regenerate.setText(Tr::tr("再生成工程…"));
    regenerate.setContext(Core::Context(Core::Constants::C_GLOBAL));
    regenerate.addToContainer(menuId);
    regenerate.addOnTriggered(this, [this] { regenerateProject(); });

    // §6.x M8：一键导出诊断包（版本 + 平台 + 设置快照 + 诊断缓存 + 日志）。
    // 采集与打包分离：这里只采磁盘/设置数据，打包走 infra 纯函数（离线可测）。
    Core::ActionBuilder exportDiag(this, "McuPack.ExportDiagnosticBundle");
    exportDiag.setText(Tr::tr("导出诊断包…"));
    exportDiag.setContext(Core::Context(Core::Constants::C_GLOBAL));
    exportDiag.addToContainer(menuId);
    exportDiag.addOnTriggered(this, [this] { exportDiagnosticBundle(); });
}

void MenuActions::exportDiagnosticBundle()
{
    if (!m_settings)
        return;

    const QString path = QFileDialog::getSaveFileName(
        Core::ICore::dialogParent(), Tr::tr("导出诊断包"),
        QDir::homePath() + QStringLiteral("/mcupack-diagnostic.zip"),
        Tr::tr("Zip 压缩包 (*.zip)"));
    if (path.isEmpty())
        return;

    // 采集（IDE 层职责）：设置快照脱敏 + 诊断缓存 + 两个日志文件
    QVector<McuPack::Infra::DiagnosticFile> files;

    const QByteArray snapshot = m_settings->snapshot();
    if (!snapshot.isEmpty())
        files << McuPack::Infra::DiagnosticFile{
            QStringLiteral("config/settings.snapshot"),
            McuPack::Infra::redactSettingsSnapshot(snapshot)};

    const QString diagText = m_settings->log().read().lastDiagCheck;
    if (!diagText.trimmed().isEmpty())
        files << McuPack::Infra::DiagnosticFile{
            QStringLiteral("diagnostics/last_selfcheck.txt"), diagText.toUtf8()};

    // M28：统一错误码表随包导出——用户报障可直接引用 MCU-E0xx ID，支持端
    // 拿到包即知码表口径（与 UI/文档同一数据源 domain/error_codes.h）。
    files << McuPack::Infra::DiagnosticFile{
        QStringLiteral("diagnostics/error_codes.txt"),
        McuPack::Domain::errorCodesDocument().toUtf8()};

    // 窗口/调试 dock 诊断日志（userResourcePath 下，appendWindowLog 写）
    const QString winLog = McuPack::Ide::windowLogPath();
    {
        QFile f(winLog);
        if (f.open(QIODevice::ReadOnly))
            files << McuPack::Infra::DiagnosticFile{
                QStringLiteral("logs/mcupack_windows.log"), f.readAll()};
    }
    // 当前工程的向导自动配置日志（SetupLog 写）
    if (const ProjectExplorer::Project *project =
            ProjectExplorer::ProjectTree::currentProject()) {
        const QString setupLog = QDir(project->projectDirectory().toFSPathString())
                                     .filePath(QStringLiteral("mcupack/setup_log.txt"));
        QFile f(setupLog);
        if (f.open(QIODevice::ReadOnly))
            files << McuPack::Infra::DiagnosticFile{
                QStringLiteral("logs/setup_log.txt"), f.readAll()};
    }

    const QString platform = QSysInfo::prettyProductName() + QStringLiteral(" / ")
                             + QSysInfo::buildAbi();
    const QString version = QString::fromLatin1(McuPack::kPluginVersion)
                            + QStringLiteral(" (") + QString::fromLatin1(McuPack::kBuildStamp)
                            + QLatin1Char(')');
    const McuPack::Infra::DiagnosticBundleResult r =
        McuPack::Infra::buildDiagnosticBundle(files, version, platform);
    if (!r.ok) {
        QMessageBox::warning(Core::ICore::dialogParent(), Tr::tr("导出诊断包"), r.error);
        return;
    }

    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(r.zipBytes) != r.zipBytes.size()
        || !out.commit()) {
        QMessageBox::warning(Core::ICore::dialogParent(), Tr::tr("导出诊断包"),
                             Tr::tr("写入失败：%1").arg(path));
        return;
    }
    QMessageBox::information(
        Core::ICore::dialogParent(), Tr::tr("导出诊断包"),
        Tr::tr("已导出 %1 个文件到：\n%2\n\n请确认内容后发送（设置里的敏感项已脱敏）。")
            .arg(r.entries.size())
            .arg(path));
}

void MenuActions::runSelfCheck()
{
    // M61：诊断走 worker 线程。GUI 线程只取一份设置快照，跑 QProcess 的活全在后台；
    // 这样工具缺失、网络盘、杀毒拦截时不会再把整个 IDE 卡住数秒。
    if (m_diagTask) {
        QMessageBox::information(nullptr, Tr::tr("MCU Pack"),
                                 Tr::tr("上一次环境诊断还在进行，请稍等。"));
        return;
    }
    const App::EnvironmentRequest request = App::EnvironmentRequest::from(*m_settings);
    auto *task = new App::EnvironmentCheckTask(request, this);
    m_diagTask = task;
    QApplication::setOverrideCursor(Qt::BusyCursor);
    connect(task, &QThread::finished, this, [this, task] {
        QApplication::restoreOverrideCursor();
        // v2.135（F5-4）：与 parse/regen 统一——模态框前置空任务指针。
        // 原来在 box.exec() 后置空，用户停留在结果框期间退出 IDE 时，
        // 析构按成员数再次 restoreOverrideCursor，光标栈失衡（Qt 警告）。
        if (m_diagTask == task)
            m_diagTask = nullptr;
        // 结论与落盘文本都来自用例（app/use_cases/run_selfcheck），这里只负责弹窗与图标
        const App::SelfCheckOutcome outcome = task->outcome();
        {
            App::LogOptions log = m_settings->log().read();
            log.lastDiagCheck = outcome.plainText;
            m_settings->log().write(log);
        }
        QMessageBox box(QMessageBox::Information, Tr::tr("MCU Pack 环境诊断"),
                        outcome.plainText, QMessageBox::Ok);
        if (!outcome.ok())
            box.setIcon(QMessageBox::Warning);
        else if (outcome.warnings > 0)
            box.setIcon(QMessageBox::Information);
        box.exec();
        task->deleteLater();
    });
    task->start();
}

void MenuActions::parseSelectedPack()
{
    // 与诊断同一条守卫：解析没跑完时再点会叠线程 + 叠外部 tar/unzip 进程
    if (m_parseTask) {
        QMessageBox::information(nullptr, Tr::tr("MCU Pack"),
                                 Tr::tr("上一次 Pack 解析还在进行，请稍等。"));
        return;
    }

    const QString path = QFileDialog::getOpenFileName(
        nullptr, Tr::tr("选择 CMSIS-Pack"), QString(),
        Tr::tr("CMSIS-Pack (*.pack);;所有文件 (*)"));
    if (path.isEmpty())
        return;

    // M61：打开 + 读 pdsc + 解析全在 worker 线程（F4 那种走外部解压的包要 1 秒以上）
    QApplication::setOverrideCursor(Qt::BusyCursor);
    auto *task = new App::PackParseTask(path, this);
    m_parseTask = task;
    connect(task, &QThread::finished, this, [this, task] {
        QApplication::restoreOverrideCursor();
        if (m_parseTask == task)
            m_parseTask = nullptr;
        const App::PackParseResult r = task->result();
        if (!r.error.isEmpty()) {
            QMessageBox::warning(nullptr, Tr::tr("MCU Pack"), r.error);
            task->deleteLater();
            return;
        }
        // 文案在 app::packParseSummary（纯函数、可逐字断言），这里只管弹窗
        QMessageBox::information(nullptr, Tr::tr("MCU Pack"),
                                 App::packParseSummary(r).join(QLatin1Char('\n')));
        qDebug().noquote() << "[McuPack] parsed" << r.packName << r.packVersion
                           << "devices =" << r.deviceCount;
        task->deleteLater();
    });
    task->start();
}

// v2.125（M4-1）菜单入口 → v2.134（审核 M1）：读事实 + 算规划整体挪 worker 线程。
// 护栏后内存有界，但极端输入下 LCS 逐格比较仍可能让 UI 卡数秒——挂死事故的
// 同款路径，按诊断/解析任务的既有模式收进后台；预览与落盘仍在主线程。
void MenuActions::regenerateProject()
{
    const ProjectExplorer::Project *project = ProjectExplorer::ProjectTree::currentProject();
    if (!project) {
        QMessageBox::information(Core::ICore::dialogParent(), Tr::tr("再生成"),
                                 Tr::tr("先打开一个 McuPack 工程（工程目录里有 mcupack/mcu_project.json）。"));
        return;
    }
    if (m_regenTask) {
        QMessageBox::information(nullptr, Tr::tr("再生成"),
                                 Tr::tr("上一次再生成还在计算，请稍等。"));
        return;
    }

    const QString projectDir = project->projectDirectory().toFSPathString();
    // 环境快照在主线程取（SettingsStore 非线程安全），worker 只吃值拷贝
    App::RegenerationEnvironment env;
    const QString toolsRoot = m_settings ? m_settings->env().toolsRoot() : QString();
    env.toolchainFile = QDir(toolsRoot).filePath(QStringLiteral("cmake/arm-none-eabi.cmake"));
    env.cmsisIncludeDir = m_settings ? m_settings->env().cmsisIncludeDir() : QString();
    env.cubeDir = m_settings ? m_settings->env().cubeDir() : QString();
    env.freertosDir = QDir(toolsRoot).filePath(QStringLiteral("sdk/freertos"));
    env.lvglDir = QDir(toolsRoot).filePath(QStringLiteral("sdk/lvgl"));
    // v2.135（F5-2）：向导首次生成走 resolveNinja() 写死 CMAKE_MAKE_PROGRAM，
    // 这里不补同一路径的话，再生成会把该行抹掉——PATH 无 ninja 的机器上
    // 原本可构建的工程再生成后构建即刻失效。与向导来源一致（同一 toolsRoot）。
    env.ninjaPath = App::GenerationDefaults::resolveNinja(toolsRoot);

    QApplication::setOverrideCursor(Qt::BusyCursor);
    auto *task = new App::RegeneratePlanTask(projectDir, env, true, this);
    m_regenTask = task;
    connect(task, &QThread::finished, this, [this, task] {
        QApplication::restoreOverrideCursor();
        if (m_regenTask == task)
            m_regenTask = nullptr;
        const App::RegenerationFacts facts = task->facts();
        const App::RegenerationPlan plan = task->plan();
        task->deleteLater();
        if (!facts.ok) {
            QMessageBox::warning(Core::ICore::dialogParent(), Tr::tr("再生成"), facts.error);
            return;
        }
        if (!plan.ok) {
            QMessageBox::warning(Core::ICore::dialogParent(), Tr::tr("再生成"), plan.error);
            return;
        }
        RegeneratePreviewDialog dialog(plan, Core::ICore::dialogParent());
        if (dialog.exec() != QDialog::Accepted)
            return;
        QString err;
        if (!App::applyRegeneration(facts.projectDir, plan, &err)) {
            QMessageBox::warning(Core::ICore::dialogParent(), Tr::tr("再生成"),
                                 Tr::tr("落盘失败：%1").arg(err));
        }
    });
    task->start();
}

void MenuActions::checkPackUpdates()
{
    // §6.8.7 M70-①：只对账本地两份事实（installed.json × 缓存 index.pidx），
    // 全程不碰网络——离线可查；无缓存报人话让用户先开商店刷新一次。
    if (!m_settings)
        return;
    const QString packsRoot = App::resolvePacksRoot(*m_settings);
    const App::PackUpdatesOutcome outcome = App::checkPackUpdates(packsRoot);
    if (!outcome.error.isEmpty()) {
        QMessageBox::warning(nullptr, Tr::tr("检查 Pack 更新"), outcome.error);
        return;
    }
    if (outcome.updates.isEmpty()) {
        const QString text = outcome.installedCount == 0
                                 ? Tr::tr("尚未安装任何 pack。可在向导的 Pack 页或 Pack 商店里安装。")
                                 : Tr::tr("已安装 %1 个 pack，商店索引里没有更新的版本。")
                                       .arg(outcome.installedCount);
        QMessageBox::information(nullptr, Tr::tr("检查 Pack 更新"), text);
        return;
    }
    PackUpdatesDialog dialog(*m_settings, outcome.updates, Core::ICore::dialogParent());
    dialog.exec();
}

} // namespace McuPack::Internal
