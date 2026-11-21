// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M70-③（v2.56）：运行期活动镜像表的记录拼装/解码与槽选择——OTA 第一期的纯函数田。
//
// 与生成器渲染的 src/partition_store.c（M68-③，v2.50；M70-⑤ 起 v2）逐字对齐：
//   记录 48 字节 = magic(4,LE) + version(4,LE) + seq(4,LE) + active[24]
//                + attempts(4,LE) + crc(4,LE)，
//   CRC-32 覆盖前 40 字节（反射 poly 0xEDB88320，初值/终值 0xFFFFFFFF）。
//   读 = 双槽过 magic+version+CRC 三关、seq 带符号差取最新；
//   写 = 永远只写「最旧」槽（最新槽^1，全无效写槽 0、seq=1）——写一半断电只伤旧槽。
//   v1 记录（无 attempts 字段）被 version 闸拒收：视为无效槽回落编译期兜底。
// 这里不认识任何器件寄存器（防断电不变量在生成物侧把关），只做字节与判定。

#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

namespace McuPack::Domain {

// 与 partitions.h 的 MCUPACK_RT_MAGIC（"MPTR"）/ VERSION / 记录几何一致
constexpr quint32 RtMagic = 0x4D505452u;
constexpr quint32 RtVersion = 2u;
constexpr int RtRecordSize = 48;   // 4+4+4+24+4+4
constexpr int RtCrcLen = 40;       // crc 字段之前的全部字节

// CRC-32（反射 poly 0xEDB88320，无表逐位）——与 partition_store.c 的 rt_crc32 同源同值
quint32 rtCrc32(const quint8 *data, quint32 len);

// 拼一条 48 字节记录：active 名按分区名惯例（大写、NUL 结尾、最多 23 字符），
// 超长截断——与生成物侧的拷贝循环同语义。attempts：探针切表一律写 0
//（切换即确认，新槽从零计数——与生成物侧 mcupack_rt_save 同语义）。
// 含非 Latin1 字符的名字返回空 QByteArray（toLatin1 会静默变 '?'，落表即脏数据）。
QByteArray assembleRtRecord(quint32 seq, const QString &activeName, quint32 attempts = 0);

struct RtRecordView
{
    quint32 seq = 0;
    QString active;
    quint32 attempts = 0;
};

// 解码一个记录槽：须传完整 48 字节（RtRecordSize，CRC 字段在第 40..43 字节），
// 少于 48 直接 nullopt；magic/version/CRC 任一关不过也返回 nullopt。
// D76：旧注释声称仅看前 40 字节，与实现（size < 48 即拒、get32(40) 读 CRC）矛盾，
// 按旧口径传 40B 会全槽误判无效并触发重写槽 0——调用方务必传整槽。
std::optional<RtRecordView> decodeRtRecord(const QByteArray &slotBytes);

struct RtSlotChoice
{
    int bestSlot = -1;     // 最新有效槽；全无效 -1
    int writeSlot = 0;     // 要写的槽 = best^1；全无效 0
    quint32 nextSeq = 1;   // best 有效 = best.seq+1；否则 1
};

// 双槽仲裁（seq 用 int32_t 带符号差比较，回绕时分得出新旧——与 rt_best_slot 同式）
RtSlotChoice chooseRtSlots(bool slot0Valid, quint32 seq0, bool slot1Valid, quint32 seq1);

// 槽距 = 擦除单元，与生成器 partitions.h 的 #if 同条件：
// F1 高密度/互联/XL 页 2KB（子家族 05/07 = CL 连接型；尺寸位 C/D/E = HD；G = XL），
// 其余家族（含 F4 等）1KB。认不出按 1KB（宁小勿大——多擦无害，判错 2KB 会擦穿）。
quint32 rtSlotSize(const QString &deviceName);

} // namespace McuPack::Domain
