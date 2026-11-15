// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QVector>

namespace McuPack::Infra {

struct TextFile
{
    QString relativePath;
    QString text;
};

bool writeTextFiles(const QString &root, const QVector<TextFile> &files, bool overwrite,
                    QString *error = nullptr);

// Trae 需求⑦ 结构升级用：一次事务里同时做「写新文件 / 移动用户文件 / 删旧生成物」。
// writeTextFiles 只有覆盖写，搬 src/user → src/app、删旧 ld/<name>.ld 会留下半拉子工程；
// 这里把三类操作登记进同一条可回滚链，任一失败整体恢复（用户代码零丢失）。
// 刻意不动 writeTextFiles：生成器与「调整分区」链已真机验收，不碰它们的行为。
enum class FileOpKind
{
    Write,   // path = 目标相对路径，text = 内容（已存在则覆盖）
    Move,    // path = 源，to = 目标（目标已存在一律拒绝，不覆盖用户文件）
    Delete,  // path = 要删除的文件（只接受普通文件，目录一律拒绝）
};

struct FileOp
{
    FileOpKind kind = FileOpKind::Write;
    QString path;
    QString to;
    QString text;
};

// root 必须已存在且是目录。所有 path/to 都是相对 root 的安全相对路径
// （复用 safeRelativePath 的 .. / 绝对路径 / 保留名 / junction 检查）。
// 删除不是 QFile::remove，而是把原文件挪进暂存目录：提交后随暂存目录一起消失，
// 失败回滚时直接 rename 回来，不会丢内容。
bool applyFileOps(const QString &root, const QVector<FileOp> &ops, QString *error = nullptr);

} // namespace McuPack::Infra
