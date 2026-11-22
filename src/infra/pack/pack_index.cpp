// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_index.h"

#include "mcupacktr.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QXmlStreamReader>

namespace McuPack::Infra {

namespace {
// 拼完整包下载地址：pidx 的 url 是 pdsc 基地址（通常带尾斜杠），
// 包文件名按 CMSIS 约定 <vendor>.<pack>.<version>.pack
QString packDownloadUrl(const PackIndexEntry &e)
{
    const QString name = QStringLiteral("%1.%2.%3.pack")
                             .arg(e.vendor, e.pack, e.version);
    QString base = e.url;
    if (!base.endsWith(QLatin1Char('/')))
        base += QLatin1Char('/');
    return base + name;
}
} // namespace

QVector<PackIndexEntry> PackIndexParser::parse(const QByteArray &xml,
                                               QString *error,
                                               const Limits &limits)
{
    if (error)
        error->clear();
    if (xml.size() > limits.maxBytes) {
        if (error)
            *error = Tr::tr("索引超出大小上限（%1 字节）").arg(limits.maxBytes);
        return {};
    }

    QVector<PackIndexEntry> out;
    int elements = 0;
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        const auto type = r.readNext();
        if (type == QXmlStreamReader::StartElement) {
            if (++elements > limits.maxElements) {
                if (error)
                    *error = Tr::tr("索引元素数超出上限（%1）").arg(limits.maxElements);
                return {};
            }
            if (r.name() != QLatin1String("pdsc"))
                continue;
            // 只认 <releases> 直接子级之外的都无妨——pidx 里叫 pdsc 的元素只有这一种语义
            const QXmlStreamAttributes a = r.attributes();
            PackIndexEntry e;
            e.vendor  = a.value(QLatin1String("vendor")).toString().trimmed();
            e.pack    = a.value(QLatin1String("name")).toString().trimmed();
            e.version = a.value(QLatin1String("version")).toString().trimmed();
            e.url     = a.value(QLatin1String("url")).toString().trimmed();
            e.date    = a.value(QLatin1String("date")).toString().trimmed();
            bool ok = false;
            const qint64 sz = a.value(QLatin1String("size")).toLongLong(&ok);
            if (ok && sz > 0)
                e.size = sz;
            // 缺关键字段的条目跳过（缓存里可能混有引用外部索引的占位条目）
            if (e.vendor.isEmpty() || e.pack.isEmpty() || e.version.isEmpty())
                continue;
            e.url = packDownloadUrl(e);
            out.append(e);
        }
    }
    if (r.hasError()) {
        if (error)
            *error = Tr::tr("索引 XML 解析失败：%1（行 %2）")
                         .arg(r.errorString())
                         .arg(r.lineNumber());
        return {};
    }
    if (out.isEmpty()) {
        if (error)
            *error = Tr::tr("索引里没有可用的 pack 条目");
        return {};
    }
    return out;
}

// ---------------------------------------------------------------- PackIndexCache

PackIndexCache::PackIndexCache(QString packsRoot)
    : m_packsRoot(std::move(packsRoot))
{
    if (!m_packsRoot.isEmpty())
        m_packsRoot = QDir::cleanPath(m_packsRoot);
}

QString PackIndexCache::filePath() const
{
    return QDir(m_packsRoot).filePath(QStringLiteral("store/index.pidx"));
}

bool PackIndexCache::exists() const
{
    return QFileInfo::exists(filePath());
}

bool PackIndexCache::isFresh(qint64 maxAgeMs) const
{
    const QFileInfo fi(filePath());
    if (!fi.isFile())
        return false;
    const qint64 age = fi.lastModified().msecsTo(QDateTime::currentDateTime());
    return age >= 0 && age < maxAgeMs;
}

qint64 PackIndexCache::ageMs() const
{
    const QFileInfo fi(filePath());
    if (!fi.isFile())
        return -1;
    const qint64 age = fi.lastModified().msecsTo(QDateTime::currentDateTime());
    return age < 0 ? 0 : age;
}

QString formatCacheAge(qint64 ageMs)
{
    if (ageMs < 0)
        return Tr::tr("未知时间");
    const qint64 minutes = qMax<qint64>(1, ageMs / 60000);
    if (minutes < 60)
        return Tr::tr("%1 分钟前").arg(minutes);
    const qint64 hours = minutes / 60;
    if (hours < 24)
        return Tr::tr("%1 小时前").arg(hours);
    return Tr::tr("%1 天前").arg(hours / 24);
}

bool PackIndexCache::load(QVector<PackIndexEntry> *entries, QString *error) const
{
    QFile f(filePath());
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = Tr::tr("无法读取本地索引缓存：%1").arg(filePath());
        return false;
    }
    const QByteArray xml = f.readAll();
    *entries = PackIndexParser::parse(xml, error);
    return entries->isEmpty() ? false : true;
}

bool PackIndexCache::save(const QByteArray &xml, QString *error) const
{
    QDir().mkpath(QDir(m_packsRoot).filePath(QStringLiteral("store")));
    QSaveFile f(filePath());
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = Tr::tr("无法写入索引缓存：%1").arg(filePath());
        return false;
    }
    if (f.write(xml) != qint64(xml.size())) {
        if (error)
            *error = Tr::tr("索引缓存写入失败：%1").arg(f.errorString());
        return false;
    }
    if (!f.commit()) {
        if (error)
            *error = Tr::tr("索引缓存写入失败：%1").arg(f.errorString());
        return false;
    }
    return true;
}

} // namespace McuPack::Infra
