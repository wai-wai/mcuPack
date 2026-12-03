// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "probe/probe_selector.h"

#include "mcupacktr.h"

namespace McuPack::Infra {

namespace {

QString boardLower(const ProbeInfo &probe)
{
    QString s = probe.board;
    s.replace(QLatin1Char('-'), QLatin1Char(' '));
    return s.trimmed().toLower();
}

QList<ProbeRole> priorityFor(const QString &preference)
{
    const QString p = preference.trimmed().toLower();
    if (p == QLatin1String("dap-first"))
        return {ProbeRole::CmsisDap, ProbeRole::JLink, ProbeRole::StLink, ProbeRole::Unknown};
    if (p == QLatin1String("stlink-first"))
        return {ProbeRole::StLink, ProbeRole::JLink, ProbeRole::CmsisDap, ProbeRole::Unknown};
    // jlink-first 与一切认不出的值：M47 的默认顺序
    return {ProbeRole::JLink, ProbeRole::CmsisDap, ProbeRole::StLink, ProbeRole::Unknown};
}

QList<ProbeInfo> selectableProbes(const QList<ProbeScanResult> &results)
{
    QList<ProbeInfo> candidates;
    for (const ProbeScanResult &r : results) {
        if (!r.ok)
            continue;
        for (const ProbeInfo &p : r.probes) {
            // D30 靠 uid 区分多探针；连序列号都没有的探针没法被命令行钉死，跳过
            if (!p.uniqueId.trimmed().isEmpty())
                candidates << p;
        }
    }
    return candidates;
}

} // namespace

QString probeRoleName(ProbeRole role)
{
    switch (role) {
    case ProbeRole::JLink:
        return QStringLiteral("J-Link");
    case ProbeRole::CmsisDap:
        return QStringLiteral("CMSIS-DAP");
    case ProbeRole::StLink:
        return QStringLiteral("ST-Link");
    case ProbeRole::Unknown:
        break;
    }
    return Tr::tr("其他");
}

ProbeRole probeRoleFor(const ProbeInfo &probe)
{
    const QString board = boardLower(probe);
    if (board.isEmpty())
        return ProbeRole::Unknown;
    if (board.contains(QLatin1String("j link")) || board.contains(QLatin1String("jlink")))
        return ProbeRole::JLink;
    if (board.contains(QLatin1String("cmsis dap")) || board.contains(QLatin1String("daplink"))
        || board.contains(QLatin1String(" dap")))
        return ProbeRole::CmsisDap;
    if (board.contains(QLatin1String("stlink")) || board.contains(QLatin1String("st link")))
        return ProbeRole::StLink;
    return ProbeRole::Unknown;
}

bool selectProbe(const QList<ProbeScanResult> &results,
                 const QString &preference,
                 const QString &rememberedSerial,
                 ProbeInfo *out,
                 QString *reason)
{
    const QList<ProbeInfo> candidates = selectableProbes(results);

    if (candidates.isEmpty()) {
        int failed = 0;
        int noProbes = 0;
        QStringList errors;
        for (const ProbeScanResult &r : results) {
            if (r.ok) {
                if (r.noProbesReported)
                    ++noProbes;
                continue;
            }
            ++failed;
            errors << Tr::tr("%1：%2").arg(probeKindName(r.kind), r.error);
        }
        // F9-4：reason 是可选出参（本函数其余分支都写了 if (reason)），
        // 这里此前裸解引用会在只关心布尔结果的调用方崩溃。先算局部串再按需回填。
        QString why;
        if (failed > 0 && noProbes == 0)
            why = Tr::tr("探针扫描失败：%1").arg(errors.join(Tr::tr("；")));
        else if (noProbes > 0 && failed == 0)
            why = Tr::tr("本机没有插探针（工具都正常回答了“没有”）");
        else if (noProbes > 0)
            why = Tr::tr("%1；另有 %2 个后端扫描失败")
                      .arg(Tr::tr("本机没有插探针"), QString::number(failed));
        else
            why = Tr::tr("列出了探针但没有一个带序列号，无法按 D30 选择");
        if (reason)
            *reason = why;
        return false;
    }

    // 记忆的序列号优先：字符串完全一致（忽略大小写）才算同一个探针，
    // 前缀/包含都不行 —— 两个探针共享序列号前缀时会选错板子。
    const QString remembered = rememberedSerial.trimmed();
    if (!remembered.isEmpty()) {
        for (const ProbeInfo &p : candidates) {
            if (QString::compare(p.uniqueId.trimmed(), remembered, Qt::CaseInsensitive) == 0) {
                if (out)
                    *out = p;
                if (reason)
                    *reason = Tr::tr("按上次使用的序列号选中");
                return true;
            }
        }
        if (reason)
            *reason = Tr::tr("上次用的序列号 %1 这次不在位").arg(remembered);
    }

    const QList<ProbeRole> priority = priorityFor(preference);
    for (ProbeRole role : priority) {
        for (const ProbeInfo &p : candidates) {
            if (probeRoleFor(p) != role)
                continue;
            if (out)
                *out = p;
            if (reason) {
                *reason = Tr::tr("按优先级选中（%1 优先）").arg(probeRoleName(role));
                if (!remembered.isEmpty())
                    *reason += Tr::tr("；上次用的序列号不在位");
            }
            return true;
        }
    }

    if (out)
        *out = candidates.first();
    if (reason)
        *reason = Tr::tr("没有匹配的探针类型，取第一个列出的");
    return true;
}

} // namespace McuPack::Infra
