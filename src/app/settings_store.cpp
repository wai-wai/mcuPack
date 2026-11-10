// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settings_store.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStorageInfo>
#include <QVariant>

namespace McuPack::App {

namespace {

constexpr const char *kPrefix = "McuPack/";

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
constexpr const char *kPrintfUart       = "gen/printfUart";
constexpr const char *kLed              = "gen/led";
constexpr const char *kAutoBuild        = "gen/autoBuildAfterGenerate";
constexpr const char *kForce            = "gen/force";

constexpr const char *kDebugBackend     = "debug/backend";
constexpr const char *kProbePref        = "debug/probePreference";
constexpr const char *kPortBase         = "debug/portBase";
constexpr const char *kFreezeWatchdog   = "debug/freezeWatchdog";
constexpr const char *kFlashVerify      = "debug/flashVerify";
constexpr const char *kDebugTimeout     = "debug/timeoutSec";

constexpr const char *kOffline          = "net/offlineMode";
constexpr const char *kProxyMode        = "net/proxyMode";
constexpr const char *kMirror           = "net/mirror";
constexpr const char *kConcurrent       = "net/concurrent";
constexpr const char *kKeepPacksDays    = "net/keepPacksDays";

constexpr const char *kLogLevel         = "log/level";
constexpr const char *kLogKeepDays      = "log/keepDays";
constexpr const char *kLastDiag         = "diag/lastCheck";

QString absoluteIfExists(const QString &path)
{
    if (path.isEmpty())
        return QString();
    const QFileInfo fi(path);
    return fi.exists() ? fi.absoluteFilePath() : QString();
}

} // namespace

SettingsStore::SettingsStore(ISettingsBackend *backend, QObject *parent)
    : QObject(parent)
    , m_backend(backend)
{
}

SettingsStore::SettingsStore(QSettings *settings, QObject *parent)
    : QObject(parent)
{
    if (settings) {
        m_ownedBackend = new QSettingsBackend(settings);
        m_backend = m_ownedBackend;
    }
}

SettingsStore::~SettingsStore()
{
    delete m_ownedBackend;
}

// ---------------------------------------------------------------- 后端适配
QVariant QSettingsBackend::value(const QString &key, const QVariant &fallback) const
{
    return m_settings ? m_settings->value(key, fallback) : fallback;
}

void QSettingsBackend::setValue(const QString &key, const QVariant &value)
{
    if (m_settings)
        m_settings->setValue(key, value);
}

bool QSettingsBackend::contains(const QString &key) const
{
    return m_settings && m_settings->contains(key);
}

QStringList QSettingsBackend::allKeys() const
{
    return m_settings ? m_settings->allKeys() : QStringList();
}

void QSettingsBackend::sync()
{
    if (m_settings)
        m_settings->sync();
}

QString SettingsStore::keyOf(const char *suffix)
{
    return QString::fromLatin1(kPrefix) + QString::fromLatin1(suffix);
}

QString SettingsStore::str(const char *suffix, const QString &fallback) const
{
    if (!m_backend)
        return fallback;
    return m_backend->value(keyOf(suffix), fallback).toString();
}

bool SettingsStore::flag(const char *suffix, bool fallback) const
{
    if (!m_backend || !m_backend->contains(keyOf(suffix)))
        return fallback;
    return m_backend->value(keyOf(suffix)).toBool();
}

int SettingsStore::number(const char *suffix, int fallback) const
{
    if (!m_backend || !m_backend->contains(keyOf(suffix)))
        return fallback;
    bool ok = false;
    const int v = m_backend->value(keyOf(suffix)).toInt(&ok);
    return ok ? v : fallback;
}

void SettingsStore::put(const char *suffix, const QVariant &value)
{
    if (!m_backend)
        return;
    const QString k = keyOf(suffix);
    if (m_backend->value(k) == value)
        return;                       // 没变化就不写，也不发信号
    m_backend->setValue(k, value);
    emit changed();
}

QString SettingsStore::deriveUnderToolsRoot(const QString &relative) const
{
    const QString root = toolsRoot();
    if (root.isEmpty())
        return QString();
    return absoluteIfExists(QDir(root).filePath(relative));
}

void SettingsStore::sync()
{
    if (m_backend)
        m_backend->sync();
}

QByteArray SettingsStore::snapshot() const
{
    if (!m_backend)
        return {};
    QByteArray out;
    for (const QString &k : m_backend->allKeys()) {
        if (k.startsWith(QString::fromLatin1(kPrefix)))
            out += k.toUtf8() + '\x1f' + m_backend->value(k).toString().toUtf8() + '\x1e';
    }
    return out;
}

// ---------------------------------------------------------------- toolsRoot
QString SettingsStore::guessToolsRoot()
{
    // 1) 环境变量优先（安装器会写它，见 tools/setup）
    const QString env = qEnvironmentVariable("MCUPACK_TOOLS_ROOT");
    if (!env.isEmpty() && QFileInfo(env).isDir())
        return QDir::cleanPath(env);

    // 2) 按"有 sdk/gcc-*/bin/arm-none-eabi-gcc.exe"识别工具根，只在少数固定相对位置上试，
    //    决不写死盘符（D27）。命中即返回，全部 stat 调用不超过十几个。
    auto hasGcc = [](const QString &root) {
        const QDir sdk(QDir(root).filePath(QStringLiteral("sdk")));
        for (const QFileInfo &fi : sdk.entryInfoList({QStringLiteral("gcc-*")}, QDir::Dirs, QDir::Name)) {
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

QString SettingsStore::toolsRoot() const
{
    QString v = str(kToolsRoot);
    if (!v.isEmpty())
        return QDir::cleanPath(v);
    return guessToolsRoot();
}

QString SettingsStore::toolsRootRaw() const
{
    const QString v = str(kToolsRoot);
    return v.isEmpty() ? QString() : QDir::cleanPath(v);
}

void SettingsStore::setToolsRoot(const QString &root)
{
    put(kToolsRoot, QDir::cleanPath(root));
}

// ---------------------------------------------------------------- 子页 1
QStringList SettingsStore::packRoots() const
{
    QStringList v;
    if (m_backend)
        v = m_backend->value(keyOf(kPackRoots)).toStringList();
    if (!v.isEmpty())
        return v;

    // 默认：<toolsRoot>/packs 与 <toolsRoot> 本身（后者是“pack 直接放在 tools 下”的常见布局）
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

QStringList SettingsStore::packRootsRaw() const
{
    return m_backend ? m_backend->value(keyOf(kPackRoots)).toStringList() : QStringList();
}

void SettingsStore::setPackRoots(const QStringList &roots)
{
    QStringList cleaned;
    for (const QString &r : roots) {
        const QString c = QDir::cleanPath(r);
        if (!c.isEmpty() && !cleaned.contains(c))
            cleaned << c;
    }
    put(kPackRoots, cleaned);
}

bool SettingsStore::packAutoScan() const { return flag(kPackAutoScan, true); }
void SettingsStore::setPackAutoScan(bool on) { put(kPackAutoScan, on); }

QString SettingsStore::gccDir() const
{
    const QString v = str(kGccDir);
    if (!v.isEmpty())
        return QDir::cleanPath(v);

    // 默认：sdk/gcc-<prefer>（gccPrefer 只当目录名用，不做版本比较 —— D27）
    const QString prefer = gccPrefer();
    const QString preferred = deriveUnderToolsRoot(QStringLiteral("sdk/gcc-") + prefer);
    if (!preferred.isEmpty())
        return preferred;

    const QString root = toolsRoot();
    if (root.isEmpty())
        return QString();
    const QDir sdk(QDir(root).filePath(QStringLiteral("sdk")));
    for (const QFileInfo &fi : sdk.entryInfoList({QStringLiteral("gcc-*")}, QDir::Dirs, QDir::Name)) {
        if (QFileInfo(QDir(fi.absoluteFilePath()).filePath(
                QStringLiteral("bin/arm-none-eabi-gcc.exe"))).exists())
            return fi.absoluteFilePath();
    }
    return QString();
}

QString SettingsStore::gccDirRaw() const
{
    const QString v = str(kGccDir);
    return v.isEmpty() ? QString() : QDir::cleanPath(v);
}

void SettingsStore::setGccDir(const QString &dir) { put(kGccDir, QDir::cleanPath(dir)); }

QString SettingsStore::gccPrefer() const { return str(kGccPrefer, QStringLiteral("12.3")); }
void SettingsStore::setGccPrefer(const QString &value) { put(kGccPrefer, value.trimmed()); }

QString SettingsStore::cmsisIncludeDir() const
{
    const QString v = str(kCmsisInclude);
    return v.isEmpty() ? deriveUnderToolsRoot(QStringLiteral("sdk/cmsis/Include"))
                       : QDir::cleanPath(v);
}

QString SettingsStore::cmsisIncludeDirRaw() const
{
    const QString v = str(kCmsisInclude);
    return v.isEmpty() ? QString() : QDir::cleanPath(v);
}

void SettingsStore::setCmsisIncludeDir(const QString &dir)
{
    put(kCmsisInclude, QDir::cleanPath(dir));
}

QString SettingsStore::pyocdDir() const { return str(kPyocdDir); }
void SettingsStore::setPyocdDir(const QString &dir) { put(kPyocdDir, QDir::cleanPath(dir)); }
QString SettingsStore::jlinkDir() const { return str(kJlinkDir); }
void SettingsStore::setJlinkDir(const QString &dir) { put(kJlinkDir, QDir::cleanPath(dir)); }
QString SettingsStore::openocdDir() const { return str(kOpenocdDir); }
void SettingsStore::setOpenocdDir(const QString &dir) { put(kOpenocdDir, QDir::cleanPath(dir)); }
QString SettingsStore::aria2Path() const { return str(kAria2Path); }
void SettingsStore::setAria2Path(const QString &path) { put(kAria2Path, QDir::cleanPath(path)); }

// ---------------------------------------------------------------- 子页 2
QString SettingsStore::defaultTemplate() const
{
    return str(kDefaultTemplate, QStringLiteral("reg"));
}
void SettingsStore::setDefaultTemplate(const QString &id) { put(kDefaultTemplate, id); }

quint32 SettingsStore::hseHz() const
{
    const quint32 v = static_cast<quint32>(number(kHseHz, 8000000));
    return v == 0 ? 8000000u : v;
}
void SettingsStore::setHseHz(quint32 hz) { put(kHseHz, static_cast<int>(hz)); }

quint32 SettingsStore::stackSize() const
{
    const quint32 v = static_cast<quint32>(number(kStackSize, 0x400));
    return v == 0 ? 0x400u : v;
}
void SettingsStore::setStackSize(quint32 bytes) { put(kStackSize, static_cast<int>(bytes)); }

quint32 SettingsStore::heapSize() const
{
    const quint32 v = static_cast<quint32>(number(kHeapSize, 0xC00));
    return v == 0 ? 0xC00u : v;
}
void SettingsStore::setHeapSize(quint32 bytes) { put(kHeapSize, static_cast<int>(bytes)); }

QString SettingsStore::optLevelDebug() const { return str(kOptDebug, QStringLiteral("-O0")); }
void SettingsStore::setOptLevelDebug(const QString &flags) { put(kOptDebug, flags.trimmed()); }
QString SettingsStore::optLevelRelease() const { return str(kOptRelease, QStringLiteral("-Os")); }
void SettingsStore::setOptLevelRelease(const QString &flags) { put(kOptRelease, flags.trimmed()); }

QString SettingsStore::cStd() const { return str(kCStd, QStringLiteral("gnu11")); }
void SettingsStore::setCStd(const QString &std) { put(kCStd, std.trimmed()); }

QString SettingsStore::printfUart() const { return str(kPrintfUart, QStringLiteral("USART1")); }
void SettingsStore::setPrintfUart(const QString &uart) { put(kPrintfUart, uart.trimmed()); }

QString SettingsStore::ledPin() const { return str(kLed, QStringLiteral("A5")); }
void SettingsStore::setLedPin(const QString &portPin) { put(kLed, portPin.trimmed().toUpper()); }

bool SettingsStore::autoBuildAfterGenerate() const { return flag(kAutoBuild, true); }
void SettingsStore::setAutoBuildAfterGenerate(bool on) { put(kAutoBuild, on); }
bool SettingsStore::forceOverwrite() const { return flag(kForce, false); }
void SettingsStore::setForceOverwrite(bool on) { put(kForce, on); }

// ---------------------------------------------------------------- 子页 3
QString SettingsStore::debugBackend() const { return str(kDebugBackend, QStringLiteral("pyocd")); }
void SettingsStore::setDebugBackend(const QString &backend) { put(kDebugBackend, backend); }

QString SettingsStore::probePreference() const
{
    return str(kProbePref, QStringLiteral("jlink-first"));
}
void SettingsStore::setProbePreference(const QString &value) { put(kProbePref, value); }

int SettingsStore::portBase() const
{
    const int v = number(kPortBase, 3333);
    return (v < 1024 || v > 65500) ? 3333 : v;
}
void SettingsStore::setPortBase(int port) { put(kPortBase, port); }

bool SettingsStore::freezeWatchdog() const { return flag(kFreezeWatchdog, true); }
void SettingsStore::setFreezeWatchdog(bool on) { put(kFreezeWatchdog, on); }
bool SettingsStore::flashVerify() const { return flag(kFlashVerify, true); }
void SettingsStore::setFlashVerify(bool on) { put(kFlashVerify, on); }

int SettingsStore::debugTimeoutSec() const
{
    const int v = number(kDebugTimeout, 30);
    return v <= 0 ? 30 : v;
}
void SettingsStore::setDebugTimeoutSec(int sec) { put(kDebugTimeout, sec); }

// ---------------------------------------------------------------- 子页 4
bool SettingsStore::offlineMode() const { return flag(kOffline, false); }
void SettingsStore::setOfflineMode(bool on) { put(kOffline, on); }
QString SettingsStore::proxyMode() const { return str(kProxyMode, QStringLiteral("system")); }
void SettingsStore::setProxyMode(const QString &mode) { put(kProxyMode, mode); }
QString SettingsStore::mirror() const { return str(kMirror, QStringLiteral("auto")); }
void SettingsStore::setMirror(const QString &value) { put(kMirror, value); }

int SettingsStore::concurrent() const
{
    const int v = number(kConcurrent, 4);
    return (v < 1 || v > 16) ? 4 : v;
}
void SettingsStore::setConcurrent(int n) { put(kConcurrent, n); }

int SettingsStore::keepPacksDays() const
{
    const int v = number(kKeepPacksDays, 30);
    return v < 0 ? 30 : v;
}
void SettingsStore::setKeepPacksDays(int days) { put(kKeepPacksDays, days); }

// ---------------------------------------------------------------- 子页 5
QString SettingsStore::logLevel() const { return str(kLogLevel, QStringLiteral("info")); }
void SettingsStore::setLogLevel(const QString &level) { put(kLogLevel, level); }
int SettingsStore::logKeepDays() const
{
    const int v = number(kLogKeepDays, 7);
    return v < 0 ? 7 : v;
}
void SettingsStore::setLogKeepDays(int days) { put(kLogKeepDays, days); }
QString SettingsStore::lastDiagCheck() const { return str(kLastDiag); }
void SettingsStore::setLastDiagCheck(const QString &text) { put(kLastDiag, text); }

} // namespace McuPack::App
