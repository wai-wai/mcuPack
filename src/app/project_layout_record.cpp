// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "project_layout_record.h"

#include <QJsonArray>
#include <QJsonValue>

#include <cmath>

namespace McuPack::App {

namespace {

QString kindToJson(Domain::PartitionKind kind)
{
    switch (kind) {
    case Domain::PartitionKind::Boot:  return QStringLiteral("boot");
    case Domain::PartitionKind::App:   return QStringLiteral("app");
    case Domain::PartitionKind::Param: return QStringLiteral("param");
    }
    return {};
}

bool kindFromJson(const QString &text, Domain::PartitionKind *out)
{
    if (text == QLatin1String("boot"))       *out = Domain::PartitionKind::Boot;
    else if (text == QLatin1String("app"))   *out = Domain::PartitionKind::App;
    else if (text == QLatin1String("param")) *out = Domain::PartitionKind::Param;
    else return false;
    return true;
}

// 32 位无符号整数在 JSON 里用数字（QJsonValue 的 qint64 精确表示），
// 不用十六进制字符串——回读时少一层解析，也避免大小写/前缀歧义。
bool readU32(const QJsonObject &obj, const QString &key, const QString &where,
             quint32 *out, QString *error)
{
    const QJsonValue v = obj.value(key);
    if (!v.isDouble()) {
        if (error)
            *error = QStringLiteral("layout.%1 缺 %2 或不是整数").arg(where, key);
        return false;
    }
    const double d = v.toDouble();
    if (d < 0.0 || d > 4294967295.0 || d != std::floor(d)) {
        if (error)
            *error = QStringLiteral("layout.%1 的 %2 不是 32 位无符号整数（读到 %3）")
                         .arg(where, key, QString::number(d, 'g', 15));
        return false;
    }
    *out = static_cast<quint32>(d);
    return true;
}

QString kindDisplay(Domain::PartitionKind kind)
{
    switch (kind) {
    case Domain::PartitionKind::Boot:  return QStringLiteral("BOOT");
    case Domain::PartitionKind::App:   return QStringLiteral("APP");
    case Domain::PartitionKind::Param: return QStringLiteral("PARAM");
    }
    return QStringLiteral("?");
}

} // namespace

QJsonObject layoutSectionToJson(const Domain::PartitionLayout &layout, bool multiTarget)
{
    QJsonArray parts;
    for (const Domain::MemoryPartition &p : layout.partitions) {
        QJsonObject item;
        item.insert(QStringLiteral("name"), p.name);
        item.insert(QStringLiteral("kind"), kindToJson(p.kind));
        item.insert(QStringLiteral("start"), QJsonValue(static_cast<qint64>(p.start)));
        item.insert(QStringLiteral("size"), QJsonValue(static_cast<qint64>(p.size)));
        parts.append(item);
    }
    QJsonObject section;
    section.insert(QStringLiteral("schema"), layoutSchemaId());
    section.insert(QStringLiteral("multiTarget"), multiTarget);
    section.insert(QStringLiteral("activeImage"), layout.activeImage);
    section.insert(QStringLiteral("partitions"), parts);
    return section;
}

LayoutRecordResult readLayoutSection(const QJsonObject &root)
{
    LayoutRecordResult out;
    const QJsonValue value = root.value(QStringLiteral("layout"));
    if (value.isUndefined())     // 老工程：没有这一段，正常
        return out;
    if (!value.isObject()) {
        out.ok = false;
        out.error = QStringLiteral("mcu_project.json 的 layout 段不是对象");
        return out;
    }

    const QJsonObject section = value.toObject();
    out.record.present = true;
    out.record.schema = section.value(QStringLiteral("schema")).toString();
    if (out.record.schema != layoutSchemaId()) {
        out.ok = false;
        out.error = QStringLiteral("layout.schema 是「%1」，本版本只认 %2")
                        .arg(out.record.schema.isEmpty() ? QStringLiteral("(空)")
                                                         : out.record.schema,
                             layoutSchemaId());
        return out;
    }
    const QJsonValue mt = section.value(QStringLiteral("multiTarget"));
    if (!mt.isBool()) {
        out.ok = false;
        out.error = QStringLiteral("layout.multiTarget 缺失或不是布尔值");
        return out;
    }
    out.record.multiTarget = mt.toBool();
    out.record.activeImage = section.value(QStringLiteral("activeImage")).toString();
    if (out.record.activeImage.isEmpty()) {
        out.ok = false;
        out.error = QStringLiteral("layout.activeImage 缺失或为空");
        return out;
    }
    const QJsonValue partsValue = section.value(QStringLiteral("partitions"));
    if (!partsValue.isArray()) {
        out.ok = false;
        out.error = QStringLiteral("layout.partitions 缺失或不是数组");
        return out;
    }

    const QJsonArray parts = partsValue.toArray();
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const QString where = QStringLiteral("partitions[%1]").arg(i);
        const QJsonObject item = parts.at(i).toObject();
        const QString name = item.value(QStringLiteral("name")).toString();
        if (name.isEmpty()) {
            out.ok = false;
            out.error = QStringLiteral("layout.%1 缺 name").arg(where);
            return out;
        }
        Domain::PartitionKind kind = Domain::PartitionKind::App;
        if (!kindFromJson(item.value(QStringLiteral("kind")).toString(), &kind)) {
            out.ok = false;
            out.error = QStringLiteral("layout.%1 的 kind 只认 boot/app/param（读到「%2」）")
                            .arg(where, item.value(QStringLiteral("kind")).toString());
            return out;
        }
        quint32 start = 0;
        quint32 size = 0;
        if (!readU32(item, QStringLiteral("start"), where, &start, &out.error)
            || !readU32(item, QStringLiteral("size"), where, &size, &out.error)) {
            out.ok = false;
            return out;
        }
        out.record.partitions.append(Domain::MemoryPartition{name, kind, start, size});
    }
    return out;
}

