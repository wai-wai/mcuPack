// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 设置页的**控件本体**（v2.32 从 mcupack_options_page.cpp 拆出来）。
//
// 本类只做五件事：把五个子页装进 QTabWidget、转发 apply/revert/脏检查、
// 跑诊断、把诊断结果渲染出来。每个子页的字段映射在 settings_tabs.cpp 里，
// 一个子页一个类 —— 想知道"这个 tab 读写哪些键"，读那一个类就够。
//
// 与 IDE 的边界：
//   * 本文件不 include 任何 coreplugin 头，只 include Qt Widgets。
//   * IOptionsPage / IOptionsPageWidget 的包装在 ide/options_page/options_page_adapter.cpp。
//   * 这样"ui 层不认识 IDE"是结构上的事实，而不是靠人记得别写。

#pragma once

#include <QByteArray>
#include <QPointer>
#include <QWidget>

namespace McuPack::App {
class EnvironmentCheckTask;
struct SelfCheckOutcome;   // 定义在 run_selfcheck.h 里是 struct，前向声明必须一致（C4099）
class SettingsStore;
}

namespace McuPack::Internal {

using App::EnvironmentCheckTask;
using App::SelfCheckOutcome;
using App::SettingsStore;

class PathsTab;
class GenerateTab;
class DebugTab;
class NetworkTab;
class LogTab;

class McuPackSettingsWidget : public QWidget
{
public:
    explicit McuPackSettingsWidget(SettingsStore *store, QWidget *parent = nullptr);
    // D8：SettingsTab 不是 QObject（widget() 的 QWidget 有 tabs 做父，会被
    // Qt 清掉，但 tab 对象自身无人管），析构必须逐个 delete——否则每开一次
    // 选项框泄漏 5 个对象
    ~McuPackSettingsWidget() override;

    // 这三件事由 ide 适配器（OptionsPageWidgetAdapter）转发过来；
    // 本类不认识 IOptionsPageWidget —— 这是 ui 层不依赖 IDE 的前提
    void applyToStore();
    void revert();
    bool isDirtyNow() const;

private:
    void loadFromStore();
    void saveTo(SettingsStore &target) const;
    // 脏检查的基线取"界面值写进临时存储后的指纹"，不取 SettingsStore::snapshot()：
    // 后者是**存储里现有的键**的指纹，而 load→save 会凭空多出三十几个"值为默认"的键，
    // 于是"什么都没改"被判成"有未保存改动"（v2.32 由 test_settings_ui 抓出）。
    // 两边都走同一路径（界面 → 临时存储 → snapshot），才谈得上可比。
    QByteArray interfaceSnapshot() const;
    void runDiagnostics();
    void renderReport(const SelfCheckOutcome &outcome);

    SettingsStore *m_store;
    QByteArray m_snapshot;

    PathsTab *m_pathsTab = nullptr;
    GenerateTab *m_generateTab = nullptr;
    DebugTab *m_debugTab = nullptr;
    NetworkTab *m_networkTab = nullptr;
    LogTab *m_logTab = nullptr;

    QPointer<EnvironmentCheckTask> m_diagTask;   // M61：诊断在 worker 线程，防重入
};

} // namespace McuPack::Internal
