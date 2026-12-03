// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M44 / D27 自检工具：对多套 arm-none-eabi-gcc 跑同一份 ToolchainProfile，
// 断言"能力集合完全一致"——这是 D27「不许版本分支」的可执行证据。

#include "toolchain_profile.h"
#include "toolchain_probe.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QVector>

using namespace McuPack;

namespace {

QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}

int g_failures = 0;

void check(bool cond, const QString &what)
{
    if (cond) {
        out() << "  [OK]   " << what << Qt::endl;
    } else {
        out() << "  [FAIL] " << what << Qt::endl;
        ++g_failures;
    }
}

} // namespace

namespace {

// F12-3（v2.144）：-profile 处理拆出（缺值/重复明确报"缺路径"，不许把旗标留在
// args 里被当 gccRoot 误读），同时守住 noGiantFunctions（≤120 行）护栏。
// 返回 0 继续主流程；非 0 为退出码。
int applyProfileArg(QStringList *args, Domain::ToolchainProfile *profile)
{
    const int idx = args->indexOf(QStringLiteral("-profile"));
    if (idx < 0)
        return 0;
    if (idx + 1 >= args->size() || args->at(idx + 1) == QStringLiteral("-profile")) {
        out() << "-profile 缺少取值：需跟一个 JSON 文件路径" << Qt::endl;
        return 2;
    }
    const QString path = args->at(idx + 1);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        out() << "无法读取 profile：" << path << Qt::endl;
        return 2;
    }
    QString err;
    *profile = Domain::ToolchainProfile::fromJson(f.readAll(), &err);
    if (!err.isEmpty()) {
        out() << "profile 解析失败：" << err << Qt::endl;
        return 2;
    }
    args->removeAt(idx);
    args->removeAt(idx);
    if (args->contains(QStringLiteral("-profile"))) {
        out() << "-profile 只能出现一次" << Qt::endl;
        return 2;
    }
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments().mid(1);

    // -profile <json>：允许外部覆盖一份 ToolchainProfile（模拟 IDE 里换工具链）
    Domain::ToolchainProfile profile = Domain::ToolchainProfile::gccArm();
    if (const int rc = applyProfileArg(&args, &profile); rc != 0)
        return rc;

    QStringList roots = args;
    if (roots.isEmpty()) {
        out() << "用法：mcupack_toolchain_probe [-profile x.json] <gccRoot> [<gccRoot> ...]" << Qt::endl;
        out() << "例：  mcupack_toolchain_probe E:/work/mcuPlugin/tools/sdk/gcc-12.3" << Qt::endl;
        return 2;
    }

    out() << "== M44 工具链探测自检 ==" << Qt::endl;
    out() << "profile: " << profile.describe() << Qt::endl;

    // ---- 0. JSON 往返（IDE 里保存/读取 profile 的等价性）----
    out() << Qt::endl << "-- profile JSON 往返 --" << Qt::endl;
    {
        const QByteArray json = profile.toJson();
        QString err;
        const Domain::ToolchainProfile back = Domain::ToolchainProfile::fromJson(json, &err);
        check(err.isEmpty(), QStringLiteral("toJson → fromJson 无错误"));
        check(back.id == profile.id, QStringLiteral("id 一致（%1）").arg(profile.id));
        check(back.programs.size() == profile.programs.size(),
              QStringLiteral("programs 数量一致（%1）").arg(profile.programs.size()));
        check(back.capabilityCandidates.size() == profile.capabilityCandidates.size(),
              QStringLiteral("能力候选数量一致（%1）").arg(profile.capabilityCandidates.size()));
        check(back.processor.cpu == profile.processor.cpu,
              QStringLiteral("processor.cpu 一致（%1）").arg(profile.processor.cpu));
        check(back.defaultCFlags == profile.defaultCFlags, QStringLiteral("defaultCFlags 一致"));
    }

    // ---- 1. 逐个探测 ----
    QVector<Infra::ToolchainReport> reports;
    for (const QString &root : roots) {
        out() << Qt::endl << "-- " << root << " --" << Qt::endl;
        if (!QFileInfo::exists(root)) {
            out() << "  [FAIL] 目录不存在" << Qt::endl;
            ++g_failures;
            continue;
        }
        reports.append(Infra::ToolchainProbe::probe(root, profile));
        out() << reports.last().summary() << Qt::endl;
        check(reports.last().ok, QStringLiteral("该工具链判定为可用"));
        check(!reports.last().compilerVersion.isEmpty(), QStringLiteral("取到编译器版本"));
        check(reports.last().targetTriple.contains(QStringLiteral("arm-none-eabi")),
              QStringLiteral("目标三元组是 arm-none-eabi"));
    }

    // ---- 2. 跨版本一致：这才证明"零版本分支" ----
    out() << Qt::endl << "-- 跨版本一致性（D27）--" << Qt::endl;
    if (reports.size() < 2) {
        out() << "  (只给了一个工具链，跳过跨版本比对)" << Qt::endl;
    } else {
        QStringList base;
        for (const QString &c : reports.first().capabilities)
            base << c;
        base.sort();
        // 差异是"数据级"的：允许某版本缺某能力（实测 10.3 就没有 libm_nano.a），
        // 但必须以 missing + 降级说明呈现，且不影响 ok —— 代码里没有任何版本判断，
        // 只判断"这份工具链有没有这个能力"。
        bool allDiffExplained = true;
        for (int i = 1; i < reports.size(); ++i) {
            for (const QString &c : base) {
                if (!reports.at(i).capabilities.contains(c)) {
                    const bool explained = reports.at(i).missing.contains(c)
                                           && !reports.at(i).degradations.isEmpty()
                                           && reports.at(i).ok;
                    out() << "  [INFO] " << QFileInfo(reports.at(i).root).fileName()
                          << " 缺 " << c
                          << (explained ? QStringLiteral(" → 已走降级路径（不影响可用性）")
                                        : QStringLiteral(" → 未被降级逻辑覆盖！"))
                          << Qt::endl;
                    if (!explained)
                        allDiffExplained = false;
                }
            }
        }
        check(allDiffExplained, QStringLiteral("跨版本差异全部由 missing+降级覆盖（无版本分支）"));

        QStringList triples;
        for (const auto &r : reports)
            if (!triples.contains(r.targetTriple))
                triples << r.targetTriple;
        check(triples.size() == 1, QStringLiteral("所有版本目标三元组相同：%1").arg(triples.join(QStringLiteral(" / "))));
        for (int i = 0; i < reports.size(); ++i)
            out() << QStringLiteral("  %1 → %2").arg(QFileInfo(reports.at(i).root).fileName(),
                                                     reports.at(i).compilerVersion.section(QLatin1Char('\n'), 0, 0))
                  << Qt::endl;
    }

    out() << Qt::endl;
    if (g_failures == 0)
        out() << "OK 全部断言通过" << Qt::endl;
    else
        out() << "FAIL " << g_failures << " 项断言失败" << Qt::endl;
    return g_failures == 0 ? 0 : 1;
}
