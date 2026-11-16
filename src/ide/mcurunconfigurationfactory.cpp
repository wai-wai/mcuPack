// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcurunconfigurationfactory.h"

#include "mcurunconfiguration.h"
#include "debug_toolbar.h"

#include "executable_locator.h"
#include "debugserver/debug_server_supervisor.h"
#include "kit_setup/mcu_kit_setup.h"
#include "probe/probe_detector.h"
#include "setup_log.h"
#include "mcupacktr.h"
#include "debug_views.h"
#include "peripherals_panel.h"
#include "svd_cache.h"

#include <debugger/debuggerconstants.h>
#include <debugger/debuggerengine.h>
#include <debugger/debuggerruncontrol.h>
#include <debugger/enginemanager.h>

#include <coreplugin/icore.h>
#include <coreplugin/messagemanager.h>
#include <coreplugin/modemanager.h>
#include <utils/qtcsettings.h>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/buildsystem.h>
#include <projectexplorer/buildtargetinfo.h>
#include <projectexplorer/project.h>
#include <projectexplorer/projectexplorerconstants.h>
#include <projectexplorer/projectmanager.h>
#include <projectexplorer/runcontrol.h>
#include <projectexplorer/target.h>
#include <utils/environment.h>
#include <utils/filepath.h>
#include <utils/processenums.h>
#include <utils/qtcprocess.h>

#include <QtTaskTree/QBarrier>
#include <QtTaskTree/QTaskTree>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimer>

namespace McuPack::Internal {

// 断点自动武装脚本（gdb-py3 专用，随 commandsAfterConnect 以 python 单行注入）。
// 背景：pyOCD gdbserver 收到目标运行中的 Z1 断点包只登记进 pending 队列，真正
// 写 FPB 被推迟到下一次 halt/resume（flush）——全速运行期间新增的断点永远不
// 命中，直到人工暂停+继续（真机复现 + 源码证实，pyOCD 上游至今未修）。
// 更深一层：QtC 对 C++ 断点一律发 -break-insert -a -f（await 断点），这类断点
// 不出现在 gdb.breakpoints() Python 列表里、也不会随 resume 武装，只有符号
// 事件（load 的 breakpoint_re_set）才会落地——所以会话启动时已存在的断点能
// 命中，运行中新增的永远不命中。因此监视不能走 gdb.breakpoints()，只能轮询
// info breakpoints 的文本签名（运行中可用，await 断点以 tracepoint 类型出现）。
// 方案：发现「目标运行中」签名变化时 interrupt 停下（此刻 pyOCD flush FPB），
// 在停点把 await 断点的地址逐个落成真断点（gdb.Breakpoint，同步发 Z1 并写入
// FPB），再延迟继续。延迟继续是必须的：停点回调里立刻 continue & 会让 gdb
// 吞掉下一个 *stopped 应答（真机实测）。0.5s 内用户手动暂停的话仍会续跑，
// 属可接受边角。made 集合防止重复落地址；删除再重建同一地址的断点不重武装，
// 属已知边角。J-Link/OpenOCD 在 RSP 层直接写比较器，无此问题，只对 pyOCD 注入。
const char kBreakpointArmScript[] = R"MCUPACK(import gdb
import re
import threading

_TICK_MS = 300
_BP_LINE = re.compile(
    r"^\s*(\d+)\s+(tracepoint|breakpoint|hw-breakpoint)\s+(keep|del)\s+([yn])\s+(\S+)\s*(.*)")


class _BpArmWatcher(object):
    def __init__(self):
        self.seen = None
        self.armed = False
        self.made = set()
        gdb.events.stop.connect(self._on_stop)
        self._schedule()

    def _schedule(self):
        timer = threading.Timer(_TICK_MS / 1000.0, self._on_timer)
        timer.daemon = True
        timer.start()

    def _on_timer(self):
        # 线程安全桥接：这里只允许 gdb.post_event，不许直接调 gdb API
        try:
            gdb.post_event(self._tick)
        except Exception:
            return
        self._schedule()

