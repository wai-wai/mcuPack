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
#include <utils/commandline.h>

namespace McuPack::Internal {

Utils::Id mcuRunConfigurationId();

class McuRunConfiguration : public ProjectExplorer::RunConfiguration
{
    Q_OBJECT

public:
    McuRunConfiguration(ProjectExplorer::BuildConfiguration *bc, Utils::Id id);

    QString disabledReason(Utils::Id runMode) const override;

    // 读到的工程事实（P0-3 第二片的 DebugWorker 直接用）
    App::McuProject projectData() const;

    // 工程文件或构建目录变了：重读
    void refresh();

private:
    void ensureLoaded() const;

    // 调试工具与参数：都从 mcu_project.json + 构建配置推出来，不读 QSettings
    QString debugToolPath() const;
    Utils::CommandLine debugCommandLine() const;

    mutable App::McuProject m_data;
    mutable bool m_loaded = false;
};

} // namespace McuPack::Internal
