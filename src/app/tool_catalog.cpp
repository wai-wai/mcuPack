// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tool_catalog.h"

#include "debugserver/debug_server_supervisor.h"
#include "mcupacktr.h"
#include "net/aria2_downloader.h"
#include "toolchain_probe.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

namespace McuPack::App {

namespace {
constexpr auto kXpackAsset = "win32-x64";   // xpack 资产名固定段

// 目录名版本段比较（数字感知）：切成数字/非数字交替段，数字段按值比——
// gcc-12.3 > gcc-9.3、gcc-13.2.1_2024.01 > gcc-13.2.1（前缀相等时长者新）。
// 字典序在这里是错的：升序挑最旧、降序把 gcc-9 排到 gcc-10 前。
bool versionNameLess(const QString &a, const QString &b)
{
    static const QRegularExpression split(QStringLiteral("(\\d+|\\D+)"));
    const auto tokens = [](const QString &s) {
        QStringList out;
        QRegularExpressionMatchIterator it = split.globalMatch(s);
        while (it.hasNext())
            out << it.next().captured(1);
        return out;
    };
    const QStringList ta = tokens(a);
    const QStringList tb = tokens(b);
    const int n = qMin(ta.size(), tb.size());
    for (int i = 0; i < n; ++i) {
        bool da = false, db = false;
        const qlonglong va = ta.at(i).toLongLong(&da);
        const qlonglong vb = tb.at(i).toLongLong(&db);
        if (da && db) {
            if (va != vb)
                return va < vb;
        } else {
            const int c = QString::compare(ta.at(i), tb.at(i), Qt::CaseInsensitive);
            if (c != 0)
                return c < 0;
        }
    }
    return ta.size() < tb.size();
}
} // namespace

QString newestGccToolchainDir(const QString &toolsRoot)
{
    if (toolsRoot.isEmpty())
        return QString();
    const QDir sdk(QDir(toolsRoot).filePath(QStringLiteral("sdk")));
    const QFileInfoList dirs = sdk.entryInfoList({QStringLiteral("gcc-*")}, QDir::Dirs);
    QString best;
    for (const QFileInfo &fi : dirs) {
        if (!QFileInfo(QDir(fi.absoluteFilePath())
                           .filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe"))).isFile())
            continue;
        if (best.isEmpty() || versionNameLess(QFileInfo(best).fileName(), fi.fileName()))
            best = fi.absoluteFilePath();
    }
    return best;
}

QVector<ToolDef> toolCatalog()
{
    return {
        {QStringLiteral("gcc"),
         Tr::tr("arm-none-eabi-gcc（xPack）"),
         QStringLiteral("xpack-dev-tools/arm-none-eabi-gcc-xpack"),
         QStringLiteral("https://xpack-dev-tools.github.io/arm-none-eabi-gcc-xpack/"),
         false,
         QLatin1String(kXpackAsset)},
        {QStringLiteral("openocd"),
         Tr::tr("OpenOCD（xPack）"),
         QStringLiteral("xpack-dev-tools/openocd-xpack"),
         QStringLiteral("https://xpack-dev-tools.github.io/openocd-xpack/"),
         false,
         QLatin1String(kXpackAsset)},
        {QStringLiteral("pyocd"),
         QStringLiteral("pyOCD"),
         QStringLiteral("pyocd/pyOCD"),
         QStringLiteral("https://pyocd.io/"),
         false,
         QStringLiteral("windows")},
        {QStringLiteral("jlink"),
         Tr::tr("J-Link 工具包"),
         QString(),
         QStringLiteral("https://www.segger.com/downloads/jlink/"),
         true,          // 官网要过许可页，禁止机器人直下（§6.8.4）
         QString()},
        {QStringLiteral("cmake"),
         QStringLiteral("CMake"),
         QStringLiteral("Kitware/CMake"),
         QStringLiteral("https://cmake.org/download/"),
         false,
         QStringLiteral("windows-x86_64")},
        {QStringLiteral("ninja"),
         QStringLiteral("Ninja"),
         QStringLiteral("ninja-build/ninja"),
         QStringLiteral("https://github.com/ninja-build/ninja/releases"),
         false,
         QStringLiteral("win")},
        {QStringLiteral("aria2"),
         Tr::tr("aria2（可选下载器）"),
         QStringLiteral("aria2/aria2"),
         QStringLiteral("https://github.com/aria2/aria2/releases"),
         false,
         QStringLiteral("win-64bit")},
    };
}

ReleaseInfo parseReleaseJson(const QByteArray &json, const ToolDef &def)
{
    ReleaseInfo info;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (root.isEmpty()) {
        info.error = Tr::tr("Releases 响应不是有效 JSON");
        return info;
    }
    if (root.contains(QStringLiteral("message"))) {
        // GitHub 限流/Not Found 都走 message
        info.error = Tr::tr("GitHub：%1").arg(root.value(QStringLiteral("message")).toString());
        return info;
    }

    info.version = root.value(QStringLiteral("tag_name")).toString();
    if (info.version.isEmpty()) {
        info.error = Tr::tr("Releases 响应缺 tag_name");
        return info;
    }

    const QJsonArray assets = root.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue &v : assets) {
        const QJsonObject a = v.toObject();
        const QString name = a.value(QStringLiteral("name")).toString();
        if (!name.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive))
            continue;
        if (!name.contains(def.assetHint, Qt::CaseInsensitive))
            continue;
        // xpack 的 win32-x64 已是精确线索；其余工具的宽线索再排除非 64 位包
        if (name.contains(QStringLiteral("win32"), Qt::CaseInsensitive)
            && !def.assetHint.contains(QStringLiteral("win32"), Qt::CaseInsensitive)
            && !name.contains(QStringLiteral("x64"), Qt::CaseInsensitive)
            && !name.contains(QStringLiteral("amd64"), Qt::CaseInsensitive)) {
            continue;
        }
        info.assetName = name;
        info.assetUrl = a.value(QStringLiteral("browser_download_url")).toString();
        info.assetSize = static_cast<qint64>(a.value(QStringLiteral("size")).toDouble());
        break;
    }
    if (info.assetUrl.isEmpty()) {
        info.error = Tr::tr("最新版本 %1 没有 Windows x64 zip 资产").arg(info.version);
        info.version.clear();
    }
    return info;
}

QString extractVersion(const QString &text)
{
    // D58：原宽松正则会把工具 --version 输出里的日期（如 "built 2024.03.15"）当版本。
    // 用 globalMatch 逐候选：排除首段是 4 位年份（19xx/20xx）或 8 位日期串的样式，
    // 取第一个像版本号的。版本首段通常是 0/个位数或两位大版本（12.3.0 / 0.12.0）。
    static const QRegularExpression rx(QStringLiteral("\\d+\\.\\d+(?:\\.\\d+)+"));
    auto it = rx.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString candidate = m.captured(0);
        const QStringList parts = candidate.split(QLatin1Char('.'));
        const QString &major = parts.first();
        if (major.size() == 4 && (major.startsWith(QLatin1Char('1'))
                                  || major.startsWith(QLatin1Char('2'))))
            continue;   // 2024.03.15 这类日期样式
        return candidate;
    }
    return QString();
}

