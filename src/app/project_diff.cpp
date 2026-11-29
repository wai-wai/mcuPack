// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "project_diff.h"

#include <QPair>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

namespace {

enum class Op { Equal, Remove, Add };
struct Edit { Op op; QString line; int oldNo; int newNo; };

// v2.132 规模护栏：核心区 n*m 超过此格数就放弃逐行 LCS（全量 DP 表要 4*n*m 字节，
// 上不封顶——v2.129 真机挂死就是这个表被"全行不同的万行文件"撑到 9GB）。护栏取
// 2e6 格 ≈ 8MB，正常生成工程文件（<1000 行）远低于此；只有异常大的全行不同文件
// 才触发退化（整段删除+整段添加），diff 变粗但永不挂死。
constexpr qlonglong kMaxLcsCells = 2 * 1000 * 1000;
// v2.134 维度上限：cells 上界不约束长宽比——极端形态（如 200 万行 × 1 行核心）会
// 分配 200 万个 QVector 行对象，仅 Qt 分配开销就百 MB 级。任一维度超限同样退化。
constexpr int kMaxLcsDim = 20000;

// 逐行 LCS 的 DP 表 + 回溯，产出核心区 edit script（行号带 pre 偏移对齐全局）。
// 调用方保证 coreN * coreM <= kMaxLcsCells。
QVector<Edit> lcsScript(const QStringList &a, const QStringList &b, int pre)
{
    const int n = a.size();
    const int m = b.size();
    // dp[i][j] = a[i..] 与 b[j..] 的 LCS 长度
    QVector<QVector<int>> dp(n + 1, QVector<int>(m + 1, 0));
    for (int i = n - 1; i >= 0; --i) {
        for (int j = m - 1; j >= 0; --j) {
            dp[i][j] = a.at(i) == b.at(j) ? dp[i + 1][j + 1] + 1
                                          : qMax(dp[i + 1][j], dp[i][j + 1]);
        }
    }
    QVector<Edit> script;
    script.reserve(n + m);
    int i = 0, j = 0;
    while (i < n && j < m) {
        if (a.at(i) == b.at(j)) {
            script.append({Op::Equal, a.at(i), pre + i + 1, pre + j + 1});
            ++i; ++j;
        } else if (dp[i + 1][j] >= dp[i][j + 1]) {
            script.append({Op::Remove, a.at(i), pre + i + 1, pre + j + 1});
            ++i;
        } else {
            script.append({Op::Add, b.at(j), pre + i + 1, pre + j + 1});
            ++j;
        }
    }
    for (; i < n; ++i)
        script.append({Op::Remove, a.at(i), pre + i + 1, pre + j + 1});
    for (; j < m; ++j)
        script.append({Op::Add, b.at(j), pre + i + 1, pre + j + 1});
    return script;
}

QVector<Edit> diffLines(const QStringList &a, const QStringList &b)
{
    const int n = a.size();
    const int m = b.size();
    // 公共前缀/后缀修剪：再生成场景绝大多数行相同，修剪后核心区往往只剩零星几行
    // ——既把 DP 内存压到核心区规模，又让大文件的 hunk 聚焦在真实变更处。
    int pre = 0;
    while (pre < n && pre < m && a.at(pre) == b.at(pre))
        ++pre;
    int suf = 0;
    while (suf < n - pre && suf < m - pre
           && a.at(n - 1 - suf) == b.at(m - 1 - suf))
        ++suf;
    const int coreN = n - pre - suf;
    const int coreM = m - pre - suf;

    QVector<Edit> script;
    script.reserve(pre + suf + coreN + coreM);
    for (int k = 0; k < pre; ++k)
        script.append({Op::Equal, a.at(k), k + 1, k + 1});

    if (qlonglong(coreN) * coreM <= kMaxLcsCells
        && qMax(coreN, coreM) <= kMaxLcsDim) {
        script += lcsScript(a.mid(pre, coreN), b.mid(pre, coreM), pre);
    } else {
        // 护栏退化：核心区整段 -/+（行号约定与尾部循环一致：对侧号冻结在当前位）。
        for (int i = 0; i < coreN; ++i)
            script.append({Op::Remove, a.at(pre + i), pre + i + 1, pre + 1});
        for (int j = 0; j < coreM; ++j)
            script.append({Op::Add, b.at(pre + j), pre + coreN + 1, pre + j + 1});
    }

    for (int k = 0; k < suf; ++k) {
        const int oldNo = n - suf + k + 1;
        script.append({Op::Equal, a.at(oldNo - 1), oldNo, m - suf + k + 1});
    }
    return script;
}

} // namespace

