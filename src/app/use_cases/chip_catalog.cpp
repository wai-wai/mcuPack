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
                const ChipEntry &kept =
                    catalog.series[existing.value().first].entries[existing.value().second];
                const bool keptHasHeader = !kept.device.compileHeader.isEmpty();
                const bool candidateHasHeader = !d->compileHeader.isEmpty();
                const bool candidateNewer = v > version.value(nameKey);
                const bool replace = candidateHasHeader
                    ? (!keptHasHeader || candidateNewer)
                    : (!keptHasHeader && candidateNewer);
                if (replace) {
                    version.insert(nameKey, v);
                    ChipEntry entry;
                    entry.device = *d;
                    entry.packPath = packPath;
                    entry.packName = index.packName;
                    entry.packVersion = index.packVersion;
                    catalog.series[existing.value().first].entries[existing.value().second] = entry;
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

} // namespace McuPack::App
