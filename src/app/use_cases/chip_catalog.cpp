// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "chip_catalog.h"

#include "mcupacktr.h"

#include <QFileInfo>
#include <QHash>
#include <QVersionNumber>
#include <algorithm>

namespace McuPack::App {

int ChipCatalog::deviceCount() const
{
    int total = 0;
    for (const ChipSeries &s : series)
        total += s.entries.size();
    return total;
}

namespace {

struct GroupKey
{
    QString vendor;
    QString family;

    bool operator==(const GroupKey &other) const
    {
        return vendor == other.vendor && family == other.family;
    }
};

inline size_t qHash(const GroupKey &key, size_t seed = 0)
{
    return qHash(key.vendor, seed) ^ qHash(key.family, seed);
}

} // namespace

ChipCatalog buildChipCatalog(const QVector<QPair<QString, Domain::DeviceIndex>> &parsed)
{
    ChipCatalog catalog;
    QHash<GroupKey, int> seriesIndex;
    // key = 器件名（小写）→ {系列号, 系列内条目号}；同名器件跨 pack 只留高版本
    QHash<QString, QPair<int, int>> bestEntry;
    QHash<QString, QVersionNumber> version;

    for (const auto &it : parsed) {
        const QString &packPath = it.first;
        const Domain::DeviceIndex &index = it.second;

        QVector<const Domain::DeviceDescriptor *> chips;
        for (const Domain::DeviceDescriptor &d : index.devices) {
            if (!d.isGenericCore() && !d.name.isEmpty())
                chips << &d;
        }
        if (chips.isEmpty()) {
            // CMSIS 模板核包 / 异常包：整体过滤，名字给人看，不进下拉
            catalog.filteredPacks << (index.packName.isEmpty()
                                          ? QFileInfo(packPath).fileName()
                                          : index.packName);
            continue;
        }
        ++catalog.chipPackCount;

        for (const Domain::DeviceDescriptor *d : chips) {
            const GroupKey key{d->vendorDisplay(), d->family.isEmpty()
                                                          ? Tr::tr("(无系列)")
                                                          : d->family};
            int si = seriesIndex.value(key, -1);
            if (si < 0) {
                si = catalog.series.size();
                seriesIndex.insert(key, si);
                ChipSeries s;
                s.vendor = key.vendor;
                s.family = key.family;
                s.label = QStringLiteral("%1 · %2").arg(key.vendor, key.family);
                catalog.series.append(s);
            }

            const QString nameKey = d->name.toLower();
            const QVersionNumber v = QVersionNumber::fromString(index.packVersion);
            const auto existing = bestEntry.constFind(nameKey);
            if (existing == bestEntry.constEnd()) {
                bestEntry.insert(nameKey, {si, catalog.series[si].entries.size()});
                version.insert(nameKey, v);
                ChipEntry entry;
                entry.device = *d;
                entry.packPath = packPath;
                entry.packName = index.packName;
                entry.packVersion = index.packVersion;
                catalog.series[si].entries.append(entry);
            } else {
                // 同名器件 = 同一颗 die 的旧/新 pack。版本高 ≠ 能生成：
                // 3.1.0 这类纯 Flash 算法包 compile 标签不带 header 属性（包里
                // 也没有设备头文件），按版本号硬选它，REG 模板会以
                // "header 字段为空"拒绝生成。口径：优先留带设备头的描述；
                // 双方都有头或都没头时才按版本号取高。
                ChipEntry &kept =
                    catalog.series[existing.value().first].entries[existing.value().second];
                const bool keptHasHeader = !kept.device.compileHeader.isEmpty();
                const bool candidateHasHeader = !d->compileHeader.isEmpty();
                const bool candidateNewer = v > version.value(nameKey);
                const bool replace = candidateHasHeader
                    ? (!keptHasHeader || candidateNewer)
                    : (!keptHasHeader && candidateNewer);
                if (replace) {
                    // v2.168（M39，§6.6.27）：原胜者降级为备选来源完整保留
                    // （含 DeviceDescriptor 与它此前积累的 alternatives，
                    // 手选零重解析、保序不丢）
                    ChipEntry demoted = kept;
                    version.insert(nameKey, v);
                    ChipEntry entry;
                    entry.device = *d;
                    entry.packPath = packPath;
                    entry.packName = index.packName;
                    entry.packVersion = index.packVersion;
                    entry.alternatives.append(demoted);
                    kept = entry;
                } else {
                    // 落败者进胜者的备选来源（v2.53 起被静默丢弃——M39 口径：
                    // 多来源的内存映射差异不能吞掉，用户要看得见、选得了）
                    ChipEntry alt;
                    alt.device = *d;
                    alt.packPath = packPath;
                    alt.packName = index.packName;
                    alt.packVersion = index.packVersion;
                    kept.alternatives.append(alt);
                }
            }
        }
    }

    std::sort(catalog.series.begin(), catalog.series.end(),
              [](const ChipSeries &a, const ChipSeries &b) { return a.label < b.label; });
    for (ChipSeries &s : catalog.series) {
        std::sort(s.entries.begin(), s.entries.end(),
                  [](const ChipEntry &a, const ChipEntry &b) {
                      return a.device.name < b.device.name;
                  });
    }
    catalog.filteredPacks.sort();
    return catalog;
}

QStringList chipSourceLabels(const ChipEntry &entry)
{
    QStringList out;
    out.reserve(1 + entry.alternatives.size());
    out << QStringLiteral("%1 %2").arg(entry.packName, entry.packVersion);
    for (const ChipEntry &alt : entry.alternatives)
        out << QStringLiteral("%1 %2").arg(alt.packName, alt.packVersion);
    return out;
}

} // namespace McuPack::App
