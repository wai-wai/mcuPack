// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦ 第 3 项：真实 UpgradeArtifacts 拼装的单测。
// 用 ProjectRenderer::cmakeListsSource 造「真实的单 target 生成物」当输入，
// 验证最小变换没有丢宏/头目录/vendor 源，且能直接喂给编排层跑完整升级。
// 全部在 QTemporaryDir 里，绝不动用户真实工程目录。

#include "use_cases/build_upgrade_artifacts.h"
#include "use_cases/upgrade_project_structure.h"

#include "project_renderer.h"

#include "devicedescriptor.h"
#include "partitions.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using McuPack::App::UpgradeArtifacts;
using McuPack::App::UpgradeArtifactsResult;
using McuPack::App::UpgradeOutcome;
using McuPack::Domain::MemoryPartition;
using McuPack::Domain::PartitionKind;

namespace {

void put(const QString &root, const QString &rel, const QString &text)
{
    const QString path = QDir(root).filePath(rel);
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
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
  "generatedAt": "2026-11-15T00:00:00Z",
  "device": { "name": "STM32F103ZE", "pack": "Keil.STM32F1xx_DFP", "packPath": "dummy.pack", "svd": "" },
  "link": { "script": "%1", "stackSize": 1024, "heapSize": 512,
            "ramSizeOverride": 0, "useRam2": false },
  "userDefines": [ "MY_FLAG=1" ]
})").arg(script);
}

QString presetsJson()
{
    return QStringLiteral(R"({
  "version": 3,
  "configurePresets": [
    { "name": "debug", "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Debug",
        "MCU_GCC_DIR": "E:/tools/gcc",
        "MCU_LD_SCRIPT": "${sourceDir}/ld/uptest.ld" } },
    { "name": "release", "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Release",
        "MCU_LD_SCRIPT": "${sourceDir}/ld/uptest.ld" } }
  ]
})");
}

void makeSingleAppProject(const QString &root)
{
    put(root, QStringLiteral("mcupack/mcu_project.json"),
        projectJson(QStringLiteral("ld/uptest.ld")));
    put(root, QStringLiteral("src/user/main.c"), QStringLiteral("int main(void){return 0;}\n"));
    put(root, QStringLiteral("src/user/sensor.c"), QStringLiteral("int sensor(void){return 1;}\n"));
    put(root, QStringLiteral("ld/uptest.ld"), QStringLiteral("/* old single ld */\n"));
    // 真实单 target 生成物：宏 / 头目录 / vendor 源都必须被复原到多 target 版
    put(root, QStringLiteral("CMakeLists.txt"),
        McuPack::App::ProjectRenderer::cmakeListsSource(
            QStringLiteral("uptest"),
            {QStringLiteral("STM32F10X_HD"), QStringLiteral("USE_STDPERIPH_DRIVER")},
            {QStringLiteral("src/spl/stm32f10x_gpio.c"),
             QStringLiteral("src/spl/stm32f10x_usart.c")},
            {QStringLiteral("src/driver")}, QString(), false));
    put(root, QStringLiteral("CMakePresets.json"), presetsJson());
}

McuPack::Domain::DeviceDescriptor f103ze()
{
    McuPack::Domain::DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F103ZE");
    dev.family = QStringLiteral("STM32F1 Series");
    dev.compileHeader = QStringLiteral("Device/Include/stm32f10x.h");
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

QVector<MemoryPartition> targetLayout()
{
    return {
        MemoryPartition{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x00004000},
        MemoryPartition{QStringLiteral("OTA_A"), PartitionKind::App, 0x08004000, 0x0003C000},
        MemoryPartition{QStringLiteral("OTA_B"), PartitionKind::App, 0x08040000, 0x0003C000},
    };
}

QString artifactText(const UpgradeArtifacts &a, const QString &path)
{
    for (const auto &file : a.files) {
        if (file.relativePath == path)
            return file.text;
    }
    return {};
}

// M51（v2.165）：断言 include 块（按块头行定位）内含/不含某目录——
// PRIVATE 与 SYSTEM 两块并存时全文 contains 分不清目录落在哪一块。
// 块闭合行允许缩进（多 target 模板是 `    )`），按「trim 后 == ")"」找。
bool blockHasDir(const QString &cmakeText, const QString &blockHead, const QString &dir,
                 bool expected)
{
    const int head = cmakeText.indexOf(blockHead);
    if (head < 0)
        return !expected;
    const QStringList lines = cmakeText.mid(head).split(QLatin1Char('\n'));
    QString block;
    for (int i = 1; i < lines.size(); ++i) {
        if (lines.at(i).trimmed() == QLatin1String(")"))
            break;
        block += lines.at(i) + QLatin1Char('\n');
    }
    return block.contains(dir) == expected;
}

} // namespace

