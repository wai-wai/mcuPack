// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦ 第 4 项：mcu_project.json 可选 layout 段的纯函数单测。
// 写入端唯一来源 / 严格读取端 / 一致性比对，全部离线断言，不建工程目录。

#include "project_layout_record.h"
#include "mcu_project_file.h"

#include "partitions.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include <utility>

using McuPack::App::layoutRecordMatches;
using McuPack::App::layoutSectionToJson;
using McuPack::App::layoutSchemaId;
using McuPack::App::readLayoutSection;
using McuPack::Domain::MemoryPartition;
using McuPack::Domain::PartitionKind;
using McuPack::Domain::PartitionLayout;

namespace {

PartitionLayout sampleLayout()
{
    PartitionLayout layout;
    layout.activeImage = QStringLiteral("BOOT");
    layout.partitions = {
        MemoryPartition{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x00008000},
        MemoryPartition{QStringLiteral("OTA_A"), PartitionKind::App, 0x08008000, 0x00038000},
        MemoryPartition{QStringLiteral("OTA_B"), PartitionKind::App, 0x08040000, 0x00038000},
        MemoryPartition{QStringLiteral("PARAM"), PartitionKind::Param, 0x0807C000, 0x00004000},
    };
    return layout;
}

QJsonObject rootWith(const QJsonObject &section)
{
    QJsonObject root;
    root.insert(QStringLiteral("schema"), QStringLiteral("mcupack/1"));
    root.insert(QStringLiteral("layout"), section);
    return root;
}

QJsonObject legacyRoot()
{
    QJsonObject root;
    root.insert(QStringLiteral("schema"), QStringLiteral("mcupack/1"));
    return root;
}

} // namespace

class TestProjectLayoutRecord : public QObject
{
    Q_OBJECT

private slots:
    void roundTripsLayoutSection();
    void oldProjectWithoutLayoutIsNotAnError();
    void rejectsMalformedSections();
    void detectsMismatchedLayout();
    void readsForwardCompatibleTopLevelSchema();
};

void TestProjectLayoutRecord::roundTripsLayoutSection()
{
    const auto layout = sampleLayout();
    const QJsonObject section = layoutSectionToJson(layout, true);
    QCOMPARE(section.value(QStringLiteral("schema")).toString(), layoutSchemaId());
    QCOMPARE(section.value(QStringLiteral("activeImage")).toString(), QStringLiteral("BOOT"));
    QVERIFY(section.value(QStringLiteral("multiTarget")).toBool());
    QCOMPARE(section.value(QStringLiteral("partitions")).toArray().size(), 4);
    const QJsonObject first = section.value(QStringLiteral("partitions")).toArray().at(0).toObject();
    QCOMPARE(first.value(QStringLiteral("name")).toString(), QStringLiteral("BOOT"));
    QCOMPARE(first.value(QStringLiteral("kind")).toString(), QStringLiteral("boot"));
    QCOMPARE(first.value(QStringLiteral("start")).toDouble(), double(0x08000000));
    QCOMPARE(first.value(QStringLiteral("size")).toDouble(), double(0x00008000));

    const auto result = readLayoutSection(rootWith(section));
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(result.record.present);
    QCOMPARE(result.record.schema, layoutSchemaId());
    QCOMPARE(result.record.activeImage, QStringLiteral("BOOT"));
    QVERIFY(result.record.multiTarget);
    QCOMPARE(result.record.partitions.size(), 4);
    QCOMPARE(result.record.partitions.at(3).name, QStringLiteral("PARAM"));
    QCOMPARE(result.record.partitions.at(3).kind, PartitionKind::Param);
    QCOMPARE(result.record.partitions.at(3).start, quint32(0x0807C000));
    QCOMPARE(result.record.partitions.at(3).size, quint32(0x00004000));

    QString error;
    QVERIFY2(layoutRecordMatches(result.record, layout, true, &error), qPrintable(error));
    QVERIFY(error.isEmpty());
}

void TestProjectLayoutRecord::oldProjectWithoutLayoutIsNotAnError()
{
    const auto result = readLayoutSection(legacyRoot());
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(!result.record.present);
    QVERIFY(result.record.partitions.isEmpty());

    QString error;
    QVERIFY(!layoutRecordMatches(result.record, sampleLayout(), true, &error));
    QVERIFY(error.contains(QStringLiteral("缺 layout 段")));
}