namespace {
// 各工具的可执行文件定位（复用既有解析设施，不新造规则）
QString locateExecutable(const ToolDef &def, const EnvironmentOptions &env)
{
    if (def.id == QLatin1String("gcc")) {
        // 显式 gccDir 优先；否则 tools/sdk/gcc-* 里挑最新（数字感知，与
        // settings_groups 的工具链目录回退同一 helper，两处口径一致）
        QString root = env.gccDir;
        if (root.isEmpty())
            root = newestGccToolchainDir(env.toolsRoot);
        if (root.isEmpty())
            return QString();
        const QString exe = QDir(root).filePath(QStringLiteral("bin/arm-none-eabi-gcc.exe"));
        return QFileInfo::exists(exe) ? exe : QString();
    }
    if (def.id == QLatin1String("openocd"))
        return Infra::resolveDebugServerExecutable(Infra::DebugBackend::OpenOcd, env.openocdDir,
                                                   env.toolsRoot);
    if (def.id == QLatin1String("pyocd"))
        return Infra::resolveDebugServerExecutable(Infra::DebugBackend::PyOcd, env.pyocdDir,
                                                   env.toolsRoot);
    if (def.id == QLatin1String("jlink"))
        return Infra::resolveDebugServerExecutable(Infra::DebugBackend::JLink, env.jlinkDir,
                                                   env.toolsRoot);
    if (def.id == QLatin1String("aria2"))
        return Infra::Aria2Downloader::resolveAria2Executable(env.aria2Path, env.toolsRoot);
    if (def.id == QLatin1String("cmake"))
        return QStandardPaths::findExecutable(QStringLiteral("cmake"));
    if (def.id == QLatin1String("ninja"))
        return QStandardPaths::findExecutable(QStringLiteral("ninja"));
    return QString();
}
} // namespace

QString detectLocalVersion(const ToolDef &def, const EnvironmentOptions &env)
{
    const QString exe = locateExecutable(def, env);
    if (exe.isEmpty())
        return QString();

    // J-Link 的 GUI 版本页要许可，不跑 --version；存在即「已装」（版本留空）
    if (def.linkOnly)
        return QStringLiteral("installed");

    QStringList args;
    if (def.id == QLatin1String("gcc"))
        args << QStringLiteral("-dumpfullversion");
    else
        args << QStringLiteral("--version");

    bool ok = false;
    const QString out = Infra::ToolchainProbe::runCapture(exe, args, 10000, &ok);
    const QString ver = extractVersion(out);
    return ver.isEmpty() ? QStringLiteral("installed") : ver;
}

} // namespace McuPack::App
