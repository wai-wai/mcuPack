// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcurunconfiguration.h"

#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/project.h>
#include <projectexplorer/target.h>
#include <utils/filepath.h>

#include <QDir>
#include <QFileInfo>

namespace McuPack::Internal {

Utils::Id mcuRunConfigurationId()
{
    return Utils::Id::fromString(QStringLiteral("McuPack.RunConfig"));
}

namespace {

QString projectJsonPath(const ProjectExplorer::BuildConfiguration *bc)
{
    if (!bc || !bc->project())
        return {};
    return bc->project()->projectDirectory()
        .pathAppended(QStringLiteral("mcupack/mcu_project.json"))
        .toString();
}

} // namespace

McuRunConfiguration::McuRunConfiguration(ProjectExplorer::BuildConfiguration *bc, Utils::Id id)
    : ProjectExplorer::RunConfiguration(bc, id)
{
    setDefaultDisplayName(tr("MCU Pack 调试"));
}

void McuRunConfiguration::ensureLoaded() const
{
    if (m_loaded)
        return;
    m_loaded = true;
    m_data = App::McuProject::read(projectJsonPath(buildConfiguration()));
}

App::McuProject McuRunConfiguration::projectData() const
{
    ensureLoaded();
    return m_data;
}

void McuRunConfiguration::refresh()
{
    m_loaded = false;
    m_data = App::McuProject{};
    ensureLoaded();
    update();
}

QString McuRunConfiguration::disabledReason(Utils::Id runMode) const
{
    Q_UNUSED(runMode)

    ensureLoaded();
    if (!m_data.valid)
        return tr("读不到 mcupack/mcu_project.json：%1").arg(m_data.error);

    // 只有"没有产物"这一条会拦；gcc / 探针缺失留给调试时再报（现在拦会把没装工具链的
    // 用户直接锁死在 Run 页，却给不出一条能动手的信息）。
    const ProjectExplorer::BuildConfiguration *bc = buildConfiguration();
    if (!bc)
        return tr("没有构建配置");

    const Utils::FilePath elf = bc->buildDirectory().pathAppended(m_data.projectName);
    if (m_data.projectName.isEmpty() || !elf.exists())
        return tr("还没构建产物（%1）；先 Build 一次").arg(elf.toUserOutput());

    return {};
}

} // namespace McuPack::Internal