    def _snapshot(self):
        # 运行中唯一可用的断点清单来源；返回(签名, await 断点地址列表)
        try:
            out = gdb.execute("info breakpoints", to_string=True)
        except Exception:
            return None, []
        sig = set()
        pending_addrs = []
        for line in out.splitlines():
            m = _BP_LINE.match(line)
            if not m:
                continue
            sig.add(m.group(0).strip())
            addr = m.group(5)
            # -break-insert -a 的 await 断点在 info breakpoints 里显示为
            # tracepoint 类型：没有地址落地、不发 Z1，需要停点落成真断点。
            # 真断点(breakpoint/hw-breakpoint)不碰，避免同一地址重复武装
            if m.group(2) == "tracepoint" and addr.lower().startswith("0x"):
                pending_addrs.append(addr)
        return sig, pending_addrs

    def _is_running(self):
        try:
            thr = gdb.selected_thread()
            return thr is not None and not thr.is_stopped()
        except Exception:
            return False

    def _tick(self):
        if self.armed:
            return
        sig, addrs = self._snapshot()
        if sig is None or self.seen is None or sig == self.seen or not self._is_running():
            self.seen = sig
            return
        self.seen = sig
        self.armed = True
        try:
            gdb.execute("interrupt")
        except Exception:
            self.armed = False

    def _on_stop(self, event):
        if not self.armed:
            return
        self.armed = False
        try:
            sig, addrs = self._snapshot()
            for addr in addrs:
                if addr in self.made:
                    continue
                self.made.add(addr)
                try:
                    gdb.Breakpoint("*" + addr, gdb.BP_BREAKPOINT)
                except Exception:
                    pass
            self.seen = sig
        except Exception:
            pass
        # 立刻 continue & 会吞掉下一个 *stopped 应答（真机实测），延迟续跑
        threading.Timer(0.5, self._delayed_continue).start()

    def _delayed_continue(self):
        try:
            gdb.post_event(self._do_continue)
        except Exception:
            pass

    def _do_continue(self):
        try:
            gdb.execute("continue &")
        except Exception:
            pass


try:
    _MCUPACK_BP_WATCHER
except NameError:
    _MCUPACK_BP_WATCHER = _BpArmWatcher()
)MCUPACK";

// 把脚本落盘到 <工程>/mcupack/bp_watch.py（SVD 缓存同一目录）。写失败返回空。
QString ensureBreakpointArmScript(const QString &projectDir)
{
    if (projectDir.isEmpty())
        return {};
    const QString path = QDir(projectDir).filePath(QStringLiteral("mcupack/bp_watch.py"));
    if (!QDir(QFileInfo(path).absolutePath()).mkpath(QStringLiteral(".")))
        return {};
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    if (file.write(kBreakpointArmScript) <= 0)
        return {};
    return path;
}

McuRunConfigurationFactory::McuRunConfigurationFactory()
{
    registerRunConfiguration<McuRunConfiguration>(mcuRunConfigurationId());

    // 生成的工程由 CMake 插件管理（CMakeLists.txt + CMakePresets.json），
    // 这里只是让工厂和该工程类型对上号；真正的过滤在 availableCreators 里按文件判。
    // 常量来源：cmakeprojectmanager/cmakeprojectconstants.h 的 CMAKE_PROJECT_ID。
    addSupportedProjectType(Utils::Id::fromString(QStringLiteral("CMakeProjectManager.CMakeProject")));

    // v2.59 M70-⑤-c：盯住每个 target 的 RC 列表变化（watchTargetForActiveRc），
    // 逐条 cleanupRunConfigurations：MCU 工程里清掉原生 CMake RC 与 stale RC
    // （用户拍板「不能用的直接不显示」），把活动 RC 钉到主应用（原生 RC 抢默认
    // 的坑：F5 跑原生 RC 会把 elf 当本地程序，秒退）。只对 MCU 工程动手，且只在
    // RC 列表变化时清理——用户此后手选谁都绝不干预。
    connect(ProjectExplorer::ProjectManager::instance(),
            &ProjectExplorer::ProjectManager::projectAdded, this,
            [this](ProjectExplorer::Project *project) { watchProject(project); });
    // 插件加载晚于会话（重启 QtC）：已打开的工程也要接管
    for (ProjectExplorer::Project *project : ProjectExplorer::ProjectManager::projects())
        watchProject(project);
}

