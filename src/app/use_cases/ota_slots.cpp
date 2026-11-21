// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ota_slots.h"

#include "mcupacktr.h"
#include "rt_table.h"

#include <QRegularExpression>

namespace McuPack::App {

QVector<OtaPartition> parseGeneratedPartitionTable(const QString &partitionsC, QString *error)
{
    QVector<OtaPartition> out;
    // 生成器渲染的固定格式（project_renderer.cpp 的 partitionsTableSource）：
    //   { MCUPACK_PARTITION_MAGIC, "BOOT", MCUPACK_PARTITION_KIND_BOOT, 0x08000000u, 0x4000u },
    static const QRegularExpression re(
        QStringLiteral("\\{\\s*MCUPACK_PARTITION_MAGIC\\s*,\\s*\"([A-Za-z0-9_]+)\"\\s*,\\s*")
        + QStringLiteral("MCUPACK_PARTITION_KIND_(BOOT|APP|PARAM)\\s*,\\s*0x([0-9A-Fa-f]+)u?\\s*,\\s*")
        + QStringLiteral("0x([0-9A-Fa-f]+)u?\\s*\\}"));
    QRegularExpressionMatchIterator it = re.globalMatch(partitionsC);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        OtaPartition p;
        p.name = m.captured(1).toUpper();
        const QString kind = m.captured(2);
        p.kind = kind == QLatin1String("BOOT") ? OtaPartitionKindBoot
               : kind == QLatin1String("PARAM") ? OtaPartitionKindParam
                                                : OtaPartitionKindApp;
        p.start = m.captured(3).toUInt(nullptr, 16);
        p.size = m.captured(4).toUInt(nullptr, 16);
        out.append(p);
    }
    if (out.isEmpty() && error)
        *error = Tr::tr("src/partitions.c 里没有认出分区表——该文件应由 McuPack 生成，"
                        "请确认选的是工程源码目录");
    return out;
}

std::optional<OtaSlotPlan> resolveOtaSlots(const QVector<OtaPartition> &partitions,
                                           const QString &deviceName,
                                           const QByteArray &slot0Bytes,
                                           const QByteArray &slot1Bytes,
                                           QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return std::nullopt;
    };

    const OtaPartition *param = nullptr;
    QVector<const OtaPartition *> apps;
    for (const OtaPartition &p : partitions) {
        if (p.kind == OtaPartitionKindParam && !param)
            param = &p;
        else if (p.kind == OtaPartitionKindApp)
            apps.append(&p);
    }
    if (!param)
        return fail(Tr::tr("该工程没有参数分区（PARAM），无处保存运行期表——"
                           "请在向导分区页加一个 PARAM 分区后重新生成"));
    if (apps.size() < 2)
        return fail(Tr::tr("该工程未启用双分区，无备用槽可更新"
                           "（分区表里 App 分区不足两个）"));
    // 空槽名会让上层拿槽名做下标/配对（如 ota_update_dialog 按 backupName 尾字母
    // 猜镜像名 .at(0)），前置拦下不产出带空槽名的计划
    for (const OtaPartition *app : apps) {
        if (app->name.isEmpty())
            return fail(Tr::tr("分区表里出现没有名字的 App 分区——"
                               "src/partitions.c 应由 McuPack 生成后使用"));
    }

    // 双槽记录解码 + 仲裁（防断电不变量在 domain/rt_table）
    const auto v0 = Domain::decodeRtRecord(slot0Bytes);
    const auto v1 = Domain::decodeRtRecord(slot1Bytes);
    const Domain::RtSlotChoice choice =
        Domain::chooseRtSlots(v0.has_value(), v0 ? v0->seq : 0u,
                              v1.has_value(), v1 ? v1->seq : 0u);

    OtaSlotPlan plan;
    plan.paramBase = param->start;
    plan.slotSize = Domain::rtSlotSize(deviceName);
    plan.writeSlot = choice.writeSlot;
    plan.writeAddress = plan.paramBase + quint32(choice.writeSlot) * plan.slotSize;
    plan.nextSeq = choice.nextSeq;
    plan.fromTable = choice.bestSlot >= 0;

    // 活动 = 表记录 active 名命中 App 优先；不命中/无表回落第一个 App（boot 同语义）
    const QString wanted = plan.fromTable ? (choice.bestSlot == 0 ? v0->active : v1->active)
                                          : QString();
    const OtaPartition *active = apps.first();
    if (!wanted.isEmpty()) {
        for (const OtaPartition *app : apps) {
            if (app->name.compare(wanted, Qt::CaseInsensitive) == 0) {
                active = app;
                break;
            }
        }
    }
    // 备用 = 另一个 App（表里只有两个 App，取不等于活动的那个）
    const OtaPartition *backup = apps.first();
    for (const OtaPartition *app : apps) {
        if (app != active) {
            backup = app;
            break;
        }
    }
    if (backup == active)
        return fail(Tr::tr("分区表里只认出一个 App 分区，无法确定备用槽"));

    plan.activeName = active->name;
    plan.activeBase = active->start;
    plan.backupName = backup->name;
    plan.backupBase = backup->start;
    return plan;
}

} // namespace McuPack::App
