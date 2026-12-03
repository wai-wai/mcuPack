// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.6 第 2 步的验收工具：不开 IDE，直接证明"不传 --pack 也能列出 pack 与器件"。
//
//   mcupack_packs <根目录...>           列出每个 pack 的器件数
//   mcupack_packs <根目录...> --find STM32F103ZET6
//                                       按器件名/订购型号跨 pack 查找
//   mcupack_packs <根目录...> --devices <pack 路径>
//                                       列出该 pack 的前 N 个器件名
// 根目录省略时取环境变量 MCUPACK_TOOLS_ROOT。

#include "pack/pack_locator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QTextStream>

using McuPack::Infra::PackLocator;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    QStringList roots;
    QString findName;
    QString devicesOf;
    const QStringList args = app.arguments().mid(1);
    QTextStream out(stdout);
    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        // F12-2（v2.144）：--find/--devices 缺取值时报错退出，不再把旗标本身
        // 落进 roots 当扫描根目录（那样只会得到"pack 数 0"，真实原因被掩盖）
        if (a == QStringLiteral("--find") || a == QStringLiteral("--devices")) {
            if (i + 1 >= args.size()) {
                out << "参数 " << a << " 缺少取值\n";
                return 2;
            }
            if (a == QStringLiteral("--find"))
                findName = args.at(++i);
            else
                devicesOf = args.at(++i);
        } else {
            roots << a;
        }
    }
    if (roots.isEmpty()) {
        const QString env = qEnvironmentVariable("MCUPACK_TOOLS_ROOT");
        if (!env.isEmpty())
            roots << env;
    }

    if (roots.isEmpty()) {
        out << "用法: mcupack_packs <根目录...> [--find 器件名] [--devices pack路径]\n";
        return 2;
    }

    PackLocator locator(roots);
    const auto packs = locator.packs();
    out << "根目录: " << roots.join(QStringLiteral(";")) << "\n";
    out << "pack 数: " << packs.size() << "\n\n";
    int usable = 0;
    for (const auto &entry : packs) {
        out << (entry.isUsable() ? "[OK] " : "[!!] ") << entry.displayName() << "\n";
        out << "     " << entry.path << "\n";
        if (entry.isUsable())
            ++usable;
    }
    out << "\n可用 pack: " << usable << " / " << packs.size() << "\n";

    if (!findName.isEmpty()) {
        const QStringList hits = locator.packsContaining(findName);
        out << "\n查找 " << findName << "：命中 " << hits.size() << " 个 pack\n";
        for (const QString &path : hits) {
            if (const auto *index = locator.deviceIndex(path)) {
                if (const auto *dev = index->find(findName))
                    out << "  " << dev->summary() << "\n";
            }
        }
        return hits.isEmpty() ? 1 : 0;
    }

    if (!devicesOf.isEmpty()) {
        const QStringList names = locator.deviceNames(devicesOf);
        out << "\n" << QFileInfo(devicesOf).fileName() << " 器件数: " << names.size() << "\n";
        const int shown = std::min<int>(names.size(), 40);
        for (int i = 0; i < shown; ++i)
            out << "  " << names.at(i) << "\n";
        if (names.size() > shown)
            out << "  ...（其余 " << names.size() - shown << " 个省略）\n";
        return names.isEmpty() ? 1 : 0;
    }

    return usable > 0 ? 0 : 1;
}