void McuRunConfigurationFactory::watchProject(ProjectExplorer::Project *project)
{
    if (!project)
        return;
    // projectAdded 与启动循环可能对同一工程各来一次（生成流程的挂接回调也
    // 会再触发 projectAdded 类信号），lambda 不支持 UniqueConnection，打属性防重
    if (project->property("mcupackRcWatched").toBool())
        return;
    project->setProperty("mcupackRcWatched", true);
    connect(project, &ProjectExplorer::Project::addedTarget, this,
            [this](ProjectExplorer::Target *target) { watchTargetForActiveRc(target); });
    // v2.70 L4：RC 创建发生在连接建立之前——生成流程里 QtC 打开工程即建 RC，
    // postGenerate 才 attach；重启恢复同理。addedRunConfiguration 只覆盖
    // 「连接后新建」的 RC，一开局那批永远清不到（实测 stm32f103cc6t 多出
    // 3 条原生 CMake RC）。可靠入口 = 每次 CMake parse 完成后清一次：
    // parse 是 RC 批量创建的触发源，parse 完 RC 列表必然稳定。
    connect(project, &ProjectExplorer::Project::anyParsingFinished, this,
            [this, project](bool success) {
        if (!success)
            return;
        for (ProjectExplorer::Target *target : project->targets()) {
            for (ProjectExplorer::BuildConfiguration *bc : target->buildConfigurations()) {
                QTimer::singleShot(0, bc, [this, bc] { cleanupRunConfigurations(bc); });
            }
        }
    });
    // parse 可能已结束（attach 晚于 parse），立即兜底清一次 + 接管存量 target
    for (ProjectExplorer::Target *target : project->targets())
        watchTargetForActiveRc(target);
}

void McuRunConfigurationFactory::watchTargetForActiveRc(ProjectExplorer::Target *target)
{
    if (!target)
        return;
    if (target->property("mcupackRcWatched").toBool())
        return;
    target->setProperty("mcupackRcWatched", true);
    connect(target, &ProjectExplorer::Target::addedRunConfiguration, this,
            [this](ProjectExplorer::RunConfiguration *rc) {
        if (!rc)
            return;
        ProjectExplorer::BuildConfiguration *bc = rc->buildConfiguration();
        if (!bc || !bc->project())
            return;
        // 延迟一拍：addedRunConfiguration 是从 updateDefaultRunConfigurations 的
        // 调用栈里发出来的，当场改 RC 列表会重入 QtC 迭代（v2.39 删 BC 崩溃同类坑）
        QTimer::singleShot(0, bc, [this, bc] { cleanupRunConfigurations(bc); });
    });
    // target 的 BC 可能后建（presets 接管重建）：每个新 BC 到位后也清一轮
    connect(target, &ProjectExplorer::Target::addedBuildConfiguration, this,
            [this](ProjectExplorer::BuildConfiguration *bc) {
        if (!bc)
            return;
        QTimer::singleShot(0, bc, [this, bc] { cleanupRunConfigurations(bc); });
    });
    for (ProjectExplorer::BuildConfiguration *bc : target->buildConfigurations())
        QTimer::singleShot(0, bc, [this, bc] { cleanupRunConfigurations(bc); });
}

