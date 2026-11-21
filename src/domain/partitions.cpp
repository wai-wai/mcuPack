// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "partitions.h"

#include <QRegularExpression>

namespace McuPack::Domain {

namespace {
constexpr quint32 kAlign = 512;
constexpr int kNameMax = 16;

const QRegularExpression &identifierRe()
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    return re;
}
} // namespace

QString PartitionLayoutValidator::regionName(const QString &name)
{
    if (!identifierRe().match(name).hasMatch() || name.size() > kNameMax)
        return {};
    return name.toUpper();
}

bool PartitionLayoutValidator::validate(const PartitionLayout &layout,
                                        const DeviceDescriptor &dev, QString *error)
{
    if (layout.isEmpty())
        return true;

    const MemoryRegion *code = dev.codeMemory();
    if (!code || code->size == 0) {
        if (error)
            *error = QStringLiteral("器件 %1 没有可用的代码区（IROM1/startup），无法分区")
                         .arg(dev.name);
        return false;
    }

    auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };

    // A12：对齐粒度取共识粒度与器件 Flash 页大小的较大者。F1 驱动按整页擦除，
    // 分区起点/长度若不按页对齐，擦除会向下取整越界、静默擦掉相邻分区的首页。
    // 页大小从 pdsc 密度宏推导（与驱动 RT_PAGE_SIZE 同源）；非 F1/未知退回 512。
    const quint32 pageSize = dev.flashPageSize();
    const quint32 align = qMax(kAlign, pageSize);
    const QString alignNote = (pageSize > kAlign)
                                  ? QStringLiteral("%1 字节（器件 Flash 页大小）").arg(align)
                                  : QStringLiteral("512 字节");

    int appCount = 0;
    int bootCount = 0;
    bool activeValid = false;
    for (int i = 0; i < layout.partitions.size(); ++i) {
        const MemoryPartition &p = layout.partitions.at(i);

        const QString upper = regionName(p.name);
        if (upper.isEmpty())
            return fail(QStringLiteral("分区 %1 名称「%2」不是合法标识符（字母/下划线开头，"
                                        "仅字母数字下划线，≤16 字符）")
                            .arg(i + 1)
                            .arg(p.name.isEmpty() ? QStringLiteral("(空)") : p.name));
        for (int j = 0; j < i; ++j) {
            if (regionName(layout.partitions.at(j).name) == upper) {
                return fail(QStringLiteral("分区名称重复（不区分大小写）：%1").arg(p.name));
            }
        }

        // D42：RAM/RAM2 是 ld 脚本保留的 MEMORY 区名（数据区，分区之外的
        // (rwx) region）。分区名撞上会生成重名 region 的必失败链接脚本，
        // 且符号 __RAM_BASE 也会被 __RAM_BASE_SIZE 之类搅乱——校验期拦下。
        if (upper == QLatin1String("RAM") || upper == QLatin1String("RAM2")) {
            return fail(QStringLiteral("分区名称「%1」是保留区名（RAM/RAM2 留给数据区，"
                                        "不可用作分区名）")
                            .arg(p.name));
        }

        if (p.kind == PartitionKind::App)
            ++appCount;
        else if (p.kind == PartitionKind::Boot)
            ++bootCount;

        if (p.size == 0 || p.start % align != 0 || p.size % align != 0) {
            return fail(QStringLiteral("分区 %1 起止必须按 %2对齐且长度 > 0"
                                       "（当前 start=0x%3 size=0x%4）")
                            .arg(p.name, alignNote)
                            .arg(p.start, 8, 16, QLatin1Char('0'))
                            .arg(p.size, 8, 16, QLatin1Char('0')));
        }

        // 溢出安全的包含判断：p 在 [code->start, code->start + code->size] 内
        if (p.start < code->start || p.size > code->size
            || p.start - code->start > code->size - p.size) {
            return fail(QStringLiteral("分区 %1 超出器件代码区 %2 [0x%3, 0x%4)")
                            .arg(p.name, code->id)
                            .arg(code->start, 8, 16, QLatin1Char('0'))
                            .arg(code->start + code->size, 8, 16, QLatin1Char('0')));
        }

        for (int j = 0; j < i; ++j) {
            const MemoryPartition &q = layout.partitions.at(j);
            const bool overlap = p.start < q.start + q.size && q.start < p.start + p.size;
            if (overlap)
                return fail(QStringLiteral("分区 %1 与 %2 地址区间重叠").arg(p.name, q.name));
        }

        // 与名称查重/保留名同口径：activeImage 匹配不区分大小写
        if (p.kind != PartitionKind::Param
            && p.name.compare(layout.activeImage, Qt::CaseInsensitive) == 0)
            activeValid = true;
    }

    if (appCount == 0)
        return fail(QStringLiteral("分区布局至少需要一个 App 分区"));
    if (appCount > 2)
        return fail(QStringLiteral("App 分区最多 2 个（当前 %1 个）——OTA 双槽语义只覆盖两个应用槽")
                        .arg(appCount));
    if (bootCount > 2)
        return fail(QStringLiteral("BOOT 分区最多 2 个（当前 %1 个）——引导双 bank 冗余上限")
                        .arg(bootCount));
    if (!activeValid) {
        return fail(QStringLiteral("activeImage「%1」必须是布局内某个 Boot/App 分区的名称")
                        .arg(layout.activeImage.isEmpty() ? QStringLiteral("(空)")
                                                          : layout.activeImage));
    }
    return true;
}

} // namespace McuPack::Domain
