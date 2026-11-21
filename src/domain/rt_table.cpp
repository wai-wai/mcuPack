// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rt_table.h"

namespace McuPack::Domain {

quint32 rtCrc32(const quint8 *data, quint32 len)
{
    quint32 crc = 0xFFFFFFFFu;
    for (quint32 i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
    }
    return crc ^ 0xFFFFFFFFu;
}

QByteArray assembleRtRecord(quint32 seq, const QString &activeName, quint32 attempts)
{
    // toLatin1 会把非 Latin1 字符静默变 '?'：往返不等说明名字含非 Latin1 字符，拒收
    if (QString::fromLatin1(activeName.toLatin1()) != activeName)
        return {};
    QByteArray rec(RtRecordSize, 0);
    auto put32 = [&rec](int offset, quint32 value) {
        // ARM 小端：与生成物侧裸结构体内存布局一致
        rec[offset] = char(value & 0xFFu);
        rec[offset + 1] = char((value >> 8) & 0xFFu);
        rec[offset + 2] = char((value >> 16) & 0xFFu);
        rec[offset + 3] = char((value >> 24) & 0xFFu);
    };
    put32(0, RtMagic);
    put32(4, RtVersion);
    put32(8, seq);
    // active[24]：最多 23 字符 + NUL，剩余补 0
    const QByteArray name = activeName.toLatin1().left(23);
    rec.replace(12, name.size(), name);
    put32(36, attempts);
    put32(40, rtCrc32(reinterpret_cast<const quint8 *>(rec.constData()), RtCrcLen));
    return rec;
}

std::optional<RtRecordView> decodeRtRecord(const QByteArray &slotBytes)
{
    if (slotBytes.size() < RtRecordSize)
        return std::nullopt;
    auto get32 = [&slotBytes](int offset) -> quint32 {
        const uchar *p = reinterpret_cast<const uchar *>(slotBytes.constData()) + offset;
        return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16)
               | (quint32(p[3]) << 24);
    };
    if (get32(0) != RtMagic || get32(4) != RtVersion)
        return std::nullopt;   // 空槽（0xFF）/ v1 旧记录（无 attempts）/ 异版本
    if (get32(40) != rtCrc32(reinterpret_cast<const uchar *>(slotBytes.constData()), RtCrcLen))
        return std::nullopt;   // 写一半断电 / 位翻转：这个槽不可信
    RtRecordView view;
    view.seq = get32(8);
    view.attempts = get32(36);
    view.active = QString::fromLatin1(slotBytes.mid(12, 24));
    // 名字是 NUL 结尾的（生成侧保证）；截到第一个 NUL
    const int nul = view.active.indexOf(QLatin1Char('\0'));
    if (nul >= 0)
        view.active.truncate(nul);
    return view;
}

RtSlotChoice chooseRtSlots(bool slot0Valid, quint32 seq0, bool slot1Valid, quint32 seq1)
{
    RtSlotChoice choice;
    const bool v[2] = { slot0Valid, slot1Valid };
    const quint32 s[2] = { seq0, seq1 };
    for (int i = 0; i < 2; ++i) {
        if (!v[i])
            continue;
        // 带符号差比较：回绕时（0xFFFFFFFF→0）仍能分出新旧
        if (choice.bestSlot < 0 || qint32(s[i] - s[choice.bestSlot]) > 0)
            choice.bestSlot = i;
    }
    choice.writeSlot = (choice.bestSlot >= 0) ? (choice.bestSlot ^ 1) : 0;
    choice.nextSeq = (choice.bestSlot >= 0) ? s[choice.bestSlot] + 1u : 1u;
    return choice;
}

quint32 rtSlotSize(const QString &deviceName)
{
    // 与生成器 partitions.h 的 #if 同条件：STM32F1 高密度/互联/XL 页 2KB，其余 1KB。
    // 器件名形如 STM32F103ZET6：下标 8 = 子家族位（3/5/7），10 = Flash 尺寸位。
    const QString name = deviceName.trimmed().toUpper();
    if (!name.startsWith(QLatin1String("STM32F1")) || name.size() < 11)
        return 1024u;
    const QChar subfamily = name.at(8);          // 05/07 = 互联型（CL）
    const QChar sizeLetter = name.at(10);        // C/D/E = 高密度（HD），G = 超大密度（XL）
    const bool connectivity = subfamily == QLatin1Char('5') || subfamily == QLatin1Char('7');
    const bool highDensity = QStringLiteral("CDEG").contains(sizeLetter);
    return (connectivity || highDensity) ? 2048u : 1024u;
}

} // namespace McuPack::Domain
