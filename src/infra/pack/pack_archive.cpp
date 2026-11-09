// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack/pack_archive.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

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
    m_readMethod.clear();
    const QByteArray data = m_zip->fileData(entry);
    if (!data.isEmpty())
        return data;
    if (!contains(entry)) {
        m_error = QStringLiteral("pack 内不存在：%1").arg(entry);
        return {};
    }
    // 条目在、数据空：QZipReader 解不开这种 zip（extra field 变体 / version 788 警告）
    const QByteArray fallback = readExternal(entry);
    if (!fallback.isEmpty())
        return fallback;
    if (m_error.isEmpty()) {
        m_error = QStringLiteral("QZipReader 解不出 %1，且系统里找不到可用的解压工具"
                                 "（tar / bsdtar / 7z）").arg(entry);
    }
    return {};
}

QByteArray PackArchive::readExternal(const QString &entry)
{
    const QString pack = QDir::fromNativeSeparators(m_packPath);
    // PATH 上 "tar" 可能是 GNU tar（不支持 zip 抽取），实测这种顺序下会静默失败。
    // 所以先钉死 Windows 自带的 bsdtar（System32\tar.exe），再退回按名字找。
    QStringList candidates;
#ifdef Q_OS_WIN
    const QString systemRoot = qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"));
    const QString bsdtar = QDir(systemRoot).filePath(QStringLiteral("System32/tar.exe"));
    if (QFileInfo(bsdtar).isFile())
        candidates << bsdtar;
    const QString bsdtar2 = QDir(systemRoot).filePath(QStringLiteral("System32/bsdtar.exe"));
    if (QFileInfo(bsdtar2).isFile())
        candidates << bsdtar2;
#endif
    for (const char *name : {"bsdtar", "tar", "7z", "7za", "unzip"}) {
        const QString exe = QStandardPaths::findExecutable(QString::fromLatin1(name));
        if (!exe.isEmpty() && QFileInfo(exe).isFile() && !candidates.contains(exe))
            candidates << exe;
    }

    QByteArray out;
    for (const QString &exe : candidates) {
        const QString base = QFileInfo(exe).fileName().toLower();
        QStringList args;
        if (base.startsWith(QLatin1String("7z")))
            args = {QStringLiteral("x"), QStringLiteral("-so"), pack, entry};
        else if (base.startsWith(QLatin1String("unzip")))
            args = {QStringLiteral("-p"), pack, entry};   // Info-ZIP 抽到 stdout
        else
            args = {QStringLiteral("-xOf"), pack, entry}; // bsdtar

        QProcess process;
        process.setProgram(exe);
        process.setArguments(args);
        process.start();
        if (!process.waitForFinished(60000)) {
            process.kill();
            process.waitForFinished(2000);
            continue;
        }
        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
            continue;
        out = process.readAllStandardOutput();
        if (!out.isEmpty()) {
            m_readMethod = base;
            m_error.clear();
            return out;
        }
    }
    return out;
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

    const QByteArray data = read(entry);
    if (data.isEmpty())
        return fail(m_error.isEmpty() ? QStringLiteral("读取失败：%1").arg(entry) : m_error);

    QFile out(cleaned);
    QDir().mkpath(QFileInfo(cleaned).absolutePath());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return fail(QStringLiteral("写文件失败：%1（%2）").arg(cleaned, out.errorString()));
    if (out.write(data) != data.size())
        return fail(QStringLiteral("写入不完整：%1").arg(cleaned));

    return true;
}

} // namespace McuPack::Infra
