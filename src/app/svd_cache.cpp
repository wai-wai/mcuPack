// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "svd_cache.h"

#include "mcupacktr.h"
#include "pack/pack_archive.h"

#include <QDir>
#include <QFileInfo>

namespace McuPack::App {

namespace {

// 与 PackArchive::extractEntry 的 zip-slip 口径一致：缓存路径在解包前先自检，
// 否则"复用旧缓存"分支会在解包被拒之后放行一个越界路径
bool saneEntry(const QString &entry)
{
    return !entry.isEmpty() && !entry.contains(QLatin1String(".."))
           && !entry.startsWith(QLatin1Char('/')) && !entry.startsWith(QLatin1Char('\\'))
           && !entry.contains(QLatin1Char('\\')) && !entry.contains(QLatin1Char(':'));
}

} // namespace

QString svdCachePath(const QString &projectDir, const QString &svdEntry)
{
    if (!saneEntry(svdEntry))
        return {};
    return QDir(projectDir).filePath(QStringLiteral("mcupack/") + svdEntry);
}

QString extractSvdToCache(const QString &packPath, const QString &svdEntry,
                          const QString &projectDir, QString *error)
{
    if (error)
        error->clear();
    if (!saneEntry(svdEntry)) {
        if (error && !svdEntry.isEmpty())
            *error = Tr::tr("拒绝可疑的 SVD 路径：%1").arg(svdEntry);
        return {};
    }

    const QString target = svdCachePath(projectDir, svdEntry);
    QString why;
    if (!packPath.isEmpty()) {
        Infra::PackArchive pack(packPath);
        if (pack.isOpen()) {
            if (pack.extractEntry(svdEntry, QDir(projectDir).filePath(QStringLiteral("mcupack")),
                                  &why))
                return target;
        } else {
            why = pack.errorString();
        }
    }

    if (QFileInfo::exists(target))
        return target;   // 旧缓存凑合用：SVD 只影响显示，不影响调试（pack 的报错只作背景）
    if (error && !why.isEmpty())
        *error = why;
    return {};
}

} // namespace McuPack::App
