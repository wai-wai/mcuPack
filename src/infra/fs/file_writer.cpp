// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "file_writer.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>

namespace McuPack::Infra {

namespace {

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

bool safeRelativePath(const QString &path)
{
    static const QRegularExpression reserved(
        QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\.|$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (path.isEmpty() || QDir::isAbsolutePath(path))
        return false;
    const QStringList parts = path.split(QLatin1Char('/'));
    for (const QString &part : parts) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String("..")
            || part.endsWith(QLatin1Char('.')) || part.endsWith(QLatin1Char(' '))
            || reserved.match(part).hasMatch())
            return false;
        for (const QChar ch : part) {
            if (ch.unicode() < 32 || QStringLiteral("\\:*?\"<>|").contains(ch))
                return false;
        }
    }
    return true;
}

bool checkPath(QString path, bool file, QString *error)
{
    while (true) {
        const QFileInfo info(path);
        if (info.isSymbolicLink() || info.isJunction())
            return fail(error, QStringLiteral("输出路径不能经过符号链接或目录联接：%1").arg(path));
        if (info.exists() && (file ? !info.isFile() : !info.isDir()))
            return fail(error, QStringLiteral("输出路径类型冲突：%1").arg(path));
        const QString parent = info.absolutePath();
        if (parent == path) {
            // 走到根仍不存在（如未映射的盘符 Z:/）：absolutePath 会原地返回，
            // 不加这道闸门下面的向上遍历就是死循环。
            if (!info.exists())
                return fail(error, QStringLiteral("输出根目录不存在：%1").arg(path));
            return true;
        }
        path = parent;
        file = false;
    }
}

QString existingAncestor(QString path)
{
    while (!QFileInfo::exists(path)) {
        const QString parent = QFileInfo(path).absolutePath();
        if (parent == path)
            return {};
        path = parent;
    }
    return path;
}

bool makeDirectories(QString path, QStringList &created, QString *error)
{
    QStringList missing;
    while (!QFileInfo::exists(path)) {
        const QString parent = QFileInfo(path).absolutePath();
        if (parent == path)
            return fail(error, QStringLiteral("输出根目录不存在：%1").arg(path));
        missing.prepend(path);
        path = parent;
    }
    for (const QString &dir : missing) {
        if (!QDir().mkdir(dir))
            return fail(error, QStringLiteral("无法创建输出目录：%1").arg(dir));
        created.append(dir);
    }
    return true;
}

struct AppliedFile
{
    QString target;
    QString backup;
    bool installed = false;
    qint64 size = -1;
    QDateTime modified;
};

bool rollback(const QVector<AppliedFile> &applied, const QStringList &created,
              QTemporaryDir &staging, QString *error)
{
    QStringList failures;
    for (auto it = applied.crbegin(); it != applied.crend(); ++it) {
        QString pathError;
        if (!checkPath(it->target, true, &pathError)) {
            failures << pathError;
            continue;
        }
        if (it->installed) {
            // 只撤回自己装上的文件：大小/修改时间对不上说明已被外部替换，
            // 此时删掉的就是别人的文件，宁可保留并报告。
            const QFileInfo info(it->target);
            if (info.exists() && (info.size() != it->size || info.lastModified() != it->modified)) {
                failures << QStringLiteral("文件已被外部修改，未撤回：%1").arg(it->target);
            } else if (info.exists() && !QFile::remove(it->target)) {
                failures << QStringLiteral("无法撤回新文件：%1").arg(it->target);
            }
        }
        if (!it->backup.isEmpty() && !QFile::rename(it->backup, it->target))
            failures << QStringLiteral("无法恢复 %1，原文件保存在 %2").arg(it->target, it->backup);
    }
    for (auto it = created.crbegin(); it != created.crend(); ++it) {
        if (!QDir().rmdir(*it) && QFileInfo::exists(*it))
            failures << QStringLiteral("无法移除已创建的目录：%1").arg(*it);
    }
    if (!failures.isEmpty()) {
        // 回滚失败时不能让临时目录析构删除唯一的原文件备份。
        staging.setAutoRemove(false);
        if (error)
            *error += QStringLiteral("；回滚未完成，保留恢复目录 %1：%2")
                          .arg(staging.path(), failures.join(QStringLiteral("；")));
    }
    return false;
}

} // namespace

