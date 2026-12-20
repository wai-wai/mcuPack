// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 档案覆盖度诊断 CLI（能力增强规划阶段一 T1.2）：
//
//   mcupack_coverage <根目录...>          列出已装 pack 的器件覆盖度（默认）
//   mcupack_coverage <根目录...> --json   机器可读输出
//   mcupack_coverage <根目录...> --show N 列出前 N 条被挡下的器件
// 根目录省略时取环境变量 MCUPACK_TOOLS_ROOT。
//
// 复用 PackLocator 解包 + CoreProfileCatalog 选档案；判定逻辑在
// domain/profile_coverage 纯函数里，这里只做 IO 编排与呈现。

#include "core_profile.h"
#include "pack/pack_locator.h"
#include "profile_coverage.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

using McuPack::Domain::CoreProfileCatalog;
using McuPack::Domain::CoverageReport;
using McuPack::Domain::analyzeCoverage;
using McuPack::Infra::PackLocator;

namespace {

struct Options
{
    QStringList roots;
    bool json = false;
    int show = 0;
};

Options parseArgs(const QStringList &args, QString *error)
{
    Options o;
    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (a == QStringLiteral("--json")) {
            o.json = true;
        } else if (a == QStringLiteral("--show")) {
            if (i + 1 >= args.size()) {
                *error = QStringLiteral("参数 --show 缺少取值");
                return o;
            }
            bool ok = false;
            o.show = args.at(++i).toInt(&ok);
            if (!ok || o.show < 0) {
                *error = QStringLiteral("--show 需要非负整数");
                return o;
            }
        } else {
            o.roots << a;
        }
    }
    if (o.roots.isEmpty()) {
        const QString env = qEnvironmentVariable("MCUPACK_TOOLS_ROOT");
        if (!env.isEmpty())
            o.roots << env;
    }
    if (o.roots.isEmpty())
        *error = QStringLiteral("未指定根目录（也没有 MCUPACK_TOOLS_ROOT）");
    return o;
}

CoverageReport collect(const QStringList &roots)
{
    PackLocator locator(roots);
    QVector<McuPack::Domain::DeviceDescriptor> devices;
    const auto packs = locator.packs();
    for (const auto &entry : packs) {
        if (!entry.isUsable())
            continue;
        // 指针契约：当次取、立即拷贝 devices（COW），不跨 locator 变更持有。
        if (const auto *index = locator.deviceIndex(entry.path))
            devices.append(index->devices);
    }
    return analyzeCoverage(devices, CoreProfileCatalog::all());
}

void printText(const CoverageReport &r, int show, QTextStream &out)
{
    out << "器件总数: " << r.total << "\n"
        << "  可生成 (covered):  " << r.covered << "\n"
        << "  档案挡下 (blocked):" << r.blocked << "\n"
        << "  无档案 (noProfile):" << r.noProfile << "\n";
    if (r.total > 0) {
        const int pct = static_cast<int>(r.covered * 100 / r.total);
        out << "覆盖率: " << pct << "%\n";
    }
    if (show > 0) {
        out << "\n被挡下的器件（前 " << show << " 条）:\n";
        int shown = 0;
        for (const auto &e : r.entries) {
            if (e.covered())
                continue;
            out << "  " << e.deviceName << "  [" << e.vendor << " / " << e.family << "]  ";
            if (e.profileId.isEmpty())
                out << "无档案";
            else
                out << "档案 " << e.profileId << ": " << e.blockReason;
            out << "\n";
            if (++shown >= show)
                break;
        }
    }
}

void printJson(const CoverageReport &r, QTextStream &out)
{
    QJsonObject root;
    root[QStringLiteral("total")] = r.total;
    root[QStringLiteral("covered")] = r.covered;
    root[QStringLiteral("blocked")] = r.blocked;
    root[QStringLiteral("noProfile")] = r.noProfile;
    QJsonArray entries;
    for (const auto &e : r.entries) {
        QJsonObject o;
        o[QStringLiteral("device")] = e.deviceName;
        o[QStringLiteral("vendor")] = e.vendor;
        o[QStringLiteral("family")] = e.family;
        o[QStringLiteral("profile")] = e.profileId;
        o[QStringLiteral("blockReason")] = e.blockReason;
        o[QStringLiteral("covered")] = e.covered();
        entries.append(o);
    }
    root[QStringLiteral("entries")] = entries;
    out << QJsonDocument(root).toJson(QJsonDocument::Indented);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    QTextStream err(stderr);

    QString error;
    const Options o = parseArgs(app.arguments().mid(1), &error);
    if (!error.isEmpty()) {
        err << error << "\n";
        out << "用法: mcupack_coverage <根目录...> [--json] [--show N]\n";
        return 2;
    }

    const CoverageReport r = collect(o.roots);
    if (o.json)
        printJson(r, out);
    else
        printText(r, o.show, out);
    return 0;
}