// v2.59 M70-⑤-c：MCU 工程的运行配置只留我们自己的（用户拍板「不能用的直接不显示」）：
// · 原生 CMake RC（QtC 给每个 target 自动建的那条）：把 elf 当本地程序跑，bare-metal
//   秒退，而 F5 默认恰好选中它（真机踩坑）；
// · 我们的 stale RC：buildKey 对不上当前有效集合（旧版本升级遗留，永远 "unavailable"）。
// 有效集合：多 target = app_a/boot/app_b；单 target = 工程名。清完把活动 RC 钉到
// 主应用；活动 RC 已是我们自己的则尊重现状（含用户手选的 boot/app_b）。
// 非 MCU 工程一根手指都不动。
void McuRunConfigurationFactory::cleanupRunConfigurations(ProjectExplorer::BuildConfiguration *bc)
{
    const ProjectExplorer::Project *project = bc->project();
    if (!project)
        return;
    const Utils::FilePath json = project->projectDirectory()
                                     .pathAppended(QStringLiteral("mcupack/mcu_project.json"));
    if (!json.exists())
        return;
    const App::McuProject data = App::McuProject::read(json.toFSPathString());
    if (!data.valid)
        return;
    const QString mainKey = QDir(project->projectDirectory().toFSPathString())
                                    .exists(QStringLiteral("ld/boot.ld"))
                                ? QStringLiteral("app_a")
                                : data.projectName;
    QStringList validKeys{mainKey};
    if (mainKey == QLatin1String("app_a"))
        validKeys << QStringLiteral("boot") << QStringLiteral("app_b");

    QList<ProjectExplorer::RunConfiguration *> doomed;
    ProjectExplorer::RunConfiguration *mainRc = nullptr;
    const QList<ProjectExplorer::RunConfiguration *> rcs = bc->runConfigurations();
    for (ProjectExplorer::RunConfiguration *rc : rcs) {
        if (rc->id() == mcuRunConfigurationId() && validKeys.contains(rc->buildKey())) {
            if (rc->buildKey() == mainKey)
                mainRc = rc;
        } else {
            doomed << rc;
        }
    }
    for (ProjectExplorer::RunConfiguration *rc : doomed)
        bc->removeRunConfiguration(rc);
    if (!doomed.isEmpty()) {
        SetupLog::write(QStringLiteral("[rc] 清掉 %1 条不可用运行配置（主应用=%2）")
                            .arg(doomed.size())
                            .arg(mainKey));
    }
    const ProjectExplorer::RunConfiguration *active = bc->activeRunConfiguration();
    const bool activeIsOurs = active && active->id() == mcuRunConfigurationId();
    if (mainRc && (!activeIsOurs || !m_defaultPinned)) {
        bc->setActiveRunConfiguration(mainRc);
        m_defaultPinned = true;
    }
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

    // QtC 的 updateDefaultRunConfigurations 会在解析数据就绪前跑：那一刻"已存在
    // RC"匹配列表恒为空，每个 creator 都会被再建一个（名字顺延"MCU Pack 调试N"，
    // 且顺延即 Customized=true，QtC 永不自动清理 → 每个会话累积一个）。解析完成
    // 后它还会再跑一次，那次才负责真正的新建与匹配。
    if (!bc->buildSystem() || !bc->buildSystem()->hasParsingData())
        return infos;

    App::McuProject data = App::McuProject::read(json.toFSPathString());
    if (!data.valid)
        return infos;   // 文件在但读不出来：宁可不出配置，也别出一个点不动的

    // v2.59 M70-⑤-c：每个可执行镜像一套运行配置。F5 默认调主应用（app_a，
    // 输出名=工程名）；boot / app_b 走 Run 工具栏下拉切换（QtC 原生惯例，
    // CMake 工程每个 target 一套 RC 就是这么用的）。
    // buildKey 必须 = CMake target 名：QtC 按它关联构建产物（BuildTargetInfo），
    // 对不上 target 的 RC 会被标 "unavailable"（真机踩过：buildKey=工程名 →
    // 三个 target 里没有叫工程名的 → 主应用 RC 灰掉）。app_a 的产物名虽是
    // 工程名（A1），但 file-api artifacts 报的就是 OUTPUT_NAME 后的真实路径
    // （stmfze555555.elf），BuildTargetInfo 直接命中；退化定位名在 RC 侧做
    // app_a→工程名映射。旧会话遗留的 buildKey=工程名 RC 会变 stale，删掉即可。
    const auto makeInfo = [this, &bc](const QString &buildKey, const QString &displayName) {
        ProjectExplorer::RunConfigurationCreationInfo info;
        info.factory = this;
        info.buildKey = buildKey;
        info.displayName = displayName;
        info.projectFilePath = bc->project()->projectFilePath();
        info.creationMode = ProjectExplorer::RunConfigurationCreationInfo::AlwaysCreate;
        return info;
    };
    if (QDir(bc->project()->projectDirectory().toFSPathString())
            .exists(QStringLiteral("ld/boot.ld"))) {
        infos.append(makeInfo(QStringLiteral("app_a"), tr("MCU Pack 调试（主应用）")));
        infos.append(makeInfo(QStringLiteral("boot"), tr("MCU Pack 调试（boot）")));
        infos.append(makeInfo(QStringLiteral("app_b"), tr("MCU Pack 调试（app_b）")));
    } else {
        infos.append(makeInfo(data.projectName, tr("MCU Pack 调试")));
    }
    return infos;
}

} // namespace McuPack::Internal

