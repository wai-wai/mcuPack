// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.4 规则 5 的落地：插件入口只组装，菜单动作的实现在这里。
//
// 为什么放在 `ide/`：这层要碰 `Core::ActionBuilder` / `Core::ActionContainer`，
// 还要弹 `QMessageBox`、开 `QFileDialog` —— 前者是 IDE 类型（`ui/` 不许 include），
// 后者是"呈现"，入口文件里既不该有文案拼接、也不该有 worker 线程的编排。
// 搬出来之后 `mcupackplugin.cpp` 只剩 new + register + 转发给 stopTasks()。

#pragma once

#include <QObject>
#include <QPointer>

namespace McuPack::App {
class SettingsStore;
class EnvironmentCheckTask;
class PackParseTask;
class RegeneratePlanTask;
}

namespace McuPack::Internal {

class WizardFactoryAdapter;

class MenuActions final : public QObject
{
    Q_OBJECT

public:
    // settings 与 wizard 的生命周期归插件所有（这里只借指针）
    MenuActions(App::SettingsStore *settings, WizardFactoryAdapter *wizard,
                QObject *parent = nullptr);
    ~MenuActions() override;

    // 建菜单「MCU Pack」+ 四个动作（新建工程 / 环境诊断 / 设置… / 解析 Pack）
    void registerActions();

    // 退出路径：等住两个 worker 线程。插件析构前必须调用（否则 delete 仍在 run() 的
    // QThread → Qt qFatal → abort IDE，见 v2.21 那条）。
    void stopTasks();

private:
    void runSelfCheck();
    void parseSelectedPack();
    void checkPackUpdates();
    void exportDiagnosticBundle();   // M8：一键导出诊断包
    void regenerateProject();        // v2.125 再生成；v2.134 规划挪 worker

    App::SettingsStore *m_settings = nullptr;
    QPointer<WizardFactoryAdapter> m_wizard;
    QPointer<App::EnvironmentCheckTask> m_diagTask;
    QPointer<App::PackParseTask> m_parseTask;
    QPointer<App::RegeneratePlanTask> m_regenTask;
};

} // namespace McuPack::Internal
