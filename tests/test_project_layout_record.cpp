// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦ 第 4 项：mcu_project.json 可选 layout 段的纯函数单测。
// 写入端唯一来源 / 严格读取端 / 一致性比对，全部离线断言，不建工程目录。

#include "project_layout_record.h"
#include "mcu_project_file.h"

#include "partitions.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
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
    // v2.167（M7-②，§6.6.26）：旧工程 projectName 缺失 → 目录名派生兜底
    void deriveProjectNameSanitizes();
    void legacyProjectDerivesNameFromDirectory();
    void legacyProjectWithoutDerivableNameStillRejected();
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

// v2.167（M7-②，§6.6.26）：目录名 → 工程名的净化规则——合法名原样、非法字符
// 映射 '_'、数字开头前缀 '_'、纯中文目录派生失败返回空。
void TestProjectLayoutRecord::deriveProjectNameSanitizes()
{
    using McuPack::App::McuProject;
    QCOMPARE(McuProject::deriveProjectName(QStringLiteral("my_proj")),
             QStringLiteral("my_proj"));
    QCOMPARE(McuProject::deriveProjectName(QStringLiteral(" my app! ")),
             QStringLiteral("my_app_"));   // 空格/感叹号映射 '_'；尾随空格已 trim，首字符字母不前缀
    QCOMPARE(McuProject::deriveProjectName(QStringLiteral("9proj")),
             QStringLiteral("_9proj"));      // 数字开头非法 → 前缀 '_'
    QCOMPARE(McuProject::deriveProjectName(QStringLiteral(" STM32F103ZE ")),
             QStringLiteral("STM32F103ZE"));
    QVERIFY(McuProject::deriveProjectName(QStringLiteral("纯中文目录")).isEmpty());
    QVERIFY(McuProject::deriveProjectName(QString()).isEmpty());
}

// 旧工程缺顶层 projectName + 目录名可派生 → 解析成功且名字=派生名；
// 无 fallback（老调用点口径不变）→ 维持原拒绝。
void TestProjectLayoutRecord::legacyProjectDerivesNameFromDirectory()
{
    using McuPack::App::McuProject;
    const QByteArray legacyJson =
        "{\"schema\":\"mcupack/1\",\"device\":{\"name\":\"STM32F103ZE\"},"
        "\"link\":{},\"runtime\":{}}";

    const auto derived = McuProject::parse(legacyJson, QStringLiteral("legacy_app"));
    QVERIFY2(derived.valid, qPrintable(derived.error));
    QCOMPARE(derived.projectName, QStringLiteral("legacy_app"));

    const auto rejected = McuProject::parse(legacyJson);
    QVERIFY(!rejected.valid);
    QVERIFY(rejected.error.contains(QStringLiteral("projectName")));
}

// 端到端：read(path) 用工程目录名兜底——临时目录里放缺 projectName 的旧 json，
// 读出后 projectName 必须等于目录名（不写回 json，原文件保持 v2.22 原貌）。
void TestProjectLayoutRecord::legacyProjectWithoutDerivableNameStillRejected()
{
    using McuPack::App::McuProject;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString projDir = dir.filePath(QStringLiteral("legacy_app"));
    QVERIFY(QDir().mkpath(projDir));
    QFile f(projDir + QStringLiteral("/mcu_project.json"));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write("{\"schema\":\"mcupack/1\",\"device\":{\"name\":\"STM32F103ZE\"},"
            "\"link\":{},\"runtime\":{}}");
    f.close();

    const auto p = McuProject::read(f.fileName());
    QVERIFY2(p.valid, qPrintable(p.error));
    QCOMPARE(p.projectName, QStringLiteral("legacy_app"));

    // 派生失败的目录（纯中文）→ 维持人话拒绝
    const QString cnDir = dir.filePath(QStringLiteral("中文工程"));
    QVERIFY(QDir().mkpath(cnDir));
    QFile f2(cnDir + QStringLiteral("/mcu_project.json"));
    QVERIFY(f2.open(QIODevice::WriteOnly | QIODevice::Text));
    f2.write("{\"schema\":\"mcupack/1\",\"device\":{\"name\":\"STM32F103ZE\"},"
             "\"link\":{},\"runtime\":{}}");
    f2.close();
    const auto r = McuProject::read(f2.fileName());
    QVERIFY(!r.valid);
    QVERIFY(r.error.contains(QStringLiteral("无法从目录名派生")));
}

QTEST_MAIN(TestProjectLayoutRecord)
#include "test_project_layout_record.moc"