QString unifiedDiffText(const QString &oldText, const QString &newText,
                        const QString &oldLabel, const QString &newLabel,
                        int contextLines)
{
    if (oldText == newText)
        return QString();
    const QStringList a = oldText.split(QLatin1Char('\n'));
    const QStringList b = newText.split(QLatin1Char('\n'));
    const QVector<Edit> script = diffLines(a, b);

    // 标记每个 edit 是否"变更"（非 Equal），据此挑 hunk 边界
    QVector<bool> changed(script.size(), false);
    for (int k = 0; k < script.size(); ++k)
        changed[k] = script.at(k).op != Op::Equal;

    QStringList out;
    out << QStringLiteral("--- %1").arg(oldLabel);
    out << QStringLiteral("+++ %1").arg(newLabel);

    // 先把"变更点"聚成 hunk：相邻变更间隔 <= 2*context 合并，否则切断。
    // 每个 hunk 再向前后各扩 context 行作上下文。全程单调推进，无回退。
    QVector<QPair<int, int>> hunks;   // [firstChange, lastChange]
    int c = 0;
    while (c < script.size()) {
        if (!changed.at(c)) { ++c; continue; }
        int last = c;
        int probe = c + 1;
        int equalRun = 0;
        while (probe < script.size()) {
            if (changed.at(probe)) {
                last = probe;
                equalRun = 0;
            } else if (++equalRun > 2 * contextLines) {
                break;   // 空档太大，当前 hunk 收尾（probe 留给下一轮当新 hunk 起点）
            }
            ++probe;
        }
        hunks.append({c, last});
        // v2.132 修复：回退起点必须是"本轮扫过的第一个等于行"（probe-equalRun+1）。
        // 原式 probe-equalRun 差一：会精确落回 hunk 末尾的变更行——若该行后面跟
        // >2*context 的等于段，下一轮从同一变更行出发、在同一处 break，c 永不前进，
        // hunks 无限 append（v2.125 起潜伏；真机再生成 mcu_project.json 单行变更
        // 即触发，工作集 9GB 挂死）。
        c = probe - equalRun + 1;
    }

    for (const auto &hunk : hunks) {
        const int hunkStart = qMax(0, hunk.first - contextLines);
        const int hunkEnd = qMin(script.size() - 1, hunk.second + contextLines);
        // @@ 头：-oldStart,count +newStart,count
        int oldStart = 0, oldCount = 0, newStart = 0, newCount = 0;
        for (int x = hunkStart; x <= hunkEnd; ++x) {
            const Edit &e = script.at(x);
            if (e.op != Op::Add) {
                if (oldCount == 0) oldStart = e.oldNo;
                ++oldCount;
            }
            if (e.op != Op::Remove) {
                if (newCount == 0) newStart = e.newNo;
                ++newCount;
            }
        }
        out << QStringLiteral("@@ -%1,%2 +%3,%4 @@")
                   .arg(oldStart).arg(oldCount).arg(newStart).arg(newCount);
        for (int x = hunkStart; x <= hunkEnd; ++x) {
            const Edit &e = script.at(x);
            const QChar sign = e.op == Op::Equal ? QLatin1Char(' ')
                               : e.op == Op::Add ? QLatin1Char('+')
                                                 : QLatin1Char('-');
            out << QString(sign) + e.line;
        }
    }
    return out.join(QLatin1Char('\n'));
}

} // namespace McuPack::App
