// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "partition_upgrade.h"

#include <algorithm>

namespace McuPack::Domain {

namespace {
constexpr quint32 kAlign = 512;   // 与 PartitionLayoutValidator::validate 同口径

bool overlaps(const MemoryPartition &a, const MemoryPartition &b)
{
    return a.start < b.start + b.size && b.start < a.start + a.size;
}

void appendByStart(QVector<MemoryPartition> &out, const QVector<MemoryPartition> &in)
{
    QVector<MemoryPartition> sorted = in;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const MemoryPartition &a, const MemoryPartition &b) {
                         return a.start < b.start;
                     });
    out.append(sorted);
}
} // namespace

ProjectStructure classifyStructure(const StructureFacts &facts)
{
    if (!facts.hasPartitionTable && !facts.hasBootLd)
        return facts.partitionCount == 0 ? ProjectStructure::SingleApp
                                         : ProjectStructure::Unknown;
    if (facts.hasPartitionTable && facts.hasBootLd)
        return facts.partitionCount > 0 ? ProjectStructure::BootDualApp
                                        : ProjectStructure::Unknown;
    if (facts.hasPartitionTable)
        return facts.partitionCount > 0 ? ProjectStructure::PartitionedSingle
                                        : ProjectStructure::Unknown;
    // 有 ld/boot.ld 却没有分区表：多 target 生成物缺了一件，不能当正常工程升级
    return ProjectStructure::Unknown;
}

QString structureDisplayName(ProjectStructure structure)
{
    switch (structure) {
    case ProjectStructure::SingleApp:
        return QStringLiteral("单 App 工程（src/user/）");
    case ProjectStructure::PartitionedSingle:
        return QStringLiteral("单 target 分区工程（src/user/）");
    case ProjectStructure::BootDualApp:
        return QStringLiteral("Boot + 双 App 多 target 工程（src/boot/ + src/app/）");
    case ProjectStructure::Unknown:
        break;
    }
    return QStringLiteral("工程结构无法识别");
}

