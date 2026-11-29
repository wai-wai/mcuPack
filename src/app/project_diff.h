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
// 算法（v2.132）：先修剪公共前缀/后缀，核心区逐行 LCS 回溯出 edit script 再按
// hunk 聚合；核心区 n*m 超护栏（2e6 格）退化为整段删除+添加——内存有上界，
// 大文件全行不同也不会再撑爆进程（v2.129 真机挂死的根因）。
QString unifiedDiffText(const QString &oldText, const QString &newText,
                        const QString &oldLabel = QStringLiteral("a"),
                        const QString &newLabel = QStringLiteral("b"),
                        int contextLines = 3);

} // namespace McuPack::App