class TestBuildUpgradeArtifacts : public QObject
{
    Q_OBJECT

private slots:
    void buildsArtifactsByMinimalEdits();
    void realArtifactsCompleteEndToEndUpgrade();
    void buildsArtifactsWithParamPartition();
    void rejectsUnparseableOrMissingInputs();
    void rejectsAlreadyUpgradedProject();
    void migratesLegacyVendorIncludeToSystemBlock();   // M51（v2.165）
};

void TestBuildUpgradeArtifacts::buildsArtifactsByMinimalEdits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path());
    const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), f103ze(), targetLayout());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.artifacts.files.size(), 3);
    QCOMPARE(r.artifacts.deviceHeader, QStringLiteral("stm32f10x.h"));
    QVERIFY(r.notes.size() >= 4);

    const QString cmake = artifactText(r.artifacts, QStringLiteral("CMakeLists.txt"));
    QVERIFY(cmake.contains(QStringLiteral("add_executable(boot")));
    QVERIFY(cmake.contains(QStringLiteral("add_executable(app_a")));
    QVERIFY(cmake.contains(QStringLiteral("add_executable(app_b")));
    QVERIFY(cmake.contains(QStringLiteral("OUTPUT_NAME \"uptest\"")));
    QVERIFY(cmake.contains(QStringLiteral("src/partitions.c")));       // boot 目标
    QVERIFY(cmake.contains(QStringLiteral("src/spl/stm32f10x_gpio.c")));
    QVERIFY(cmake.contains(QStringLiteral("src/spl/stm32f10x_usart.c")));
    QVERIFY(cmake.contains(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/src/driver")));
    // A10：头目录在新模板里带引号（防空格/注入），旧格式裸写——这里断言新格式
    QVERIFY(cmake.contains(QStringLiteral("\"${CMAKE_CURRENT_SOURCE_DIR}/src\"\r\n")));
    QVERIFY(cmake.contains(QStringLiteral("STM32F10X_HD")));
    QVERIFY(cmake.contains(QStringLiteral("USE_STDPERIPH_DRIVER")));
    QVERIFY(cmake.contains(QStringLiteral("MCUPACK_SLOT_NAME=\\\"BOOT\\\"")));
    QVERIFY(cmake.contains(QStringLiteral("MCUPACK_SLOT_NAME=\\\"OTA_A\\\"")));
    QVERIFY(cmake.contains(QStringLiteral("MCUPACK_SLOT_NAME=\\\"OTA_B\\\"")));
    QVERIFY(!cmake.contains(QStringLiteral("src/user/")));

    const QString presets = artifactText(r.artifacts, QStringLiteral("CMakePresets.json"));
    QVERIFY(!presets.contains(QStringLiteral("MCU_LD_SCRIPT")));
    QVERIFY(presets.contains(QStringLiteral("MCU_GCC_DIR")));
    QVERIFY(presets.contains(QStringLiteral("\"name\": \"release\"")));
    const QJsonDocument presetsDoc = QJsonDocument::fromJson(presets.toUtf8());
    QVERIFY(presetsDoc.object().value(QStringLiteral("configurePresets")).toArray().size() == 2);

    const QString json = artifactText(r.artifacts, QStringLiteral("mcupack/mcu_project.json"));
    const QJsonObject root = QJsonDocument::fromJson(json.toUtf8()).object();
    QCOMPARE(root.value(QStringLiteral("link")).toObject().value(QStringLiteral("script")).toString(),
             QStringLiteral("ld/boot.ld"));
    QCOMPARE(root.value(QStringLiteral("generatedAt")).toString(),
             QStringLiteral("2026-11-15T00:00:00Z"));
    QCOMPARE(root.value(QStringLiteral("userDefines")).toArray().size(), 1);
    QCOMPARE(root.value(QStringLiteral("projectName")).toString(), QStringLiteral("uptest"));
    // 第 4 项：顶层 schema 不动，布局回写进可选 layout 段（老读取端仍读得动）
    QCOMPARE(root.value(QStringLiteral("schema")).toString(), QStringLiteral("mcupack/1"));
    const QJsonObject lay = root.value(QStringLiteral("layout")).toObject();
    QCOMPARE(lay.value(QStringLiteral("schema")).toString(),
             QStringLiteral("mcupack-layout/1"));
    QVERIFY(lay.value(QStringLiteral("multiTarget")).toBool());
    QCOMPARE(lay.value(QStringLiteral("activeImage")).toString(), QStringLiteral("BOOT"));
    QCOMPARE(lay.value(QStringLiteral("partitions")).toArray().size(), 3);
    QVERIFY(!cmake.contains(QStringLiteral("src/partition_store.c")));
    QVERIFY(!cmake.contains(QStringLiteral("src/partition_flash_f1.c")));
    QVERIFY2(McuPack::App::McuProject::parse(json.toUtf8()).valid,
             "升级后的工程 JSON 必须仍能被现有读取端解析");
}

// M51（v2.165）：旧生成物（v2.164 及更早）没有 SYSTEM 块，include/vendor 混在
// 用户目录的 PRIVATE 块里——升级时按固定名搬进 SYSTEM 分类重渲染，用户目录留 PRIVATE。
void TestBuildUpgradeArtifacts::migratesLegacyVendorIncludeToSystemBlock()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path());
    // 覆写为「旧版生成物形状」：include/vendor 与用户头目录同在 PRIVATE 块
    put(dir.path(), QStringLiteral("CMakeLists.txt"),
        McuPack::App::ProjectRenderer::cmakeListsSource(
            QStringLiteral("uptest"),
            {QStringLiteral("STM32F10X_HD"), QStringLiteral("USE_STDPERIPH_DRIVER")},
            {QStringLiteral("src/spl/stm32f10x_gpio.c")},
            {QStringLiteral("src/driver"), QStringLiteral("include/vendor")}, QString(), false));
    const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), f103ze(), targetLayout());
    QVERIFY2(r.ok, qPrintable(r.error));

    const QString cmake = artifactText(r.artifacts, QStringLiteral("CMakeLists.txt"));
    const QString systemHead =
        QStringLiteral("target_include_directories(${t} SYSTEM PRIVATE");
    const QString plainHead = QStringLiteral("target_include_directories(${t} PRIVATE");
    const QString vendorDir = QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/include/vendor");
    QVERIFY(cmake.contains(systemHead));
    QVERIFY(blockHasDir(cmake, systemHead, vendorDir, true));
    QVERIFY(blockHasDir(cmake, plainHead, vendorDir, false));
    // 用户目录不陪跑：仍在 PRIVATE 块里
    const QString userDir = QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/src/driver");
    QVERIFY(blockHasDir(cmake, plainHead, userDir, true));
    QVERIFY(blockHasDir(cmake, systemHead, userDir, false));
}