bool layoutRecordMatches(const ProjectLayoutRecord &record,
                         const Domain::PartitionLayout &layout, bool multiTarget,
                         QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };
    if (!record.present)
        return fail(QStringLiteral("mcu_project.json 缺 layout 段（结构升级必须回写布局）"));
    if (record.schema != layoutSchemaId())
        return fail(QStringLiteral("layout.schema 是「%1」，应为 %2").arg(record.schema,
                                                                        layoutSchemaId()));
    if (record.multiTarget != multiTarget)
        return fail(QStringLiteral("layout.multiTarget 与结构升级结果不一致"));
    if (record.activeImage.compare(layout.activeImage, Qt::CaseInsensitive) != 0)
        return fail(QStringLiteral("layout.activeImage「%1」与实际启动镜像「%2」不一致")
                        .arg(record.activeImage, layout.activeImage));
    if (record.partitions.size() != layout.partitions.size())
        return fail(QStringLiteral("layout.partitions 有 %1 项，实际布局有 %2 项")
                        .arg(record.partitions.size()).arg(layout.partitions.size()));
    for (qsizetype i = 0; i < layout.partitions.size(); ++i) {
        const Domain::MemoryPartition &want = layout.partitions.at(i);
        const Domain::MemoryPartition &got = record.partitions.at(i);
        if (got.name.compare(want.name, Qt::CaseInsensitive) != 0
            || got.kind != want.kind || got.start != want.start || got.size != want.size) {
            return fail(QStringLiteral("layout.partitions[%1] 与实际布局不一致"
                                       "（JSON：%2/%3/0x%4/0x%5；实际：%6/%7/0x%8/0x%9）")
                            .arg(i)
                            .arg(got.name, kindDisplay(got.kind))
                            .arg(got.start, 8, 16, QLatin1Char('0'))
                            .arg(got.size, 8, 16, QLatin1Char('0'))
                            .arg(want.name, kindDisplay(want.kind))
                            .arg(want.start, 8, 16, QLatin1Char('0'))
                            .arg(want.size, 8, 16, QLatin1Char('0')));
        }
    }
    return true;
}

} // namespace McuPack::App
