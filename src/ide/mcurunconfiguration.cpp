// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcurunconfiguration.h"

#include "executable_locator.h"
#include "kit_setup/mcu_kit_setup.h"

#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/buildtargetinfo.h>
#include <projectexplorer/project.h>
#include <projectexplorer/target.h>
#include <utils/filepath.h>
#include <utils/processinterface.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>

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
    // toFSPathString：本地路径用这个，别用已废弃的 toString
    return bc->project()->projectDirectory()
        .pathAppended(QStringLiteral("mcupack/mcu_project.json"))
        .toFSPathString();
}

// mcupack_debug.exe 的三种来路，按"最不容易出错"的顺序：
// ① 环境变量（自己指定，排障用）；② IDE bin（-Install 时会拷过去，正好是
// applicationDirPath()）；③ PATH。都不在就让 disabledReason 说清楚，别等 F5 才炸。
QString findDebugTool()
{
    const QString fromEnv = QProcessEnvironment::systemEnvironment()
                                .value(QStringLiteral("MCUPACK_DEBUG_TOOL"));
    if (!fromEnv.isEmpty() && QFileInfo::exists(fromEnv))
        return fromEnv;

    const QString beside = QCoreApplication::applicationDirPath()
                           + QStringLiteral("/mcupack_debug.exe");
    if (QFileInfo::exists(beside))
        return beside;

    return QStandardPaths::findExecutable(QStringLiteral("mcupack_debug"));
}

} // namespace

McuRunConfiguration::McuRunConfiguration(ProjectExplorer::BuildConfiguration *bc, Utils::Id id)
    : ProjectExplorer::RunConfiguration(bc, id)
{
    setDefaultDisplayName(tr("MCU Pack 调试"));
    // getter 每次求值，工程文件或构建目录变了不用重建配置
    setCommandLineGetter([this]() { return debugCommandLine(); });
    // CommandLine 本身不带工作目录：产物的相对路径、gdb 的 .gdbinit 都按构建目录算
    setRunnableModifier([this](Utils::ProcessRunData &run) {
        if (const auto *bc = buildConfiguration())
            run.workingDirectory = bc->buildDirectory();
    });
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

QString McuRunConfiguration::debugToolPath() const
{
    return findDebugTool();
}

Utils::CommandLine McuRunConfiguration::debugCommandLine() const
{
    ensureLoaded();
    const ProjectExplorer::BuildConfiguration *bc = buildConfiguration();
    if (!bc || !m_data.valid)
        return {};

    const QString tool = debugToolPath();
    if (tool.isEmpty())
        return {};

    // 产物路径不猜：先问 CMake 插件的 BuildTargetInfo（它知道真实后缀），
    // 拿不到再退化成 buildDir/projectName，.elf 与无后缀都试（v2.29）
    const App::ExecutableLocation loc = App::locateExecutable(
        bc->buildDirectory().toFSPathString(), m_data.projectName,
        buildTargetInfo().targetFilePath.toFSPathString());
    const QString elf = loc.path;
    const QString gdb = m_data.gccDir.isEmpty()
                            ? QString()
                            : McuKitSetup::resolveArmGdb(m_data.gccDir);

    QStringList args{
        QStringLiteral("--elf"), elf,
        QStringLiteral("--gdb"), gdb,
        QStringLiteral("--target"), m_data.deviceName,
        QStringLiteral("--backend"), m_data.debug.backend,
        QStringLiteral("--port"), QString::number(m_data.debug.portBase),
        QStringLiteral("--timeout"), QString::number(m_data.debug.timeoutSec),
    };
    // --pack 用落盘的绝对路径：pyOCD 不认没有 pack 支撑的目标名（F1 实测
    // "Target type stm32f103ze not recognized"），生成器把 packPath 写进 json，
    // 这里照搬即可；旧工程没有这个字段时留给 mcupack_debug 自行报错。
    if (!m_data.devicePackPath.isEmpty())
        args << QStringLiteral("--pack") << m_data.devicePackPath;
    // 擦除方式与烧录校验：默认值不传，mcupack_debug 的行为保持原样
    if (m_data.debug.flashVerify)
        args << QStringLiteral("--verify");
    if (m_data.debug.eraseMode.compare(QLatin1String("chip"), Qt::CaseInsensitive) == 0)
        args << QStringLiteral("--erase") << QStringLiteral("chip");
    return Utils::CommandLine(Utils::FilePath::fromString(tool), args);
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

    const App::ExecutableLocation loc = App::locateExecutable(
        bc->buildDirectory().toFSPathString(), m_data.projectName,
        buildTargetInfo().targetFilePath.toFSPathString());
    if (!loc.found())
        return loc.describe();

    // 这一条也是"拦了才有用"：没有调试工具时按 F5 只会起一个空进程。
    if (debugToolPath().isEmpty()) {
        return tr("找不到 mcupack_debug.exe：把它放进 IDE 的 bin 目录或 PATH，"
                  "或设环境变量 MCUPACK_DEBUG_TOOL");
    }

    return {};
}

} // namespace McuPack::Internal