void TestBuildUpgradeArtifacts::realArtifactsCompleteEndToEndUpgrade()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path());
    const auto device = f103ze();
    const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), device, targetLayout());
    QVERIFY2(r.ok, qPrintable(r.error));

    // 预览：真实 artifacts 能直接喂编排层，三张清单齐全
    const UpgradeOutcome outcome = McuPack::App::planProjectUpgrade(dir.path(), device,
                                                                    targetLayout(), r.artifacts);
    QVERIFY2(outcome.ok, qPrintable(outcome.error));
    QCOMPARE(outcome.deletes, 1);
    QCOMPARE(outcome.moves, 2);
    QCOMPARE(outcome.writes, 9);   // 3 件 artifacts + 3 份 ld + partitions.h/.c + boot/main.c
    QCOMPARE(outcome.activeImage, QStringLiteral("BOOT"));

    // 落盘：事务一次提交，用户代码只搬不改，旧 ld 删除
    QString error;
    QVERIFY2(McuPack::App::applyProjectUpgrade(dir.path(), device, targetLayout(), r.artifacts,
                                               &error), qPrintable(error));
    QCOMPARE(take(dir.path(), QStringLiteral("src/app/main.c")),
             QStringLiteral("int main(void){return 0;}\n"));
    QCOMPARE(take(dir.path(), QStringLiteral("src/app/sensor.c")),
             QStringLiteral("int sensor(void){return 1;}\n"));
    QCOMPARE(take(dir.path(), QStringLiteral("src/user/main.c")), QStringLiteral("<missing>"));
    QCOMPARE(take(dir.path(), QStringLiteral("ld/uptest.ld")), QStringLiteral("<missing>"));
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("ld/boot.ld"))));
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("ld/app_a.ld"))));
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("ld/app_b.ld"))));
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("src/boot/main.c"))));
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("src/partitions.c"))));
    QVERIFY(take(dir.path(), QStringLiteral("CMakeLists.txt"))
                .contains(QStringLiteral("add_executable(app_b")));
    QVERIFY2(McuPack::App::McuProject::read(
                 QDir(dir.path()).filePath(QStringLiteral("mcupack/mcu_project.json"))).valid,
             "升级后的工程 JSON 必须仍能被读取端解析");
}

