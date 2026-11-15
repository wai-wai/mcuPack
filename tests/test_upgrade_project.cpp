// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦：结构升级编排用例的端到端单测。
// 全部在 QTemporaryDir 里造最小单 App 工程并升级，绝不动用户真实工程目录。

#include "use_cases/upgrade_project_structure.h"

#include "project_layout_record.h"

#include "devicedescriptor.h"
#include "partitions.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <functional>

using McuPack::App::UpgradeArtifacts;
using McuPack::App::UpgradeFacts;
using McuPack::App::UpgradeOutcome;
using McuPack::App::applyProjectUpgrade;
using McuPack::App::planProjectUpgrade;
using McuPack::App::readUpgradeFacts;
using McuPack::Domain::MemoryPartition;
using McuPack::Domain::PartitionKind;

namespace {

QVector<MemoryPartition> targetLayout();   // 定义在下方，夹具要按它回写 layout 段

void put(const QString &root, const QString &rel, const QString &text)
{
    const QString path = QDir(root).filePath(rel);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile out(path);
    QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Text));
    const QByteArray bytes = text.toUtf8();
    QCOMPARE(out.write(bytes), qint64(bytes.size()));
    out.close();
}

QString take(const QString &root, const QString &rel)
{
    QFile in(QDir(root).filePath(rel));
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
        return QStringLiteral("<missing>");
    return QString::fromUtf8(in.readAll());
}

QString projectJson(const QString &script)
{
    return QStringLiteral(R"({
  "schema": "mcupack/1",
  "projectName": "uptest",
  "device": { "name": "STM32F103ZE", "pack": "Keil.STM32F1xx_DFP", "packPath": "dummy.pack", "svd": "" },
  "link": { "script": "%1", "stackSize": 1024, "heapSize": 512,
            "ramSizeOverride": 0, "useRam2": false }
})").arg(script);
}

void makeSingleAppProject(const QString &root)
{
    put(root, QStringLiteral("mcupack/mcu_project.json"),
        projectJson(QStringLiteral("ld/uptest.ld")));
    put(root, QStringLiteral("src/user/main.c"), QStringLiteral("int main(void){return 0;}\n"));
    put(root, QStringLiteral("src/user/sensor.c"), QStringLiteral("int sensor(void){return 1;}\n"));
    put(root, QStringLiteral("ld/uptest.ld"), QStringLiteral("/* old single ld */\n"));
    put(root, QStringLiteral("CMakeLists.txt"), QStringLiteral("# old single target\n"));
    put(root, QStringLiteral("CMakePresets.json"), QStringLiteral("{\"version\": 1}\n"));
}

// 第 4 项：调用方给的工程 JSON 必须回写 layout 段，且与实际目标布局逐项一致。
// 用写入端纯函数生成，避免测试里手抄一份字段名把闭环测成假绿。
UpgradeArtifacts artifacts(const QString &script,
                           const QVector<MemoryPartition> &parts = targetLayout())
{
    McuPack::Domain::PartitionLayout layout;
    layout.activeImage = QStringLiteral("BOOT");
    layout.partitions = parts;
    QJsonDocument doc = QJsonDocument::fromJson(projectJson(script).toUtf8());
    QJsonObject root = doc.object();
    root.insert(QStringLiteral("layout"),
                McuPack::App::layoutSectionToJson(layout, true));
    doc.setObject(root);

    UpgradeArtifacts a;
    a.deviceHeader = QStringLiteral("stm32f10x.h");
    a.files = {
        {QStringLiteral("CMakeLists.txt"), QStringLiteral("# boot + app_a + app_b\n")},
        {QStringLiteral("CMakePresets.json"), QStringLiteral("{\"version\": 2}\n")},
        {QStringLiteral("mcupack/mcu_project.json"),
         QString::fromUtf8(doc.toJson(QJsonDocument::Indented))},
    };
    return a;
}

QVector<MemoryPartition> targetLayout()
{
    return {
        MemoryPartition{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x00008000},
        MemoryPartition{QStringLiteral("OTA_A"), PartitionKind::App, 0x08008000, 0x00038000},
        MemoryPartition{QStringLiteral("OTA_B"), PartitionKind::App, 0x08040000, 0x00038000},
        MemoryPartition{QStringLiteral("PARAM"), PartitionKind::Param, 0x0807C000, 0x00004000},
    };
}

McuPack::Domain::DeviceDescriptor f103ze()
{
    McuPack::Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F103ZE");
    McuPack::Domain::MemoryRegion rom;
    rom.id = QStringLiteral("IROM1");
    rom.start = 0x08000000;
    rom.size = 0x00080000;   // 512 KB
    rom.isStartup = true;
    McuPack::Domain::MemoryRegion ram;
    ram.id = QStringLiteral("IRAM1");
    ram.start = 0x20000000;
    ram.size = 0x00010000;
    ram.isDefault = true;
    dev.memories = {rom, ram};
    return dev;
}

} // namespace

