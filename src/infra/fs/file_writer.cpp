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

// ---------------------------------------------------------------------------
// Trae 需求⑦：结构升级的 Write / Move / Delete 事务（与上面的覆盖写互不干扰）
// ---------------------------------------------------------------------------

namespace {

struct AppliedOp
{
    FileOpKind kind = FileOpKind::Write;
    QString path;      // 绝对路径（Write/Delete 目标、Move 源）
    QString to;        // 绝对路径（Move 目标）
    QString backup;    // 原文件在暂存区的备份（Write 覆盖前 / Delete 删除前）
    bool installed = false;
    qint64 size = -1;
    QDateTime modified;
};

bool rollbackOps(const QVector<AppliedOp> &applied, const QStringList &created,
                 QTemporaryDir &staging, QString *error)
{
    QStringList failures;
    for (auto it = applied.crbegin(); it != applied.crend(); ++it) {
        const AppliedOp &a = *it;
        QString pathError;
        if (a.kind == FileOpKind::Move) {
            if (!checkPath(a.to, true, &pathError)) {
                failures << pathError;
                continue;
            }
            if (QFileInfo::exists(a.to)) {
                const QFileInfo info(a.to);
                if (info.size() != a.size || info.lastModified() != a.modified)
                    failures << QStringLiteral("移动后的文件已被外部修改，未撤回：%1").arg(a.to);
                else if (!QFile::rename(a.to, a.path))
                    failures << QStringLiteral("无法撤回移动：%1").arg(a.to);
            }
            continue;
        }
        if (!checkPath(a.path, true, &pathError)) {
            failures << pathError;
            continue;
        }
        if (a.kind == FileOpKind::Write && a.installed && QFileInfo::exists(a.path)) {
            const QFileInfo info(a.path);
            if (info.size() != a.size || info.lastModified() != a.modified)
                failures << QStringLiteral("新文件已被外部修改，未撤回：%1").arg(a.path);
            else if (!QFile::remove(a.path))
                failures << QStringLiteral("无法撤回新文件：%1").arg(a.path);
        }
        if (!a.backup.isEmpty() && !QFile::rename(a.backup, a.path)) {
            failures << QStringLiteral("无法恢复 %1，原文件保存在 %2").arg(a.path, a.backup);
        }
    }
    for (auto it = created.crbegin(); it != created.crend(); ++it) {
        if (!QDir().rmdir(*it) && QFileInfo::exists(*it))
            failures << QStringLiteral("无法移除已创建的目录：%1").arg(*it);
    }
    if (!failures.isEmpty()) {
        staging.setAutoRemove(false);
        if (error)
            *error += QStringLiteral("；回滚未完成，保留恢复目录 %1：%2")
                          .arg(staging.path(), failures.join(QStringLiteral("；")));
    }
    return false;
}

} // namespace

