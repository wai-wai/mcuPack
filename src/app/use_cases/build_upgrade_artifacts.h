// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦：为「结构升级」拼装真实的 UpgradeArtifacts。
//
// 刻意不重跑 ProjectGenerator：那需要 pack / ToolchainProbe / TemplateCatalog 的
// 完整上下文，而且会把 toolchain、generatedAt 等段落全量重建，冲掉工程里用户
// 改过的字段。这里改成「以现有三份生成物为底做最小变换」：
//   - CMakeLists.txt：从现有单 target 文本抽出器件宏 / 头目录 / vendor 源，
//     交给 ProjectRenderer::cmakeListsMultiTargetSource（唯一模板来源，不另写一份）
//   - CMakePresets.json：只删 MCU_LD_SCRIPT 一个键，其余 cacheVariables 原样
//   - mcupack/mcu_project.json：link.script 改成 ld/boot.ld + 新增可选 layout 段
//     （回写布局/启动镜像/多 target 标记，顶层 schema 不动），其余字段原样
//
// 目标结构 = 1 BOOT + 2 App + 可选 1 参数区；有参数区时把运行期表三件套挂到
// boot 目标，与 project_generator.cpp 同源。
// 本文件只读工程目录，不写盘；落盘由 applyProjectUpgrade 的事务负责。

#pragma once

#include "upgrade_project_structure.h"

#include "devicedescriptor.h"
#include "partitions.h"

#include <QString>
#include <QStringList>

namespace McuPack::App {

struct UpgradeArtifactsResult
{
    bool ok = false;
    QString error;
    QStringList notes;             // 预览里给人看的一句话说明，逐条列出做了什么变换
    UpgradeArtifacts artifacts;
};

// target 是 UI 分区页给出的目标布局（结构锁死后只允许改几何）。
// device 用于取器件头文件名与（未来）家族判定；只读，不加载 pack。
UpgradeArtifactsResult buildUpgradeArtifacts(const QString &projectDir,
                                              const Domain::DeviceDescriptor &device,
                                              const QVector<Domain::MemoryPartition> &target);

} // namespace McuPack::App
