// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_archive.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <QtCore/private/qzipreader_p.h>

namespace McuPack::Infra {

PackArchive::PackArchive(const QString &packPath)
    : m_packPath(packPath)
    , m_zip(std::make_unique<QZipReader>(packPath))
{
    if (!m_zip->isReadable()) {
        m_error = QStringLiteral("pack 打不开或不是合法 zip：%1（status=%2）")
                      .arg(packPath)
                      .arg(int(m_zip->status()));
        m_zip.reset();
    }
}

PackArchive::~PackArchive() = default;

QStringList PackArchive::filePaths() const
{
    QStringList out;
    if (!m_zip)
        return out;
    const auto entries = m_zip->fileInfoList();
    out.reserve(entries.size());
    for (const QZipReader::FileInfo &info : entries) {
        if (!info.isDir && info.isValid())
            out.append(info.filePath);
    }
    return out;
}

bool PackArchive::contains(const QString &entry) const
{
    if (!m_zip)
        return false;
    for (const QZipReader::FileInfo &info : m_zip->fileInfoList()) {
        if (info.isFile && info.filePath == entry)
            return true;
    }
    return false;
}

QByteArray PackArchive::read(const QString &entry)
{
    if (!m_zip) {
        m_error = QStringLiteral("pack 未打开");
        return {};
    }
    const QByteArray data = m_zip->fileData(entry);
    if (data.isEmpty() && !contains(entry))
        m_error = QStringLiteral("pack 内不存在：%1").arg(entry);
    return data;
}

QString PackArchive::findPdsc() const
{
    if (!m_zip)
        return {};
    QString fallback;
    for (const QZipReader::FileInfo &info : m_zip->fileInfoList()) {
        if (!info.isFile || !info.filePath.endsWith(QLatin1String(".pdsc"), Qt::CaseInsensitive))
            continue;
        if (!info.filePath.contains(QLatin1Char('/')))   // 根目录优先
            return info.filePath;
        if (fallback.isEmpty())
            fallback = info.filePath;
    }
    return fallback;
}

bool PackArchive::extractEntry(const QString &entry, const QString &destDir, QString *error)
{
    auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };

    if (!m_zip)
        return fail(QStringLiteral("pack 未打开"));
    if (!contains(entry))
        return fail(QStringLiteral("pack 内不存在：%1").arg(entry));

    // ---- zip-slip 防护（M5）----
    if (entry.contains(QLatin1String("..")) || entry.startsWith(QLatin1Char('/'))
        || entry.startsWith(QLatin1Char('\\')) || entry.contains(QLatin1Char('\\'))
        || entry.contains(QLatin1Char(':'))) {
        return fail(QStringLiteral("拒绝可疑路径：%1").arg(entry));
    }

    const QDir targetRoot(destDir);
    const QString cleaned = QDir::cleanPath(targetRoot.absolutePath() + QLatin1Char('/') + entry);
    if (!cleaned.startsWith(targetRoot.absolutePath() + QLatin1Char('/')))
        return fail(QStringLiteral("目标路径越界：%1").arg(cleaned));

    const QByteArray data = m_zip->fileData(entry);
    if (data.isEmpty() && !contains(entry))
        return fail(QStringLiteral("读取失败：%1").arg(entry));

    QFile out(cleaned);
    QDir().mkpath(QFileInfo(cleaned).absolutePath());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return fail(QStringLiteral("写文件失败：%1（%2）").arg(cleaned, out.errorString()));
    if (out.write(data) != data.size())
        return fail(QStringLiteral("写入不完整：%1").arg(cleaned));

    return true;
}

} // namespace McuPack::Infra