bool applyFileOps(const QString &root, const QVector<FileOp> &ops, QString *error)
{
    if (error)
        error->clear();
    if (root.isEmpty())
        return fail(error, QStringLiteral("未指定输出目录"));
    const QString output = QDir(root).absolutePath();
    if (!checkPath(output, false, error))
        return false;
    if (!QFileInfo::exists(output) || !QFileInfo(output).isDir())
        return fail(error, QStringLiteral("输出根目录不存在或不是目录：%1").arg(output));
    if (ops.isEmpty())
        return true;

    // ---- 预检：全部在落盘前做完，任何一条不满足都零改动 ----
    QSet<QString> outputs;    // Write.path / Move.to
    QSet<QString> deletions;  // Delete.path
    QSet<QString> sources;    // Move.path
    for (const FileOp &op : ops) {
        if (!safeRelativePath(op.path))
            return fail(error, QStringLiteral("非法相对路径：%1").arg(op.path));
        const QString absPath = QDir(output).filePath(op.path);
        if (!checkPath(absPath, true, error))
            return false;
        QString absTo;
        if (op.kind == FileOpKind::Move) {
            if (!safeRelativePath(op.to))
                return fail(error, QStringLiteral("非法相对路径：%1").arg(op.to));
            absTo = QDir(output).filePath(op.to);
            if (!checkPath(absTo, true, error))
                return false;
        }

        if (op.kind == FileOpKind::Write) {
            if (QFileInfo::exists(absPath) && !QFileInfo(absPath).isFile())
                return fail(error, QStringLiteral("写入目标不是普通文件：%1").arg(op.path));
            const QString key = op.path.toCaseFolded();
            if (outputs.contains(key))
                return fail(error, QStringLiteral("重复的输出路径：%1").arg(op.path));
            outputs.insert(key);
        } else if (op.kind == FileOpKind::Move) {
            const QString srcKey = op.path.toCaseFolded();
            if (sources.contains(srcKey))
                return fail(error, QStringLiteral("重复的移动源：%1").arg(op.path));
            sources.insert(srcKey);
            if (!QFileInfo::exists(absPath) || !QFileInfo(absPath).isFile())
                return fail(error, QStringLiteral("移动的源不是普通文件：%1").arg(op.path));
            if (QFileInfo::exists(absTo))
                return fail(error, QStringLiteral("移动目标已存在，不覆盖用户文件：%1").arg(op.to));
            const QString outKey = op.to.toCaseFolded();
            if (outputs.contains(outKey))
                return fail(error, QStringLiteral("重复的输出路径：%1").arg(op.to));
            outputs.insert(outKey);
        } else {  // Delete
            if (!QFileInfo::exists(absPath) || !QFileInfo(absPath).isFile())
                return fail(error, QStringLiteral("删除目标不是普通文件（目录不删）：%1").arg(op.path));
            const QString key = op.path.toCaseFolded();
            if (deletions.contains(key))
                return fail(error, QStringLiteral("重复的删除路径：%1").arg(op.path));
            deletions.insert(key);
        }
    }
    for (const QString &key : sources) {
        if (outputs.contains(key) || deletions.contains(key))
            return fail(error, QStringLiteral("同一路径既是移动源又是输出/删除目标：%1").arg(key));
    }
    for (const QString &key : deletions) {
        if (outputs.contains(key))
            return fail(error, QStringLiteral("同一路径既删除又写入：%1").arg(key));
    }

    QTemporaryDir staging(QDir(output).filePath(QStringLiteral(".mcupack-upgrade-XXXXXX")));
    if (!staging.isValid())
        return fail(error, QStringLiteral("无法创建升级暂存目录：%1").arg(staging.errorString()));

    // 新内容先全部落进暂存区：提交阶段只做 rename，不再有写失败
    QVector<QString> staged(int(ops.size()));
    for (qsizetype i = 0; i < ops.size(); ++i) {
        if (ops.at(i).kind != FileOpKind::Write)
            continue;
        const QString stagedPath = staging.filePath(QStringLiteral("new-%1").arg(i));
        QSaveFile file(stagedPath);
        const QByteArray bytes = ops.at(i).text.toUtf8();
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()
            || !file.commit())
            return fail(error, QStringLiteral("暂存新文件失败：%1（%2）")
                                   .arg(ops.at(i).path, file.errorString()));
        staged[int(i)] = stagedPath;
    }

    QVector<AppliedOp> applied;
    QStringList created;
    for (qsizetype i = 0; i < ops.size(); ++i) {
        const FileOp &op = ops.at(i);
        const QString absPath = QDir(output).filePath(op.path);
        const QString absTo = op.kind == FileOpKind::Move ? QDir(output).filePath(op.to)
                                                          : QString();
        if (op.kind == FileOpKind::Move) {
            if (!makeDirectories(QFileInfo(absTo).absolutePath(), created, error))
                return rollbackOps(applied, created, staging, error);
        } else if (op.kind == FileOpKind::Write) {
            if (!makeDirectories(QFileInfo(absPath).absolutePath(), created, error))
                return rollbackOps(applied, created, staging, error);
        }

        if (op.kind == FileOpKind::Delete) {
            const QString backup = staging.filePath(QStringLiteral("del-%1").arg(i));
            if (!checkPath(absPath, true, error))
                return rollbackOps(applied, created, staging, error);
            QFile original(absPath);
            if (!original.rename(backup)) {
                fail(error, QStringLiteral("备份待删文件失败：%1（%2）")
                                .arg(op.path, original.errorString()));
                return rollbackOps(applied, created, staging, error);
            }
            applied.append({FileOpKind::Delete, absPath, {}, backup, false, -1, {}});
        } else if (op.kind == FileOpKind::Move) {
            if (!checkPath(absTo, true, error))
                return rollbackOps(applied, created, staging, error);
            QFile source(absPath);
            if (!source.rename(absTo)) {
                fail(error, QStringLiteral("移动用户文件失败：%1 → %2（%3）")
                                .arg(op.path, op.to, source.errorString()));
                return rollbackOps(applied, created, staging, error);
            }
            const QFileInfo moved(absTo);
            applied.append({FileOpKind::Move, absPath, absTo, {}, true,
                            moved.size(), moved.lastModified()});
        } else {
            AppliedOp ao;
            ao.kind = FileOpKind::Write;
            ao.path = absPath;
            if (QFileInfo::exists(absPath)) {
                ao.backup = staging.filePath(QStringLiteral("old-%1").arg(i));
                if (!checkPath(absPath, true, error))
                    return rollbackOps(applied, created, staging, error);
                QFile original(absPath);
                if (!original.rename(ao.backup)) {
                    fail(error, QStringLiteral("备份原文件失败：%1（%2）")
                                    .arg(op.path, original.errorString()));
                    return rollbackOps(applied, created, staging, error);
                }
            }
            if (!checkPath(absPath, true, error))
                return rollbackOps(applied, created, staging, error);
            QFile replacement(staged.at(int(i)));
            if (!replacement.rename(absPath)) {
                fail(error, QStringLiteral("提交新文件失败：%1（%2）")
                                .arg(op.path, replacement.errorString()));
                return rollbackOps(applied, created, staging, error);
            }
            ao.installed = true;
            const QFileInfo installed(absPath);
            ao.size = installed.size();
            ao.modified = installed.lastModified();
            applied.append(ao);
        }
    }
    return true;
}

} // namespace McuPack::Infra