void TestBuildUpgradeArtifacts::buildsArtifactsWithParamPartition()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path());
    auto layout = targetLayout();
    layout.append(MemoryPartition{QStringLiteral("PARAM"), PartitionKind::Param,
                                  0x0807C000, 0x00002000});
    const auto device = f103ze();
    const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), device, layout);
    QVERIFY2(r.ok, qPrintable(r.error));

    // 运行期表三件套只挂 boot 目标（与 project_generator.cpp 同源），app 目标不查表
    const QString cmake = artifactText(r.artifacts, QStringLiteral("CMakeLists.txt"));
    const int bootStart = cmake.indexOf(QStringLiteral("add_executable(boot"));
    const int bootEnd = cmake.indexOf(QLatin1Char(')'), bootStart);
    QVERIFY(bootStart >= 0 && bootEnd > bootStart);
    const QString bootBlock = cmake.mid(bootStart, bootEnd - bootStart);
    QVERIFY(bootBlock.contains(QStringLiteral("src/partitions.c")));
    QVERIFY(bootBlock.contains(QStringLiteral("src/partition_store.c")));
    QVERIFY(bootBlock.contains(QStringLiteral("src/partition_flash_f1.c")));   // F1
    const int appStart = cmake.indexOf(QStringLiteral("add_executable(app_a"));
    const int appEnd = cmake.indexOf(QLatin1Char(')'), appStart);
    QVERIFY(appStart >= 0 && appEnd > appStart);
    // M70-⑤：app 目标同样挂 rt 源（confirm/switch_to 写表），partitions.c 连带
    QVERIFY(cmake.mid(appStart, appEnd - appStart)
                .contains(QStringLiteral("src/partitions.c")));
    QVERIFY(cmake.mid(appStart, appEnd - appStart)
                .contains(QStringLiteral("src/partition_store.c")));
    QVERIFY(cmake.mid(appStart, appEnd - appStart)
                .contains(QStringLiteral("src/partition_flash_f1.c")));

    // layout 段回写四项，PARAM 的 kind 与几何都在
    const QString json = artifactText(r.artifacts, QStringLiteral("mcupack/mcu_project.json"));
    const QJsonObject root = QJsonDocument::fromJson(json.toUtf8()).object();
    QCOMPARE(root.value(QStringLiteral("schema")).toString(), QStringLiteral("mcupack/1"));
    const QJsonObject lay = root.value(QStringLiteral("layout")).toObject();
    QCOMPARE(lay.value(QStringLiteral("partitions")).toArray().size(), 4);
    const QJsonObject param =
        lay.value(QStringLiteral("partitions")).toArray().at(3).toObject();
    QCOMPARE(param.value(QStringLiteral("name")).toString(), QStringLiteral("PARAM"));
    QCOMPARE(param.value(QStringLiteral("kind")).toString(), QStringLiteral("param"));
    QCOMPARE(param.value(QStringLiteral("start")).toDouble(), double(0x0807C000));

    // 真实 artifacts → 编排层 → 事务落盘：运行期表源文件真的写到盘上
    const UpgradeOutcome outcome =
        McuPack::App::planProjectUpgrade(dir.path(), device, layout, r.artifacts);
    QVERIFY2(outcome.ok, qPrintable(outcome.error));
    QCOMPARE(outcome.writes, 11);   // 3 + 3 ld + partitions 2 + boot main 1 + 运行期表 2
    QCOMPARE(outcome.layout.size(), 4);
    QString error;
    QVERIFY2(McuPack::App::applyProjectUpgrade(dir.path(), device, layout, r.artifacts, &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("src/partition_store.c"))));
    QVERIFY(QFileInfo::exists(
        QDir(dir.path()).filePath(QStringLiteral("src/partition_flash_f1.c"))));
    QVERIFY(take(dir.path(), QStringLiteral("src/partitions.h"))
                .contains(QStringLiteral("MCUPACK_REGION_PARAM_BASE")));
    QVERIFY(take(dir.path(), QStringLiteral("src/partitions.h"))
                .contains(QStringLiteral("MCUPACK_RT_BASE")));
    QVERIFY(take(dir.path(), QStringLiteral("src/partitions.c"))
                .contains(QStringLiteral("\"PARAM\"")));
    QCOMPARE(take(dir.path(), QStringLiteral("src/app/main.c")),
             QStringLiteral("int main(void){return 0;}\n"));
}

