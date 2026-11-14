// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 只对"目录里有 mcupack/mcu_project.json"的工程挂配置。判据用文件而不是工程类型：
// 生成的工程是 CMake 工程（类型是 CMakeProjectManager 的），按类型挂会给一堆无关工程
// 也造出 MCU 配置。

#pragma once

#include <projectexplorer/runconfiguration.h>

#include <QObject>

namespace McuPack::Internal {

class McuRunConfigurationFactory : public QObject, public ProjectExplorer::RunConfigurationFactory
{
    Q_OBJECT

public:
    McuRunConfigurationFactory();

protected:
    QList<ProjectExplorer::RunConfigurationCreationInfo>
    availableCreators(ProjectExplorer::BuildConfiguration *bc) const override;

private:
    void watchTargetForActiveRc(ProjectExplorer::Target *target);
    void cleanupRunConfigurations(ProjectExplorer::BuildConfiguration *bc);
};

// 注册"怎么跑"：QtC 的 RunControl 靠 RunWorkerFactory（按 runConfigId 匹配）找执行者，
// 没有它 Ctrl+R/运行按钮静默无动作——RC 出现在列表里≠能被运行。
void registerRunWorkerFactories();

} // namespace McuPack::Internal
