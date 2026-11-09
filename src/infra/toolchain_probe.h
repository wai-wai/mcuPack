// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.12 / D27 ToolchainProbe —— 只做"探测"，不做判断。
//
// 关键纪律：这里**不做版本号比较**。版本号只用于显示与日志，
// 功能一律看 capabilities（按 ToolchainProfile 给的候选文件是否存在来定）。

#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

namespace McuPack::Domain {
struct ToolchainProfile;
}

namespace McuPack::Infra {

struct ToolchainReport
{
    QString root;                 // 工具链根目录（绝对）
    QString profileId;            // 用哪份 profile 探的
    QString compilerVersion;      // gcc -dumpfullversion 原始输出（仅显示用）
    QString targetTriple;         // gcc -dumpmachine 原始输出（如 arm-none-eabi）
    QStringList capabilities;     // 具备的能力
    QStringList missing;          // 缺失的能力
    QStringList degradations;     // 降级说明（人话，按 §6.12 表）
    QStringList missingPrograms;  // 必需程序缺失
    QHash<QString, QString> programPaths;   // 逻辑名 → 绝对路径（不存在的填空）
    bool ok = false;              // 必需程序齐 + 至少有 nanoSpecs 或 nosysSpecs

    QString summary() const;
};

class ToolchainProbe
{
public:
    // root 为工具链根（其下有 bin/ 与 arm-none-eabi/）
    static ToolchainReport probe(const QString &root,
                                 const Domain::ToolchainProfile &profile,
                                 int timeoutMs = 15000);

    // 跑一个命令并抓 stdout+stderr（失败返回空串，不抛异常）
    static QString runCapture(const QString &exe, const QStringList &args,
                              int timeoutMs, bool *ok = nullptr);
};

} // namespace McuPack::Infra