void TestProjectLayoutRecord::rejectsMalformedSections()
{
    const QJsonObject good = layoutSectionToJson(sampleLayout(), true);

    auto expectFail = [](const QJsonObject &section, const QString &hint) {
        const auto r = readLayoutSection(rootWith(section));
        QVERIFY2(!r.ok, qPrintable(QStringLiteral("本应拒绝：%1").arg(hint)));
        QVERIFY2(!r.error.isEmpty(), qPrintable(hint));
    };

    {   // 布局段不是对象
        QJsonObject root;
        root.insert(QStringLiteral("layout"), QStringLiteral("nope"));
        const auto r = readLayoutSection(root);
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains(QStringLiteral("不是对象")));
    }
    {
        QJsonObject bad = good;
        bad.insert(QStringLiteral("schema"), QStringLiteral("mcupack-layout/99"));
        expectFail(bad, QStringLiteral("不认识的子版本"));
    }
    {
        QJsonObject bad = good;
        bad.insert(QStringLiteral("multiTarget"), QStringLiteral("yes"));
        expectFail(bad, QStringLiteral("multiTarget 不是布尔"));
    }
    {
        QJsonObject bad = good;
        bad.remove(QStringLiteral("activeImage"));
        expectFail(bad, QStringLiteral("activeImage 缺失"));
    }
    {
        QJsonObject bad = good;
        bad.insert(QStringLiteral("partitions"), QStringLiteral("nope"));
        expectFail(bad, QStringLiteral("partitions 不是数组"));
    }
    {
        QJsonArray parts = good.value(QStringLiteral("partitions")).toArray();
        QJsonObject item = parts.at(0).toObject();
        item.insert(QStringLiteral("kind"), QStringLiteral("blob"));
        parts.replace(0, item);
        QJsonObject bad = good;
        bad.insert(QStringLiteral("partitions"), parts);
        expectFail(bad, QStringLiteral("非法 kind"));
    }
    {
        QJsonArray parts = good.value(QStringLiteral("partitions")).toArray();
        QJsonObject item = parts.at(0).toObject();
        item.insert(QStringLiteral("start"), -1);
        parts.replace(0, item);
        QJsonObject bad = good;
        bad.insert(QStringLiteral("partitions"), parts);
        expectFail(bad, QStringLiteral("负数 start"));
    }
    {
        QJsonArray parts = good.value(QStringLiteral("partitions")).toArray();
        QJsonObject item = parts.at(0).toObject();
        item.insert(QStringLiteral("size"), 1.5);
        parts.replace(0, item);
        QJsonObject bad = good;
        bad.insert(QStringLiteral("partitions"), parts);
        expectFail(bad, QStringLiteral("小数 size"));
    }
    {
        QJsonArray parts = good.value(QStringLiteral("partitions")).toArray();
        QJsonObject item = parts.at(0).toObject();
        item.remove(QStringLiteral("name"));
        parts.replace(0, item);
        QJsonObject bad = good;
        bad.insert(QStringLiteral("partitions"), parts);
        expectFail(bad, QStringLiteral("缺 name"));
    }
}

void TestProjectLayoutRecord::detectsMismatchedLayout()
{
    const auto layout = sampleLayout();
    QString error;
    QVERIFY(layoutRecordMatches(readLayoutSection(
                                    rootWith(layoutSectionToJson(layout, true))).record,
                                layout, true, &error));

    {   // 少一项
        PartitionLayout fewer = layout;
        fewer.partitions.removeLast();
        const auto r = readLayoutSection(rootWith(layoutSectionToJson(fewer, true)));
        QVERIFY(!layoutRecordMatches(r.record, layout, true, &error));
        QVERIFY(error.contains(QStringLiteral("有 3 项")));
    }
    {   // 几何改了
        PartitionLayout resized = layout;
        resized.partitions[2].size -= 0x1000u;
        const auto r = readLayoutSection(rootWith(layoutSectionToJson(resized, true)));
        QVERIFY(!layoutRecordMatches(r.record, layout, true, &error));
        QVERIFY(error.contains(QStringLiteral("partitions[2]")));
    }
    {   // 启动镜像改了
        PartitionLayout otherActive = layout;
        otherActive.activeImage = QStringLiteral("OTA_A");
        const auto r = readLayoutSection(rootWith(layoutSectionToJson(otherActive, true)));
        QVERIFY(!layoutRecordMatches(r.record, layout, true, &error));
        QVERIFY(error.contains(QStringLiteral("activeImage")));
    }
    {   // 单/多 target 标记改了
        const auto r = readLayoutSection(rootWith(layoutSectionToJson(layout, false)));
        QVERIFY(!layoutRecordMatches(r.record, layout, true, &error));
        QVERIFY(error.contains(QStringLiteral("multiTarget")));
    }
    {   // 顺序换了
        PartitionLayout reordered = layout;
        std::swap(reordered.partitions[1], reordered.partitions[2]);
        const auto r = readLayoutSection(rootWith(layoutSectionToJson(reordered, true)));
        QVERIFY(!layoutRecordMatches(r.record, layout, true, &error));
        QVERIFY(error.contains(QStringLiteral("partitions[1]")));
    }
}

void TestProjectLayoutRecord::readsForwardCompatibleTopLevelSchema()
{
    const QString minimal = QStringLiteral(
        "{\"schema\":\"%1\",\"projectName\":\"p\","
        "\"device\":{\"name\":\"STM32F103ZE\"},"
        "\"link\":{},\"runtime\":{}}");
    const auto v1 = McuPack::App::McuProject::parse(
        minimal.arg(QStringLiteral("mcupack/1")).toUtf8());
    QVERIFY2(v1.valid, qPrintable(v1.error));
    const auto v2 = McuPack::App::McuProject::parse(
        minimal.arg(QStringLiteral("mcupack/2")).toUtf8());
    QVERIFY2(v2.valid, qPrintable(v2.error));   // 前向兼容，写入端仍只写 /1
    const auto other = McuPack::App::McuProject::parse(
        minimal.arg(QStringLiteral("other/1")).toUtf8());
    QVERIFY(!other.valid);
    QVERIFY(other.error.contains(QStringLiteral("mcupack/1 或 mcupack/2")));
}

QTEST_MAIN(TestProjectLayoutRecord)
#include "test_project_layout_record.moc"