StructureUpgradePlan planStructureUpgrade(const StructureFacts &current,
                                          const QVector<MemoryPartition> &target,
                                          const QString &requestedActiveImage)
{
    StructureUpgradePlan out;
    const auto fail = [&out](const QString &msg) {
        out.check.error = msg;
        return out;
    };

    const ProjectStructure from = classifyStructure(current);
    if (from == ProjectStructure::Unknown)
        return fail(QStringLiteral("工程现状自相矛盾（分区表与 ld/boot.ld 对不上），"
                                   "不能自动升级；请先重新生成工程"));
    if (from == ProjectStructure::BootDualApp)
        return fail(QStringLiteral("工程已经是 Boot + 双 App 多 target 结构，无需升级；"
                                   "只改容量/基址请用「调整分区…」"));

    QVector<MemoryPartition> boots;
    QVector<MemoryPartition> apps;
    QVector<MemoryPartition> params;
    for (const MemoryPartition &p : target) {
        switch (p.kind) {
        case PartitionKind::Boot:  boots.append(p);  break;
        case PartitionKind::App:   apps.append(p);   break;
        case PartitionKind::Param: params.append(p); break;
        }
    }
    if (boots.size() != 1)
        return fail(QStringLiteral("目标布局必须恰好 1 个 BOOT 分区（当前 %1 个）").arg(boots.size()));
    if (apps.size() != 2)
        return fail(QStringLiteral("目标布局必须恰好 2 个 App 分区（当前 %1 个）").arg(apps.size()));
    if (params.size() > 1)
        return fail(QStringLiteral("目标布局最多 1 个 Param 参数区（当前 %1 个）").arg(params.size()));

    QStringList seenNames;
    for (int i = 0; i < target.size(); ++i) {
        const MemoryPartition &p = target.at(i);
        const QString upper = PartitionLayoutValidator::regionName(p.name);
        if (upper.isEmpty())
            return fail(QStringLiteral("第 %1 个分区名称「%2」不是合法标识符"
                                       "（字母/下划线开头，仅字母数字下划线，≤16 字符）")
                            .arg(i + 1)
                            .arg(p.name.isEmpty() ? QStringLiteral("(空)") : p.name));
        if (seenNames.contains(upper, Qt::CaseInsensitive))
            return fail(QStringLiteral("分区名称重复（不区分大小写）：%1").arg(p.name));
        seenNames.append(upper);

        if (p.size == 0 || p.start % kAlign != 0 || p.size % kAlign != 0)
            return fail(QStringLiteral("分区 %1 起止必须 512 字节对齐且长度 > 0"
                                       "（start=0x%2 size=0x%3）")
                            .arg(p.name)
                            .arg(p.start, 8, 16, QLatin1Char('0'))
                            .arg(p.size, 8, 16, QLatin1Char('0')));
        for (int j = 0; j < i; ++j) {
            if (overlaps(p, target.at(j)))
                return fail(QStringLiteral("分区 %1 与 %2 地址区间重叠")
                                .arg(p.name, target.at(j).name));
        }
    }

    // 归一化顺序只有这一处：调用方（ld 三件套 / partitions.h/.c / CMake target）
    // 全部按这个顺序取名字，不再各自 find 第一个 Boot/App。
    appendByStart(out.layout, boots);
    appendByStart(out.layout, apps);
    appendByStart(out.layout, params);

    out.bootName = boots.at(0).name;
    out.appAName = out.layout.at(1).name;
    out.appBName = out.layout.at(2).name;
    // 多 target 工程的启动镜像必须是 BOOT（v2.59 ⑤-a 软启动、三份 ld 锚点同口径）。
    // 传入别的值不报错，但显式记一条 warning，避免"我明明选了 App 却被改掉"的静默感。
    out.activeImage = out.bootName;
    if (!requestedActiveImage.isEmpty()
        && requestedActiveImage.compare(out.bootName, Qt::CaseInsensitive) != 0) {
        out.check.warnings.append(
            QStringLiteral("多 target 工程的启动镜像必须是 BOOT 分区：已按「%1」覆盖传入的「%2」")
                .arg(out.bootName, requestedActiveImage));
    }
    if (from == ProjectStructure::PartitionedSingle) {
        out.check.warnings.append(
            QStringLiteral("原工程是单 target 分区工程，src/partitions.c/.h 与 ld/ 下旧链接脚本"
                           "会被整体重写为多 target 生成物"));
    }

    out.check.ok = true;
    return out;
}

MigrationPlan planUserCodeMigration(const QStringList &userFileNames,
                                    const QStringList &existingAppFileNames)
{
    MigrationPlan plan;
    QStringList seen;
    QStringList reasons;
    for (const QString &name : userFileNames) {
        MigrationItem item;
        item.from = QStringLiteral("src/user/") + name;
        item.to = QStringLiteral("src/app/") + name;
        const bool badPath = name.isEmpty() || name.contains(QLatin1Char('/'))
                             || name.contains(QLatin1Char('\\')) || name == QStringLiteral(".")
                             || name == QStringLiteral("..") || name.contains(QStringLiteral(".."));
        if (badPath) {
            item.kind = MigrationKind::Conflict;
            item.reason = QStringLiteral("文件名含路径分隔符或相对路径：%1").arg(name);
        } else if (existingAppFileNames.contains(name, Qt::CaseInsensitive)) {
            item.kind = MigrationKind::Conflict;
            item.reason = QStringLiteral("src/app/ 下已存在同名文件：%1（不覆盖用户文件）").arg(name);
        } else if (seen.contains(name.toUpper())) {
            item.kind = MigrationKind::Conflict;
            item.reason = QStringLiteral("src/user/ 下有大小写重复的文件名：%1").arg(name);
        } else {
            seen.append(name.toUpper());
        }
        if (item.kind == MigrationKind::Conflict)
            reasons.append(item.reason);
        plan.items.append(item);
    }

    plan.ok = reasons.isEmpty();
    if (!plan.ok) {
        plan.error = QStringLiteral("有 %1 个文件无法迁移，整体放弃：%2")
                         .arg(reasons.size())
                         .arg(reasons.join(QStringLiteral("；")));
    }
    return plan;
}

} // namespace McuPack::Domain
