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

        if (p.kind == PartitionKind::App)
            ++appCount;
        else if (p.kind == PartitionKind::Boot)
            ++bootCount;

        if (p.size == 0 || p.start % kAlign != 0 || p.size % kAlign != 0) {
            return fail(QStringLiteral("分区 %1 起止必须 512 字节对齐且长度 > 0"
                                       "（当前 start=0x%2 size=0x%3）")
                            .arg(p.name)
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

        if (p.kind != PartitionKind::Param && p.name == layout.activeImage)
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
