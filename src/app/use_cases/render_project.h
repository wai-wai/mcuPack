// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 `app/render_project`：把工程"渲染"成一个内存清单，一个字节都不落盘。
//
// 为什么要有它：IDE 向导的 generateFiles 不能有写盘副作用 —— Qt Creator 的
// promptOverwrite 在检查"文件是否已存在"之后才轮到我们说话，谁先写盘谁就
// 造出"每次生成必弹覆盖框"的 bug（v2.36）。清单（相对路径 + 内容）交给
// Qt Creator：只有真正撞上盘上已有文件的条目才进覆盖对话框，用户勾完
// 由 writeFiles 写盘。CLI 的"先生成再说"语义仍走 createProject。

#pragma once

#include "create_project.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

struct RenderedFile
{
    QString path;       // 绝对路径（outputDir + 相对路径）
    QString contents;   // 文本内容（CRLF 已按生成器规则处理）
};

struct RenderedProjectOutcome
{
    bool ok = false;
    QString error;              // ok=false 时的一句话原因（可直接进 UI）
    QVector<RenderedFile> files;
    QStringList warnings;       // 生成器给的非致命提示，不许吞
    QString projectFile;        // 应作为"工程"打开的那个文件（OpenProjectAttribute）；空 = 没有
};

// 同步、可控、可测：不写盘、不弹窗、不碰 QWidget。
RenderedProjectOutcome renderProject(const GenerationRequest &request);

} // namespace McuPack::App
