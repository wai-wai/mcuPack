// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcurunconfigurationfactory.h"

#include "mcurunconfiguration.h"
#include "mcurundebugrecipe.h"
#include "breakpoint_armer.h"
#include "debug_toolbar.h"

#include "executable_locator.h"
#include "debugserver/debug_server_supervisor.h"
#include "mcu_project_file.h"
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

#include <cmakeprojectmanager/cmakeprojectconstants.h>
#include <coreplugin/icore.h>
#include <coreplugin/messagemanager.h>
#include <coreplugin/modemanager.h>
#include <utils/qtcsettings.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>

#include <algorithm>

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

namespace {

// 多目标工程（有 BOOT 且有 App）的构建/运行事实源：优先 mcu_project.json 的
// layout 段（分区类型与数量），老工程回退 ld/boot.* 存在性；链接脚本后缀按
// 实盘文件/方言推导（Gcc=.ld / AC6=.sct / IAR=.icf）。
// 2026-12-24 用户定盘：Boot+App+Param 也有 boot/app_a 两个目标；只认
// ld/boot.ld 会让 AC6/IAR 分区工程的 boot/app 在构建/运行处直接消失。
struct MultiTargetFacts {
    bool multi = false;
    QStringList keys;        // CMake target 名，首项为主应用（app_a）
    QString bootTarget;      // boot / boot_a / boot_b
    QString ldExt;           // .ld / .sct / .icf

