// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcurunconfigurationfactory.h"

#include "mcurunconfiguration.h"

#include "executable_locator.h"
#include "debugserver/debug_server_supervisor.h"
#include "kit_setup/mcu_kit_setup.h"
#include "mcupacktr.h"

#include <debugger/debuggerengine.h>
#include <debugger/debuggerruncontrol.h>

#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/buildtargetinfo.h>
#include <projectexplorer/project.h>
#include <projectexplorer/projectexplorerconstants.h>
#include <projectexplorer/runcontrol.h>
#include <projectexplorer/target.h>
#include <utils/environment.h>
#include <utils/filepath.h>
#include <utils/processenums.h>
#include <utils/qtcprocess.h>

#include <QtTaskTree/QBarrier>
#include <QtTaskTree/QTaskTree>

#include <QDir>
#include <QFileInfo>
#include <QTimer>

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

namespace McuPack::Internal {

namespace {

// Ctrl+R / 运行按钮的执行端：默认 processTask 用 RunControl 里从 RC 拷来的
// 命令行（mcupack_debug.exe …）在本地起进程，输出走"应用程序输出"。
// mcupack_debug 自己负责烧录→跑→命中断点→回收 gdbserver，断点 UI 属 P3。
class McuRunWorkerFactory : public ProjectExplorer::RunWorkerFactory
{
public:
    McuRunWorkerFactory()
    {
        setId(Utils::Id::fromString(QStringLiteral("McuPack.RunWorker")));
        addSupportedRunConfig(mcuRunConfigurationId());
        addSupportedRunMode(ProjectExplorer::Constants::NORMAL_RUN_MODE);
        addSupportForLocalRunConfigs();
        setRecipeProducer([](ProjectExplorer::RunControl *rc) {
            return rc->processRecipe([](Utils::Process &) {});
        });
    }
};

} // namespace

namespace {

// F5（DEBUG_RUN_MODE）的执行端：先起 gdbserver（作为 RunControl 的进程任务，
// 调试会话结束随之回收，不留孤儿），就绪后把控制权交给 Debugger 插件——
// 断点/调用栈/变量/寄存器全是 Qt Creator 原生 UI，不再走 mcupack_debug CLI。
// 编排范式照抄 QtC BareMetal 的 debugServerRecipe()：
//   When(server 任务, StopOnSuccessOrError) >> Do { Debugger::debuggerRecipe(...) }
// server 提前退出（崩溃/拔探针）整场调试即停；会话结束 When 分支被停 → server 被杀。
QtTaskTree::Group mcuDebugRecipe(ProjectExplorer::RunControl *rc)
{
    using namespace QtTaskTree;

    // RunControl 没有暴露 runConfiguration()，Target 也只给 activeRunConfiguration——
    // F5 跑的就是活动 RC，正合适。数据全部来自 mcupack/mcu_project.json。
    auto *mcuRc = qobject_cast<McuRunConfiguration *>(
        rc->target() ? rc->target()->activeRunConfiguration() : nullptr);
    if (!mcuRc)
        return rc->errorTask(McuPack::Tr::tr("调试：找不到 MCU Pack 运行配置"));

    const App::McuProject data = mcuRc->projectData();
    if (!data.valid)
        return rc->errorTask(
            McuPack::Tr::tr("调试：读不到 mcupack/mcu_project.json：%1").arg(data.error));

    // 产物路径与 debugCommandLine() 同一套口径：BuildTargetInfo 优先，退化按名字找
    const ProjectExplorer::BuildConfiguration *bc = mcuRc->buildConfiguration();
    const App::ExecutableLocation loc = App::locateExecutable(
        bc ? bc->buildDirectory().toFSPathString() : QString(),
        data.projectName,
        mcuRc->buildTargetInfo().targetFilePath.toFSPathString());
    if (!loc.found())
        return rc->errorTask(loc.describe());

    const QString gdb = data.gccDir.isEmpty()
                            ? QString()
                            : McuKitSetup::resolveArmGdb(data.gccDir);
    if (gdb.isEmpty() || !QFileInfo::exists(gdb))
        return rc->errorTask(McuPack::Tr::tr("调试：找不到 arm-none-eabi-gdb（工具链目录 %1）")
                                 .arg(data.gccDir));

    Infra::DebugServerRequest request;
    request.backend = Infra::debugBackendFromName(data.debug.backend);
    request.targetName = data.deviceName;
    request.packPath = data.devicePackPath;
    // 端口冲突顺延（3333 → 3334/…）：remoteChannel 必须用顺延后的实际值
    request.gdbPort = Infra::pickFreeTcpPort(data.debug.portBase);
    request.freezeWatchdog = data.debug.freezeWatchdog;
    request.probeUid = data.debug.probeSerial;
    request.connectMode = data.debug.connectMode;
    // server 位置解析与 mcupack_debug CLI 同一口径：gdb 同目录 → <toolRoot>/sdk/<tool>
    // → SEGGER 安装根 → PATH（buildDebugServerPlan 不做解析， executable 空直接报错）
    const QString gdbBinDir = data.gccDir + QStringLiteral("/bin");
    const QString toolRoot = QDir(gdbBinDir + QStringLiteral("/../../..")).absolutePath();
    request.executable = Infra::resolveDebugServerExecutable(request.backend, gdbBinDir, toolRoot);
    const Infra::DebugServerPlan plan = Infra::buildDebugServerPlan(request);
    if (!plan.isValid())
        return rc->errorTask(plan.error);

    // 老 kit 可能还挂着不带 Python 的 gdb.exe：F5 起飞前就地修到 gdb-py3，
    // 必须在 fromRunControl 读 Debugger aspect 之前完成。
    McuKitSetup::healDebuggerAspect(mcuRc->target() ? mcuRc->target()->kit() : nullptr, gdb);

    // gdb 可执行文件从 kit 的 Debugger aspect 来（ensureArmKit 注册的
    // McuPack arm-none-eabi-gdb），fromRunControl 负责带上
    Debugger::DebuggerRunParameters rp = Debugger::DebuggerRunParameters::fromRunControl(rc);
    rp.setStartMode(Debugger::AttachToRemoteServer);
    rp.setRemoteChannel(QStringLiteral("localhost:%1").arg(plan.gdbPort));
    rp.setSymbolFile(Utils::FilePath::fromString(loc.path));
    rp.setInferiorExecutable(Utils::FilePath::fromString(loc.path));
    rp.setDisplayName(McuPack::Tr::tr("MCU Debug (%1)").arg(data.deviceName));
    // 与 CLI 链路同款节奏：连上先复位停住（命令按后端方言：J-Link 的 monitor reset
    // 只认数字延时，"halt" 会被拒 → 目标不复位 → main 断点等不到、停在任意旧位置），
    // QtC 随后给 main 下断点再继续
    rp.setCommandsAfterConnect(QStringLiteral("set remotetimeout 30\n")
                               + Infra::debugMonitorResetCommand(request.backend));
    rp.setUseExtendedRemote(true);
    rp.setUseContinueInsteadOfRun(true);
    rp.setBreakOnMain(true);

    const auto serverKicker = [rc, plan](const QStoredBarrier &ready) -> ExecutableItem {
        return rc->processTaskWithModifier([rc, plan, ready](Utils::Process &process) {
            process.setCommand(Utils::CommandLine{Utils::FilePath::fromString(plan.executable),
                                                  plan.arguments});
            // pyOCD 在 GBK 控制台打印 '❌' 会崩（P5 的坑）：server 子进程统一钉 UTF-8
            Utils::Environment env = Utils::Environment::systemEnvironment();
            env.set(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
            process.setEnvironment(env);
            QBarrier *barrier = ready.activeStorage();
            // 就绪判定与 DebugServerSupervisor 同一个函数：输出出现 "listening <port>"。
            // 整块 buffer 上匹配而不是逐行：MultiLine 模式下提示仍可能被切成两块。
            const auto onText = [barrier, buffer = std::make_shared<QString>()](
                                    const QString &chunk) {
                *buffer += chunk;
                if (Infra::parseListeningPort(*buffer) > 0)
                    barrier->advance();
                if (buffer->size() > 4096)
                    buffer->remove(0, buffer->size() - 256);
            };
            process.setTextChannelMode(Utils::Channel::Output, Utils::TextChannelMode::MultiLine);
            process.setTextChannelMode(Utils::Channel::Error, Utils::TextChannelMode::MultiLine);
            QObject::connect(&process, &Utils::Process::textOnStandardOutput, barrier, onText);
            QObject::connect(&process, &Utils::Process::textOnStandardError, barrier, onText);
            // 超时兜底照 BareMetal：没等到就绪提示也放行。J-Link 起 server 要 5~8 秒，
            // 各后端提示文案的差异交给这个兜底，不为每个后端维护一份提示词表。
            QObject::connect(&process, &Utils::Process::started, barrier,
                             [rc, barrier, timeoutMs = plan.readyTimeoutMs] {
                QTimer::singleShot(timeoutMs, barrier, [rc, barrier, timeoutMs] {
                    if (barrier->isRunning()) {
                        rc->postMessage(McuPack::Tr::tr("调试服务器 %1 秒内未报告就绪，仍继续启动调试器。")
                                            .arg(timeoutMs / 1000),
                                        Utils::ErrorMessageFormat);
                        barrier->advance();
                    }
                });
            });
        });
    };

    return {When(serverKicker, WorkflowPolicy::StopOnSuccessOrError)
            >> Do { Debugger::debuggerRecipe(rc, rp) }};
}

// RunWorkerFactory 按 runConfigId + runMode 匹配；没有 DEBUG_RUN_MODE 的工厂时
// F5 会落到 QtC 的桌面调试器上（elf "not executable"、desktop gdb 缺 Python）。
class McuDebugWorkerFactory : public ProjectExplorer::RunWorkerFactory
{
public:
    McuDebugWorkerFactory()
    {
        setId(Utils::Id::fromString(QStringLiteral("McuPack.DebugWorker")));
        addSupportedRunConfig(mcuRunConfigurationId());
        addSupportedRunMode(ProjectExplorer::Constants::DEBUG_RUN_MODE);
        addSupportForLocalRunConfigs();
        setRecipeProducer([](ProjectExplorer::RunControl *rc) { return mcuDebugRecipe(rc); });
    }
};

} // namespace

void registerRunWorkerFactories()
{
    // RunWorkerFactory 构造即自注册进 RunControl 的工厂表，保持实例存活即可
    static McuRunWorkerFactory theFactory;
    static McuDebugWorkerFactory theDebugFactory;
}

} // namespace McuPack::Internal
