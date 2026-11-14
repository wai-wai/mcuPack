// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.56 M70-③：OTA 第一期的槽判定用例。
//
// 分区几何是编译期事实（M68 定盘）：生成物 src/partitions.c 的常量表是唯一来源，
// 这里按我们生成的固定格式解析（不猜用户手写文件）；运行期活动镜像从探针读回的
// 参数区双槽记录解码（domain/rt_table），无表/全无效回落第一个 App——与 boot 跳转
// 样板的语义逐字一致（按名找 App 优先、不命中回落第一个）。

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>
#include <optional>

namespace McuPack::App {

// 与生成物 partitions.h 的 MCUPACK_PARTITION_KIND_* 一致
constexpr int OtaPartitionKindBoot = 0;
constexpr int OtaPartitionKindApp = 1;
constexpr int OtaPartitionKindParam = 2;

struct OtaPartition
{
    QString name;    // 大写（生成物里就是大写）
    int kind = OtaPartitionKindApp;
    quint32 start = 0;
    quint32 size = 0;
};

// 解析生成物 src/partitions.c：吃形如
//   { MCUPACK_PARTITION_MAGIC, "OTA_A", MCUPACK_PARTITION_KIND_APP, 0x08004000u, 0x3C000u },
// 的表项。解析不到任何表项时报人话（文件不是我们生成的那套格式）。
QVector<OtaPartition> parseGeneratedPartitionTable(const QString &partitionsC, QString *error);

struct OtaSlotPlan
{
    QString activeName;      // 当前活动的 App 分区名
    quint32 activeBase = 0;
    QString backupName;      // 备用（本次要烧的）App 分区名
    quint32 backupBase = 0;
    quint32 paramBase = 0;
    quint32 slotSize = 0;    // 运行期表槽距（domain::rtSlotSize）
    int writeSlot = 0;       // 运行期表要写的槽（0/1）
    quint32 writeAddress = 0;   // paramBase + writeSlot*slotSize
    quint32 nextSeq = 1;
    bool fromTable = false;  // false = 无表/全无效，本次是首 update（回落语义）
};

// 判槽：双槽记录字节由调用方经探针读回（--read-memory，两槽各取 40 字节，空 = 无效）。
// 规则：活动 = 表记录 active 名命中 App 优先，不命中/无表回落第一个 App（与 boot 跳转
// 样板同语义）；备用 = 另一个 App；写槽与 seq 由 Domain::chooseRtSlots 给（防断电不变量）。
// 单 App 分区 / 无参数区 → 报人话。
std::optional<OtaSlotPlan> resolveOtaSlots(const QVector<OtaPartition> &partitions,
                                           const QString &deviceName,
                                           const QByteArray &slot0Bytes,
                                           const QByteArray &slot1Bytes,
                                           QString *error);

} // namespace McuPack::App
