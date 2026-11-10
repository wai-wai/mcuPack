// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 `app/create_project`：编排"新建工程"这一件事。
//
// 为什么要有它：生成器（ProjectGenerator）只负责"给定输入 → 写出一堆文件"，
// 而"哪些文件要写、哪个文件要当作工程打开、失败怎么归因"属于**用例**，
// 不该散落在向导工厂里。抽出来的直接收益是：CLI（tools/gen_probe）、向导、
// 未来的批量生成三处共用同一条规则，不会再出现"这里挑 CMakeLists、那里挑别的"。

#pragma once

#include "project_generator.h"

#include <QString>
#include <QStringList>

namespace McuPack::App {

struct CreatedProject
{
    bool ok = false;
    QString error;              // ok=false 时的一句话原因（可直接进 UI）
    QStringList files;          // 实际落盘的文件（绝对路径）
    QStringList warnings;       // 生成器给的非致命提示，不许吞
    QString projectFile;        // 应作为"工程"打开的那个文件；空 = 没有
    QString projectDirectory;   // 工程根目录
    QString device;             // 解析到的器件名（pdsc 的 Dname）
    int interruptCount = 0;
};

// 同步、可控、可测：不弹窗、不碰 QWidget、不做事后交互。
CreatedProject createProject(const GenerationRequest &request);

// "哪个文件算工程"的规则只在这里写一次（CMakeLists.txt / .uvprojx / .ewp），
// createProject 用它挑 projectFile，renderProject 用它标 OpenProjectAttribute。
// 返回值空 = 清单里没有工程入口。
QString projectEntryFile(const QStringList &paths);

} // namespace McuPack::App
