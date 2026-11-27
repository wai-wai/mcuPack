// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.6 第 2 步的单测：只给根目录、不给 --pack，也要能列出 pack 与器件。
// pack 路径取环境变量 MCUPACK_PACK_PATH，缺省用仓库 tools 下的 F1 pack；找不到就 skip。

#include "pack/pack_archive.h"
#include "pack/pack_locator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QThread>
#include <QtTest>

using McuPack::Infra::PackArchive;
using McuPack::Infra::PackEntry;
using McuPack::Infra::PackLocator;

namespace {
// 夹具路径：优先环境变量，其次从可执行文件往上找 tests/data/packs（见 tests/data/README.md）
QString packPath()
{
    const QString env = qEnvironmentVariable("MCUPACK_PACK_PATH");
    if (!env.isEmpty())
        return QDir::fromNativeSeparators(env);
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        const QString candidate = dir.filePath(QStringLiteral("tests/data/packs/mini-f1.pack"));
        if (QFileInfo::exists(candidate))
            return candidate;
        if (!dir.cdUp())
            break;
    }
    // D48：不写死开发机盘符——找不到时返回空，由调用方的存在性断言报清晰错误
    return {};
}
} // namespace

// v2.128：打断扫描的一次性载具。打断标志只能置不能清（Qt 无
// clearInterruption），在 worker 自己的 run 里置标志并跑扫描，主测试线程不受污染；
// 结果在 finished 后读（线程收尾 → 主线程读，happens-before）。
class InterruptedScanThread : public QThread
{
public:
    QStringList roots;
    QVector<PackEntry> result;
    QString lastError;
    void run() override
    {
        QThread::currentThread()->requestInterruption();
        PackLocator locator(roots);
        result = locator.packs(/*refresh=*/true);
        lastError = locator.lastError();
    }
};

class TestPackLocator : public QObject
{
    Q_OBJECT

private slots:
    void listsPacksFromRoot();
    void resolvesKnownDevice();
    void interruptedScanKeepsStateRescanable();
    void cachesIndexUntilPackChanges();
    void pointerStableAcrossCacheHitReads();
    void findsPackByDeviceName();
    void rejectsTooManyEntries();
    void rejectsOversizedEntry();
    void rejectsOversizedTotal();
    void readsWithinLimits();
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

void TestPackLocator::interruptedScanKeepsStateRescanable()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    // v2.128 契约：当前线程被打断时扫描提前收场——零结果、有原因说明。
    // 打断标志只能置不能清（Qt 无 clearInterruption），用一次性 worker 线程驱动。
    InterruptedScanThread t;
    t.roots = {QFileInfo(path).absolutePath()};
    t.start();
    QVERIFY(t.wait());
    QVERIFY(t.result.isEmpty());
    QVERIFY2(!t.lastError.isEmpty(), qPrintable(t.lastError));

    // 半截状态没污染：换一个没打断的线程上下文重扫要能拿到完整清单
    PackLocator locator({QFileInfo(path).absolutePath()});
    const auto again = locator.packs(/*refresh=*/true);
    QVERIFY(again.size() >= 1);
    QVERIFY(locator.lastError().isEmpty());   // 重扫成功后不再残留打断说明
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

void TestPackLocator::pointerStableAcrossCacheHitReads()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    // 契约护栏（R-P2 批3）：非变更调用链（hasCachedIndex / 同路径缓存命中 /
    // deviceNames 内部命中）不得使已取回的 index 指针失效 —— 这是 deviceIndex
    // 注释里钉死的"当次取、立即解引用"用法的合法延长线。跨路径新 insert /
    // primeIndex 新键 / setRoots 允许失效（Qt6 QHash rehash），调用方不得那样持有。
    PackLocator locator({QFileInfo(path).absolutePath()});
    const auto *first = locator.deviceIndex(path);
    QVERIFY(first != nullptr);
    QCOMPARE(first->packName, QStringLiteral("Keil.STM32F1xx_DFP"));

    QVERIFY(locator.hasCachedIndex(path));
    QCOMPARE(locator.deviceIndex(path), first);
    QVERIFY(locator.deviceNames(path).contains(QStringLiteral("STM32F103ZE")));
    QVERIFY(locator.hasCachedIndex(path));
    QCOMPARE(locator.deviceIndex(path), first);
    // 最后再解引用一次：整条只读链走完指针仍指向有效缓存
    QVERIFY(!first->devices.isEmpty());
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

void TestPackLocator::rejectsTooManyEntries()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    // 先量出夹具的真实条目数，再把上限压到比它小 1 —— 打开即拒绝（不是读到一半才发现）
    PackArchive probe(path);
    QVERIFY2(probe.isOpen(), qPrintable(probe.errorString()));
    const int entries = probe.filePaths().size();
    QVERIFY(entries > 1);

    PackArchive::Limits limits;
    limits.maxEntries = entries - 1;
    PackArchive pack(path, limits);
    QVERIFY(!pack.isOpen());
    QVERIFY2(pack.errorString().contains(QStringLiteral("条目数超限")), qPrintable(pack.errorString()));
    QVERIFY(pack.read(QStringLiteral("Keil.STM32F1xx_DFP.pdsc")).isEmpty());
}

void TestPackLocator::rejectsOversizedEntry()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    // stm32f10x.h 声明 637 KB；上限压到 64 KB → 读前预检就要拦住
    PackArchive::Limits limits;
    limits.maxEntryBytes = 64 * 1024;
    PackArchive pack(path, limits);
    QVERIFY(pack.isOpen());
    const QByteArray data = pack.read(QStringLiteral("Device/Include/stm32f10x.h"));
    QVERIFY(data.isEmpty());
    QVERIFY2(pack.lastError().contains(QStringLiteral("单条解压大小超限")), qPrintable(pack.lastError()));
}

void TestPackLocator::rejectsOversizedTotal()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    // 声明的解压总量（pdsc 210 KB + svd 867 KB + 头 637 KB ≈ 1.7 MB）压到 512 KB → 打开即拒绝
    PackArchive::Limits limits;
    limits.maxTotalBytes = 512 * 1024;
    PackArchive pack(path, limits);
    QVERIFY(!pack.isOpen());
    QVERIFY2(pack.errorString().contains(QStringLiteral("解压总量超限")), qPrintable(pack.errorString()));
}

void TestPackLocator::readsWithinLimits()
{
    const QString path = packPath();
    QVERIFY2(QFileInfo(path).isFile(), qPrintable(QStringLiteral("夹具缺失：") + path));

    // 回归：默认上限下必须照常能读，别把正常包也挡了
    PackArchive pack(path);
    QVERIFY2(pack.isOpen(), qPrintable(pack.errorString()));
    const QByteArray pdsc = pack.read(QStringLiteral("Keil.STM32F1xx_DFP.pdsc"));
    QVERIFY2(!pdsc.isEmpty(), qPrintable(pack.lastError()));
    QVERIFY(pdsc.contains("<device"));
}

QTEST_MAIN(TestPackLocator)
#include "test_pack_locator.moc"