namespace McuPack::Internal {

// v2.59 M70-⑤-a：分区工程调试 app 镜像的软启动 gdb 命令。
// 根因（真机复现）：monitor reset 后 PC 从 boot 向量起跑，板上的 boot 按参数区
// 旧表跳去别的槽——F5 的 main 断点在当前调试镜像的槽里，永远等不到（线程一直
// "正在运行"）。复位停住后把 SP/PC 从 __MCUPACK_ACTIVE_BASE 指向的向量表直接
// 拨进 app：此时芯片是干净复位态（时钟没人动过），app 的 SystemInit 自己重配，
// 等价"干净上电进 app"，不依赖 boot/参数区。anchor=BOOT（调试的就是 boot 本身）
// 或非分区工程返回空，保持原有复位序列。
QString anchorSoftStart(const QString &ldPath);

// ld 文件按 RC 的 buildKey（调试目标）选：多 target 工程三套 RC 各调各的
// 镜像——boot → ld/boot.ld（anchor=BOOT，anchorSoftStart 返回空，复位直达
// boot 本身）；app_a（主应用）/app_b → 各自的 ld。单 target 工程按留档的
// ld.script（active 镜像自己的 ld）。
// 注意 mcu_project.json 的 ld.script 在多 target 下指向 boot.ld，读它会误判
// 成"调试 boot"而漏掉软启动——所以多 target 必须走 ld 文件直选分支。
QString softStartCommands(const QString &projectDir, const QString &buildKey)
{
    if (projectDir.isEmpty())
        return {};
    QDir dir(projectDir);
    if (dir.exists(QStringLiteral("ld/boot.ld"))) {
        const QString ldName = buildKey == QLatin1String("boot")   ? QStringLiteral("boot.ld")
                               : buildKey == QLatin1String("app_b") ? QStringLiteral("app_b.ld")
                                                                    : QStringLiteral("app_a.ld");
        return anchorSoftStart(dir.filePath(QStringLiteral("ld/") + ldName));
    }
    QFile meta(dir.filePath(QStringLiteral("mcupack/mcu_project.json")));
    if (!meta.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject root = QJsonDocument::fromJson(meta.readAll()).object();
    const QString script = root.value(QStringLiteral("ld"))
                               .toObject()
                               .value(QStringLiteral("script"))
                               .toString();
    if (script.isEmpty())
        return {};
    return anchorSoftStart(dir.filePath(script));
}

QString anchorSoftStart(const QString &ldPath)
{
    QFile ldFile(ldPath);
    if (!ldFile.open(QIODevice::ReadOnly))
        return {};
    const QString ld = QString::fromUtf8(ldFile.readAll());
    const QRegularExpression re(
        QStringLiteral("__MCUPACK_ACTIVE_BASE\\s*=\\s*__(\\w+)_BASE"));
    const QRegularExpressionMatch m = re.match(ld);
    if (!m.hasMatch() || m.captured(1).compare(QLatin1String("BOOT"), Qt::CaseInsensitive) == 0)
        return {};
    // 生成代码里 __MCUPACK_ACTIVE_BASE 是 extern uint32_t 对象（system_clock.c
    // 的 VTOR 用 & 取址，链接脚本符号"非变量"）——gdb 里写符号名取到的是"内容"
    // （恰为向量表第 0 字 = 初始 SP），必须先 &sym 取地址再解引用；否则双重
    // 解引用读到 RAM 末尾外（真机复现：Cannot access memory at 0x20010000），
    // 注入静默失效，板子经 boot 旧表跑去别的槽——app_a"能进 main"只是表恰
    // 好指向它的假象，app_b 一戳就穿（真机复现 + gdb 逐符号验证）。
    // $base 为 gdb convenience 变量，+4 即字节步进（无指针缩放）。
    return QStringLiteral("set $base = (unsigned int)&__MCUPACK_ACTIVE_BASE\n"
                          "set $sp = *(unsigned int *)$base\n"
                          "set $pc = *(unsigned int *)($base + 4)\n");
}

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

    // v2.68（评审 A3 / P1）：F5 是调试会话，必然停在 main 断点；旧实现静默忽略工程里
    // 的「下载后 = 复位运行（纯烧录）」，用户以为在烧录、实际进了调试（设置项说谎）。
    // 真接线要动 gdb 的 breakOnMain / resume 语义，而三后端在断连时是否真 resume 还没
    // 真机验收（与 §6.6.13 的 A2 留项同源）。本版先让冲突显性化，不留"点了没用"。
    if (data.debug.runAfterFlash)
        return rc->errorTask(McuPack::Tr::tr(
            "调试：工程里「下载后」选的是「复位运行（纯烧录）」，与 F5 调试会话冲突。"
            "请在 Run 页改回「停在 main 断点（调试）」；纯烧录请用工具菜单或 "
            "mcupack_debug --run 命令行。"));

    // 产物路径与 debugCommandLine() 同一套口径：BuildTargetInfo 优先，退化按名字找。
    // 退化名：boot/app_b 直接用 buildKey（=产物基名）；主应用 buildKey=app_a
    // 但产物名=工程名（A1，BuildTargetInfo 命中时用不到退化名）
    const QString bk = mcuRc->buildKey();
    const QString exeName = (bk.isEmpty() || bk == QLatin1String("app_a"))
                                ? data.projectName
                                : bk;
    const ProjectExplorer::BuildConfiguration *bc = mcuRc->buildConfiguration();
    const App::ExecutableLocation loc = App::locateExecutable(
        bc ? bc->buildDirectory().toFSPathString() : QString(),
        exeName,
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
    request.probeKind = data.debug.probeKind;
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
    // F5 语义 = 调试当前构建（对齐 Keil/CubeIDE）：先把 elf 烧进 flash（gdb load，
    // flash 算法由 server 提供），再按后端方言复位停住（J-Link 的 monitor reset
    // 只认数字延时，"halt" 会被拒 → 目标不复位 → main 断点等不到、停在任意旧位置）。
    // 真机验证过时序：QtC 先插断点后跑本串命令，load 后 gdb 会重插断点，main 照停。
    // 之后的 DWT 三条是运行时间测量（Cortex-M3 内核外设，不在 SVD 里）：
    // TRCENA → 清零 → CYCCNTENA，纯 gdb 内存写、各后端通用。continue 后计数器从 0
    // 起走，两次停点的差值 / SystemCoreClock = 实测耗时（真机验证 CYCCNT 正常走）。
    // "mem inaccessible-by-default off" 必须在任意外设访问前跑：pyOCD 提供给 gdb
    // 的内存映射只有 Flash/RAM（PDSC 不声明外设总线区），gdb 拿到映射后默认拒读
    // 未列出地址（真机复现 "Cannot access memory at 0x40020000"，连 SCB 都拒），
    // 外设观察面板/独立窗口因此永远 "—"。关闭后读请求直达 gdbserver，真机解锁。
    // 擦除方式（Keil Utilities→Flash Download 对标）：sector=按扇区（gdb load 自带），
    // chip=全芯片。J-Link/OpenOCD 在 gdb 会话里发 monitor 方言命令；pyOCD 的
    // gdbserver 没有 erase monitor 命令，在 server 起来之前先跑 pyocd erase --chip。
    const bool chipErase =
        data.debug.eraseMode.compare(QLatin1String("chip"), Qt::CaseInsensitive) == 0;
    // pyOCD 全芯片擦除：plan.executable 就是 pyocd.exe（gdbserver 是它的子命令）。
    // 向导没存 probeSerial（老工程）时先扫一遍探针兜底：无 uid 的 pyocd erase
    // 会打印探针表，冻结版 0.46 在 GBK 控制台打尾部 ✖ 直接崩 —— 带 uid 才稳。
    QStringList pyocdEraseArgs;
    if (chipErase && request.backend == Infra::DebugBackend::PyOcd) {
        QString eraseUid = request.probeUid;
        if (eraseUid.isEmpty()) {
            // pyocd.exe 在 <toolRoot>/sdk/pyocd/，上溯两级到 toolRoot
            const QString pyocdToolRoot =
                QFileInfo(plan.executable).absolutePath() + QStringLiteral("/../..");
            Infra::ProbeDetector detector(Infra::ProbeDetector::defaultBackends(pyocdToolRoot));
            for (const Infra::ProbeScanResult &r : detector.scanAll()) {
                if (!r.ok)
                    continue;
                for (const Infra::ProbeInfo &p : r.probes) {
                    if (p.kind == Infra::ProbeKind::PyOcd && !p.uniqueId.isEmpty()) {
                        eraseUid = p.uniqueId;
                        break;
                    }
                }
                if (!eraseUid.isEmpty())
                    break;
            }
            if (eraseUid.isEmpty())
                rc->postMessage(McuPack::Tr::tr(
                                    "未找到 pyOCD 探针序列号，全芯片擦除回退为区域擦除"),
                                Utils::LogMessageFormat);
        }
        if (!eraseUid.isEmpty()) {
            pyocdEraseArgs = Infra::buildPyocdEraseArguments(request.targetName,
                                                             request.packPath, eraseUid);
        }
    }
    // v2.68（评审 A3）：前缀交给 infra 纯函数拼——工程的超时 / 复位类型 / 擦除 /
    // 校验全部接线；默认参数下逐字节等价于 v2.67 的硬编码串（回归基线见
    // test_debugserver::f5ConnectCommandsHonourProjectSettings）。join 后末尾不带
    // 换行，与旧串一致：下面的软启动 / DWT 段会自己补 '\n'。
    Infra::F5ConnectOptions connectOpts;
    connectOpts.timeoutSec = data.debug.timeoutSec;
    connectOpts.backend = request.backend;
    connectOpts.resetType = data.debug.resetType;
    connectOpts.eraseMode = data.debug.eraseMode;
    connectOpts.deviceName = data.deviceName;
    connectOpts.flashVerify = data.debug.flashVerify;
    QString afterConnect =
        Infra::buildF5ConnectCommands(connectOpts).join(QLatin1Char('\n'));
    // v2.59：分区工程调试 app 镜像 → 复位停住后软启动进 app（SP/PC 拨向量表），
    // 绕开板上 boot 的旧参数表；ld 按 RC 调试目标选（boot 不软启动），见
    // softStartCommands 注释
    const QString projectDirForSoftStart =
        rc->target() && rc->target()->project()
            ? rc->target()->project()->projectDirectory().toFSPathString()
            : QString();
    const QString softStart = softStartCommands(projectDirForSoftStart, mcuRc->buildKey());
    // 诊断一行：postMessage 必须等 RunControl 起来才有听众——创建期发的整行
    // 会被丢弃（真机实测输出窗看不到），延迟 3 秒等会话起完再发；会话中途
    // 结束时 rc 已析构，singleShot 以 rc 为接收者自动失效。
    const QString diagLine =
        McuPack::Tr::tr("调试目标 buildKey=%1，镜像=%2，软启动=%3")
            .arg(bk.isEmpty() ? QStringLiteral("<空>") : bk, loc.path,
                 softStart.isEmpty() ? McuPack::Tr::tr("不注入（复位直达）")
                                     : McuPack::Tr::tr("注入 SP/PC"));
    QTimer::singleShot(3000, rc, [rc, diagLine] { rc->postMessage(diagLine, Utils::LogMessageFormat); });
    if (!softStart.isEmpty())
        afterConnect += QLatin1Char('\n') + softStart;
    afterConnect += QStringLiteral("\nset {unsigned int}0xE000EDFC = 0x01000000"
                         "\nset {unsigned int}0xE0001004 = 0"
                         "\nset {unsigned int}0xE0001000 = 1");
    // pyOCD 运行中下断点不生效的修复：给 gdb 注入看门脚本（commandsAfterConnect
    // 按 \n 逐行执行，Python 必须单行）。只对 pyOCD 注入——J-Link/OpenOCD 在
    // RSP 层直接写 FPB 比较器，运行中 Z1 立即生效。脚本落盘失败只发提示，
    // 不挡调试主线（行为退化为修复前的 pyOCD：断点等下次暂停才生效）。
    if (request.backend == Infra::DebugBackend::PyOcd) {
        const QString projectDir =
            rc->target() && rc->target()->project()
                ? rc->target()->project()->projectDirectory().toFSPathString()
                : QString();
        const QString bpWatchPath = ensureBreakpointArmScript(projectDir);
        // v2.70 评审 A7：路径不再内插进 Python 字面量（O'Brien / 反斜杠 / 换行会断句），
        // 走 infra 的十六进制字面量；顺带补存在性校验，落盘后文件被外部删掉也要有提示。
        if (!bpWatchPath.isEmpty() && QFileInfo::exists(bpWatchPath)) {
            // 必须显式 encoding='utf-8'：脚本含中文注释，Windows 默认 GBK
            // 打开直接 UnicodeDecodeError，watcher 静默失效（真机踩过）
            afterConnect += QLatin1Char('\n')
                            + Infra::buildGdbPythonScriptCommand(bpWatchPath);
        } else {
            rc->postMessage(McuPack::Tr::tr("断点即时生效脚本（pyOCD 运行中下断点）落盘或存在性校验失败，"
                                            "运行中新增断点要等下次暂停才会武装"),
                            Utils::LogMessageFormat);
        }
    }
    rp.setCommandsAfterConnect(afterConnect);
    rc->postMessage(McuPack::Tr::tr("运行时间测量已开启：观察窗口加 *(unsigned int*)0xE0001004，"
                                    "两次停点差值 ÷ SystemCoreClock = 秒"),
                    Utils::LogMessageFormat);
    rp.setUseExtendedRemote(true);
    rp.setUseContinueInsteadOfRun(true);
    rp.setBreakOnMain(true);
    // 全速运行后「暂停」能停的关键：QtC 的 interruptInferior 只在 target-async
    // 打开时走 -exec-interrupt（gdb 向 gdbserver 发 \x03，JLink/pyOCD 都会停住
    // 目标）；否则 Windows 上改走按 PID 发信号，远程会话 inferiorPid 为 0，
    // 停止必然失败——「全速后停不下来」的根因（默认值恰好是 false）
    rp.setUseTargetAsync(true);

    // 外设寄存器视图（Keil Peripherals 对标）：SVD 从 pack 抽到工程缓存后交给
    // Debugger 引擎（gdb Python 解析，会话启动时读文件，所以必须先落盘）。
    // 拿不到只发警告——外设树缺位不影响断点/单步这条主线。
    if (!data.svdPath.isEmpty()) {
        QString svdError;
        const QString projectDir =
            rc->target()->project()->projectDirectory().toFSPathString();
        const QString svd = App::extractSvdToCache(data.devicePackPath, data.svdPath,
                                                   projectDir, &svdError);
        if (!svd.isEmpty()) {
            // 原始 SVD 即"按外设分组"（GPIOA/GPIOB/…各一组，derivedFrom 组由 QtC
            // 解析器整表继承父外设并换基址），每组寄存器少，停点刷新不卡
            rp.setPeripheralDescriptionFile(Utils::FilePath::fromString(svd));
            rc->postMessage(McuPack::Tr::tr("外设寄存器视图：SVD 已就绪（%1）。"
                                            "工具条「外设」开关可显隐浮动外设面板；"
                                            "内置 Peripheral Registers 面板仍可"
                                            "右键 → View Groups 选择外设").arg(svd),
                            Utils::LogMessageFormat);
            if (!Ide::createPeripheralsPanel(rc, svd))
                rc->postMessage(McuPack::Tr::tr("浮动外设面板解析 SVD 失败，"
                                                "内置 Peripheral Registers 不受影响"),
                                Utils::LogMessageFormat);
        } else if (!svdError.isEmpty()) {
            rc->postMessage(McuPack::Tr::tr("外设寄存器视图不可用（不影响调试）：%1")
                                .arg(svdError),
                            Utils::LogMessageFormat);
        }
    }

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

    // 自制调试视图（局部变量/观察/寄存器/堆栈）+ 工具条。定时器挂 rc，
    // 会话结束随之销毁；这里只负责发起，别掺进任务树时序。
    // cpu 用于寄存器视图选清单（cortex-m4 追加 FPU 寄存器）
    Ide::createDebugViews(rc, data.cpu);
    Ide::createDebugFloatingToolbar(rc);

    // pyOCD 全芯片擦除的预擦除任务：gdbserver 没有 erase monitor 命令，在 server
    // 起来之前独立跑一次 pyocd erase --chip。失败即停：flash 内容未知，继续只会
    // 烧进去一份自己都不知道落在哪的镜像。
    const auto makePyocdEraseTask = [rc, exe = plan.executable,
                                     args = pyocdEraseArgs]() -> ExecutableItem {
        return rc->processTaskWithModifier([rc, exe, args](Utils::Process &process) {
            rc->postMessage(McuPack::Tr::tr("全芯片擦除（pyocd erase --chip）进行中…"),
                            Utils::LogMessageFormat);
            process.setCommand(Utils::CommandLine{Utils::FilePath::fromString(exe), args});
            // pyOCD 在 GBK 控制台打印 '❌' 会崩：与 gdbserver 子进程同一纪律，钉 UTF-8
            Utils::Environment env = Utils::Environment::systemEnvironment();
            env.set(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
            process.setEnvironment(env);
        });
    };

    if (!pyocdEraseArgs.isEmpty()) {
        return {makePyocdEraseTask(), When(serverKicker, WorkflowPolicy::StopOnSuccessOrError)
                >> Do { Debugger::debuggerRecipe(rc, rp) }};
    }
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
