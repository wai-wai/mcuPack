// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.125（M4-1）：逐文件 diff 纯函数——生成 unified-diff 风格文本供 --diff 与
// IDE 预览显示。不依赖 QtC DiffEditor（那是 ide 层、不可离线测），纯字符串进出。

#pragma once

#include <QString>

namespace McuPack::App {

// 返回 unified diff 文本（--- old / +++ new / @@ 行 / 空格上下文 / - 删 / + 增）。
// contextLines = 每处差异前后保留的上下文行数（默认 3）。相同文本返回空串。
// 算法：逐行 LCS（最长公共子序列）回溯出 edit script，再按 hunk 聚合。
QString unifiedDiffText(const QString &oldText, const QString &newText,
                        const QString &oldLabel = QStringLiteral("a"),
                        const QString &newLabel = QStringLiteral("b"),
                        int contextLines = 3);

} // namespace McuPack::App
