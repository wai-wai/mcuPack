// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-①：Keil 官方索引 index.pidx 的解析与本地缓存。
//
// 职责分两半（§5.1 分层）：
//   * PackIndexParser —— 纯函数（无 QObject、不碰文件系统），pidx 字节 → 版本条目列表。
//     真实 pidx（与 Keil 器件库同源）的 <releases> 段一行一个 <pdsc>：
//       <pdsc url="http://www.keil.com/pack/" vendor="Keil"
//             name="STM32F1xx_DFP" version="2.4.1" date="2024-06-14"/>
//     注意 pidx **不含包大小**（大小在各自 pdsc 的 <releases> 段里），size 缺省 -1
//     表示"未知"；校验链遇到未知大小就跳过大小比对（手动 URL / 本地文件同理）。
//   * PackIndexCache —— 磁盘缓存：缓存在 <packsRoot>/store/index.pidx，
//     24h 新鲜度按 mtime 判定；「强制刷新」= 调用方重下后 save() 覆盖。
//
// 下载本身归 PackDownloader（infra/net），这里只管"字节怎么变成条目、字节存哪"。

#pragma once

#include <QString>
#include <QVector>

class QByteArray;

namespace McuPack::Infra {

struct PackIndexEntry
{
    QString vendor;     // "Keil"
    QString pack;       // "STM32F1xx_DFP"
    QString version;    // "2.4.1"
    QString url;        // pdsc 基地址（拼 pack 文件名即下载 URL）
    QString date;       // "2024-06-14"，原样展示
    qint64 size = -1;   // pidx 通常没有；-1 = 未知，校验链跳过大小比对
};

class PackIndexParser
{
public:
    // 畸形 pidx 的量化上限（与 PdscReader::Limits 同思路，pidx 正常几十 KB）
    struct Limits
    {
        int maxBytes = 32 << 20;      // 输入字节数
        int maxElements = 200000;     // 累计元素个数
    };

    // 缺关键字段的 <pdsc> 条目跳过（不致命）；XML 本身畸形 / 全部条目无效才报错
    static QVector<PackIndexEntry> parse(const QByteArray &xml,
                                         QString *error = nullptr,
                                         const Limits &limits = Limits());
};

class PackIndexCache
{
public:
    static constexpr qint64 kFreshMs = 24LL * 3600 * 1000;   // §6.8.1：本地缓存 24h

    explicit PackIndexCache(QString packsRoot);

    QString filePath() const;    // <packsRoot>/store/index.pidx

    bool exists() const;
    bool isFresh(qint64 maxAgeMs = kFreshMs) const;   // 按 mtime；不存在 = 不新鲜

    // 缓存距今的毫秒数（v2.55 M70-②：过期提示用）；文件不存在 = -1，mtime 在未来 = 0
    qint64 ageMs() const;

    // 读缓存并解析；文件不存在 / 解析失败都返回 false 并置 error
    bool load(QVector<PackIndexEntry> *entries, QString *error) const;

    // 原子覆盖缓存（QSaveFile）；store 目录不存在则创建
    bool save(const QByteArray &xml, QString *error) const;

private:
    QString m_packsRoot;
};

// 「X 分钟前 / X 小时前 / X 天前」人话时长（v2.55 M70-②：状态栏过期提示）；
// 纯函数，<1 小时按分钟、<24 小时按小时、其余按天（向下取整，最小 1 分钟）
QString formatCacheAge(qint64 ageMs);

} // namespace McuPack::Infra