bool writeTextFiles(const QString &root, const QVector<TextFile> &files, bool overwrite,
                    QString *error)
{
    if (error)
        error->clear();
    if (root.isEmpty())
        return fail(error, QStringLiteral("未指定输出目录"));
    const QString output = QDir(root).absolutePath();
    if (!checkPath(output, false, error))
        return false;
    if (!overwrite && QFileInfo::exists(output)
        && !QDir(output).entryList(QDir::AllEntries | QDir::Hidden | QDir::System
                                  | QDir::NoDotAndDotDot).isEmpty())
        return fail(error, QStringLiteral("输出目录非空，未指定 force：%1").arg(output));

    QSet<QString> paths;
    for (const TextFile &file : files) {
        if (!safeRelativePath(file.relativePath))
            return fail(error, QStringLiteral("非法输出相对路径：%1").arg(file.relativePath));
        const QString key = file.relativePath.toCaseFolded();
        if (paths.contains(key))
            return fail(error, QStringLiteral("重复的输出路径：%1").arg(file.relativePath));
        paths.insert(key);
        if (!checkPath(QDir(output).filePath(file.relativePath), true, error))
            return false;
    }
    if (files.isEmpty())
        return true;

    // 暂存优先落在输出目录自身：共享父目录可能只读，而输出目录可写。
    const QString stagingParent = QFileInfo::exists(output) ? output : existingAncestor(output);
    if (stagingParent.isEmpty())
        return fail(error, QStringLiteral("输出根目录不存在：%1").arg(output));
    QTemporaryDir staging(QDir(stagingParent).filePath(QStringLiteral(".mcupack-stage-XXXXXX")));
    if (!staging.isValid())
        return fail(error, QStringLiteral("无法创建生成暂存目录：%1").arg(staging.errorString()));

    for (qsizetype i = 0; i < files.size(); ++i) {
        QSaveFile file(staging.filePath(QStringLiteral("new-%1").arg(i)));
        const QByteArray bytes = files.at(i).text.toUtf8();
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()
            || !file.commit())
            return fail(error, QStringLiteral("暂存文件失败：%1（%2）")
                                   .arg(files.at(i).relativePath, file.errorString()));
    }

    QVector<AppliedFile> applied;
    QStringList created;
    for (qsizetype i = 0; i < files.size(); ++i) {
        const QString target = QDir(output).filePath(files.at(i).relativePath);
        if (!checkPath(target, true, error)
            || !makeDirectories(QFileInfo(target).absolutePath(), created, error))
            return rollback(applied, created, staging, error);
        applied.append({target, {}, false});
        if (QFileInfo::exists(target)) {
            if (!overwrite) {
                fail(error, QStringLiteral("输出文件已存在：%1").arg(target));
                return rollback(applied, created, staging, error);
            }
            const QString backup = staging.filePath(QStringLiteral("old-%1").arg(i));
            // 检查与改名之间祖先仍可能被换成 junction（TOCTOU）；每次改名前
            // 重验把窗口压到最小，回滚侧另有文件身份核对兜底。
            if (!checkPath(target, true, error))
                return rollback(applied, created, staging, error);
            QFile original(target);
            if (!original.rename(backup)) {
                fail(error, QStringLiteral("备份原文件失败：%1（%2）").arg(target, original.errorString()));
                return rollback(applied, created, staging, error);
            }
            applied.last().backup = backup;
        }
        if (!checkPath(target, true, error))
            return rollback(applied, created, staging, error);
        QFile replacement(staging.filePath(QStringLiteral("new-%1").arg(i)));
        if (!replacement.rename(target)) {
            fail(error, QStringLiteral("提交生成文件失败：%1（%2）").arg(target, replacement.errorString()));
            return rollback(applied, created, staging, error);
        }
        applied.last().installed = true;
        const QFileInfo installed(target);
        applied.last().size = installed.size();
        applied.last().modified = installed.lastModified();
    }
    return true;
}

} // namespace McuPack::Infra