    QString ldNameFor(const QString &buildKey) const
    {
        if (!multi)
            return QString();
        const QString stem = keys.contains(buildKey) ? buildKey : bootTarget;
        return stem.isEmpty() ? QString() : stem + ldExt;
    }
};

QString detectLdExt(const QString &projectDir, const QString &toolchainKind)
{
    const QDir ldDir(projectDir + QStringLiteral("/ld"));
    for (const char *stem : {"boot", "boot_a", "app_a"}) {
        const QStringList names = ldDir.entryList(
            {QString::fromLatin1(stem) + QStringLiteral(".*")}, QDir::Files);
        if (!names.isEmpty()) {
            const int dot = names.first().lastIndexOf(QLatin1Char('.'));
            if (dot > 0)
                return names.first().mid(dot);
        }
    }
    if (toolchainKind == QLatin1String("ac6") || toolchainKind == QLatin1String("clang"))
        return QStringLiteral(".sct");
    if (toolchainKind == QLatin1String("iar"))
        return QStringLiteral(".icf");
    return QStringLiteral(".ld");
}

MultiTargetFacts readMultiTargetFacts(const QString &projectDir, const QJsonObject &root)
{
    MultiTargetFacts out;
    const QJsonObject layout = root.value(QStringLiteral("layout")).toObject();
    const QJsonObject toolchain = root.value(QStringLiteral("toolchain")).toObject();
    out.ldExt = detectLdExt(projectDir, toolchain.value(QStringLiteral("kind")).toString());

    QVector<QPair<quint32, QString>> boots;
    QVector<QPair<quint32, QString>> apps;
    for (const QJsonValue &v : layout.value(QStringLiteral("partitions")).toArray()) {
        const QJsonObject p = v.toObject();
        const QString kind = p.value(QStringLiteral("kind")).toString();
        const quint32 start = quint32(p.value(QStringLiteral("start")).toVariant().toULongLong());
        if (kind == QLatin1String("boot"))
            boots << qMakePair(start, QString());
        else if (kind == QLatin1String("app"))
            apps << qMakePair(start, QString());
    }
    auto byStart = [](const auto &a, const auto &b) { return a.first < b.first; };
    std::stable_sort(boots.begin(), boots.end(), byStart);
    std::stable_sort(apps.begin(), apps.end(), byStart);

    for (int i = 0; i < boots.size(); ++i) {
        const QString name = boots.size() == 1
                                 ? QStringLiteral("boot")
                                 : QStringLiteral("boot_%1").arg(QLatin1Char('a' + i));
        out.keys << name;
        out.bootTarget = name;
    }
    for (int i = 0; i < apps.size(); ++i)
        out.keys << QStringLiteral("app_%1").arg(QLatin1Char('a' + i));
    out.multi = !boots.isEmpty() && !apps.isEmpty();
    if (out.multi) {
        // 主应用排第一（与 cleanupRunConfigurations 的 mainKey 同口径）
        QStringList ordered;
        for (const QString &k : out.keys)
            if (k.startsWith(QLatin1String("app_")))
                ordered << k;
        for (const QString &k : out.keys)
            if (!k.startsWith(QLatin1String("app_")))
                ordered << k;
        out.keys = ordered;
        return out;
    }

    // 老工程没有 layout 段：ld/boot.* 存在即多目标（兼容 boot_a/boot_b 命名）
    QDir ldDir(projectDir + QStringLiteral("/ld"));
    const QString bootStem = ldDir.exists(QStringLiteral("boot") + out.ldExt)
                                 ? QStringLiteral("boot")
                                 : QString();
    if (bootStem.isEmpty()) {
        for (const char *b : {"boot_a", "boot_b"}) {
            if (ldDir.exists(QString::fromLatin1(b) + out.ldExt)) {
                out.bootTarget = QString::fromLatin1(b);
                out.keys << out.bootTarget;
            }
        }
    } else {
        out.bootTarget = bootStem;
        out.keys << bootStem;
    }
    const bool hasBoot = !out.keys.isEmpty();
    const bool hasApp = ldDir.exists(QStringLiteral("app_a") + out.ldExt)
                        || ldDir.exists(QStringLiteral("app_b") + out.ldExt);
    if (hasBoot && hasApp) {
        for (const char *a : {"app_a", "app_b"}) {
            if (ldDir.exists(QString::fromLatin1(a) + out.ldExt))
                out.keys << QString::fromLatin1(a);
        }
        out.multi = true;
    }
    if (out.multi) {
        QStringList ordered;
        for (const QString &k : out.keys)
            if (k.startsWith(QLatin1String("app_")))
                ordered << k;
        for (const QString &k : out.keys)
            if (!k.startsWith(QLatin1String("app_")))
                ordered << k;
        out.keys = ordered;
    }
    return out;
}

QJsonObject readProjectJsonRoot(const QString &jsonPath)
{
    QFile f(jsonPath);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QString displayNameForTargetKey(const QString &key)
{
    if (key == QLatin1String("app_a"))
        return McuPack::Tr::tr("MCU Pack 调试（主应用）");
    if (key.startsWith(QLatin1String("boot")))
        return McuPack::Tr::tr("MCU Pack 调试（boot）");
    return McuPack::Tr::tr("MCU Pack 调试（%1）").arg(key);
}

} // namespace

// 断点自动武装脚本：v2.108 M2/A7 移入资源文件 :/mcupack/bp_watch.py
// （背景与职责分工的完整说明见该 py 文件头部注释；脚本本体有 Python 单测
// tests/test_bp_watch.py，用假 gdb 桩驱动 stop hook 与 await 断点解析）。

// 把脚本落盘到 <工程>/mcupack/bp_watch.py（SVD 缓存同一目录）。写失败返回空。
QString ensureBreakpointArmScript(const QString &projectDir)
{
    if (projectDir.isEmpty())
        return {};
    const QString path = QDir(projectDir).filePath(QStringLiteral("mcupack/bp_watch.py"));
    if (!QDir(QFileInfo(path).absolutePath()).mkpath(QStringLiteral(".")))
        return {};
    QFile res(QStringLiteral(":/mcupack/bp_watch.py"));
    if (!res.open(QIODevice::ReadOnly))
        return {};
    const QByteArray script = res.readAll();
    if (script.isEmpty())
        return {};
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    if (file.write(script) <= 0)
        return {};
    return path;
}

McuRunConfigurationFactory::McuRunConfigurationFactory()
{
    registerRunConfiguration<McuRunConfiguration>(mcuRunConfigurationId());

    // 生成的工程由 CMake 插件管理（CMakeLists.txt + CMakePresets.json），
    // 这里只是让工厂和该工程类型对上号；真正的过滤在 availableCreators 里按文件判。
    // 常量来源：cmakeprojectmanager/cmakeprojectconstants.h 的 CMAKE_PROJECT_ID。
    addSupportedProjectType(Utils::Id(CMakeProjectManager::Constants::CMAKE_PROJECT_ID));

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
    ProjectExplorer::Project *project = bc->project();
    if (!project)
        return;
    const Utils::FilePath json = project->projectDirectory()
                                     .pathAppended(QLatin1String(McuPack::App::kMcuProjectJsonRelPath));
    if (!json.exists())
        return;
    const App::McuProject data = App::McuProject::read(json.toFSPathString());
    if (!data.valid)
        return;
    const MultiTargetFacts facts = readMultiTargetFacts(
        project->projectDirectory().toFSPathString(),
        readProjectJsonRoot(json.toFSPathString()));
    const QString mainKey = facts.multi ? facts.keys.first() : data.projectName;
    QStringList validKeys{mainKey};
    if (facts.multi)
        for (const QString &k : facts.keys.mid(1))
            validKeys << k;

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
        SetupLog::write(Tr::tr("[rc] 清掉 %1 条不可用运行配置（主应用=%2）")
                            .arg(doomed.size())
                            .arg(mainKey));
    }
    const ProjectExplorer::RunConfiguration *active = bc->activeRunConfiguration();
    const bool activeIsOurs = active && active->id() == mcuRunConfigurationId();
    // R-P2：首钉标志按工程区分（旧实现是工厂级 bool，第一个工程钉过后，后续
    // 工程的首轮清理不再强制拨回主应用——QtC 对新工程默认指派的活动 RC 可能
    // 不是主应用，F5 默认就调错镜像）。挂在 Project 动态属性上，随工程析构失效。
    const bool alreadyPinned = project->property("mcupackDefaultPinned").toBool();
    if (mainRc && (!activeIsOurs || !alreadyPinned)) {
        bc->setActiveRunConfiguration(mainRc);
        project->setProperty("mcupackDefaultPinned", true);
    }
}

