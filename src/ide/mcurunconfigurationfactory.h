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
};

} // namespace McuPack::Internal
