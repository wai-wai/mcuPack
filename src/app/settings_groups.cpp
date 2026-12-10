// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 五个分组的实现：键名、默认值、归一化、以及工具根相关的推导全在这里。

#include "settings_groups.h"

#include "generation_defaults.h"
#include "settings_store.h"
#include "tool_catalog.h"

#include <QDir>
#include <QFileInfo>
#include <QStorageInfo>
#include <QVariant>

namespace McuPack::App {

namespace {

constexpr const char *kPackRoots        = "packs/roots";
constexpr const char *kPackAutoScan     = "packs/autoScan";
constexpr const char *kGccDir           = "toolchain/gccDir";
constexpr const char *kGccPrefer        = "toolchain/gccPrefer";
constexpr const char *kCmsisInclude     = "cmsis/includeDir";
constexpr const char *kPyocdDir         = "tools/pyocdDir";
constexpr const char *kJlinkDir         = "tools/jlinkDir";
constexpr const char *kOpenocdDir       = "tools/openocdDir";
constexpr const char *kAria2Path        = "tools/aria2Path";
constexpr const char *kToolsRoot        = "paths/toolsRoot";

constexpr const char *kDefaultTemplate  = "gen/defaultTemplate";
constexpr const char *kHseHz            = "gen/hseHz";
constexpr const char *kStackSize        = "gen/stackSize";
constexpr const char *kHeapSize         = "gen/heapSize";
constexpr const char *kOptDebug         = "gen/optLevelDebug";
constexpr const char *kOptRelease       = "gen/optLevelRelease";
constexpr const char *kCStd             = "gen/cStd";
constexpr const char *kCppLanguage      = "gen/cppLanguage";
constexpr const char *kPrintfUart       = "gen/printfUart";
constexpr const char *kLed              = "gen/led";
constexpr const char *kAutoBuild        = "gen/autoBuildAfterGenerate";
constexpr const char *kForce            = "gen/force";

constexpr const char *kDebugBackend     = "debug/backend";
constexpr const char *kProbePref        = "debug/probePreference";
constexpr const char *kLastProbeSerial  = "debug/lastProbeSerial";
constexpr const char *kPortBase         = "debug/portBase";
constexpr const char *kFreezeWatchdog   = "debug/freezeWatchdog";
constexpr const char *kFlashVerify      = "debug/flashVerify";
constexpr const char *kEraseMode        = "debug/eraseMode";
constexpr const char *kRunAfterFlash    = "debug/runAfterFlash";
constexpr const char *kResetType        = "debug/resetType";
constexpr const char *kAutoResume       = "debug/autoResumeAfterArm";   // A8/C2
constexpr const char *kDebugTimeout     = "debug/timeoutSec";

constexpr const char *kOffline          = "net/offlineMode";
constexpr const char *kProxyMode        = "net/proxyMode";
constexpr const char *kProxyHost        = "net/proxyHost";
constexpr const char *kProxyPort        = "net/proxyPort";
constexpr const char *kMirror           = "net/mirror";
constexpr const char *kConcurrent       = "net/concurrent";
constexpr const char *kKeepPacksDays    = "net/keepPacksDays";

constexpr const char *kLogLevel         = "log/level";
constexpr const char *kLogKeepDays      = "log/keepDays";
constexpr const char *kLastDiag         = "diag/lastCheck";
constexpr const char *kSerialLastPort   = "serial/lastPort";    // v2.64 M45
constexpr const char *kSerialLastBaud   = "serial/lastBaud";
constexpr const char *kSerialLastDisplayMode = "serial/lastDisplayMode";   // v2.65
constexpr const char *kSerialShowTimestamp = "serial/showTimestamp";       // v2.66
constexpr const char *kSerialAutoScroll = "serial/autoScroll";
constexpr const char *kGeneralLanguage  = "general/language";   // i18n：system/zh_CN/en

QString cleanOrEmpty(const QString &path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(path);
}

QString absoluteIfExists(const QString &path)
{
    if (path.isEmpty())
        return QString();
    const QFileInfo fi(path);
    return fi.exists() ? fi.absoluteFilePath() : QString();
}

} // namespace

// C2：autoResume 全键唯一真源（ide 层 breakpoint_armer 实时读同一键）
const char kDebugAutoResumeFullKey[] = "McuPack/debug/autoResumeAfterArm";

// ---------------------------------------------------------------- 基类助手

QVariant SettingsGroup::value(const char *suffix) const
{
    return m_store->rawValue(suffix);
}

QString SettingsGroup::str(const char *suffix, const QString &fallback) const
{
    const QVariant v = m_store->rawValue(suffix);
    return v.isValid() ? v.toString() : fallback;
}

bool SettingsGroup::flag(const char *suffix, bool fallback) const
{
    const QVariant v = m_store->rawValue(suffix);
    return v.isValid() ? v.toBool() : fallback;
}

int SettingsGroup::number(const char *suffix, int fallback) const
{
    const QVariant v = m_store->rawValue(suffix);
    if (!v.isValid())
        return fallback;
    bool ok = false;
    const int n = v.toInt(&ok);
    return ok ? n : fallback;
}

void SettingsGroup::put(const char *suffix, const QVariant &value)
{
    m_store->rawPut(suffix, value);
}

// ---------------------------------------------------------------- 子页 1：环境与路径

EnvironmentOptions EnvironmentSettings::read() const
{
    EnvironmentOptions opt;
    opt.toolsRoot = cleanOrEmpty(str(kToolsRoot));
    opt.packRoots = value(kPackRoots).toStringList();
    opt.packAutoScan = flag(kPackAutoScan, true);
    opt.gccDir = cleanOrEmpty(str(kGccDir));
    opt.gccPrefer = str(kGccPrefer, QStringLiteral("12.3"));
    opt.cmsisIncludeDir = cleanOrEmpty(str(kCmsisInclude));
    opt.pyocdDir = cleanOrEmpty(str(kPyocdDir));
    opt.jlinkDir = cleanOrEmpty(str(kJlinkDir));
    opt.openocdDir = cleanOrEmpty(str(kOpenocdDir));
    opt.aria2Path = cleanOrEmpty(str(kAria2Path));
    return opt;
}

void SettingsGroup::putIfNotDefault(const char *suffix, const QVariant &value,
                                        const QVariant &def)
{
    put(suffix, value == def ? QVariant() : value);
}

void EnvironmentSettings::write(const EnvironmentOptions &opt)
{
    SettingsBatch batch(m_store);   // 整组写完只发一次 changed()
    const EnvironmentOptions def;   // 默认实例：判定「这个字段用户动过没有」
    putIfNotDefault(kToolsRoot, cleanOrEmpty(opt.toolsRoot), def.toolsRoot);
    QStringList roots;
    for (const QString &r : opt.packRoots) {
        const QString c = QDir::cleanPath(r);
        if (!c.isEmpty() && !roots.contains(c))
            roots << c;
    }
    putIfNotDefault(kPackRoots, roots, def.packRoots);
    putIfNotDefault(kPackAutoScan, opt.packAutoScan, def.packAutoScan);
    putIfNotDefault(kGccDir, cleanOrEmpty(opt.gccDir), def.gccDir);
    putIfNotDefault(kGccPrefer, opt.gccPrefer.trimmed(), def.gccPrefer);
    putIfNotDefault(kCmsisInclude, cleanOrEmpty(opt.cmsisIncludeDir), def.cmsisIncludeDir);
    putIfNotDefault(kPyocdDir, cleanOrEmpty(opt.pyocdDir), def.pyocdDir);
    putIfNotDefault(kJlinkDir, cleanOrEmpty(opt.jlinkDir), def.jlinkDir);
    putIfNotDefault(kOpenocdDir, cleanOrEmpty(opt.openocdDir), def.openocdDir);
    putIfNotDefault(kAria2Path, cleanOrEmpty(opt.aria2Path), def.aria2Path);
}

QString EnvironmentSettings::toolsRoot() const
{
    const QString v = cleanOrEmpty(str(kToolsRoot));
    if (!v.isEmpty())
        return v;
    return guessToolsRoot();
}

QStringList EnvironmentSettings::packRoots() const
{
    const QStringList v = value(kPackRoots).toStringList();
    if (!v.isEmpty())
        return v;

    // 默认：<toolsRoot>/packs 与 <toolsRoot> 本身（后者是"pack 直接放在 tools 下"的常见布局）
    const QString root = toolsRoot();
    if (root.isEmpty())
        return {};
    QStringList def;
    const QString packsDir = QDir(root).filePath(QStringLiteral("packs"));
    if (QFileInfo(packsDir).isDir())
        def << QFileInfo(packsDir).absoluteFilePath();
    if (QFileInfo(root).isDir())
        def << QFileInfo(root).absoluteFilePath();
    return def;
}

QString EnvironmentSettings::gccDir() const
{
    const QString v = cleanOrEmpty(str(kGccDir));
    if (!v.isEmpty())
        return v;

    // 默认：sdk/gcc-<prefer>；找不到再扫 sdk/gcc-*（gccPrefer 只当目录名用，不做版本比较 —— D27）
    const QString prefer = str(kGccPrefer, QStringLiteral("12.3"));
    const QString preferred = deriveUnderToolsRoot(QStringLiteral("sdk/gcc-") + prefer);
    if (!preferred.isEmpty())
        return preferred;

    const QString root = toolsRoot();
    const QString newest = newestGccToolchainDir(root);
    return newest.isEmpty() ? QString() : newest;
}

QString EnvironmentSettings::cmsisIncludeDir() const
{
    const QString v = cleanOrEmpty(str(kCmsisInclude));
    if (!v.isEmpty())
        return v;
    // v2.182：目标机没有 <toolsRoot>/sdk/cmsis（那是开发机布局），向导 P6 写盘
    // 当场报 MCU-E004「CMSIS Core 必需头缺失」。分发安装器现把 CMSIS Core 头装进
    // 插件资源目录，回落链补第三级（GenerationDefaults 与 app 同层，无越层依赖）。
    // v2.184：安装器落的是平铺 McuPack\cmsis\core_cm3.h（payload 展开口径），
    // 此处原只认 cmsis/Include 子层导致真机 E004 复发——两种布局都认。
    const QString installed = GenerationDefaults::installedResourceRoot();
    if (!installed.isEmpty()) {
        const QDir resDir(installed);
        for (const QString &rel : { QStringLiteral("cmsis/Include"), QStringLiteral("cmsis") }) {
            const QString bundled = resDir.filePath(rel);
            if (QFileInfo(QDir(bundled).filePath(QStringLiteral("core_cm3.h"))).isFile())
                return bundled;
        }
    }
    return deriveUnderToolsRoot(QStringLiteral("sdk/cmsis/Include"));
}

QString EnvironmentSettings::cubeDir() const
{
    return deriveUnderToolsRoot(QStringLiteral("sdk/cube"));
}

QString EnvironmentSettings::deriveUnderToolsRoot(const QString &relative) const
{
    const QString root = toolsRoot();
    if (root.isEmpty())
        return QString();
    return absoluteIfExists(QDir(root).filePath(relative));
}

QString EnvironmentSettings::guessToolsRoot()
{
    // 1) 环境变量优先（安装器会写它，见 tools/setup）
    const QString env = qEnvironmentVariable("MCUPACK_TOOLS_ROOT");
    if (!env.isEmpty() && QFileInfo(env).isDir())
        return QDir::cleanPath(env);

    // 2) 按"有 sdk/gcc-*/bin/arm-none-eabi-gcc.exe"识别工具根，只在少数固定相对位置上试，
    //    决不写死盘符（D27）。命中即返回，全部 stat 调用不超过十几个。
    auto hasGcc = [](const QString &root) {
        const QDir sdk(QDir(root).filePath(QStringLiteral("sdk")));
        for (const QFileInfo &fi :
             sdk.entryInfoList({QStringLiteral("gcc-*")}, QDir::Dirs, QDir::Name)) {
            if (QFileInfo(QDir(fi.absoluteFilePath())
                              .filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe"))).isFile())
                return true;
        }
        return false;
    };

    QStringList bases;
    for (const QStorageInfo &si : QStorageInfo::mountedVolumes()) {
        if (!si.isValid() || !si.isReady())
            continue;
        const QString root = si.rootPath();
        bases << QDir(root).filePath(QStringLiteral("mcuPlugin/tools"))
              << QDir(root).filePath(QStringLiteral("work/mcuPlugin/tools"))
              << QDir(root).filePath(QStringLiteral("tools"))
              << QDir(root).filePath(QStringLiteral("mcupack/tools"));
    }
    const QString home = QDir::homePath();
    bases << QDir(home).filePath(QStringLiteral("mcuPlugin/tools"))
          << QDir(home).filePath(QStringLiteral("Documents/mcuPlugin/tools"))
          << QDir(home).filePath(QStringLiteral(".mcupack/tools"));

    for (const QString &base : bases) {
        if (hasGcc(base))
            return QDir::cleanPath(base);
    }
    return QString();
}

// ---------------------------------------------------------------- 子页 2：生成默认

GenerateOptions GenerateSettings::read() const
{
    GenerateOptions opt;
    opt.defaultTemplate = str(kDefaultTemplate, QStringLiteral("reg"));
    const quint32 hse = static_cast<quint32>(number(kHseHz, 8000000));
    opt.hseHz = hse == 0 ? 8000000u : hse;
    const quint32 stack = static_cast<quint32>(number(kStackSize, 0x400));
    opt.stackSize = stack == 0 ? 0x400u : stack;
    const quint32 heap = static_cast<quint32>(number(kHeapSize, 0xC00));
    opt.heapSize = heap == 0 ? 0xC00u : heap;
    opt.optLevelDebug = str(kOptDebug, QStringLiteral("-O0"));
    opt.optLevelRelease = str(kOptRelease, QStringLiteral("-Os"));
    opt.cStd = str(kCStd, QStringLiteral("gnu11"));
    opt.cppLanguage = flag(kCppLanguage, false);
    opt.printfUart = str(kPrintfUart, QStringLiteral("USART1"));
    opt.ledPin = str(kLed, QStringLiteral("A5"));
    opt.autoBuildAfterGenerate = flag(kAutoBuild, true);
    opt.forceOverwrite = flag(kForce, false);
    return opt;
}

void GenerateSettings::write(const GenerateOptions &opt)
{
    SettingsBatch batch(m_store);   // 整组写完只发一次 changed()
    const GenerateOptions def;   // 默认实例：判定「这个字段用户动过没有」
    putIfNotDefault(kDefaultTemplate, opt.defaultTemplate, def.defaultTemplate);
    putIfNotDefault(kHseHz, static_cast<int>(opt.hseHz), static_cast<int>(def.hseHz));
    putIfNotDefault(kStackSize, static_cast<int>(opt.stackSize), static_cast<int>(def.stackSize));
    putIfNotDefault(kHeapSize, static_cast<int>(opt.heapSize), static_cast<int>(def.heapSize));
    putIfNotDefault(kOptDebug, opt.optLevelDebug.trimmed(), def.optLevelDebug);
    putIfNotDefault(kOptRelease, opt.optLevelRelease.trimmed(), def.optLevelRelease);
    putIfNotDefault(kCStd, opt.cStd.trimmed(), def.cStd);
    putIfNotDefault(kCppLanguage, opt.cppLanguage, def.cppLanguage);
    putIfNotDefault(kPrintfUart, opt.printfUart.trimmed(), def.printfUart);
    putIfNotDefault(kLed, opt.ledPin.trimmed().toUpper(), def.ledPin);
    putIfNotDefault(kAutoBuild, opt.autoBuildAfterGenerate, def.autoBuildAfterGenerate);
    putIfNotDefault(kForce, opt.forceOverwrite, def.forceOverwrite);
}

// ---------------------------------------------------------------- 子页 3：调试与烧录

DebugOptions DebugSettings::read() const
{
    DebugOptions opt;
    opt.backend = str(kDebugBackend, QStringLiteral("pyocd"));
    opt.probePreference = str(kProbePref, QStringLiteral("jlink-first"));
    opt.lastProbeSerial = str(kLastProbeSerial, QString());
    const int port = number(kPortBase, 3333);
    opt.portBase = (port < 1024 || port > 65500) ? 3333 : port;
    opt.freezeWatchdog = flag(kFreezeWatchdog, true);
    opt.flashVerify = flag(kFlashVerify, true);
    opt.eraseMode = str(kEraseMode, QStringLiteral("sector"));
    opt.runAfterFlash = flag(kRunAfterFlash, false);
    opt.resetType = str(kResetType, QStringLiteral("auto"));
    opt.autoResumeAfterArm = flag(kAutoResume, false);
    const int timeout = number(kDebugTimeout, 30);
    opt.timeoutSec = timeout <= 0 ? 30 : timeout;
    return opt;
}

void DebugSettings::write(const DebugOptions &opt)
{
    SettingsBatch batch(m_store);   // 整组写完只发一次 changed()
    const DebugOptions def;   // 默认实例：判定「这个字段用户动过没有」
    putIfNotDefault(kDebugBackend, opt.backend, def.backend);
    putIfNotDefault(kProbePref, opt.probePreference, def.probePreference);
    putIfNotDefault(kLastProbeSerial, opt.lastProbeSerial.trimmed(), def.lastProbeSerial);
    putIfNotDefault(kPortBase, opt.portBase, def.portBase);
    putIfNotDefault(kFreezeWatchdog, opt.freezeWatchdog, def.freezeWatchdog);
    putIfNotDefault(kFlashVerify, opt.flashVerify, def.flashVerify);
    putIfNotDefault(kEraseMode, opt.eraseMode, def.eraseMode);
    putIfNotDefault(kRunAfterFlash, opt.runAfterFlash, def.runAfterFlash);
    putIfNotDefault(kResetType, opt.resetType, def.resetType);
    putIfNotDefault(kAutoResume, opt.autoResumeAfterArm, def.autoResumeAfterArm);
    putIfNotDefault(kDebugTimeout, opt.timeoutSec, def.timeoutSec);
}

// ---------------------------------------------------------------- 子页 4：网络与下载

NetworkOptions NetworkSettings::read() const
{
    NetworkOptions opt;
    opt.offline = flag(kOffline, false);
    opt.proxyMode = str(kProxyMode, QStringLiteral("system"));
    opt.proxyHost = str(kProxyHost, QString());
    opt.proxyPort = number(kProxyPort, 0);
    // v2.52：net/mirror 从策略枚举占位改为存加速前缀；老值一律当「关闭」归零，
    // 不能把 "auto" 之类当 URL 前缀拼出去。
    const QString mirror = str(kMirror, QString());
    const bool legacyMirror =
        mirror.isEmpty()
        || mirror == QLatin1String("auto") || mirror == QLatin1String("official")
        || mirror == QLatin1String("github-mirror") || mirror == QLatin1String("manual");
    opt.mirrorPrefix = legacyMirror ? QString() : mirror;
    const int concurrent = number(kConcurrent, 4);
    opt.concurrent = (concurrent < 1 || concurrent > 16) ? 4 : concurrent;
    const int keep = number(kKeepPacksDays, 30);
    opt.keepPacksDays = keep < 0 ? 30 : keep;
    return opt;
}

void NetworkSettings::write(const NetworkOptions &opt)
{
    SettingsBatch batch(m_store);   // 整组写完只发一次 changed()
    const NetworkOptions def;   // 默认实例：判定「这个字段用户动过没有」
    putIfNotDefault(kOffline, opt.offline, def.offline);
    putIfNotDefault(kProxyMode, opt.proxyMode, def.proxyMode);
    putIfNotDefault(kProxyHost, opt.proxyHost, def.proxyHost);
    putIfNotDefault(kProxyPort, opt.proxyPort, def.proxyPort);
    putIfNotDefault(kMirror, opt.mirrorPrefix, def.mirrorPrefix);
    putIfNotDefault(kConcurrent, opt.concurrent, def.concurrent);
    putIfNotDefault(kKeepPacksDays, opt.keepPacksDays, def.keepPacksDays);
}

// ---------------------------------------------------------------- 子页 5：诊断与日志

LogOptions LogSettings::read() const
{
    LogOptions opt;
    opt.level = str(kLogLevel, QStringLiteral("info"));
    const int keep = number(kLogKeepDays, 7);
    opt.keepDays = keep < 0 ? 7 : keep;
    opt.lastDiagCheck = str(kLastDiag);
    return opt;
}

void LogSettings::write(const LogOptions &opt)
{
    SettingsBatch batch(m_store);   // 整组写完只发一次 changed()
    const LogOptions def;   // 默认实例：判定「这个字段用户动过没有」
    putIfNotDefault(kLogLevel, opt.level, def.level);
    putIfNotDefault(kLogKeepDays, opt.keepDays, def.keepDays);
    putIfNotDefault(kLastDiag, opt.lastDiagCheck, def.lastDiagCheck);
}

// ---------------------------------------------------------------- 串口终端（v2.64 M45）

SerialOptions SerialSettings::read() const
{
    SerialOptions opt;
    opt.lastPort = str(kSerialLastPort);
    const int baud = number(kSerialLastBaud, 115200);
    opt.lastBaud = baud <= 0 ? 115200 : baud;
    opt.lastDisplayMode = str(kSerialLastDisplayMode);
    opt.showTimestamp = flag(kSerialShowTimestamp, false);
    opt.autoScroll = flag(kSerialAutoScroll, true);
    return opt;
}

void SerialSettings::write(const SerialOptions &opt)
{
    SettingsBatch batch(m_store);
    const SerialOptions def;
    putIfNotDefault(kSerialLastPort, opt.lastPort.trimmed(), def.lastPort);
    putIfNotDefault(kSerialLastBaud, opt.lastBaud, def.lastBaud);
    putIfNotDefault(kSerialLastDisplayMode, opt.lastDisplayMode, def.lastDisplayMode);
    putIfNotDefault(kSerialShowTimestamp, opt.showTimestamp, def.showTimestamp);
    putIfNotDefault(kSerialAutoScroll, opt.autoScroll, def.autoScroll);
}

// ---------------------------------------------------------------- 界面语言（i18n）

GeneralOptions GeneralSettings::read() const
{
    GeneralOptions opt;
    QString lang = str(kGeneralLanguage, QStringLiteral("system")).trimmed();
    // 未知值回落 system，防止手改 ini 写坏后翻译加载链路哑掉
    if (lang != QStringLiteral("system") && lang != QStringLiteral("zh_CN")
        && lang != QStringLiteral("en"))
        lang = QStringLiteral("system");
    opt.language = lang;
    return opt;
}

void GeneralSettings::write(const GeneralOptions &opt)
{
    SettingsBatch batch(m_store);
    const GeneralOptions def;
    putIfNotDefault(kGeneralLanguage, opt.language, def.language);
}

} // namespace McuPack::App