QList<ProjectExplorer::RunConfigurationCreationInfo>
McuRunConfigurationFactory::availableCreators(ProjectExplorer::BuildConfiguration *bc) const
{
    QList<ProjectExplorer::RunConfigurationCreationInfo> infos;
    if (!bc || !bc->project())
        return infos;

    const Utils::FilePath json = bc->project()->projectDirectory()
                                     .pathAppended(QLatin1String(McuPack::App::kMcuProjectJsonRelPath));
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
    const MultiTargetFacts facts = readMultiTargetFacts(
        bc->project()->projectDirectory().toFSPathString(),
        readProjectJsonRoot(json.toFSPathString()));
    if (facts.multi) {
        for (const QString &key : facts.keys)
            infos.append(makeInfo(key, displayNameForTargetKey(key)));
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
    QFile meta(dir.filePath(QLatin1String(McuPack::App::kMcuProjectJsonRelPath)));
    if (!meta.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject root = QJsonDocument::fromJson(meta.readAll()).object();
    const MultiTargetFacts facts = readMultiTargetFacts(projectDir, root);
    if (facts.multi) {
        const QString ldName = facts.ldNameFor(buildKey);
        return ldName.isEmpty() ? QString()
                                : anchorSoftStart(dir.filePath(QStringLiteral("ld/") + ldName));
    }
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

    // v2.68（评审 A3）：F5 遇「复位运行」旧版给显式冲突指引（errorTask）；v2.114：新增「仅连接」第三态（合法 F5 会话）。
    // v2.163（§6.6.22）：复位运行真接线——pyOCD（v2.159 真机）/ J-Link（v2.48 基线）resume 成立。
    // v2.164（§6.6.23）：OpenOCD 放开——CLI 真机探针验得 gdbserver 断连即 resume（EXIT=0 + COM8 tick 连续），
    // 判定表「断连即 resume」分支命中，三后端 F5 复位运行语义统一（OpenOCD 复位段走复位停住，见 recipe）。
    const bool attachOnly = data.debug.startMode == QLatin1String("attach");
    const bool runMode = attachOnly ? false
                         : data.debug.startMode.isEmpty()
                             ? data.debug.runAfterFlash
                             : data.debug.startMode == QLatin1String("run");
    const Infra::DebugBackend backend = Infra::debugBackendFromName(data.debug.backend);

    // B1-3：起飞前准备（产物定位/gdb 解析/server plan/探针匹配）收进 helper
    const F5DebugLaunch launch = makeF5DebugLaunch(rc, data, mcuRc);
    if (!launch.error.isEmpty())
        return rc->errorTask(launch.error);

    // 老 kit 可能还挂着不带 Python 的 gdb.exe：F5 起飞前就地修到 gdb-py3，
    // 必须在 fromRunControl 读 Debugger aspect 之前完成。
    McuKitSetup::healDebuggerAspect(mcuRc->target() ? mcuRc->target()->kit() : nullptr,
                                    launch.gdb);

    // gdb 可执行文件从 kit 的 Debugger aspect 来（ensureArmKit 注册的
    // McuPack arm-none-eabi-gdb），fromRunControl 负责带上
    Debugger::DebuggerRunParameters rp = Debugger::DebuggerRunParameters::fromRunControl(rc);
    rp.setStartMode(Debugger::AttachToRemoteServer);
    rp.setRemoteChannel(QStringLiteral("localhost:%1").arg(launch.plan.gdbPort));
    rp.setSymbolFile(Utils::FilePath::fromString(launch.exe.path));
    rp.setInferiorExecutable(Utils::FilePath::fromString(launch.exe.path));
    rp.setDisplayName(McuPack::Tr::tr("MCU Debug (%1)").arg(data.deviceName));
    // 擦除方式（Keil Utilities→Flash Download 对标）：sector=按扇区（gdb load 自带），
    // chip=全芯片。J-Link/OpenOCD 在 gdb 会话里发 monitor 方言命令；pyOCD 的
    // gdbserver 没有 erase monitor 命令，在 server 起来之前先跑 pyocd erase --chip。
    const bool chipErase =
        data.debug.eraseMode.compare(QLatin1String("chip"), Qt::CaseInsensitive) == 0;
    QStringList pyocdEraseArgs;
    if (chipErase && launch.request.backend == Infra::DebugBackend::PyOcd) {
        const QString eraseUid = resolvePyocdEraseUid(rc, launch.request, launch.plan);
        if (!eraseUid.isEmpty())
            pyocdEraseArgs = Infra::buildPyocdEraseArguments(launch.request.targetName,
                                                             launch.request.packPath, eraseUid);
    }
    // B1-3：连接后命令串收进 helper（F5 前缀 + 软启动 + DWT + bp 看门；
    // v2.163：runMode 时软启动跳过、尾追复位运行方言）
    const QString afterConnect = buildAfterConnectCommands(
        rc, mcuRc, data, backend, attachOnly, runMode, launch.exe.path, mcuRc->buildKey());
    rp.setCommandsAfterConnect(afterConnect);
    if (attachOnly)
        rc->postMessage(McuPack::Tr::tr("仅连接模式：不下载、不复位；gdb 连到目标当前状态，可直接看寄存器/手动暂停下断点"), Utils::LogMessageFormat);
    else if (runMode)
        rc->postMessage(McuPack::Tr::tr("复位运行（纯烧录）：烧录校验通过后目标全速运行，可随时暂停或下断点"), Utils::LogMessageFormat);
    if (!attachOnly)
        rc->postMessage(McuPack::Tr::tr("运行时间测量已开启：观察窗口加 *(unsigned int*)0xE0001004，两次停点差值 ÷ SystemCoreClock = 秒"), Utils::LogMessageFormat);
    rp.setUseExtendedRemote(true);
    rp.setUseContinueInsteadOfRun(true);
    // v2.114：attach 不停 main（早已越过）；v2.163：复位运行同样关——否则 QtC 先插的
    // main 断点会把复位后全速运行的目标停回 main（breakOnMain 是 QtC 侧行为）
    rp.setBreakOnMain(!attachOnly && !runMode);
    // v2.163：commandsAfterConnect 尾部 continue 之后，QtC 引擎 attach 初始装配还会打断
    // 一次停在暂停态（真机实测不开即 COM8 零字节）——打开让引擎装配完自动续跑
    // v2.163：停止会话也走 detach——复位运行是纯烧录语义，会话结束后目标应保持全速
    //（kill 会把目标留在 halt，真机实测停止后 COM8 零字节；detach resume 见 v2.159 结论）
    if (runMode) {
        rp.setContinueAfterAttach(true);
        rp.setCloseMode(Debugger::DetachAtClose);
    }
    // 全速运行后「暂停」能停的关键：QtC 的 interruptInferior 只在 target-async
    // 打开时走 -exec-interrupt（gdb 向 gdbserver 发 \x03，JLink/pyOCD 都会停住
    // 目标）；否则 Windows 上改走按 PID 发信号，远程会话 inferiorPid 为 0，
    // 停止必然失败——「全速后停不下来」的根因（默认值恰好是 false）
    rp.setUseTargetAsync(true);

    // 外设寄存器视图（B1-3：SVD 抽缓存 + 面板接线收进 helper）
    setupPeripheralViews(rc, data, rp);

    // B1-3：进程任务本体收进 helper（就绪 barrier + 超时兜底）
    const auto serverKicker = [rc, plan = launch.plan](const QStoredBarrier &ready) -> ExecutableItem {
        return f5ServerKickerTask(rc, plan, ready);
    };

    // 自制调试视图（局部变量/观察/寄存器/堆栈）+ 工具条。定时器挂 rc，
    // 会话结束随之销毁；这里只负责发起，别掺进任务树时序。
    // cpu 用于寄存器视图选清单（cortex-m4 追加 FPU 寄存器）
    Ide::createDebugViews(rc, data.cpu);
    Ide::createDebugFloatingToolbar(rc);

    // B1-3：预擦除进程任务收进 helper（失败即停：flash 内容未知，继续只会烧进
    // 去一份自己都不知道落在哪的镜像）
    const auto makePyocdEraseTask = [rc, exe = launch.plan.executable,
                                     args = pyocdEraseArgs]() -> ExecutableItem {
        return f5PyocdEraseTask(rc, exe, args);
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

    // A8：断点自动武装适配器常驻，跟随 EngineManager 的当前 engine 切换绑定。
    // autoResume 由 armer 在断点新增事件时实时读（设置页「调试与烧录」/
    // McuPack/debug/autoResumeAfterArm），默认关——用户手动暂停绝不被顶掉。
    static McuPack::Ide::McuBreakpointArmer theArmer;
}

} // namespace McuPack::Internal
