// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M35 ProbeDetector —— 枚举本机可用的调试探针。
//
// 纪律（§5.3 / D30）：
//   * 这一层只回答"有哪些探针"，不决定"用哪个"（那是 Run 配置/D30 的事）；
//   * 输出解析必须是**纯函数**，与进程无关 —— 否则本机没有探针就永远测不到
//     "表格长什么样"，只能测"没有探针"这一条路径；
//   * 工具没装 / 输出认不出 / 明确说没探针，是三种不同状态，必须分开报，
//     不能都塌成"空列表"（那会让 UI 把"解析崩了"显示成"没插探针"）。

#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace McuPack::Infra {

enum class ProbeKind { PyOcd, JLink };

QString probeKindName(ProbeKind kind);
bool probeKindFromName(const QString &name, ProbeKind *out);

struct ProbeInfo
{
    ProbeKind kind = ProbeKind::PyOcd;
    QString board;       // "ST-Link/V2" / "J-Link" 这类名字
    QString uniqueId;    // 序列号 / pyOCD 的 Unique ID（多探针时靠它区分，D30）
    QString target;      // pyOCD 的 Target 列（可能为空）
    QString rawLine;     // 原始行，排错时直接用

    QString describe() const;
};

struct ProbeScanResult
{
    ProbeKind kind = ProbeKind::PyOcd;
    QList<ProbeInfo> probes;

    // 三种状态，互斥语义：
    //   !ok                      → 工具没装 / 跑不起来 / 输出认不出
    //   ok && noProbesReported   → 工具正常回答"一个探针都没有"
    //   ok && probes 非空         → 真列出了探针
    bool ok = false;
    bool noProbesReported = false;

    QString error;        // !ok 时给人看的原因
    QString toolNote;     // ok 时的非致命异常说明（工具崩了但结果已解析），随 summary 展示
    QString rawOutput;    // 原始 stdout+stderr（截断到 4 KB）

    QString summary() const;
};

// 纯函数：把工具的输解析成探针列表。
// exitCode != 0 一律视为 !ok（工具自己报错），但"没探针"这种正常回答退出码是 0。
// 例外（2026-11 真机事故）：pyOCD 0.46 在 GBK 控制台遇到未知目标会以
// UnicodeEncodeError 崩掉 —— 但探针行在此之前已经打全。这种"崩在打印尾部"的
// 输出仍然解析出探针并经 toolNote 说明，不能把真探针报成工具失败。
ProbeScanResult parseProbeListing(ProbeKind kind,
                                  const QString &output,
                                  int exitCode,
                                  const QString &stderrText = QString());

struct ProbeBackend
{
    ProbeKind kind = ProbeKind::PyOcd;
    QString exe;            // 绝对路径或裸名（裸名由 QProcess 走 PATH）
    QStringList args;
    int timeoutMs = 20000;
};

class ProbeDetector
{
public:
    // 默认后端：pyOCD（能吃 .pack，与包同源，Q4/Q12）+ J-Link（Q10/Q11 首选）
    //
    // toolRoot 是"工具根"（仓库布局下就是 <repo>/tools），用来找 sdk/pyocd/pyocd.exe；
    // 传空则只认环境变量与 PATH，不猜仓库位置（infra 层不该知道仓库在哪）。
    // 环境变量优先级最高：MCUPACK_PYOCD / MCUPACK_JLINK。
    static QList<ProbeBackend> defaultBackends(const QString &toolRoot = QString());

    explicit ProbeDetector(const QList<ProbeBackend> &backends = QList<ProbeBackend>());

    ProbeScanResult scan(const ProbeBackend &backend) const;
    QList<ProbeScanResult> scanAll() const;

    // 把多份结果拼成一段人话（设置页"环境诊断"直接用）
    static QString describeAll(const QList<ProbeScanResult> &results);

private:
    QList<ProbeBackend> m_backends;
};

} // namespace McuPack::Infra
