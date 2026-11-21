// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "check_pack_updates.h"

#include "installed_packs.h"
#include "mcupacktr.h"
#include "pack/pack_index.h"
#include "settings_store.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>

namespace McuPack::App {

namespace {

// "2.10.1" → {2, 10, 1}；任一段非数字返回空列表（调用方按「不可比」处理）
QVector<qint64> versionSegments(const QString &version)
{
    QVector<qint64> segments;
    const QStringList parts = version.split(QLatin1Char('.'));
    for (const QString &part : parts) {
        bool ok = false;
        const qint64 value = part.toLongLong(&ok);
        if (!ok || part.trimmed().isEmpty())
            return {};
        segments.append(value);
    }
    return segments;
}

} // namespace

QString resolvePacksRoot(SettingsStore &settings)
{
    // §6.8.7：第一个存在的 pack 根；都没有则 toolsRoot()/packs 创建
    const QStringList roots = settings.env().packRoots();
    for (const QString &r : roots) {
        if (QFileInfo::exists(r))
            return QDir(r).absolutePath();
    }
    QString fallback = roots.isEmpty() ? QString() : roots.first();
    if (fallback.isEmpty() && !settings.env().toolsRoot().isEmpty())
        fallback = QDir(settings.env().toolsRoot()).filePath(QStringLiteral("packs"));
    if (fallback.isEmpty())
        fallback = QDir(QDir::homePath()).filePath(QStringLiteral(".mcupack/packs"));
    QDir().mkpath(fallback);
    return QDir(fallback).absolutePath();
}

bool isNewerVersion(const QString &candidate, const QString &installed)
{
    const QVector<qint64> a = versionSegments(candidate);
    const QVector<qint64> b = versionSegments(installed);
    if (a.isEmpty() || b.isEmpty())
        return false;   // 不可比（空串/非数字段）：宁可漏报不误报
    const int n = qMax(a.size(), b.size());
    for (int i = 0; i < n; ++i) {
        const qint64 x = i < a.size() ? a.at(i) : 0;   // 缺段补 0："2.4" == "2.4.0"
        const qint64 y = i < b.size() ? b.at(i) : 0;
        if (x != y)
            return x > y;
    }
    return false;
}

PackUpdatesOutcome checkPackUpdates(const QString &packsRoot)
{
    PackUpdatesOutcome out;
    out.installedCount = 0;

    // 安装事实与缓存事实各读各的：缓存缺失报错时 installedCount 仍保留真实值
    // （「装了 1 个但不知道有没有新版」比「没装过」信息量大——测试固化此语义）
    const QVector<InstalledPackRecord> installed = InstalledPacks::load(packsRoot);
    out.installedCount = installed.size();

    QVector<Infra::PackIndexEntry> entries;
    QString error;
    Infra::PackIndexCache cache(packsRoot);
    if (!cache.load(&entries, &error)) {
        out.error = Tr::tr("本地没有可用的商店索引缓存（%1）。请先打开 Pack 商店刷新一次。")
                        .arg(error);
        return out;
    }

    if (installed.isEmpty())
        return out;   // 没装过任何 pack：不是错误，UI 层给「尚未安装」人话

    // 同一 vendor/pack 的已装最高版本（版本目录并存，可能同时装着 2.3.0 与 2.4.0）
    QHash<QPair<QString, QString>, QString> latestInstalled;
    for (const InstalledPackRecord &r : installed) {
        const QPair<QString, QString> key{r.vendor, r.pack};
        const QString current = latestInstalled.value(key);
        if (current.isEmpty() || isNewerVersion(r.version, current))
            latestInstalled.insert(key, r.version);
    }

    QHash<QPair<QString, QString>, int> seen;   // 同 pack 多条索引取更高者 → updates 下标
    for (const Infra::PackIndexEntry &e : entries) {
        const QPair<QString, QString> key{e.vendor, e.pack};
        const QString have = latestInstalled.value(key);
        if (have.isEmpty() || !isNewerVersion(e.version, have))
            continue;   // 没装过（不由更新提示管，商店里本来就有）或已是最新

        const int at = seen.value(key, -1);
        if (at >= 0) {
            if (isNewerVersion(e.version, out.updates.at(at).latestVersion)) {
                out.updates[at].latestVersion = e.version;
                out.updates[at].url = e.url;
                out.updates[at].date = e.date;
            }
            continue;
        }
        PackUpdate u;
        u.vendor = e.vendor;
        u.pack = e.pack;
        u.installedVersion = have;
        u.latestVersion = e.version;
        u.url = e.url;
        u.date = e.date;
        seen.insert(key, out.updates.size());
        out.updates.append(u);
    }
    return out;
}

} // namespace McuPack::App
