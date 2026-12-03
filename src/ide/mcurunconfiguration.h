// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// P0-3 第一片：让 MCU Pack 工程在 Run 配置列表里出现，并且参数来自 mcupack/mcu_project.json
// （不是从 QSettings 猜，也不是第二份手抄的字段名，见 app/mcu_project_file）。
//
// P0-3 第二片 b：runnable() 指向 mcupack_debug（起 GDB server → attach → break main）。
// 口径照 §6.6.2 —— P0-3 不碰 IDE 内部类，所以这里只给一条命令行，
// "源码级断点 UI" 留给 P3 的 Debugger::debuggerRecipe()。

#pragma once

#include "mcu_project_file.h"

#include <projectexplorer/runconfiguration.h>
#include <utils/aspects.h>
#include <utils/commandline.h>

#include <QSet>
#include <QTimer>

namespace McuPack::Internal {

Utils::Id mcuRunConfigurationId();

// v2.46-C：Run 页随时换调试器。QtC 20 的 Run 配置页 UI 走 aspect 机制——
// 在 RC 上注册 SelectionAspect/StringAspect/BoolAspect，页面自动渲染；
// 值一变就同步 m_data.debug 并原子写回 mcupack/mcu_project.json（单一事实
// 来源是 json，RC 的 QSettings 不持久化这些值），F5 链路下轮 refresh 即生效。
class McuRunConfiguration : public ProjectExplorer::RunConfiguration
{
    Q_OBJECT

public:
    McuRunConfiguration(ProjectExplorer::BuildConfiguration *bc, Utils::Id id);
    ~McuRunConfiguration() override;

    QString disabledReason(Utils::Id runMode) const override;

    // 读到的工程事实（P0-3 第二片的 DebugWorker 直接用）
    App::McuProject projectData() const;

    // 工程文件或构建目录变了：重读
    void refresh();

    // v2.128：有未落盘的防抖改动就立刻写盘并停表（幂等）。
    // 「调试器设置…」对话框 exec 前调用：对话框构造读 json 填表，若带着旧值
    // 进对话框，Save 的重读合并会以框里的旧值覆盖用户刚在 Run 页改的键入。
    void flushPendingWrite(bool notifySiblings = true);

private:
    void ensureLoaded() const;

    // 调试工具与参数：都从 mcu_project.json + 构建配置推出来，不读 QSettings
    QString debugToolPath() const;
    Utils::CommandLine debugCommandLine() const;

    void registerDebugAspects();
    void applyDebugToAspects() const;   // json → aspects（只灌值，不回写）
    void syncDebugFromAspects();        // aspects → m_data.debug → 防抖写回 json
    // 防抖到期真正落盘（析构时未到期也强制一次）。notifySiblings=false 用于
    // 析构路径：广播会触达可能正在析构的兄弟 RC。
    void writeDebugBack(bool notifySiblings = true);
    // F13-1（v2.145）：兄弟 RC 写回后的同步——自己有 pending 防抖先落盘（字段
    // 级合并，不会覆盖兄弟刚写的键），再重读磁盘吸收兄弟的改动。
    void absorbSiblingWrite();

    mutable App::McuProject m_data;
    mutable bool m_loaded = false;
    QTimer *m_writeDebounce = nullptr;  // D2-M：StringAspect 逐键 changed 逐键写盘太费
    // F13-1（v2.145）：本 RC 自上次写回成功后真正改过的 debug 段 json 键。
    // 写回走字段级合并（updateDebug 的 dirtyKeys），兄弟 RC 落盘的其余键不被
    // 陈旧缓存整段冲掉；写回成功 / refresh 重读后清空。
    QSet<QString> m_debugDirty;
    bool m_rebroadcasting = false;      // 广播兄弟同步期间抑制再广播（防递归）

    // Run 页控件（构造时注册进 AspectContainer，成员直接持有）
    Utils::SelectionAspect *m_backend = nullptr;      // pyocd / jlink / openocd
    Utils::StringAspect *m_probeSerial = nullptr;     // 留空 = F5 时自动扫描
    Utils::SelectionAspect *m_connectMode = nullptr;  // auto / under-reset / pre-reset
    Utils::SelectionAspect *m_eraseMode = nullptr;    // sector / chip
    Utils::BoolAspect *m_flashVerify = nullptr;       // load 后 compare-sections
    Utils::SelectionAspect *m_runAfterFlash = nullptr;  // v2.48 M63-①：停在 main / 复位运行
    Utils::SelectionAspect *m_resetType = nullptr;      // v2.48 M63-②：auto/hw/sysresetreq/core/vectreset
    Utils::IntegerAspect *m_speedKhz = nullptr;        // v2.115 M3：SWD 速率 kHz，0=后端默认
    mutable bool m_updatingAspects = false;           // 灌值时抑制回写
};

} // namespace McuPack::Internal
