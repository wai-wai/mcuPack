// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-①：已装 pack 索引（<packsRoot>/store/installed.json）的读写。
//
// 只回答「本地装了哪些 vendor/pack/version」——商店列表标"已装·可更新·最新"、
// 重复安装拦截都以此为准。物理目录是事实本体，本文件只是登记簿：
// 用户手删目录后这里会留孤儿记录，装同版本时会因版本目录不存在而重新解压覆盖登记。

#pragma once

#include <QString>
#include <QVector>

namespace McuPack::App {

struct InstalledPackRecord
{
    QString vendor;
    QString pack;
    QString version;
    QString sha256;        // 下载校验链算出的摘要；本地文件安装也会算
    QString installedAt;   // ISO 8601 本地时间
    QString url;           // 来源 URL；本地文件安装为空
};

class InstalledPacks
{
public:
    // 文件不存在 = 空列表 + 无错（首次安装是常态）；JSON 坏了才报错
    static QVector<InstalledPackRecord> load(const QString &packsRoot, QString *error = nullptr);

    // QSaveFile 原子读改写；store 目录不存在则创建
    static bool save(const QString &packsRoot, const QVector<InstalledPackRecord> &records,
                     QString *error = nullptr);

    // 读改写一步：追加或替换（同 vendor/pack/version 以新记录覆盖）
    static bool upsert(const QString &packsRoot, const InstalledPackRecord &record,
                       QString *error = nullptr);

    static bool isInstalled(const QVector<InstalledPackRecord> &records,
                            const QString &vendor, const QString &pack, const QString &version);
};

} // namespace McuPack::App
