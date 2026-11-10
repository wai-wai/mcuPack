// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// P0-1 自检程序（§9 P0 第一步）：不依赖 GUI、不依赖 IDE，
// 直接读 .pack（内部用 QZipReader，不调用外部解压工具）→ 解析 pdsc → 打印器件事实，
// 并断言 §6.1.1 已记录的实测值。
//
// 用法：mcupack_pdsc_probe.exe <x.pack|y.pdsc> [器件名...]

#include "devicedescriptor.h"
#include "pack/pack_archive.h"
#include "pdsc_reader.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

using namespace McuPack;

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    out.setEncoding(QStringConverter::Utf8);

    const QStringList args = app.arguments();
    if (args.size() < 2) {
        out << "用法：mcupack_pdsc_probe <pack 或 pdsc 路径> [器件名...]\n";
        return 2;
    }

    const QString input = args.at(1);
    QString pdscEntry;
    QByteArray xml;

    if (input.endsWith(QLatin1String(".pdsc"), Qt::CaseInsensitive)) {
        QFile f(input);
        if (!f.open(QIODevice::ReadOnly)) {
            out << "打不开 pdsc：" << f.errorString() << "\n";
            return 1;
        }
        xml = f.readAll();
        pdscEntry = QFileInfo(input).fileName();
        out << "pdsc      : " << input << "（" << xml.size() << " 字节）\n";
    } else {
        Infra::PackArchive pack(input);
        if (!pack.isOpen()) {
            out << "打不开 pack：" << pack.errorString() << "\n";
            return 1;
        }
        const QStringList files = pack.filePaths();
        pdscEntry = pack.findPdsc();
        out << "pack 文件 : " << QFileInfo(input).fileName() << "（"
            << files.size() << " 个文件条目）\n";
        if (pdscEntry.isEmpty()) {
            out << "失败：pack 内找不到 .pdsc\n";
            return 1;
        }
        xml = pack.read(pdscEntry);
        out << "pdsc      : " << pdscEntry << "（" << xml.size() << " 字节）\n";
    }

    QString error;
    Domain::DeviceIndex index = Domain::PdscReader::parse(xml, &error);
    if (!error.isEmpty()) {
        out << "解析失败：" << error << "\n";
        return 1;
    }
    index.pdscPath = pdscEntry;

    out << "pack 名   : " << index.packName << " " << index.packVersion
        << "（vendor=" << index.vendor << "）\n";
    out << "device 数 : " << index.count() << "\n";

    QStringList families;
    for (const auto &d : index.devices) {
        const QString key = d.family.isEmpty() ? QStringLiteral("-") : d.family;
        if (!families.contains(key))
            families.append(key);
    }
    out << "family    : " << families.join(QStringLiteral(" | ")) << "\n\n";

    QStringList targets;
    for (int i = 2; i < args.size(); ++i)
        targets.append(args.at(i));
    if (targets.isEmpty())
        targets << QStringLiteral("STM32F103ZE") << QStringLiteral("STM32F103VC");

    int failures = 0;
    for (const QString &target : targets) {
        const Domain::DeviceDescriptor *dev = index.find(target);
        if (!dev) {
            out << "X 找不到器件：" << target << "\n";
            ++failures;
            continue;
        }
        out << "-- " << dev->name << " --\n";
        out << "  vendor/family : " << dev->vendor << " / " << dev->family
            << " / " << dev->subFamily << "\n";
        out << "  clock         : " << dev->clockHz << " Hz\n";
        out << "  variants      : "
            << (dev->variants.isEmpty() ? QStringLiteral("(无)")
                                        : dev->variants.join(QLatin1Char(',')))
            << "\n";
        out << "  compile       : header=" << dev->compileHeader
            << " define=" << dev->compileDefines.join(QLatin1Char(' ')) << "\n";
        out << "  svd           : " << dev->svdPath << "\n";
        out << "  memory        :\n";
        for (const auto &m : dev->memories) {
            out << "      " << m.id.leftJustified(8)
                << " start=0x" << QString::number(m.start, 16).rightJustified(8, QLatin1Char('0'))
                << " size=0x" << QString::number(m.size, 16).rightJustified(8, QLatin1Char('0'))
                << " (" << m.size / 1024 << "K)"
                << (m.isStartup ? " startup" : "") << (m.isDefault ? " default" : "") << "\n";
        }
        out << "  algorithm     :\n";
        for (const auto &a : dev->algorithms) {
            out << "      " << a.name << "  start=0x" << QString::number(a.start, 16)
                << " size=0x" << QString::number(a.size, 16)
                << (a.isDefault ? " default" : "") << "\n";
        }
        out << "  摘要          : " << dev->summary() << "\n\n";
    }

    // ---- 硬断言（§6.1.1 实测值；改解析逻辑必须仍然成立），按 pack 分别校验 ----
    const auto expect = [&](bool ok, const char *what) {
        if (!ok) {
            out << "X 断言失败：" << what << "\n";
            ++failures;
        }
    };

    const bool isF1 = index.packName.contains(QLatin1String("STM32F1"));
    const bool isF4 = index.packName.contains(QLatin1String("STM32F4"));

    if (isF1) {
        expect(index.count() == 95, "F1 pack 器件数应为 95");

        if (const auto *ze = index.find(QStringLiteral("STM32F103ZE"))) {
            const auto *rom = ze->codeMemory();
            const auto *ram = ze->dataMemory();
            expect(rom && rom->start == 0x08000000 && rom->size == 0x80000,
                   "ZE IROM1 应 0x08000000/0x80000");
            expect(ram && ram->start == 0x20000000 && ram->size == 0x10000,
                   "ZE IRAM1 应 0x20000000/0x10000");
            expect(ze->variants.isEmpty(), "F1 pack 中 STM32F103ZE 不应有 variant");
            expect(ze->svdPath == QLatin1String("SVD/STM32F103xx.svd"),
                   "ZE svd 应 SVD/STM32F103xx.svd");
            expect(ze->compileDefines.contains(QStringLiteral("STM32F10X_HD")),
                   "ZE define 应含 STM32F10X_HD");
            expect(ze->algorithms.size() >= 2
                       && ze->algorithms.first().name.startsWith(QLatin1String("Flash/")),
                   "ZE 应至少 2 个 Flash 算法");
        } else {
            expect(false, "应能找到 STM32F103ZE");
        }

        if (const auto *vc = index.find(QStringLiteral("STM32F103VC"))) {
            const auto *rom = vc->codeMemory();
            expect(rom && rom->start == 0x08000000 && rom->size == 0x40000,
                   "VC IROM1 应为 0x08000000/0x40000（不能取算法的 512K）");
            const auto *ram = vc->dataMemory();
            expect(ram && ram->size == 0xC000, "VC IRAM1 应为 0xC000");
        } else {
            expect(false, "应能找到 STM32F103VC");
        }
    } else if (isF4) {
        // variant 独立成条目后：149 个 <device> + 211 个 <variant>（2.17.1 实测）
        expect(index.count() == 360, "F4 pack 条目数应为 360（149 器件 + 211 variant）");

        if (const auto *zg = index.find(QStringLiteral("STM32F407ZG"))) {
            const auto *rom = zg->codeMemory();
            const auto *ram = zg->dataMemory();
            expect(rom && rom->start == 0x08000000 && rom->size == 0x100000,
                   "F407ZG IROM1 应 0x08000000/0x100000");
            expect(ram && ram->start == 0x20000000 && ram->size == 0x20000,
                   "F407ZG IRAM1 应 0x20000000/0x20000");
            expect(zg->variants.contains(QStringLiteral("STM32F407ZGTx")),
                   "F407ZG 应解析出 variant STM32F407ZGTx");
            expect(!zg->svdPath.isEmpty(), "F407ZG svd 应继承自 subFamily");
            expect(zg->clockHz > 0, "F407ZG clock 应继承自 subFamily");
        } else {
            expect(false, "应能找到 STM32F407ZG");
        }
        // 通过订购型号反查器件（§6.1.1 规则①）：variant 独立成条目，variantOf 指回母器件
        const auto *byVariant = index.find(QStringLiteral("STM32F407ZGTx"));
        expect(byVariant && byVariant->name == QLatin1String("STM32F407ZGTx")
                   && byVariant->variantOf == QLatin1String("STM32F407ZG"),
               "按 ordering code STM32F407ZGTx 应命中独立 variant 条目且 variantOf=STM32F407ZG");
    }

    out << (failures == 0 ? "OK 全部断言通过\n"
                          : QStringLiteral("FAIL %1 项断言失败\n").arg(failures));
    return failures == 0 ? 0 : 1;
}