class TestUpgradeProject : public QObject
{
    Q_OBJECT

private slots:
    void plansAndAppliesFullUpgrade();
    void deletesStaleRuntimeTableWhenDroppingParam();
    void rejectsExistingAppFilesWithoutTouching();
    void rejectsBadTargetLayout();
    void rejectsMissingArtifacts();
    void rejectsStaleLinkScriptInJson();
    void rejectsAlreadyUpgradedProject();
    void rejectsAlreadyUpgradedWithoutSrcUser();
    void rejectsMissingOrMismatchedLayoutSection();
};

void TestUpgradeProject::plansAndAppliesFullUpgrade()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    makeSingleAppProject(root);
    const UpgradeArtifacts a = artifacts(QStringLiteral("ld/boot.ld"));

    const UpgradeOutcome plan =
        planProjectUpgrade(root, f103ze(), targetLayout(), a);
    QVERIFY2(plan.ok, qPrintable(plan.error));
    QCOMPARE(plan.moves, 2);
    QCOMPARE(plan.deletes, 1);
    // 3 件调用方生成物 + 3 ld + partitions.h/.c + boot main + 运行期表 2 件（带 PARAM / F1）
    QCOMPARE(plan.writes, 11);
    QCOMPARE(plan.ops.size(), 14);
    QCOMPARE(plan.activeImage, QStringLiteral("BOOT"));
    QCOMPARE(plan.layout.size(), 4);

    QString error;
    QVERIFY2(applyProjectUpgrade(root, f103ze(), targetLayout(), a, &error),
             qPrintable(error));

    // 旧单份 ld 没了，三份新 ld 各自挂自己的 active 锚点
    QVERIFY(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("ld/uptest.ld"))));
    QVERIFY(take(root, QStringLiteral("ld/boot.ld"))
                .contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __BOOT_BASE;")));
    QVERIFY(take(root, QStringLiteral("ld/app_a.ld"))
                .contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __OTA_A_BASE;")));
    QVERIFY(take(root, QStringLiteral("ld/app_b.ld"))
                .contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __OTA_B_BASE;")));

    // 用户代码只搬不改
    QCOMPARE(take(root, QStringLiteral("src/app/main.c")),
             QStringLiteral("int main(void){return 0;}\n"));
    QCOMPARE(take(root, QStringLiteral("src/app/sensor.c")),
             QStringLiteral("int sensor(void){return 1;}\n"));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("src/user/main.c"))));

    // 分区生成物与 boot 样板
    const QString table = take(root, QStringLiteral("src/partitions.c"));
    QVERIFY(table.contains(QStringLiteral("\"OTA_A\"")));
    QVERIFY(table.contains(QStringLiteral("\"OTA_B\"")));
    QVERIFY(take(root, QStringLiteral("src/partitions.h"))
                .contains(QStringLiteral("MCUPACK_ACTIVE_IMAGE_BOOT")));
    QVERIFY(take(root, QStringLiteral("src/partitions.h"))
                .contains(QStringLiteral("MCUPACK_RT_BASE")));
    QVERIFY(!take(root, QStringLiteral("src/boot/main.c")).isEmpty());
    // 第 4 项：参数区 → 运行期表读/写实现 + F1 内置 Flash 驱动真的落盘
    QVERIFY(take(root, QStringLiteral("src/partition_store.c"))
                .contains(QStringLiteral("mcupack_partition_flash_erase")));
    QVERIFY(take(root, QStringLiteral("src/partition_flash_f1.c"))
                .contains(QStringLiteral("mcupack_partition_flash_erase")));

    // 调用方给的生成物原样落盘
    QCOMPARE(take(root, QStringLiteral("CMakeLists.txt")),
             QStringLiteral("# boot + app_a + app_b\n"));
    QVERIFY(take(root, QStringLiteral("mcupack/mcu_project.json"))
                .contains(QStringLiteral("ld/boot.ld")));
}

