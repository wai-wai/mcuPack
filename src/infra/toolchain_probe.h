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
    QString compilerVersion;      // 版本探测参数首行（数据来自 profile，仅显示用）
    QString targetTriple;         // 目标三元组（AC6/IAR profile 留空 → 不探测）
    QStringList capabilities;     // 具备的能力
    QStringList missing;          // 缺失的能力
    QStringList degradations;     // 降级说明（人话，按 §6.12 表）
    QStringList missingPrograms;  // 必需程序缺失
    QHash<QString, QString> programPaths;   // 逻辑名 → 绝对路径（不存在的填空）
    bool ok = false;              // 必需程序齐 + 至少一个能力（GCC 仍以 nano/nosys specs 为准）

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

    // 纯判定：由已填好的"事实"（programPaths / capabilities / missing / 版本）算出
    // degradations 与 ok。抽出来是为了离线单测——无需起进程即可锁定 GCC 零回归
    // 与 AC6/IAR 的运行时能力判据。probe() 抓完输出后调用它。
    static void finalizeReport(const Domain::ToolchainProfile &profile, ToolchainReport &report);
};

} // namespace McuPack::Infra
