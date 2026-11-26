// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "installed_packs.h"

#include "mcupacktr.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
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
            *error = Tr::tr("无法读取已装索引：%1").arg(f.fileName());
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray()) {
        if (error)
            *error = Tr::tr("已装索引格式损坏：%1").arg(f.fileName());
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
            *error = Tr::tr("无法写入已装索引：%1").arg(f.fileName());
        return false;
    }
    // v2.119：write 返回值必须查——否则磁盘满时 commit 仍成功，落半截 json
    // 让 load() 走"格式损坏"分支，所有已装 pack 显示为未安装（同 pack_index.cpp:162）。
    const QByteArray bytes = QJsonDocument(arr).toJson(QJsonDocument::Indented);
    if (f.write(bytes) != qint64(bytes.size())) {
        if (error)
            *error = Tr::tr("已装索引写入失败：%1").arg(f.errorString());
        return false;
    }
    if (!f.commit()) {
        if (error)
            *error = Tr::tr("已装索引写入失败：%1").arg(f.errorString());
        return false;
    }
    return true;
}

bool InstalledPacks::upsert(const QString &packsRoot, const InstalledPackRecord &record,
                            QString *error)
{
    // D24：读改写全程持锁。QSaveFile 只保证单次写原子，挡不住 load→save 窗口
    // 竞态——并发安装（多入口 / 跨进程）不加锁时后写覆盖前写，登记丢失。
    // 先建目录：QLockFile 不会自动补父目录，首次安装 store/ 不存在时锁文件
    // 创建会报 ERROR_PATH_NOT_FOUND（实测 error 3）。
    QDir().mkpath(QDir(packsRoot).filePath(QStringLiteral("store")));
    QLockFile lock(installedJsonPath(packsRoot) + QStringLiteral(".lock"));
    if (!lock.lock()) {
        if (error)
            *error = Tr::tr("无法锁定已装索引（另一个安装正在进行？）");
        return false;
    }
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