void TestBuildUpgradeArtifacts::rejectsUnparseableOrMissingInputs()
{
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeSingleAppProject(dir.path());
        QVERIFY(QFile::remove(QDir(dir.path()).filePath(QStringLiteral("CMakeLists.txt"))));
        const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), f103ze(), targetLayout());
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains(QStringLiteral("CMakeLists.txt")));
    }
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeSingleAppProject(dir.path());
        put(dir.path(), QStringLiteral("CMakePresets.json"), QStringLiteral("{ not json"));
        const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), f103ze(), targetLayout());
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains(QStringLiteral("CMakePresets.json")));
    }
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeSingleAppProject(dir.path());
        put(dir.path(), QStringLiteral("CMakeLists.txt"),
            QStringLiteral("# 手工改过的工程\nadd_executable(myproj src/user/main.c)\n"));
        const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), f103ze(), targetLayout());
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains(QStringLiteral("add_executable")));
    }
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        makeSingleAppProject(dir.path());
        McuPack::Domain::DeviceDescriptor noHeader = f103ze();
        noHeader.compileHeader.clear();
        const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), noHeader, targetLayout());
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains(QStringLiteral("compileHeader")));
    }
}

void TestBuildUpgradeArtifacts::rejectsAlreadyUpgradedProject()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path());
    put(dir.path(), QStringLiteral("ld/boot.ld"), QStringLiteral("/* already */\n"));
    const auto r = McuPack::App::buildUpgradeArtifacts(dir.path(), f103ze(), targetLayout());
    QVERIFY(!r.ok);   // hasBootLd 但无分区表 → 现状自相矛盾
    QVERIFY(r.artifacts.files.isEmpty());
    QVERIFY(take(dir.path(), QStringLiteral("CMakeLists.txt"))
                .contains(QStringLiteral("add_executable(${PROJECT_NAME}")));
}

QTEST_MAIN(TestBuildUpgradeArtifacts)
#include "test_build_upgrade_artifacts.moc"
