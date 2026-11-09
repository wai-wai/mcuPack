// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.6 第 2 步的单测：只给根目录、不给 --pack，也要能列出 pack 与器件。
// pack 路径取环境变量 MCUPACK_PACK_PATH，缺省用仓库 tools 下的 F1 pack；找不到就 skip。

#include "pack/pack_locator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QtTest>

using McuPack::Infra::PackLocator;

namespace {
// 夹具路径：优先环境变量，其次从可执行文件往上找 tests/data/packs（见 tests/data/README.md）
QString packPath()
{
    const QString env = qEnvironmentVariable("MCUPACK_PACK_PATH");
    if (!env.isEmpty())
        return env;
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        const QString candidate = dir.filePath(QStringLiteral("tests/data/packs/mini-f1.pack"));
        if (QFileInfo::exists(candidate))
            return candidate;
        if (!dir.cdUp())
            break;
    }
    return QStringLiteral("E:/work/mcuPlugin/tests/data/packs/mini-f1.pack");
}
} // namespace

class TestPackLocator : public QObject
{
    Q_OBJECT

private slots:
    void listsPacksFromRoot();
    void resolvesKnownDevice();
    void cachesIndexUntilPackChanges();
    void findsPackByDeviceName();
};

void TestPackLocator::listsPacksFromRoot()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    PackLocator locator({QFileInfo(path).absolutePath()});
    const auto packs = locator.packs();
    QVERIFY(packs.size() >= 1);

    bool found = false;
    for (const auto &entry : packs) {
        if (QFileInfo(entry.path) == QFileInfo(path)) {
            found = true;
            QVERIFY2(entry.isUsable(), qPrintable(entry.error));
            QVERIFY(!entry.packName.isEmpty());
            QVERIFY(entry.deviceCount >= 90);      // F1 pack 实测 95 个 device
            QVERIFY(entry.displayName().contains(QStringLiteral("器件")));
        }
    }
    QVERIFY(found);
}

void TestPackLocator::resolvesKnownDevice()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    PackLocator locator({QFileInfo(path).absolutePath()});
    const auto *index = locator.deviceIndex(path);
    QVERIFY(index != nullptr);
    QCOMPARE(index->packName, QStringLiteral("Keil.STM32F1xx_DFP"));

    const auto *ze = index->find(QStringLiteral("STM32F103ZE"));
    QVERIFY(ze != nullptr);
    QCOMPARE(ze->codeMemory() ? ze->codeMemory()->start : 0u, 0x08000000u);
    QCOMPARE(ze->codeSizeBytes(), 0x80000u);      // 512K
    QCOMPARE(ze->dataSizeBytes(), 0x10000u);      // 64K
    QVERIFY(ze->compileDefines.contains(QStringLiteral("STM32F10X_HD")));

    const auto *vc = index->find(QStringLiteral("STM32F103VC"));
    QVERIFY(vc != nullptr);
    QCOMPARE(vc->codeSizeBytes(), 0x40000u);      // 256K

    // 器件名列表可直接喂给向导下拉框
    const QStringList names = locator.deviceNames(path);
    QVERIFY(names.contains(QStringLiteral("STM32F103ZE")));
}

void TestPackLocator::cachesIndexUntilPackChanges()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    PackLocator locator({QFileInfo(path).absolutePath()});
    const auto *first = locator.deviceIndex(path);
    QVERIFY(first != nullptr);
    const auto *second = locator.deviceIndex(path);
    QVERIFY(second != nullptr);
    QCOMPARE(second, first);                     // 同一份缓存对象，没重复解析
}

void TestPackLocator::findsPackByDeviceName()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    PackLocator locator({QFileInfo(path).absolutePath()});
    const QStringList hits = locator.packsContaining(QStringLiteral("STM32F103ZE"));
    QVERIFY(hits.size() >= 1);
    // tools 下同时有 2.3.0 与 2.4.0 两个 F1 pack，两个都应命中；只要求目标在其中
    bool found = false;
    for (const QString &hit : hits) {
        if (QFileInfo(hit) == QFileInfo(path))
            found = true;
    }
    QVERIFY2(found, qPrintable(hits.join(QStringLiteral(";"))));

    const QStringList miss = locator.packsContaining(QStringLiteral("STM32F407ZGT6"));
    QCOMPARE(miss.size(), 0);                    // F1 pack 里不该出现 F4 器件
}

QTEST_MAIN(TestPackLocator)
#include "test_pack_locator.moc"
