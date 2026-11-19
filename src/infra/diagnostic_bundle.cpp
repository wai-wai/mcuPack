// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diagnostic_bundle.h"

#include <QtCore/private/qzipwriter_p.h>

#include <QBuffer>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>

namespace McuPack::Infra {

namespace {

// zip 内路径白名单：仅相对路径、正斜杠分段、每段非空且不是 . / ..、不含控制字符。
// D75：额外拒绝盘符绝对路径（"C:/foo" 首段 "C:" 非空非 .. 会误过白名单）——
// 这类条目名解包到 Windows 上会被当作绝对路径落盘，是 zip-slip 的一种。
bool safeArchivePath(const QString &path)
{
    if (path.isEmpty() || path.startsWith(QLatin1Char('/')) || path.contains(QLatin1Char('\\')))
        return false;
    for (const QChar &c : path) {
        const ushort u = c.unicode();
        if (u < 0x20 || u == 0x7f)
            return false;
    }
    const QStringList segs = path.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    for (int i = 0; i < segs.size(); ++i) {
        const QString &s = segs.at(i);
        if (s.isEmpty() || s == QLatin1String(".") || s == QLatin1String(".."))
            return false;
        // 首段以 "C:" / "d:" 开头（单字母 + 冒号）= 盘符绝对路径，拒绝。
        // 覆盖 "C:/foo"（首段恰为 "C:"）与 "d:evil.txt"（盘符紧接文件名）两种形态。
        if (i == 0 && s.size() >= 2 && s.at(0).isLetter() && s.at(1) == QLatin1Char(':'))
            return false;
    }
    return true;
}

// 快照里出现这些关键词（不区分大小写）的键，其值视为敏感 → 脱敏。
bool sensitiveKey(const QString &key)
{
    static const QRegularExpression re(QStringLiteral(
        "token|password|passwd|secret|apikey|api_key|credential|authorization|privatekey"),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(key).hasMatch();
}

} // namespace

QByteArray redactSettingsSnapshot(const QByteArray &rawSnapshot)
{
    if (rawSnapshot.isEmpty())
        return {};
    const QList<QByteArray> records = rawSnapshot.split('\x1e');
    QList<QByteArray> out;
    out.reserve(records.size());
    for (const QByteArray &rec : records) {
        if (rec.isEmpty())
            continue;
        const int sep = rec.indexOf('\x1f');
        if (sep < 0) {
            out << rec;   // 无分隔符的异常记录原样保留（不吞用户数据）
            continue;
        }
        const QString key = QString::fromUtf8(rec.constData(), sep);
        if (sensitiveKey(key))
            out << QByteArray(rec.constData(), sep) + '\x1f' + "<redacted>";
        else
            out << rec;
    }
    QByteArray result;
    for (const QByteArray &rec : out)
        result += rec + '\x1e';
    return result;
}

QByteArray diagnosticManifest(const QVector<QString> &entryNames,
                              const QString &pluginVersion,
                              const QString &platform,
                              const QString &timestampIso)
{
    QStringList lines;
    lines << QStringLiteral("McuPack Diagnostic Bundle");
    lines << QStringLiteral("plugin-version: %1").arg(pluginVersion.isEmpty()
                                                          ? QStringLiteral("unknown")
                                                          : pluginVersion);
    lines << QStringLiteral("platform: %1").arg(platform.isEmpty()
                                                    ? QStringLiteral("unknown")
                                                    : platform);
    lines << QStringLiteral("generated-at: %1").arg(timestampIso);
    lines << QStringLiteral("entries: %1").arg(entryNames.size());
    for (const QString &name : entryNames)
        lines << QStringLiteral("  - %1").arg(name);
    lines << QStringLiteral("");
    lines << QStringLiteral("注意：本包可能含工程路径与设置，请确认后再对外发送。");
    return (lines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();
}

DiagnosticBundleResult buildDiagnosticBundle(const QVector<DiagnosticFile> &files,
                                             const QString &pluginVersion,
                                             const QString &platform)
{
    DiagnosticBundleResult r;

    // 1. 先全量校验路径（有任何非法项就整包拒绝，不写半个包）
    // D75：同时查重复条目名——QZipWriter 同名 addFile 会覆盖前一个，manifest
    // 却按 files 全量列条目，导致清单与 zip 实际内容不符；整包拒绝更明确。
    QSet<QString> seen;
    for (const DiagnosticFile &f : files) {
        if (!safeArchivePath(f.archivePath)) {
            r.error = QStringLiteral("诊断包条目路径非法（需相对路径、正斜杠、无 ..）：%1")
                          .arg(f.archivePath);
            return r;
        }
        if (seen.contains(f.archivePath)) {
            r.error = QStringLiteral("诊断包条目名重复：%1").arg(f.archivePath);
            return r;
        }
        seen.insert(f.archivePath);
    }
    const QString manifestName = QStringLiteral("manifest.txt");
    for (const DiagnosticFile &f : files) {
        if (f.archivePath == manifestName) {
            r.error = QStringLiteral("诊断包保留条目名 manifest.txt，不可占用");
            return r;
        }
    }

    // 2. 组装条目清单（manifest 置顶）
    QVector<QString> names;
    names << manifestName;
    for (const DiagnosticFile &f : files)
        names << f.archivePath;

    const QString stamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    const QByteArray manifest = diagnosticManifest(names, pluginVersion, platform, stamp);

    // 3. 写入内存 zip（QZipWriter 需要 QIODevice*）
    QByteArray buffer;
    QBuffer io(&buffer);
    if (!io.open(QIODevice::WriteOnly)) {
        r.error = QStringLiteral("诊断包缓冲区打开失败");
        return r;
    }
    {
        QZipWriter zip(&io);
        zip.addFile(manifestName, manifest);
        for (const DiagnosticFile &f : files)
            zip.addFile(f.archivePath, f.content);
        zip.close();
    }
    io.close();

    if (buffer.isEmpty()) {
        r.error = QStringLiteral("诊断包压缩结果为空");
        return r;
    }
    r.ok = true;
    r.zipBytes = buffer;
    r.entries = names;
    return r;
}

} // namespace McuPack::Infra
