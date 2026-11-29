// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.125（M4-1）：工程"再生成"use case——三段式（读事实 / 算计划 / 事务落盘），
// 沿用 upgrade_project_structure 的纪律：plan 只算不写、可离线断言、UI 预览吃 Plan。
//
// 核心语义：用 mcu_project.json 回填出 GenerationRequest，重新 render 出生成物；
// 对每个已存在的生成物跑 mergePreservedRegions，把 USER CODE 保护区的用户行接回；
// 只写纯生成物——src/user/（单 target）与 src/app//src/boot/（多 target）用户代码
// 即使出现在 render 清单里也一律跳过（保护用户代码是硬约束，不靠保护区兜底）。

#pragma once

#include "project_document.h"
#include "project_generator.h"
#include "fs/file_writer.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

struct RegenerationFacts
{
    bool ok = false;
    QString error;           // 人话：工程 JSON 无效 / 回填失败
    QString projectDir;      // 工程根（绝对路径）
    McuProject project;      // 磁盘元数据
    GenerationRequest request;  // 回填出的生成输入（outputDir 已设为 projectDir）
    QStringList warnings;
};

// 读事实：读 mcu_project.json + 回填 GenerationRequest。不写盘。
RegenerationFacts readRegenerationFacts(const QString &projectDir,
                                       const RegenerationEnvironment &env);

struct RegenerationChange
{
    QString relativePath;
    bool existed = false;      // 盘上已有（会被覆盖/合并）
    bool userCodeSkipped = false;  // 命中用户区，跳过不写
    bool upToDate = false;     // v2.134：内容与渲染产物一致，跳过写盘（不 touch mtime，
                               // 避免零 diff 再生成也拖 CMake 重新配置）；不进 plan.writes
    QString diffPreview;       // 该文件的逐行 diff 文本（新增/修改）
};

struct RegenerationPlan
{
    bool ok = false;
    QString error;
    QVector<Infra::TextFile> writes;   // 待事务落盘的纯生成物（相对路径）
    QVector<RegenerationChange> changes;  // 每个文件的预览信息
    QStringList preserved;             // 命中并回填了 USER CODE 的文件
    QStringList warnings;
};

// 算计划：render(facts.request) + 逐文件合并保护区 + 生成 diff 预览。只算不写。
// computeDiff=true 才逐文件算 unified diff（LCS 有成本，--diff/UI 预览时才需要；
// 直接落盘路径传 false，避免对几十个未变生成物白算）。
RegenerationPlan planRegeneration(const RegenerationFacts &facts, bool computeDiff = true);

// 落盘：把 plan.writes 走 writeTextFiles(overwrite=true) 一次事务写。
bool applyRegeneration(const QString &projectDir, const RegenerationPlan &plan,
                       QString *error = nullptr);

} // namespace McuPack::App
