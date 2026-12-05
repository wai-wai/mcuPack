// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcurunconfiguration.h"

#include "executable_locator.h"
#include "kit_setup/mcu_kit_setup.h"

#include "mcu_project_file.h"

#include <coreplugin/messagemanager.h>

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
        .pathAppended(QLatin1String(McuPack::App::kMcuProjectJsonRelPath))
        .toFSPathString();
}

} // namespace

// itemData 键值 ↔ 显示名互转（SelectionAspect 的存值是下标，显示名是界面语言）。
// 放在 registerDebugAspects 之前：下面的置灰 lambda 与 syncDebugFromAspects 都要用。
namespace {

QString displayNameForItemKey(const Utils::SelectionAspect *a, const QString &itemKey)
{
    const int idx = a->indexForItemValue(itemKey);
    if (idx < 0)
        return {};
    const std::optional<Utils::SelectionAspect::Option> opt = a->optionForIndex(idx);
    return opt ? opt->displayName : QString();
}

QString itemKeyOfCurrent(const Utils::SelectionAspect *a)
{
    const std::optional<Utils::SelectionAspect::Option> opt = a->optionForIndex(a->value());
    return opt ? opt->itemData.toString() : QString();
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
    // v2.46-C：Run 页控件（后端/探针/连接模式/擦除/校验）——值变即写回 json
    registerDebugAspects();

    // v2.109 D2-M：探针序列号是 StringAspect，逐键 changed；直接写盘每键一次 IO。
    // 改 400ms 防抖，m_data/update() 仍即时生效，json 由 writeDebugBack 统一落。
    m_writeDebounce = new QTimer(this);
    m_writeDebounce->setSingleShot(true);
    m_writeDebounce->setInterval(400);
    // writeDebugBack 现带 notifySiblings 形参（F13-1），timeout 无参信号连 lambda
    connect(m_writeDebounce, &QTimer::timeout, this, [this] { writeDebugBack(); });
}

McuRunConfiguration::~McuRunConfiguration()
{
    // json 是单一事实来源：销毁时若有未到期的防抖写回，强制刷一次。
    // 不广播兄弟：工程关闭时兄弟可能正在析构，触达即悬垂。
    flushPendingWrite(false);
}

void McuRunConfiguration::flushPendingWrite(bool notifySiblings)
{
    if (m_writeDebounce && m_writeDebounce->isActive()) {
        m_writeDebounce->stop();
        writeDebugBack(notifySiblings);
    }
}

void McuRunConfiguration::registerDebugAspects()
{
    m_backend = new Utils::SelectionAspect(this);
    m_backend->setId(Utils::Id::fromString(QStringLiteral("mcu.backend")));
    m_backend->setDisplayName(tr("调试后端"));
    m_backend->setDisplayStyle(Utils::SelectionAspect::DisplayStyle::ComboBox);
    m_backend->addOption({tr("pyOCD"), {}, QStringLiteral("pyocd")});
    m_backend->addOption({tr("J-Link"), {}, QStringLiteral("jlink")});
    m_backend->addOption({tr("OpenOCD"), {}, QStringLiteral("openocd")});

    m_probeSerial = new Utils::StringAspect(this);
    m_probeSerial->setId(Utils::Id::fromString(QStringLiteral("mcu.probeSerial")));
    m_probeSerial->setDisplayName(tr("探针序列号"));
    m_probeSerial->setDisplayStyle(Utils::StringAspect::LineEditDisplay);
    m_probeSerial->setPlaceHolderText(tr("留空 = 烧录时自动扫描"));

    m_connectMode = new Utils::SelectionAspect(this);
    m_connectMode->setId(Utils::Id::fromString(QStringLiteral("mcu.connectMode")));
    m_connectMode->setDisplayName(tr("连接模式"));
    m_connectMode->setDisplayStyle(Utils::SelectionAspect::DisplayStyle::ComboBox);
    m_connectMode->addOption({tr("自动"), {}, QStringLiteral("auto")});
    m_connectMode->addOption({tr("复位下连接"), {}, QStringLiteral("under-reset")});
    m_connectMode->addOption({tr("预复位"), {}, QStringLiteral("pre-reset")});

    m_eraseMode = new Utils::SelectionAspect(this);
    m_eraseMode->setId(Utils::Id::fromString(QStringLiteral("mcu.eraseMode")));
    m_eraseMode->setDisplayName(tr("擦除方式"));
    m_eraseMode->setDisplayStyle(Utils::SelectionAspect::DisplayStyle::ComboBox);
    m_eraseMode->addOption({tr("区域擦除"), {}, QStringLiteral("sector")});
    m_eraseMode->addOption({tr("全片擦除"), {}, QStringLiteral("chip")});

    m_flashVerify = new Utils::BoolAspect(this);
    m_flashVerify->setId(Utils::Id::fromString(QStringLiteral("mcu.flashVerify")));
    m_flashVerify->setDisplayName(tr("烧录校验"));
    m_flashVerify->setLabel(tr("下载后 compare-sections 校验"));

    // v2.48 M63-①：下载后行为（Keil "Reset and Run" 对标）
    m_runAfterFlash = new Utils::SelectionAspect(this);
    m_runAfterFlash->setId(Utils::Id::fromString(QStringLiteral("mcu.runAfterFlash")));
    m_runAfterFlash->setDisplayName(tr("下载后"));
    m_runAfterFlash->setDisplayStyle(Utils::SelectionAspect::DisplayStyle::ComboBox);
    m_runAfterFlash->addOption({tr("停在 main 断点（调试）"), {}, QStringLiteral("halt")});
    m_runAfterFlash->addOption({tr("复位运行（纯烧录）"), {}, QStringLiteral("run")});
    // v2.114（M3 attach）：第三态——仅连接已运行目标，不下载不复位不停 main。
    // F5 / CLI 都认这一态（CLI 侧对应 --no-load + 无 monitor reset）。
    m_runAfterFlash->addOption({tr("仅连接（不烧录）"), {}, QStringLiteral("attach")});
    // v2.163（§6.6.14 留项收口）：复位运行在 F5 也真接线了（pyOCD / J-Link）——
    // 烧录校验通过后目标全速运行，会话保持，可随时暂停/下断点；OpenOCD 暂不支持
    //（resume 语义未真机验收，F5 给显式指引）。仅连接仍然三后端通用。
    m_runAfterFlash->setToolTip(tr(
        "选「复位运行」时 F5 烧录校验通过后目标全速运行（OpenOCD 后端暂不支持，"
        "会给指引）；命令行 / 菜单烧录同样生效。选「仅连接」时 F5 不下载、不复位，"
        "直接连到目标当前状态。"));

    // M63-②：复位类型细分。pyOCD 无等价——后端切到 pyocd 时置灰（见 connect 链）
    m_resetType = new Utils::SelectionAspect(this);
    m_resetType->setId(Utils::Id::fromString(QStringLiteral("mcu.resetType")));
    m_resetType->setDisplayName(tr("复位类型"));
    m_resetType->setDisplayStyle(Utils::SelectionAspect::DisplayStyle::ComboBox);
    m_resetType->addOption({tr("默认"), {}, QStringLiteral("auto")});
    m_resetType->addOption({tr("硬件复位（复位引脚）"), {}, QStringLiteral("hw")});
    m_resetType->addOption({tr("SYSRESETREQ"), {}, QStringLiteral("sysresetreq")});
    m_resetType->addOption({tr("内核复位"), {}, QStringLiteral("core")});
    m_resetType->addOption({tr("矢量复位"), {}, QStringLiteral("vectreset")});
    m_resetType->setToolTip(tr("仅 J-Link / OpenOCD 生效；pyOCD 无等价参数，自动忽略。"));

    // v2.115（M3 适配器速率）：0 = 后端默认；非 0 钳到 [1,12000] 后按方言下发。
    // setSpecialValueText 让 0 显示"自动"而不是裸 0，用户一眼知道没覆盖。
    m_speedKhz = new Utils::IntegerAspect(this);
    m_speedKhz->setId(Utils::Id::fromString(QStringLiteral("mcu.speedKhz")));
    m_speedKhz->setDisplayName(tr("SWD 速率"));
    m_speedKhz->setRange(0, 12000);
    m_speedKhz->setSuffix(tr(" kHz"));
    m_speedKhz->setSpecialValueText(tr("自动（后端默认）"));
    m_speedKhz->setToolTip(tr(
        "0 = 不覆盖，用各后端默认（J-Link 4000 kHz）；非 0 按后端方言下发："
        "pyOCD --frequency、J-Link -speed、OpenOCD adapter speed。"));

    // AspectContainer::registerAspect：不注册的话控件不上 Run 页
    registerAspect(m_backend);
    registerAspect(m_probeSerial);
    registerAspect(m_connectMode);
    registerAspect(m_eraseMode);
    registerAspect(m_flashVerify);
    registerAspect(m_runAfterFlash);
    registerAspect(m_resetType);
    registerAspect(m_speedKhz);

    const QList<Utils::BaseAspect *> aspects{m_backend, m_probeSerial, m_connectMode,
                                             m_eraseMode, m_flashVerify,
                                             m_runAfterFlash, m_resetType, m_speedKhz};
    for (Utils::BaseAspect *a : aspects)
        a->addOnChanged(this, [this]() { syncDebugFromAspects(); });
    // pyOCD 没有复位类型等价：后端是 pyocd 时置灰（灌值链路同样经过 changed 回调）
    m_backend->addOnChanged(this, [this] {
        const bool pyocd = itemKeyOfCurrent(m_backend) == QLatin1String("pyocd");
        m_resetType->setEnabled(!pyocd);
    });
}

void McuRunConfiguration::applyDebugToAspects() const
{
    m_updatingAspects = true;
    const QString backendName = displayNameForItemKey(m_backend, m_data.debug.backend);
    if (!backendName.isEmpty())
        m_backend->setStringValue(backendName);
    m_probeSerial->setValue(m_data.debug.probeSerial);
    const QString connectName = displayNameForItemKey(m_connectMode, m_data.debug.connectMode);
    if (!connectName.isEmpty())
        m_connectMode->setStringValue(connectName);
    const QString eraseName = displayNameForItemKey(m_eraseMode, m_data.debug.eraseMode);
    if (!eraseName.isEmpty())
        m_eraseMode->setStringValue(eraseName);
    m_flashVerify->setValue(m_data.debug.flashVerify);
    // v2.48 M63-①② / v2.114 M3：startMode 三态；空值（老工程在 parse 时
    // 已从 runAfterFlash 推导，这里再兜一层防御）退回 halt/run。
    const QString modeKey = m_data.debug.startMode.isEmpty()
                                ? (m_data.debug.runAfterFlash ? QStringLiteral("run")
                                                              : QStringLiteral("halt"))
                                : m_data.debug.startMode;
    const QString runName = displayNameForItemKey(m_runAfterFlash, modeKey);
    if (!runName.isEmpty())
        m_runAfterFlash->setStringValue(runName);
    const QString resetName = displayNameForItemKey(m_resetType, m_data.debug.resetType);
    if (!resetName.isEmpty())
        m_resetType->setStringValue(resetName);
    m_speedKhz->setValue(m_data.debug.speedKhz);
    m_updatingAspects = false;
}

void McuRunConfiguration::syncDebugFromAspects()
{
    if (m_updatingAspects || !m_loaded || !m_data.valid)
        return;

    App::McuProjectDebug next = m_data.debug;
    next.backend = itemKeyOfCurrent(m_backend);
    next.probeSerial = m_probeSerial->value();
    next.connectMode = itemKeyOfCurrent(m_connectMode);
    next.eraseMode = itemKeyOfCurrent(m_eraseMode);
    next.flashVerify = m_flashVerify->value();
    // v2.114 M3：三态真相落 startMode；runAfterFlash 保持兼容（attach→false），
    // 与 debugSectionToJson 的归一口径一致。
    const QString modeKey = itemKeyOfCurrent(m_runAfterFlash);
    next.startMode = modeKey;
    next.runAfterFlash = modeKey == QLatin1String("run");
    next.resetType = itemKeyOfCurrent(m_resetType);
    next.speedKhz = static_cast<int>(m_speedKhz->value());
    if (next == m_data.debug)
        return; // 灌值触发的假变更不落盘

    // F13-1（v2.145）：累积记录本次真正变更的 json 键，写回走字段级合并——
    // 多 target 工程三套 RC 共享同一 json，各 RC 只落自己改过的键，兄弟 RC
    // 落盘的其余键不被陈旧缓存整段冲掉。键名与 debugSectionToJson 对齐。
    if (next.backend != m_data.debug.backend)
        m_debugDirty.insert(QStringLiteral("backend"));
    if (next.probeSerial != m_data.debug.probeSerial)
        m_debugDirty.insert(QStringLiteral("probeSerial"));
    if (next.connectMode != m_data.debug.connectMode)
        m_debugDirty.insert(QStringLiteral("connectMode"));
    if (next.eraseMode != m_data.debug.eraseMode)
        m_debugDirty.insert(QStringLiteral("eraseMode"));
    if (next.flashVerify != m_data.debug.flashVerify)
        m_debugDirty.insert(QStringLiteral("flashVerify"));
    if (next.startMode != m_data.debug.startMode) {
        // startMode 变则 runAfterFlash 随归一口径一起变（debugSectionToJson 注释）
        m_debugDirty.insert(QStringLiteral("startMode"));
        m_debugDirty.insert(QStringLiteral("runAfterFlash"));
    } else if (next.runAfterFlash != m_data.debug.runAfterFlash) {
        m_debugDirty.insert(QStringLiteral("runAfterFlash"));
    }
    if (next.resetType != m_data.debug.resetType)
        m_debugDirty.insert(QStringLiteral("resetType"));
    if (next.speedKhz != m_data.debug.speedKhz)
        m_debugDirty.insert(QStringLiteral("speedKhz"));

    m_data.debug = next;
    m_writeDebounce->start(); // 逐键防抖，停 400ms 再落盘（析构时强制刷）
    update(); // 让 F5 的命令行 getter 与 enabled 状态立即重算
}

void McuRunConfiguration::writeDebugBack(bool notifySiblings)
{
    // v2.119：此前裸调用丢返回值——Run 页改了后端/串口/速率，界面显示已改、
    // m_data 也是新值，但 json 写失败时无人知晓，下次 F5 静默按旧配置运行。
    // 同一 API 在 debugger_settings_dialog.cpp:224 明确接 error 并弹提示，这里
    // 对齐：防抖 timer 与析构强刷都走本函数，失败经 General Messages 面板可见。
    QString error;
    // F13-1（v2.145）：m_debugDirty 非空 = 字段级合并写回；空 = 全字段（与
    // 旧行为一致——理论上 Run 页总会攒出 dirty，空集兜底防御不改变现状）。
    const bool ok = App::McuProject::updateDebug(projectJsonPath(buildConfiguration()),
                                                 m_data.debug, &error, m_debugDirty);
    if (!ok) {
        Core::MessageManager::writeFlashing(
            tr("McuPack：调试设置写回 mcu_project.json 失败，本次改动未保存：%1").arg(error));
        return;   // 写失败不清 dirty：下次防抖到期/强刷继续重试
    }
    m_debugDirty.clear();

    // F13-1（v2.145）：广播兄弟 RC 同步——同一工程的 boot/app_a/app_b 共享
    // 同一份 json 的 debug 段，本 RC 落盘后兄弟的 m_data 缓存已陈旧（F5 命令
    // 行 getter 会拿旧配置跑）。兄弟有 pending 防抖就先落自己的 dirty 键
    // （字段级合并，不会覆盖刚写的键），再重读吸收；无 pending 直接重读。
    if (notifySiblings && !m_rebroadcasting) {
        m_rebroadcasting = true;
        if (ProjectExplorer::BuildConfiguration *bc = buildConfiguration()) {
            const auto siblings = bc->runConfigurations();
            for (ProjectExplorer::RunConfiguration *rc : siblings) {
                if (auto *sib = qobject_cast<McuRunConfiguration *>(rc);
                    sib && sib != this)
                    sib->absorbSiblingWrite();
            }
        }
        m_rebroadcasting = false;
    }
}

void McuRunConfiguration::absorbSiblingWrite()
{
    if (m_rebroadcasting)
        return;
    m_rebroadcasting = true;   // 自己 flush 落盘时不再回广播（兄弟刚同步完）
    if (m_writeDebounce && m_writeDebounce->isActive()) {
        m_writeDebounce->stop();
        writeDebugBack(false);
    }
    refresh();   // 以盘上为准重读；refresh 会清 dirty（丢弃的内存改动已先落盘）
    m_rebroadcasting = false;
}

void McuRunConfiguration::ensureLoaded() const
{
    // v2.118 修复：这里原本是一行裸 return（2026-11-10 f673b283 遗留），
    // 导致 m_data 永远是默认构造、disabledReason 恒报「读不到 json」而冒号后为空。
    // 正确语义是幂等守卫：首次读盘，后续直接返回。
    if (m_loaded)
        return;
    m_loaded = true;
    m_data = App::McuProject::read(projectJsonPath(buildConfiguration()));
    applyDebugToAspects();
}

App::McuProject McuRunConfiguration::projectData() const
{
    ensureLoaded();
    return m_data;
}

void McuRunConfiguration::refresh()
{
    // refresh 的语义是「json 已被外部（调试器设置对话框 save）改写，以盘上为准」。
    // 未落盘的防抖改动这里**不能**写回：writeDebugBack 是整段覆盖 debug 段，
    // 而此刻 m_data 还没见过对话框的四项改动，写回会把它们冲掉——丢弃才对。
    // 「键入会不会丢」由入口侧保证：menu_actions 在对话框 exec 前
    // flushPendingWrite()，对话框读到的就是最新值；且模态 exec 的事件循环
    // 会把 pending 防抖正常触发落盘，refresh 被调时防抖实际不可能仍 active。
    if (m_writeDebounce && m_writeDebounce->isActive())
        m_writeDebounce->stop();
    m_loaded = false;
    m_data = App::McuProject{};
    m_debugDirty.clear();   // F13-1：以盘上为准重读，旧基线的 dirty 键作废
    ensureLoaded();
    update();
}

QString McuRunConfiguration::debugToolPath() const
{
    return App::locateDebugTool();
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
    // 拿不到再退化成 buildDir/<名>，.elf 与无后缀都试（v2.29）。
    // v2.59 多 target：退化名 boot/app_b 直接用 buildKey（=产物基名）；主应用
    // buildKey=app_a 但产物名=工程名（A1——BuildTargetInfo 命中时用不到退化名）
    const QString bk = buildKey();
    const QString exeName = (bk.isEmpty() || bk == QLatin1String("app_a"))
                                ? m_data.projectName
                                : bk;
    const App::ExecutableLocation loc = App::locateExecutable(
        bc->buildDirectory().toFSPathString(), exeName,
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
    // v2.120（M3 attach CLI 链）：startMode=attach → --attach（仅连接不烧录）。
    // 同时抑制 --verify/--erase chip/--run——attach 语义是不动目标，冗余开关
    // 即使 CLI 侧会短路，也不该透传造成误导。
    const bool attachOnly = m_data.debug.startMode == QLatin1String("attach");
    if (attachOnly)
        args << QStringLiteral("--attach");
    // 擦除方式与烧录校验：默认值不传，mcupack_debug 的行为保持原样
    if (!attachOnly && m_data.debug.flashVerify)
        args << QStringLiteral("--verify");
    if (!attachOnly
        && m_data.debug.eraseMode.compare(QLatin1String("chip"), Qt::CaseInsensitive) == 0)
        args << QStringLiteral("--erase") << QStringLiteral("chip");
    // v2.48 M63-①②：下载后行为与复位类型（CLI 侧 auto 不传，保持默认）
    // v2.120：attach 与 --run 互斥，attach 时不发
    if (!attachOnly && m_data.debug.runAfterFlash)
        args << QStringLiteral("--run");
    if (!m_data.debug.resetType.isEmpty()
        && m_data.debug.resetType != QLatin1String("auto")) {
        args << QStringLiteral("--reset-type") << m_data.debug.resetType;
    }
    // v2.115（M3 适配器速率）：0 不传（后端默认）；非 0 交 CLI 与 F5 同一钳位口径
    if (m_data.debug.speedKhz > 0)
        args << QStringLiteral("--speed") << QString::number(m_data.debug.speedKhz);
    // v2.117：连接模式透传；空/auto 不传（后端默认），归一化交 infra
    if (!m_data.debug.connectMode.isEmpty()
        && m_data.debug.connectMode != QLatin1String("auto"))
        args << QStringLiteral("--connect") << m_data.debug.connectMode;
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

    // 与 debugCommandLine() 同一套退化名口径（app_a→工程名映射）
    const QString bk = buildKey();
    const QString exeName = (bk.isEmpty() || bk == QLatin1String("app_a"))
                                ? m_data.projectName
                                : bk;
    const App::ExecutableLocation loc = App::locateExecutable(
        bc->buildDirectory().toFSPathString(), exeName,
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
