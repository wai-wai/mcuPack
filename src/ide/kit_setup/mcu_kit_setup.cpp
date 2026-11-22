// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "kit_setup/mcu_kit_setup.h"

#include "executable_locator.h"
#include "setup_log.h"

#include "mcu_project_file.h"

#include <cmakeprojectmanager/cmakebuildconfiguration.h>

#include <cmakeprojectmanager/cmakekitaspect.h>
#include <cmakeprojectmanager/cmakeprojectconstants.h>
#include <cmakeprojectmanager/cmakebuildstep.h>
#include <cmakeprojectmanager/cmaketool.h>
#include <cmakeprojectmanager/cmaketoolmanager.h>
#include <coreplugin/coreconstants.h>
#include <coreplugin/modemanager.h>
#include <debugger/debuggerconstants.h>
#include <debugger/debuggeritem.h>
#include <debugger/debuggeritemmanager.h>
#include <debugger/debuggerkitaspect.h>
#include <mcurunconfiguration.h>
#include <projectexplorer/buildconfiguration.h>
#include <projectexplorer/buildsteplist.h>
#include <projectexplorer/devicesupport/devicekitaspects.h>
#include <projectexplorer/environmentkitaspect.h>
#include <projectexplorer/gcctoolchain.h>
#include <projectexplorer/kit.h>
#include <projectexplorer/kitmanager.h>
#include <projectexplorer/project.h>
#include <projectexplorer/projectexplorerconstants.h>
#include <projectexplorer/projecttree.h>
#include <projectexplorer/runconfiguration.h>
#include <projectexplorer/target.h>
#include <projectexplorer/toolchainkitaspect.h>
#include <projectexplorer/toolchainmanager.h>
#include <qtsupport/qtkitaspect.h>
#include <utils/environment.h>
#include <utils/id.h>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>

#include <exception>

