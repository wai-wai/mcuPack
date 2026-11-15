// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦「单 App → Boot+双 App 结构升级」领域规则的脱机单测。
// 全是纯函数：不建工程目录、不碰 QFile/QDir、不需要器件 pack。
// 落盘事务与 UI 接线不在本组覆盖（见规划「Trae 需求⑦ 定盘」剩余项）。

#include "partition_upgrade.h"

#include <QStringList>
#include <QtTest>

using namespace McuPack::Domain;

namespace {

QVector<MemoryPartition> orderedDualApp()
{
    MemoryPartition boot{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x00008000};
    MemoryPartition appA{QStringLiteral("OTA_A"), PartitionKind::App, 0x08008000, 0x00020000};
    MemoryPartition appB{QStringLiteral("OTA_B"), PartitionKind::App, 0x08028000, 0x00020000};
    MemoryPartition param{QStringLiteral("PARAM"), PartitionKind::Param, 0x08048000, 0x00000800};
    return {boot, appA, appB, param};
}

// 故意乱序（Param, OTA_B, BOOT, OTA_A），用来验归一化顺序而不是"碰巧排对"
QVector<MemoryPartition> dualAppLayout()
{
    const QVector<MemoryPartition> ordered = orderedDualApp();
    return {ordered.at(3), ordered.at(2), ordered.at(0), ordered.at(1)};
}

StructureFacts singleAppFacts()
{
    return StructureFacts{false, false, 0};
}

} // namespace

class TestPartitionUpgrade : public QObject
{
    Q_OBJECT

private slots:
    void classifyStructureDistinguishesShapes();
    void displayNamesAreHumanReadable();
    void upgradeAcceptsBootAndTwoAppsAndNormalizes();
    void upgradeWarnsWhenActiveImageIsNotBoot();
    void upgradeRejectsBadTargetShapes();
    void upgradeRejectsAlreadyUpgradedAndContradictoryFacts();
    void migrationMovesEveryUserFile();
    void migrationRejectsConflictsWithoutPartialApply();
};

void TestPartitionUpgrade::classifyStructureDistinguishesShapes()
{
    QCOMPARE(classifyStructure(singleAppFacts()), ProjectStructure::SingleApp);
    QCOMPARE(classifyStructure(StructureFacts{true, false, 3}), ProjectStructure::PartitionedSingle);
    QCOMPARE(classifyStructure(StructureFacts{true, true, 4}), ProjectStructure::BootDualApp);
    // 矛盾事实一律 Unknown：宁可拒绝，也不在不认识的工程上动手
    QCOMPARE(classifyStructure(StructureFacts{false, true, 4}), ProjectStructure::Unknown);
    QCOMPARE(classifyStructure(StructureFacts{true, false, 0}), ProjectStructure::Unknown);
    QCOMPARE(classifyStructure(StructureFacts{false, false, 2}), ProjectStructure::Unknown);
}

void TestPartitionUpgrade::displayNamesAreHumanReadable()
{
    const QStringList names = {
        structureDisplayName(ProjectStructure::SingleApp),
        structureDisplayName(ProjectStructure::PartitionedSingle),
        structureDisplayName(ProjectStructure::BootDualApp),
        structureDisplayName(ProjectStructure::Unknown),
    };
    for (const QString &n : names)
        QVERIFY(!n.isEmpty());
    QVERIFY(names.at(0).contains(QStringLiteral("src/user")));
    QVERIFY(names.at(2).contains(QStringLiteral("src/app")));
    QVERIFY(names.at(3).contains(QStringLiteral("无法识别")));
}

void TestPartitionUpgrade::upgradeAcceptsBootAndTwoAppsAndNormalizes()
{
    const StructureUpgradePlan plan = planStructureUpgrade(singleAppFacts(), dualAppLayout());
    QVERIFY(plan.check.ok);
    QVERIFY(plan.check.error.isEmpty());
    QVERIFY(plan.check.warnings.isEmpty());
    QCOMPARE(plan.layout.size(), 4);
    QCOMPARE(plan.layout.at(0).name, QStringLiteral("BOOT"));
    QCOMPARE(plan.layout.at(1).name, QStringLiteral("OTA_A"));
    QCOMPARE(plan.layout.at(2).name, QStringLiteral("OTA_B"));
    QCOMPARE(plan.layout.at(3).name, QStringLiteral("PARAM"));
    QCOMPARE(plan.activeImage, QStringLiteral("BOOT"));
    QCOMPARE(plan.bootName, QStringLiteral("BOOT"));
    QCOMPARE(plan.appAName, QStringLiteral("OTA_A"));
    QCOMPARE(plan.appBName, QStringLiteral("OTA_B"));

    // 单 target 分区工程也能升级，但要明说旧生成物会被整体重写
    const StructureUpgradePlan fromPartitioned =
        planStructureUpgrade(StructureFacts{true, false, 2}, dualAppLayout());
    QVERIFY(fromPartitioned.check.ok);
    QCOMPARE(fromPartitioned.check.warnings.size(), 1);
    QVERIFY(fromPartitioned.check.warnings.at(0).contains(QStringLiteral("整体重写")));
}

void TestPartitionUpgrade::upgradeWarnsWhenActiveImageIsNotBoot()
{
    const StructureUpgradePlan plan =
        planStructureUpgrade(singleAppFacts(), dualAppLayout(), QStringLiteral("OTA_A"));
    QVERIFY(plan.check.ok);
    // 不被静默改掉：留一条人话 warning，但启动镜像仍按多 target 语义钉在 BOOT
    QCOMPARE(plan.activeImage, QStringLiteral("BOOT"));
    QCOMPARE(plan.check.warnings.size(), 1);
    QVERIFY(plan.check.warnings.at(0).contains(QStringLiteral("OTA_A")));
    QVERIFY(plan.check.warnings.at(0).contains(QStringLiteral("BOOT")));
}

