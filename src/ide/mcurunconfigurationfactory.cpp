// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcurunconfigurationfactory.h"

#include "mcurunconfiguration.h"

#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/project.h>
#include <utils/filepath.h>

namespace McuPack::Internal {

McuRunConfigurationFactory::McuRunConfigurationFactory()
{
    registerRunConfiguration<McuRunConfiguration>(mcuRunConfigurationId());

    // 生成的工程由 CMake 插件管理（CMakeLists.txt + CMakePresets.json），
    // 这里只是让工厂和该工程类型对上号；真正的过滤在 availableCreators 里按文件判。
    // 常量来源：cmakeprojectmanager/cmakeprojectconstants.h 的 CMAKE_PROJECT_ID。
    addSupportedProjectType(Utils::Id::fromString(QStringLiteral("CMakeProjectManager.CMakeProject")));
}

QList<ProjectExplorer::RunConfigurationCreationInfo>
McuRunConfigurationFactory::availableCreators(ProjectExplorer::BuildConfiguration *bc) const
{
    QList<ProjectExplorer::RunConfigurationCreationInfo> infos;
    if (!bc || !bc->project())
        return infos;

    const Utils::FilePath json = bc->project()->projectDirectory()
                                     .pathAppended(QStringLiteral("mcupack/mcu_project.json"));
    if (!json.exists())
        return infos;   // 不是 MCU Pack 工程：一个都不造

    App::McuProject data = App::McuProject::read(json.toFSPathString());
    if (!data.valid)
        return infos;   // 文件在但读不出来：宁可不出配置，也别出一个点不动的

    ProjectExplorer::RunConfigurationCreationInfo info;
    info.factory = this;
    // buildKey 与 CMake target 同名（生成器就是这么给 target 起名的），
    // Qt Creator 靠它把 Run 配置和构建产物关联起来。
    info.buildKey = data.projectName;
    info.displayName = tr("MCU Pack 调试");
    info.projectFilePath = bc->project()->projectFilePath();
    info.creationMode = ProjectExplorer::RunConfigurationCreationInfo::AlwaysCreate;
    infos.append(info);
    return infos;
}

} // namespace McuPack::Internal
