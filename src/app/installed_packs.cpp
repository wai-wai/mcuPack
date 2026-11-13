// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "installed_packs.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace McuPack::App {

namespace {
QString installedJsonPath(const QString &packsRoot)
{
    return QDir(packsRoot).filePath(QStringLiteral("store/installed.json"));
}

QJsonObject toJson(const InstalledPackRecord &r)
{
    QJsonObject o;
    o.insert(QStringLiteral("vendor"), r.vendor);
    o.insert(QStringLiteral("pack"), r.pack);
    o.insert(QStringLiteral("version"), r.version);
    o.insert(QStringLiteral("sha256"), r.sha256);
    o.insert(QStringLiteral("installedAt"), r.installedAt);
    o.insert(QStringLiteral("url"), r.url);
    return o;
}

InstalledPackRecord fromJson(const QJsonObject &o)
{
    InstalledPackRecord r;
    r.vendor = o.value(QStringLiteral("vendor")).toString();
    r.pack = o.value(QStringLiteral("pack")).toString();
    r.version = o.value(QStringLiteral("version")).toString();
    r.sha256 = o.value(QStringLiteral("sha256")).toString();
    r.installedAt = o.value(QStringLiteral("installedAt")).toString();
    r.url = o.value(QStringLiteral("url")).toString();
    return r;
}
} // namespace

QVector<InstalledPackRecord> InstalledPacks::load(const QString &packsRoot, QString *error)
{
    if (error)
        error->clear();
    QFile f(installedJsonPath(packsRoot));
    if (!f.exists())
        return {};                                  // 首次安装：不算错
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法读取已装索引：%1").arg(f.fileName());
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray()) {
        if (error)
            *error = QStringLiteral("已装索引格式损坏：%1").arg(f.fileName());
        return {};
    }
    QVector<InstalledPackRecord> out;
    const QJsonArray arr = doc.array();
    out.reserve(arr.size());
    for (const QJsonValue &v : arr)
        out.append(fromJson(v.toObject()));
    return out;
}

bool InstalledPacks::save(const QString &packsRoot, const QVector<InstalledPackRecord> &records,
                          QString *error)
{
    if (error)
        error->clear();
    QDir().mkpath(QDir(packsRoot).filePath(QStringLiteral("store")));
    QJsonArray arr;
    for (const InstalledPackRecord &r : records)
        arr.append(toJson(r));
    QSaveFile f(installedJsonPath(packsRoot));
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("无法写入已装索引：%1").arg(f.fileName());
        return false;
    }
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error)
            *error = QStringLiteral("已装索引写入失败：%1").arg(f.errorString());
        return false;
    }
    return true;
}

bool InstalledPacks::upsert(const QString &packsRoot, const InstalledPackRecord &record,
                            QString *error)
{
    QVector<InstalledPackRecord> records = load(packsRoot, error);
    if (error && !error->isEmpty())
        return false;
    for (InstalledPackRecord &r : records) {
        if (r.vendor == record.vendor && r.pack == record.pack
            && r.version == record.version) {
            r = record;   // 重装同版本：覆盖登记（目录重解压）
            return save(packsRoot, records, error);
        }
    }
    records.append(record);
    return save(packsRoot, records, error);
}

bool InstalledPacks::isInstalled(const QVector<InstalledPackRecord> &records,
                                 const QString &vendor, const QString &pack,
                                 const QString &version)
{
    for (const InstalledPackRecord &r : records) {
        if (r.vendor == vendor && r.pack == pack && r.version == version)
            return true;
    }
    return false;
}

} // namespace McuPack::App