void TestUpgradeProject::deletesStaleRuntimeTableWhenDroppingParam()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    makeSingleAppProject(root);
    // 源工程是「单 target 分区工程」遗留的运行期表源文件（没有 src/partitions.c，
    // 所以 classifyStructure 仍是 SingleApp）；目标不带参数区时它们不会被任何
    // target 引用，必须随升级一起删掉，不留孤儿生成物。
    put(root, QStringLiteral("src/partition_store.c"), QStringLiteral("/* old store */\n"));
    put(root, QStringLiteral("src/partition_flash_f1.c"), QStringLiteral("/* old flash */\n"));

    QVector<MemoryPartition> noParam = targetLayout();
    noParam.removeLast();
    const UpgradeArtifacts a = artifacts(QStringLiteral("ld/boot.ld"), noParam);
    const UpgradeOutcome plan = planProjectUpgrade(root, f103ze(), noParam, a);
    QVERIFY2(plan.ok, qPrintable(plan.error));
    QCOMPARE(plan.deletes, 3);   // 旧单份 ld + 两个运行期表源文件
    QCOMPARE(plan.writes, 9);    // 不生成运行期表
    QCOMPARE(plan.layout.size(), 3);

    QString error;
    QVERIFY2(applyProjectUpgrade(root, f103ze(), noParam, a, &error), qPrintable(error));
    QCOMPARE(take(root, QStringLiteral("src/partition_store.c")), QStringLiteral("<missing>"));
    QCOMPARE(take(root, QStringLiteral("src/partition_flash_f1.c")), QStringLiteral("<missing>"));
    QCOMPARE(take(root, QStringLiteral("ld/uptest.ld")), QStringLiteral("<missing>"));
}

void TestUpgradeProject::rejectsMissingOrMismatchedLayoutSection()
{
    const auto rewriteJson = [](UpgradeArtifacts *a,
                                const std::function<QJsonObject(QJsonObject)> &mutate) {
        for (auto &file : a->files) {
            if (file.relativePath != QStringLiteral("mcupack/mcu_project.json"))
                continue;
            QJsonDocument doc = QJsonDocument::fromJson(file.text.toUtf8());
            doc.setObject(mutate(doc.object()));
            file.text = QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
        }
    };

    {   // 漏回写 layout 段：只改 link.script 的旧调用方一律拒绝
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeSingleAppProject(dir.path());
        UpgradeArtifacts a = artifacts(QStringLiteral("ld/boot.ld"));
        rewriteJson(&a, [](QJsonObject root) {
            root.remove(QStringLiteral("layout"));
            return root;
        });
        const UpgradeOutcome plan =
            planProjectUpgrade(dir.path(), f103ze(), targetLayout(), a);
        QVERIFY(!plan.ok);
        QVERIFY(plan.error.contains(QStringLiteral("layout")));
        QVERIFY(plan.ops.isEmpty());
    }
    {   // JSON 说一套、实际布局是另一套（几何被改过）
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeSingleAppProject(dir.path());
        UpgradeArtifacts a = artifacts(QStringLiteral("ld/boot.ld"));
        rewriteJson(&a, [](QJsonObject root) {
            QJsonObject section = root.value(QStringLiteral("layout")).toObject();
            QJsonArray parts = section.value(QStringLiteral("partitions")).toArray();
            QJsonObject item = parts.at(2).toObject();
            item.insert(QStringLiteral("size"), 0x00037000);
            parts.replace(2, item);
            section.insert(QStringLiteral("partitions"), parts);
            root.insert(QStringLiteral("layout"), section);
            return root;
        });
        const UpgradeOutcome plan =
            planProjectUpgrade(dir.path(), f103ze(), targetLayout(), a);
        QVERIFY(!plan.ok);
        QVERIFY(plan.error.contains(QStringLiteral("不一致")));
        QVERIFY(plan.error.contains(QStringLiteral("partitions[2]")));
        QVERIFY(plan.ops.isEmpty());
    }
}

void TestUpgradeProject::rejectsExistingAppFilesWithoutTouching()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    makeSingleAppProject(root);
    put(root, QStringLiteral("src/app/main.c"), QStringLiteral("EXISTING USER CODE\n"));

    const UpgradeOutcome plan =
        planProjectUpgrade(root, f103ze(), targetLayout(), artifacts(QStringLiteral("ld/boot.ld")));
    QVERIFY(!plan.ok);
    QVERIFY(plan.error.contains(QStringLiteral("src/app/")));
    QVERIFY(plan.ops.isEmpty());
    // 零落盘：一个文件都没动
    QCOMPARE(take(root, QStringLiteral("src/app/main.c")),
             QStringLiteral("EXISTING USER CODE\n"));
    QCOMPARE(take(root, QStringLiteral("src/user/main.c")),
             QStringLiteral("int main(void){return 0;}\n"));
    QVERIFY(QFileInfo::exists(QDir(root).filePath(QStringLiteral("ld/uptest.ld"))));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("ld/boot.ld"))));
}

void TestUpgradeProject::rejectsBadTargetLayout()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    makeSingleAppProject(root);
    QVector<MemoryPartition> bad = targetLayout();
    bad.removeAt(0);   // 没有 BOOT
    const UpgradeOutcome plan =
        planProjectUpgrade(root, f103ze(), bad, artifacts(QStringLiteral("ld/boot.ld")));
    QVERIFY(!plan.ok);
    QVERIFY(plan.error.contains(QStringLiteral("1 个 BOOT")));
    QVERIFY(plan.ops.isEmpty());
}