namespace McuPack::Internal {

using namespace ProjectExplorer;

namespace {

Utils::Id idFrom(const char *s)
{
    return Utils::Id::fromString(QString::fromLatin1(s));
}

QString compilerIn(const QString &gccRoot, const QString &name)
{
    const QString bin = gccRoot + QStringLiteral("/bin/") + name;
    if (QFileInfo::exists(bin))
        return bin;
    return gccRoot + QLatin1Char('/') + name;
}

bool sameExe(const Utils::FilePath &a, const Utils::FilePath &b)
{
    return QDir::cleanPath(a.toString()).compare(QDir::cleanPath(b.toString()), Qt::CaseInsensitive) == 0;
}

Toolchain *findOrCreateToolchain(const Utils::FilePath &command, Utils::Id language,
                                 const QString &displayName)
{
    if (Toolchain *existing = ToolchainManager::toolchain(
            [&](const Toolchain *tc) { return sameExe(tc->compilerCommand(), command); }))
        return existing;
    auto *tc = new GccToolchain(idFrom(Constants::GCC_TOOLCHAIN_TYPEID));
    tc->setLanguage(language);
    tc->setCompilerCommand(command);
    tc->setDisplayName(displayName);
    // Qt Creator >= 16 returns the REJECTED list; empty means registration succeeded.
    const Toolchains rejected = ToolchainManager::registerToolchains({tc});
    if (rejected.contains(tc)) {
        delete tc;
        return nullptr;
    }
    return tc;
}

QVariant findOrCreateDebugger(const Utils::FilePath &command)
{
    const Debugger::DebuggerItem existing = Debugger::DebuggerItemManager::findByCommand(command);
    if (!existing.command().isEmpty())
        return existing.id();
    Debugger::DebuggerItem item;
    item.createId();
    item.setCommand(command);
    item.setEngineType(Debugger::GdbEngineType);
    item.setUnexpandedDisplayName(QStringLiteral("McuPack arm-none-eabi-gdb"));
    return Debugger::DebuggerItemManager::registerDebugger(item);
}

Utils::FilePath resolveCMakeExecutable()
{
    if (CMakeProjectManager::CMakeTool *tool = CMakeProjectManager::CMakeToolManager::defaultCMakeTool())
        if (!tool->cmakeExecutable().isEmpty())
            return tool->cmakeExecutable();
    const QList<CMakeProjectManager::CMakeTool *> tools = CMakeProjectManager::CMakeToolManager::cmakeTools();
    for (CMakeProjectManager::CMakeTool *tool : tools)
        if (tool->isValid() && !tool->cmakeExecutable().isEmpty())
            return tool->cmakeExecutable();
    return Utils::FilePath::fromString(QStandardPaths::findExecutable(QStringLiteral("cmake")));
}

bool sameProject(const Utils::FilePath &a, const Utils::FilePath &b)
{
    return QDir::cleanPath(a.toString()).compare(QDir::cleanPath(b.toString()), Qt::CaseInsensitive) == 0;
}

// IDE 进程环境的 TEMP/TMP 可能缺失或不可写（特殊启动链下 GetTempPath 回退到
// C:\WINDOWS），arm gcc 一建临时文件就 Permission denied 直接退出（0xc0000409）。
// kit 构建环境里显式钉住一个探测过可写的临时目录，配置/构建对启动方式免疫。
QString writableTempDir()
{
    QStringList candidates{
        QDir::homePath() + QStringLiteral("/AppData/Local/Temp"),
        QStandardPaths::writableLocation(QStandardPaths::TempLocation),
    };
    // 插件自身目录与进程环境无关，作为最后兜底
    const QString appTmp = QCoreApplication::applicationDirPath() + QStringLiteral("/tmp");
    QDir().mkpath(appTmp);
    candidates << appTmp;
    for (const QString &dir : candidates) {
        if (dir.isEmpty())
            continue;
        QTemporaryFile probe(QDir(dir).filePath(QStringLiteral("mcupack-tmp-XXXXXX")));
        if (probe.open())
            return dir;
    }
    return {};
}

// preset 已把 ninja 绝对路径写进 CMAKE_MAKE_PROGRAM，常规构建不依赖 PATH；
// 这里再向 kit 构建环境 PATH 前插一次，兜底无 preset 的手写 CMakeLists 工程。
void applyBuildEnvFixes(Kit *kit, const QString &ninjaExe)
{
    if (!kit)
        return;
    // R6：在 kit 已有环境改动之上合并，而不是整体替换——整体替换会把用户在
    // Projects → Build → Environment 里自己加的条目清掉。TEMP/TMP/TMPDIR 同名键
    // 以我们的为准（M62 修复必须生效）；PATH 只前插不覆盖用户条目。
    Utils::EnvironmentChanges changes = EnvironmentKitAspect::buildEnvChanges(kit);
    const QString tmp = writableTempDir();
    SetupLog::write(QStringLiteral("[envFixes] tempDir='%1' (%2)").arg(
        tmp, tmp.isEmpty() ? Tr::tr("探测全失败") : Tr::tr("探测通过")));
    if (!tmp.isEmpty()) {
        const Utils::EnvironmentItems tempItems = {
            Utils::EnvironmentItem(QStringLiteral("TEMP"), tmp),
            Utils::EnvironmentItem(QStringLiteral("TMP"), tmp),
            Utils::EnvironmentItem(QStringLiteral("TMPDIR"), tmp),
        };
        const Utils::EnvironmentItems existing = changes.itemsFromUser();
        for (int i = existing.size() - 1; i >= 0; --i) {
            if (std::any_of(tempItems.cbegin(), tempItems.cend(),
                            [key = existing.at(i).name](const Utils::EnvironmentItem &it) {
                                return it.name == key;
                            })) {
                changes.removeUserItemAt(i);
            }
        }
        for (const auto &item : tempItems)
            changes.appendUserItem(item);
    }
    if (!ninjaExe.isEmpty() && QFileInfo::exists(ninjaExe)) {
        changes.appendUserItem(Utils::EnvironmentItem(
            QStringLiteral("PATH"), QFileInfo(ninjaExe).absolutePath(),
            Utils::EnvironmentItem::Prepend));
    } else {
        SetupLog::write(Tr::tr("[envFixes] ninja 不存在或为空：%1").arg(ninjaExe));
    }
    SetupLog::write(Tr::tr("[envFixes] 合并后 kit 环境改动 %1 条")
                        .arg(changes.itemsFromUser().size()));
    EnvironmentKitAspect::setBuildEnvChanges(kit, changes);
}

// kit 默认构建配置可能在 preset BC 接管前抢跑过一次 configure（生成器回退成
// NMake），在 preset 的 binaryDir 里留下错误生成器的缓存；生成器对不上 cmake
// 直接拒绝重配。只清缓存与 CMakeFiles，目录里其余内容不动。
void wipeStaleGeneratorCache(const QString &binaryDir, const QString &presetGenerator)
{
    if (presetGenerator.isEmpty())
        return;
    QFile cache(QDir(binaryDir).filePath(QStringLiteral("CMakeCache.txt")));
    if (!cache.exists() || !cache.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    // 标记位置：CMakeCache.txt 是 cmake configure 时写的（project_renderer 不落它），
    // 变量按字典序落盘，CMAKE_GENERATOR 通常在头部几 KB，但缓存可被三方工具改写/
    // 追加，不能赌固定 256KB 截断（截断丢标记 → 该删的残留生成器缓存不删）。
    // 改为流式逐行扫到标记行为止，找不到就扫完全文（recorded 空 → 不动目录，保守）。
    QString recorded;
    const char marker[] = "CMAKE_GENERATOR:INTERNAL=";
    while (!cache.atEnd()) {
        const QByteArray line = cache.readLine().trimmed();
        if (line.startsWith(marker)) {
            recorded = QString::fromUtf8(line.mid(int(sizeof(marker) - 1)));
            break;
        }
    }
    cache.close();
    if (recorded.isEmpty() || recorded == presetGenerator)
        return;
    QDir dir(binaryDir);
    dir.remove(QStringLiteral("CMakeCache.txt"));
    const QString cmakeFiles = dir.filePath(QStringLiteral("CMakeFiles"));
    if (QFileInfo::exists(cmakeFiles))
        QDir(cmakeFiles).removeRecursively();
}

// kit 默认构建配置天生配不了 McuPack 工程：CMakeLists 第一道检查就要求
// CMAKE_TOOLCHAIN_FILE，而它是工程内路径，kit 不可知。向导生成的工程带
// CMakePresets.json（缓存变量是我们自己写的），直接按 preset 重建构建配置，
// 与 README 的 `cmake --preset debug` 口径一致。
void adoptPresetBuildConfigurations(Target *target, const Utils::FilePath &projectFile)
{
    if (!target)
        return;
    const QString projectPath = projectFile.toFileInfo().absolutePath();
    QFile presetsFile(QDir(projectPath).filePath(QStringLiteral("CMakePresets.json")));
    if (!presetsFile.open(QIODevice::ReadOnly)) {
        SetupLog::write(Tr::tr("[presets] 打不开 CMakePresets.json，跳过接管"));
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(presetsFile.readAll());
    const QJsonArray presets = doc.object().value(QStringLiteral("configurePresets")).toArray();
    if (presets.isEmpty()) {
        SetupLog::write(Tr::tr("[presets] CMakePresets.json 里没有 configurePresets"));
        return;
    }
    SetupLog::write(Tr::tr("[presets] 发现 %1 个 preset，准备重建构建配置").arg(presets.size()));

    // A15（2026-11-18）：只移除插件自己按 preset 建过的构建配置（id 带 .<preset> 后缀）。
    // 旧实现无差别清空 target 的 BC，用户自建的自定义配置会在重新生成后凭空消失。
    QSet<QString> presetNames;
    for (const QJsonValue &v : presets) {
        const QString name = v.toObject().value(QStringLiteral("name")).toString();
        if (!name.isEmpty())
            presetNames.insert(name);
    }
    QList<BuildConfiguration *> stale;
    for (BuildConfiguration *bc : target->buildConfigurations()) {
        const QString id = bc->id().toString();
        for (const QString &name : presetNames) {
            if (id.endsWith(QStringLiteral(".") + name)) {
                stale << bc;
                break;
            }
        }
    }
    for (BuildConfiguration *bc : stale) {
        SetupLog::write(Tr::tr("[presets] 移除旧接管构建配置 %1").arg(bc->displayName()));
        target->removeBuildConfiguration(bc);
    }

    // D10：只从「本次新建」的 BC 里选活动配置。A15 修复后用户自建 BC 不再被清，
    // buildConfigurations().first() 可能钉到接管前就存在的旧配置（全新工程不受影响，
    // 但重新生成含自定义配置工程时必现）。
    QList<BuildConfiguration *> created;
    for (const QJsonValue &v : presets) {
        const QJsonObject preset = v.toObject();
        const QString name = preset.value(QStringLiteral("name")).toString();
        const QString display = preset.value(QStringLiteral("displayName")).toString(name);
        QString binaryDir = preset.value(QStringLiteral("binaryDir")).toString();
        binaryDir.replace(QStringLiteral("${sourceDir}"), QDir::fromNativeSeparators(projectPath));
        if (binaryDir.isEmpty())
            binaryDir = QDir::fromNativeSeparators(
                QDir(projectPath).filePath(QStringLiteral("build/") + name));

        wipeStaleGeneratorCache(binaryDir, preset.value(QStringLiteral("generator")).toString());

        auto *bc = new CMakeProjectManager::CMakeBuildConfiguration(
            target, Utils::Id(CMakeProjectManager::Constants::CMAKE_BUILDCONFIGURATION_ID)
                        .withSuffix(name));
        // configure 走 ConfigureEnvironmentAspect、build 走 BC 环境层，两者都不消费 kit 层
        // 的环境改动（实测 TEMP 钉 kit 后 gcc 仍落到 C:\WINDOWS）。把 kit 上算好的改动
        // （TEMP/TMP/TMPDIR + ninja PATH）直接写进这两层，随工程 .user 持久化。
        const Utils::EnvironmentChanges fixes = EnvironmentKitAspect::buildEnvChanges(target->kit());
        bc->configureEnv.setUserEnvironmentChanges(fixes);
        bc->setUserEnvironmentChanges(fixes);
        bc->setDisplayName(display);
        bc->setBuildDirectory(Utils::FilePath::fromString(binaryDir));

        QStringList args;
        // configure 期 QC 只透传 BC 自身的初始参数（BuildDirParameters），且
        // setInitialCMakeArguments 是整体替换 —— 生成器必须在这里显式带上，
        // 否则全新缓存目录会让 cmake 落到平台默认生成器（本机 = NMake Makefiles），
        // arm 交叉编译的编译器探测直接失败、文件级 API 拿不到 reply。
        const CMakeProjectManager::CMakeConfig generatorConfig
            = CMakeProjectManager::CMakeGeneratorKitAspect::generatorCMakeConfig(target->kit());
        for (const CMakeProjectManager::CMakeConfigItem &item : generatorConfig.toList())
            args << item.toArgument();
        const QJsonObject vars = preset.value(QStringLiteral("cacheVariables")).toObject();
        for (auto it = vars.begin(); it != vars.end(); ++it) {
            QString value = it.value().toVariant().toString();
            value.replace(QStringLiteral("${sourceDir}"), QDir::fromNativeSeparators(projectPath));
            args << QStringLiteral("-D%1=%2").arg(it.key(), value);
        }
        bc->setInitialCMakeArguments(args);

        // QtC 只在 factory 创建路径填默认步骤；手动 new 的 BC 步骤列表是空的
        // （.user 里 StepsCount=0），点"构建"零反应。显式补上构建/清除步骤。
        const Utils::Id makeStepId = idFrom("CMakeProjectManager.MakeStep");
        bc->buildSteps()->appendStep(makeStepId);
        bc->cleanSteps()->appendStep(makeStepId);

        const QString cmakeBuildType = vars.value(QStringLiteral("CMAKE_BUILD_TYPE")).toString();
        if (!cmakeBuildType.isEmpty())
            bc->setCMakeBuildType(cmakeBuildType, true);

        target->addBuildConfiguration(bc);
        created << bc;
        SetupLog::write(Tr::tr("[presets] 接管 %1 → %2（初始参数 %3 条，环境改动 %4 条，构建步骤 %5 个）")
                            .arg(name, binaryDir)
                            .arg(args.size())
                            .arg(fixes.itemsFromUser().size())
                            .arg(bc->buildSteps()->count()));
    }
    // D10：只激活本次按首个 preset 新建的 BC，不碰用户自建或接管前残留的旧配置。
    if (!created.isEmpty())
        target->setActiveBuildConfiguration(created.first(), SetActive::NoCascade);
}

// R-P2：registerKit 半创建回滚。异常若发生在 registerKit 返回之后（如 saveKits
// 落盘失败），kit 已入库——不 deregister 就会留下一个半配置 kit 污染用户设置。
// 异若发生在 init 回调内部，kit 尚未入库（不会进 settings），仅进程内泄漏一个
// Kit 对象：那根指针在我们侧拿不到（registerKit 未返回），且 QtC 内部异常路径
// 可能还要 touch 它，外部 delete 不安全，只能不碰。
void rollbackHalfRegisteredKit(Kit *kit)
{
    if (!kit)
        return;
    KitManager::deregisterKit(kit);
    SetupLog::write(Tr::tr("[kit] 新建 kit 异常，已撤销注册回滚"));
}

} // namespace

// v2.56：实现提成 App::resolveArmGdbExecutable（OTA 对话框共用同一份 gdb 口径）
QString McuKitSetup::resolveArmGdb(const QString &gccDir)
{
    return App::resolveArmGdbExecutable(gccDir);
}

void McuKitSetup::healDebuggerAspect(Kit *kit, const QString &gdbExe)
{
    if (!kit)
        return;
    const Utils::FilePath gdbPath = Utils::FilePath::fromString(gdbExe);
    if (!gdbPath.exists())
        return;
    // 比对用 sameExe 口径（清洗路径 + 大小写不敏感）：裸 FilePath == 对分隔符/
    // 大小写敏感，向导存的 '/' 路径与 DebuggerItem 回读（settings 往返）的
    // '\' 路径会判不等 → 每次 F5 都重复 heal + saveKits，这才是 F5 热路径
    // 同步磁盘 IO 的根因（R-P2 批4）。
    if (sameExe(Debugger::DebuggerKitAspect::debugger(kit).command(), gdbPath))
        return;
    const QVariant dbgId = findOrCreateDebugger(gdbPath);
    if (dbgId.isValid()) {
        Debugger::DebuggerKitAspect::setDebugger(kit, dbgId);
        // saveKits 是同步写 settings 磁盘 IO。heal 常挂在 F5 起飞栈上
        // （mcurunconfigurationfactory 在 fromRunControl 读 Debugger aspect
        // 之前调进来）：aspect 修改必须同步（调试器读取依赖它），但持久化
        // 不必阻塞起飞——延到事件循环空转时落盘，不丢（QtC 退出时也会兜底保存）。
        QTimer::singleShot(0, KitManager::instance(), []() { KitManager::saveKits(); });
        SetupLog::write(Tr::tr("[kit] Debugger aspect 修到 %1").arg(gdbExe));
    }
}

Kit *McuKitSetup::ensureArmKit(const QString &gccRoot, const QString &gdbExe, const QString &ninjaExe)
{
    SetupLog::write(QStringLiteral("[kit] ensureArmKit: gccRoot=%1 gdb=%2 ninja=%3")
                        .arg(gccRoot, gdbExe, ninjaExe));
    const Utils::Id kitId = idFrom("McuPack.ArmNoneEabiKit");
    if (Kit *existing = KitManager::kit(kitId)) {        // 老版本建的 kit 没有 GeneratorInfo：generatorCMakeConfig 对空生成器什么都不
        // 发，工程配置就会落到平台默认生成器。只补空，不覆盖已选值（M63 将开放改选）。
        if (CMakeProjectManager::CMakeGeneratorKitAspect::generator(existing).isEmpty()) {
            CMakeProjectManager::CMakeGeneratorKitAspect::setGenerator(existing,
                                                                       QStringLiteral("Ninja"));
        }
        // 老版本建的 kit 也没有 Debugger aspect：F5 会落到桌面调试器上
        // （elf "not executable"）。缺就补，已指向同一个 gdb 就不动。
        healDebuggerAspect(existing, gdbExe);
        applyBuildEnvFixes(existing, ninjaExe);
        KitManager::saveKits();
        SetupLog::write(Tr::tr("[kit] 复用已有 kit：%1").arg(existing->displayName()));
        return existing;
    }

    const Utils::FilePath cc = Utils::FilePath::fromString(compilerIn(gccRoot, QStringLiteral("arm-none-eabi-gcc.exe")));
    const Utils::FilePath cxx = Utils::FilePath::fromString(compilerIn(gccRoot, QStringLiteral("arm-none-eabi-g++.exe")));
    const Utils::FilePath gdb = Utils::FilePath::fromString(gdbExe);
    const Utils::FilePath cmake = resolveCMakeExecutable();
    // A14：只查 cc 会漏"有 gcc 没 g++"的工具链目录——kit 注册出一个指向
    // 不存在 g++ 的 C++ 工具链，QtC 判 kit 无效，用户只看到莫名其妙的
    // "编译器不支持"。缺哪个都明确写日志，不建半残 kit。
    if (!cc.exists() || !cxx.exists() || cmake.isEmpty()) {
        SetupLog::write(Tr::tr("[kit] 新建 kit 失败：cc 存在=%1 cxx 存在=%2 cmake='%3'")
                            .arg(cc.exists())
                            .arg(cxx.exists())
                            .arg(cmake.toString()));
        return nullptr;
    }

    Toolchain *cTc = findOrCreateToolchain(cc, idFrom(Constants::C_LANGUAGE_ID),
                                           QStringLiteral("McuPack arm-none-eabi-gcc (C)"));
    Toolchain *cxxTc = findOrCreateToolchain(cxx, idFrom(Constants::CXX_LANGUAGE_ID),
                                             QStringLiteral("McuPack arm-none-eabi-g++ (C++)"));
    if (!cTc || !cxxTc) {
        SetupLog::write(Tr::tr("[kit] 工具链注册被拒（rejected list），新建 kit 失败"));
        return nullptr;
    }
    const QVariant dbgId = findOrCreateDebugger(gdb);

    Kit *kit = nullptr;
    try {
        kit = KitManager::registerKit(
            [&](Kit *k) {
                k->setUnexpandedDisplayName(QStringLiteral("McuPack ARM (arm-none-eabi)"));
                ToolchainKitAspect::setToolchain(k, cTc);
                ToolchainKitAspect::setToolchain(k, cxxTc);
                CMakeProjectManager::CMakeKitAspect::setCMakeExecutable(k, cmake);
                CMakeProjectManager::CMakeGeneratorKitAspect::setGenerator(k, QStringLiteral("Ninja"));
                applyBuildEnvFixes(k, ninjaExe);
                if (dbgId.isValid())
                    Debugger::DebuggerKitAspect::setDebugger(k, dbgId);
                BuildDeviceTypeKitAspect::setDeviceTypeId(k, idFrom(Constants::DESKTOP_DEVICE_TYPE));
                RunDeviceTypeKitAspect::setDeviceTypeId(k, idFrom(Constants::DESKTOP_DEVICE_TYPE));
                // completeKit 会塞默认 Qt 版本；裸机 arm 编译器无法为其产码 → kit 判废。
                QtSupport::QtKitAspect::setQtVersion(k, nullptr);
            },
            kitId);
        KitManager::saveKits();
    } catch (const std::exception &e) {
        SetupLog::write(Tr::tr("[kit] registerKit 异常：%1").arg(e.what()));
        rollbackHalfRegisteredKit(kit);
        return nullptr;
    } catch (...) {
        SetupLog::write(Tr::tr("[kit] registerKit 未知异常"));
        rollbackHalfRegisteredKit(kit);
        return nullptr;
    }
    SetupLog::write(Tr::tr("[kit] 新建 kit 成功：%1").arg(kit->displayName()));
    return kit;
}

namespace {

// QtC 会在同一 BC 下自动建一条通用 CMakeRunConfiguration：F5 默认选中它就会
// 走到 McuPack 调试 recipe 之外（实测弹 "no GDB binary available"、ABI 落 unknown）。
// 接管完成后把活动 RC 钉到 McuPack.RunConfig（QtC 20 的 RC 挂在 BC 下）；RC 是
// 解析产物，可能晚于接管出现，用短轮询兜底（25×200ms）。
void selectMcuRunConfiguration(QPointer<Target> guard, int tries = 0)
{
    if (!guard)
        return;
    if (BuildConfiguration *bc = guard->activeBuildConfiguration()) {
        const QList<RunConfiguration *> rcs = bc->runConfigurations();
        for (RunConfiguration *rc : rcs) {
            if (rc->id() == mcuRunConfigurationId()) {
                if (bc->activeRunConfiguration() != rc) {
                    bc->setActiveRunConfiguration(rc);
                    SetupLog::write(Tr::tr("[attach] 活动 RC 已钉到 McuPack.RunConfig"));
                }
                return;
            }
        }
    }
    if (tries < 25) {
        QTimer::singleShot(200, guard, [guard, tries]() {
            selectMcuRunConfiguration(guard, tries + 1);
        });
    }
}

// 等工程空闲（解析结束）后按 preset 接管构建配置。两条铁律：
// 1) 解析进行中替换 BC 会打断 configure，解析状态卡死（构建零反应）；
// 2) 绝不能在 TaskTree/解析完成回调的调用栈里直接改 BC 列表——删除带任务的
//    CMakeBuildSystem 会崩在 Qt6TaskTree（v2.39 实测闪退）。所以一律经事件循环
//    轮询，等解析结束且回调栈退干净后再动手。
// R-P2：链上只传 kit 的 id 而不是裸 Kit*——QtC 20 的 Kit 不是 QObject（无
// destroyed 信号，QPointer 不可用），15 s 轮询期间用户可能在 Kits 页删掉我们的
// kit；每次动手前按 id 重新解析，被删即放弃接管，不留悬空指针。
void attemptAdopt(QPointer<Project> guard, const Utils::Id &kitId, const Utils::FilePath &projectFile,
                  bool waited = false, bool activateEdit = false, int waitedMs = 0)
{
    if (!guard)
        return;
    if (guard->isParsing()) {
        // A16（2026-11-18）：旧实现 200 ms 无限重试，工程一直 parse（大工程/坏 CMake）
        // 就永远占着一个定时器回调链。15 s 后明确放弃并留日志。
        constexpr int kMaxWaitMs = 15000;
        if (waitedMs >= kMaxWaitMs) {
            SetupLog::write(QStringLiteral(
                "[attach] 工程解析超过 15 s，放弃自动接管（可重新打开工程再试）"));
            return;
        }
        if (!waited)
            SetupLog::write(Tr::tr("[attach] 工程解析中，延后接管"));
        const int nextMs = qMin(waitedMs + 200, kMaxWaitMs);
        QTimer::singleShot(200, guard.data(),
                           [guard, kitId, projectFile, activateEdit, nextMs]() {
                               attemptAdopt(guard, kitId, projectFile, true, activateEdit, nextMs);
                           });
        return;
    }
    Kit *kit = KitManager::kit(kitId);
    if (!kit) {
        SetupLog::write(Tr::tr("[attach] Kit 已被删除，放弃接管"));
        return;
    }
    Target *target = guard->target(kit);
    if (!target)
        target = guard->addTargetForKit(kit);
    SetupLog::write(Tr::tr("[attach] 工程已打开，target=%1，开始接管构建配置")
                        .arg(target ? target->displayName() : Tr::tr("<空>")));
    QElapsedTimer timer;
    timer.start();
    adoptPresetBuildConfigurations(target, projectFile);
    SetupLog::write(Tr::tr("[attach] 接管完成，耗时 %1 ms").arg(timer.elapsed()));
    selectMcuRunConfiguration(QPointer<Target>(target));
    // 向导生成的新工程：QtC 开完工程停在 Projects 配置页，接管完直接回编辑器。
    if (activateEdit)
        Core::ModeManager::activateMode(Core::Constants::MODE_EDIT);
}

void adoptWhenIdle(Project *p, const Utils::Id &kitId, const Utils::FilePath &projectFile,
                   bool activateEdit = false)
{
    // singleShot(0) 把接管挪出当前信号调用栈（currentProjectChanged / 解析回调）；
    // kit 只带 id，取 Kit 的动作推迟到 attemptAdopt 内（见其注释的悬空防护）。
    QTimer::singleShot(0, p, [p, kitId, projectFile, activateEdit]() {
        attemptAdopt(QPointer<Project>(p), kitId, projectFile, false, activateEdit);
    });
}

} // namespace

void McuKitSetup::attachWhenOpened(const Utils::FilePath &projectFile, Kit *kit,
                                   bool activateEdit)
{
    if (!kit || projectFile.isEmpty())
        return;
    // 只在入口解一次 id，后续轮询链全程不带裸 Kit*（R-P2：kit 可能在链上被删）
    const Utils::Id kitId = kit->id();
    const auto attach = [projectFile, kitId, activateEdit](Project *p) {
        if (!p || !sameProject(p->projectFilePath(), projectFile))
            return false;
        adoptWhenIdle(p, kitId, projectFile, activateEdit);
        return true;
    };
    if (attach(ProjectTree::currentProject()))
        return;
    auto *ctx = new QObject(ProjectTree::instance());  // A17：有父对象，工程永不打开也不泄漏
    QObject::connect(ProjectTree::instance(), &ProjectTree::currentProjectChanged, ctx,
                     [ctx, attach](Project *p) {
                         if (attach(p))
                             ctx->deleteLater();
                     });
}

// 打开工程时主动修复旧缺陷：v2.39 之前自建 BC 的构建步骤列表是空的（StepsCount=0），
// 点"构建"零反应。健康工程一律不碰；只在发现活动 BC 没有构建步骤时重新接管一次。
void McuKitSetup::installOpenAdoptHook()
{
    QObject::connect(ProjectTree::instance(), &ProjectTree::currentProjectChanged,
                     ProjectTree::instance(), [](Project *p) {
                         if (!p)
                             return;
                         if (!p->projectFilePath().parentDir()
                                  .pathAppended(QLatin1String(McuPack::App::kMcuProjectJsonRelPath))
                                  .exists())
                             return;
                         Kit *kit = KitManager::kit(idFrom("McuPack.ArmNoneEabiKit"));
                         if (!kit)
                             return;
                         Target *target = p->target(kit);
                         BuildConfiguration *bc = target ? target->activeBuildConfiguration() : nullptr;
                         if (!bc || !bc->buildSteps()->isEmpty())
                             return;
                         SetupLog::begin(p->projectFilePath().parentDir().toString());
                         SetupLog::write(Tr::tr("[openFix] 活动 BC 无构建步骤，重新接管修复"));
                         adoptWhenIdle(p, kit->id(), p->projectFilePath());
                     });
}

} // namespace McuPack::Internal