void TestPartitionUpgrade::upgradeRejectsBadTargetShapes()
{
    const auto expectFail = [](const QVector<MemoryPartition> &parts, const QString &keyword) {
        const StructureUpgradePlan plan = planStructureUpgrade(singleAppFacts(), parts);
        QVERIFY2(!plan.check.ok, qPrintable(plan.check.error));
        QVERIFY2(plan.check.error.contains(keyword), qPrintable(plan.check.error));
        QVERIFY(plan.layout.isEmpty());   // 失败绝不落半个布局
    };

    QVector<MemoryPartition> parts = orderedDualApp();
    parts.removeAt(0);                        // 去掉 BOOT
    expectFail(parts, QStringLiteral("1 个 BOOT"));

    parts = orderedDualApp();
    parts.removeAt(2);                        // 去掉 OTA_B，只剩 1 个 App
    expectFail(parts, QStringLiteral("2 个 App"));

    QVector<MemoryPartition> threeApps = orderedDualApp();
    threeApps.append(MemoryPartition{QStringLiteral("OTA_C"), PartitionKind::App,
                                     0x08050000, 0x00000800});
    expectFail(threeApps, QStringLiteral("2 个 App"));

    QVector<MemoryPartition> twoParams = orderedDualApp();
    twoParams.append(MemoryPartition{QStringLiteral("PARAM2"), PartitionKind::Param,
                                     0x08050000, 0x00000800});
    expectFail(twoParams, QStringLiteral("Param"));

    QVector<MemoryPartition> dupName = orderedDualApp();
    dupName[1].name = QStringLiteral("boot");   // 与 BOOT 大小写重复
    expectFail(dupName, QStringLiteral("重复"));

    QVector<MemoryPartition> badName = orderedDualApp();
    badName[1].name = QStringLiteral("1BAD");
    expectFail(badName, QStringLiteral("合法标识符"));

    QVector<MemoryPartition> misaligned = orderedDualApp();
    misaligned[0].size = 0x00008001;
    expectFail(misaligned, QStringLiteral("512"));

    QVector<MemoryPartition> overlapped = orderedDualApp();
    overlapped[0].size = 0x00028000;   // BOOT 盖住 OTA_A
    expectFail(overlapped, QStringLiteral("重叠"));
}

void TestPartitionUpgrade::upgradeRejectsAlreadyUpgradedAndContradictoryFacts()
{
    const StructureUpgradePlan already =
        planStructureUpgrade(StructureFacts{true, true, 4}, dualAppLayout());
    QVERIFY(!already.check.ok);
    QVERIFY(already.check.error.contains(QStringLiteral("已经是")));
    QVERIFY(already.check.error.contains(QStringLiteral("调整分区")));

    const StructureUpgradePlan broken =
        planStructureUpgrade(StructureFacts{false, true, 4}, dualAppLayout());
    QVERIFY(!broken.check.ok);
    QVERIFY(broken.check.error.contains(QStringLiteral("自相矛盾")));
}

void TestPartitionUpgrade::migrationMovesEveryUserFile()
{
    const QStringList userFiles = {QStringLiteral("main.c"), QStringLiteral("sensor.c"),
                                   QStringLiteral("util.cpp")};
    const MigrationPlan plan = planUserCodeMigration(userFiles, {});
    QVERIFY(plan.ok);
    QVERIFY(plan.error.isEmpty());
    QCOMPARE(plan.items.size(), 3);
    for (const MigrationItem &item : plan.items)
        QCOMPARE(item.kind, MigrationKind::Move);
    QCOMPARE(plan.items.at(0).from, QStringLiteral("src/user/main.c"));
    QCOMPARE(plan.items.at(0).to, QStringLiteral("src/app/main.c"));

    // 空清单不是错误：没文件的 src/user/ 无需搬迁
    const MigrationPlan empty = planUserCodeMigration({}, {});
    QVERIFY(empty.ok);
    QVERIFY(empty.items.isEmpty());
}

void TestPartitionUpgrade::migrationRejectsConflictsWithoutPartialApply()
{
    const QStringList userFiles = {QStringLiteral("main.c"), QStringLiteral("sensor.c")};
    const MigrationPlan exists =
        planUserCodeMigration(userFiles, {QStringLiteral("main.c")});
    QVERIFY(!exists.ok);
    QVERIFY(exists.error.contains(QStringLiteral("已存在")));
    QCOMPARE(exists.items.size(), 2);
    QCOMPARE(exists.items.at(0).kind, MigrationKind::Conflict);
    QCOMPARE(exists.items.at(1).kind, MigrationKind::Move);
    // 关键语义：即使只有一项冲突，整体 ok=false —— 调用方不许按 items 部分搬
    QVERIFY(exists.error.contains(QStringLiteral("整体放弃")));

    const MigrationPlan caseDup = planUserCodeMigration(
        {QStringLiteral("A.c"), QStringLiteral("a.c")}, {});
    QVERIFY(!caseDup.ok);
    QVERIFY(caseDup.error.contains(QStringLiteral("大小写重复")));

    const MigrationPlan traversal = planUserCodeMigration(
        {QStringLiteral("../evil.c")}, {});
    QVERIFY(!traversal.ok);
    QVERIFY(traversal.error.contains(QStringLiteral("路径")));

    const MigrationPlan backslash = planUserCodeMigration(
        {QStringLiteral("sub\\evil.c")}, {});
    QVERIFY(!backslash.ok);

    const MigrationPlan emptyName = planUserCodeMigration({QString()}, {});
    QVERIFY(!emptyName.ok);
}

QTEST_MAIN(TestPartitionUpgrade)
#include "test_partition_upgrade.moc"