void TestUpgradeProject::rejectsMissingArtifacts()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    makeSingleAppProject(root);
    UpgradeArtifacts a = artifacts(QStringLiteral("ld/boot.ld"));
    a.files.removeAt(0);   // 去掉 CMakeLists.txt
    const UpgradeOutcome plan = planProjectUpgrade(root, f103ze(), targetLayout(), a);
    QVERIFY(!plan.ok);
    QVERIFY(plan.error.contains(QStringLiteral("CMakeLists.txt")));
}

void TestUpgradeProject::rejectsStaleLinkScriptInJson()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    makeSingleAppProject(root);
    const UpgradeOutcome plan = planProjectUpgrade(
        root, f103ze(), targetLayout(), artifacts(QStringLiteral("ld/uptest.ld")));
    QVERIFY(!plan.ok);
    QVERIFY(plan.error.contains(QStringLiteral("link.script")));
    QVERIFY(plan.error.contains(QStringLiteral("ld/boot.ld")));
}

void TestUpgradeProject::rejectsAlreadyUpgradedProject()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    makeSingleAppProject(root);
    put(root, QStringLiteral("ld/boot.ld"), QStringLiteral("/* fake boot ld */\n"));
    put(root, QStringLiteral("src/partitions.c"),
        QStringLiteral(
            "const mcupack_partition_t mcupack_partition_table[] = {\n"
            "    { MCUPACK_PARTITION_MAGIC, \"BOOT\", MCUPACK_PARTITION_KIND_BOOT, 0x08000000u, 0x4000u },\n"
            "    { MCUPACK_PARTITION_MAGIC, \"OTA_A\", MCUPACK_PARTITION_KIND_APP, 0x08004000u, 0x3C000u },\n"
            "};\n"));

    const UpgradeOutcome plan = planProjectUpgrade(
        root, f103ze(), targetLayout(), artifacts(QStringLiteral("ld/boot.ld")));
    QVERIFY(!plan.ok);
    QVERIFY(plan.error.contains(QStringLiteral("已经是")) || plan.error.contains(QStringLiteral("自相矛盾")));
}

// L4 真实工程踩中的回归：已升级工程 src/user 早已搬到 src/app，此时打开
// 「升级为 Boot + 双 App…」必须给出「无需升级」的明确结论，而不是误报
// 「找不到可迁移的用户代码；工程可能被手工改过」。
void TestUpgradeProject::rejectsAlreadyUpgradedWithoutSrcUser()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    put(root, QStringLiteral("mcupack/mcu_project.json"),
        projectJson(QStringLiteral("ld/boot.ld")));
    put(root, QStringLiteral("src/partitions.c"),
        QStringLiteral(
            "const mcupack_partition_t mcupack_partition_table[] = {\n"
            "    { MCUPACK_PARTITION_MAGIC, \"BOOT\", MCUPACK_PARTITION_KIND_BOOT, 0x08000000u, 0x4000u },\n"
            "    { MCUPACK_PARTITION_MAGIC, \"OTA_A\", MCUPACK_PARTITION_KIND_APP, 0x08004000u, 0x3C000u },\n"
            "    { MCUPACK_PARTITION_MAGIC, \"OTA_B\", MCUPACK_PARTITION_KIND_APP, 0x08040000u, 0x3C000u },\n"
            "};\n"));
    put(root, QStringLiteral("ld/boot.ld"), QStringLiteral("/* boot ld */\n"));
    put(root, QStringLiteral("src/app/main.c"), QStringLiteral("int main(void){return 0;}\n"));
    put(root, QStringLiteral("src/boot/main.c"), QStringLiteral("/* boot sample */\n"));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("src/user"))));

    const UpgradeFacts facts = readUpgradeFacts(root);
    QVERIFY(!facts.ok);
    QVERIFY2(facts.error.contains(QStringLiteral("已经是 Boot + 双 App 多 target 结构")),
             qPrintable(facts.error));
    QVERIFY(facts.error.contains(QStringLiteral("调整分区")));

    // 编排层同口径拒绝，且一个文件都不写
    const UpgradeOutcome plan = planProjectUpgrade(
        root, f103ze(), targetLayout(), artifacts(QStringLiteral("ld/boot.ld")));
    QVERIFY(!plan.ok);
    QCOMPARE(plan.error, facts.error);
    QVERIFY(plan.ops.isEmpty());
    QCOMPARE(take(root, QStringLiteral("src/app/main.c")),
             QStringLiteral("int main(void){return 0;}\n"));
    QCOMPARE(take(root, QStringLiteral("mcupack/mcu_project.json")),
             projectJson(QStringLiteral("ld/boot.ld")));
}

QTEST_MAIN(TestUpgradeProject)
#include "test_upgrade_project.moc"
