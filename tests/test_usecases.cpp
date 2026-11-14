// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 用例层（v2.30）。
//
// 这一组存在的意义：以前 create_project / scan_devices / run_selfcheck 的编排
// 长在 UI 和线程壳里，只能靠点向导、点菜单来验。现在它们是一组同步函数，
// 可以脱机断言 —— 这是"把编排从 UI 里拉出来"的可验证回报，不是目录搬家。

#include "use_cases/create_project.h"
#include "use_cases/chip_catalog.h"
#include "use_cases/ota_slots.h"
#include "use_cases/render_project.h"
#include "use_cases/run_selfcheck.h"
#include "pack_report.h"
#include "rt_table.h"
#include "use_cases/scan_devices.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using namespace McuPack;

namespace {

QString repoRoot()
{
    const QString env = qEnvironmentVariable("MCUPACK_REPO");
    if (!env.isEmpty())
        return env;
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("tests/data/packs/mini-f1.pack"))))
            return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    return QStringLiteral("E:/work/mcuPlugin");
}

QString miniPack()
{
    const QString env = qEnvironmentVariable("MCUPACK_F1_PACK");
    if (!env.isEmpty())
        return env;
    return repoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack");
}

QString packsDir()
{
    return repoRoot() + QStringLiteral("/tests/data/packs");
}

} // namespace

class TestUseCases : public QObject
{
    Q_OBJECT

private slots:
    void createProjectReportsEntryFile();
    void createProjectRejectsEmptyOutputDir();
    void createProjectRejectsMissingPack();
    void renderProjectWritesNothingToDisk();
    void renderProjectToleratesNonEmptyDir();
    void renderProjectRejectsMissingPack();
    void scanFindsMiniPack();
    void scanReportsBadRoot();
    void loadIndexFindsDeviceByVariant();
    void loadIndexFailsOnMissingPack();
    void selfCheckHeadlineAgreesWithCounts();
    void selfCheckPlainTextCarriesHeadline();
    void packSummaryListsCounts();
    void packSummaryReportsErrorAlone();
    void chipCatalogGroupsFiltersAndDedupes();
    // v2.56 M70-③：OTA 槽判定
    void otaParsesGeneratedPartitionTable();
    void otaResolvesSlotsByRuntimeTable();
};

void TestUseCases::createProjectReportsEntryFile()
{
    const QString pack = miniPack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();
    req.projectName = QStringLiteral("stm32f103ze");
    req.gccDir = repoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = repoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = repoRoot() + QStringLiteral("/tests/data/cmsis/Include");

    const App::CreatedProject created = App::createProject(req);
    QVERIFY2(created.ok, qPrintable(created.error));
    QVERIFY(!created.files.isEmpty());
    // "哪个文件算工程"是这条用例的职责，别处不该再判一次
    QVERIFY(created.projectFile.endsWith(QStringLiteral("CMakeLists.txt")));
    QCOMPARE(created.projectDirectory, QDir::cleanPath(tmp.path()));
    QVERIFY(created.device.contains(QStringLiteral("STM32F103")));
}

void TestUseCases::createProjectRejectsEmptyOutputDir()
{
    App::GenerationRequest req;
    req.packPath = miniPack();
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = QString();

    const App::CreatedProject created = App::createProject(req);
    QVERIFY(!created.ok);
    QVERIFY(created.error.contains(QStringLiteral("输出目录")));
}

void TestUseCases::createProjectRejectsMissingPack()
{
    QTemporaryDir tmp;
    App::GenerationRequest req;
    req.packPath = tmp.path() + QStringLiteral("/not-a-pack.pack");
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();

    const App::CreatedProject created = App::createProject(req);
    QVERIFY(!created.ok);
    QVERIFY(!created.error.isEmpty());
}

namespace {
bool dirIsEmpty(const QString &path)
{
    return QDir(path).entryList(QDir::AllEntries | QDir::Hidden | QDir::System
                                | QDir::NoDotAndDotDot).isEmpty();
}
} // namespace

// v2.36：向导工厂走这条路径。渲染绝不能写盘 —— Qt Creator 的 promptOverwrite
// 只看"盘上有没有文件"，我们若在它检查前落盘，每次生成都会弹覆盖框。
void TestUseCases::renderProjectWritesNothingToDisk()
{
    const QString pack = miniPack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();
    req.projectName = QStringLiteral("stm32f103ze");
    req.gccDir = repoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = repoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = repoRoot() + QStringLiteral("/tests/data/cmsis/Include");

    const App::RenderedProjectOutcome rendered = App::renderProject(req);
    QVERIFY2(rendered.ok, qPrintable(rendered.error));
    QVERIFY(!rendered.files.isEmpty());
    QVERIFY(rendered.projectFile.endsWith(QStringLiteral("CMakeLists.txt")));
    // 清单里的路径 = outputDir + 相对路径，内容不许是空的
    bool hasCmake = false;
    for (const App::RenderedFile &file : rendered.files) {
        QVERIFY(file.path.startsWith(QDir::cleanPath(tmp.path())));
        QVERIFY(!file.contents.isEmpty());
        if (file.path.endsWith(QStringLiteral("CMakeLists.txt")))
            hasCmake = true;
    }
    QVERIFY(hasCmake);
    QVERIFY2(dirIsEmpty(tmp.path()), "renderProject 之后输出目录必须仍然是空的");
}

// 输出目录非空时 render 不拦：覆盖与否不是渲染的决定，是覆盖对话框的决定。
// 且调用方目录里的原有文件必须原样保留。
void TestUseCases::renderProjectToleratesNonEmptyDir()
{
    const QString pack = miniPack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(pack));

    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString preExisting = tmp.filePath(QStringLiteral("user.txt"));
    QFile keeper(preExisting);
    QVERIFY2(keeper.open(QIODevice::WriteOnly), "预置文件建不出来");
    keeper.write("user data");
    keeper.close();

    App::GenerationRequest req;
    req.packPath = pack;
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();
    req.gccDir = repoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = repoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = repoRoot() + QStringLiteral("/tests/data/cmsis/Include");

    const App::RenderedProjectOutcome rendered = App::renderProject(req);
    QVERIFY2(rendered.ok, qPrintable(rendered.error));
    QCOMPARE(QFileInfo(preExisting).size(), qint64(9));
    // 原有文件不在清单里 —— 清单只描述"我们要写的"，不含别人的
    for (const App::RenderedFile &file : rendered.files)
        QVERIFY(file.path != preExisting);
}

void TestUseCases::renderProjectRejectsMissingPack()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    App::GenerationRequest req;
    req.packPath = tmp.path() + QStringLiteral("/not-a-pack.pack");
    req.deviceName = QStringLiteral("STM32F103ZE");
    req.outputDir = tmp.path();

    const App::RenderedProjectOutcome rendered = App::renderProject(req);
    QVERIFY(!rendered.ok);
    QVERIFY(!rendered.error.isEmpty());
    QVERIFY(rendered.files.isEmpty());
    QVERIFY2(dirIsEmpty(tmp.path()), "失败路径同样不许写盘");
}

void TestUseCases::scanFindsMiniPack()
{
    const App::PackScanOutcome outcome = App::scanDevicePacks({packsDir()});
    QVERIFY(outcome.rootErrors.isEmpty());
    QVERIFY(outcome.packs.size() >= 1);

    bool usable = false;
    for (const auto &entry : outcome.packs) {
        if (entry.isUsable())
            usable = true;
    }
    QVERIFY2(usable, "tests/data/packs 里应当至少有一个能解析出器件的 pack");
}

void TestUseCases::scanReportsBadRoot()
{
    const QString missing = QDir::tempPath() + QStringLiteral("/mcupack-no-such-root");
    const App::PackScanOutcome outcome = App::scanDevicePacks({missing});
    QVERIFY(outcome.packs.isEmpty());
    // 根目录问题和"包坏了"必须分开：否则用户会去查 pack
    QVERIFY(!outcome.rootErrors.isEmpty());
}

void TestUseCases::loadIndexFindsDeviceByVariant()
{
    const App::DeviceIndexOutcome outcome = App::loadDeviceIndex(miniPack());
    QVERIFY2(outcome.ok, qPrintable(outcome.error));
    QVERIFY(outcome.deviceCount >= 1);
    QVERIFY(outcome.entryCount > 0);
    QVERIFY(outcome.pdscBytes > 0);
    QVERIFY(outcome.pdsc.endsWith(QStringLiteral(".pdsc")));
    QVERIFY(outcome.index.find(QStringLiteral("STM32F103ZE")) != nullptr);
}

void TestUseCases::loadIndexFailsOnMissingPack()
{
    QTemporaryDir tmp;
    const App::DeviceIndexOutcome outcome =
        App::loadDeviceIndex(tmp.path() + QStringLiteral("/nope.pack"));
    QVERIFY(!outcome.ok);
    QVERIFY(!outcome.error.isEmpty());
    QCOMPARE(outcome.deviceCount, 0);
}

void TestUseCases::selfCheckHeadlineAgreesWithCounts()
{
    // 空 request 必然缺工具 → 有错误项，结论句必须和计数一致
    App::EnvironmentRequest empty;
    const App::SelfCheckOutcome outcome = App::runSelfCheck(empty);
    QCOMPARE(outcome.errors, outcome.report.errors());
    QCOMPARE(outcome.warnings, outcome.report.warnings());
    QVERIFY(!outcome.headline.isEmpty());
    if (outcome.errors > 0) {
        QVERIFY(outcome.headline.contains(QString::number(outcome.errors)));
        QVERIFY(outcome.headline.contains(QStringLiteral("错误")));
    }
}

void TestUseCases::selfCheckPlainTextCarriesHeadline()
{
    App::EnvironmentRequest empty;
    const App::SelfCheckOutcome outcome = App::runSelfCheck(empty);
    QVERIFY(!outcome.report.items.isEmpty());
    QVERIFY(outcome.plainText.contains(outcome.headline));
}

void TestUseCases::packSummaryListsCounts()
{
    // v2.34：这几行原来在插件入口的 lambda 里拼，只能靠"点菜单看弹窗"验。
    // 现在它是纯函数，可以逐字断言 —— 尤其是"器件数来自结构体，不是数摘要行"。
    App::PackParseResult r;
    r.packName = QStringLiteral("Mini.F1_DFP");
    r.packVersion = QStringLiteral("1.0.0");
    r.vendor = QStringLiteral("Test");
    r.pdsc = QStringLiteral("Mini.F1_DFP.pdsc");
    r.pdscBytes = 4096;
    r.entryCount = 12;
    r.deviceCount = 3;
    r.deviceSummaries << QStringLiteral("STM32F103ZE (Cortex-M3)");

    const QStringList lines = App::packParseSummary(r);
    const QString all = lines.join(QLatin1Char('\n'));
    QVERIFY(all.contains(QStringLiteral("Mini.F1_DFP")));
    QVERIFY(all.contains(QStringLiteral("4096")));
    QVERIFY(all.contains(QStringLiteral("器件数：3")));
    QVERIFY(all.contains(QStringLiteral("STM32F103ZE")));
    QCOMPARE(lines.size(), 6);          // 4 行统计 + 空行 + 1 行摘要
}

void TestUseCases::packSummaryReportsErrorAlone()
{
    App::PackParseResult r;
    r.error = QStringLiteral("打不开 pack：文件被占用");
    const QStringList lines = App::packParseSummary(r);
    QCOMPARE(lines.size(), 1);
    QCOMPARE(lines.first(), r.error);
    // 失败时不许留着"器件数：0"这种空壳，否则弹窗会让人以为解析成功但没器件
    QVERIFY(!lines.join(QLatin1Char('\n')).contains(QStringLiteral("器件数")));
}

void TestUseCases::chipCatalogGroupsFiltersAndDedupes()
{
    using Domain::DeviceDescriptor;
    using Domain::DeviceIndex;

    // 包 1：CMSIS 模板核（family "ARM Cortex ..."）→ 整包过滤
    DeviceDescriptor core;
    core.name = QStringLiteral("ARMCM3");
    core.vendor = QStringLiteral("ARM:82");
    core.family = QStringLiteral("ARM Cortex M3");
    DeviceIndex cmsis;
    cmsis.packName = QStringLiteral("ARM.CMSIS");
    cmsis.packVersion = QStringLiteral("5.9.0");
    cmsis.devices = {core};

    // 包 2/3：同一颗 STM32F103ZE 分别出现在 F1 2.3.0 与 2.4.0 → 去重留高版本
    DeviceDescriptor f103v23;
    f103v23.name = QStringLiteral("STM32F103ZE");
    f103v23.vendor = QStringLiteral("STMicroelectronics:13");
    f103v23.family = QStringLiteral("STM32F1 Series");
    DeviceIndex f1v23;
    f1v23.packName = QStringLiteral("Keil.STM32F1xx_DFP");
    f1v23.packVersion = QStringLiteral("2.3.0");
    f1v23.devices = {f103v23};

    DeviceDescriptor f103v24 = f103v23;
    f103v24.compileHeader = QStringLiteral("stm32f1xx.h");   // 用可观察字段区分版本
    DeviceDescriptor f101v24;
    f101v24.name = QStringLiteral("STM32F101RG");
    f101v24.vendor = QStringLiteral("STMicroelectronics:13");
    f101v24.family = QStringLiteral("STM32F1 Series");
    DeviceIndex f1v24;
    f1v24.packName = QStringLiteral("Keil.STM32F1xx_DFP");
    f1v24.packVersion = QStringLiteral("2.4.0");
    f1v24.devices = {f103v24, f101v24};

    // 包 3b：更高版本但 compile 标签不带 header（仿 STM32F4xx_DFP 3.1.0 纯
    // Flash 算法包）→ 版本高也不能顶掉带头文件的 2.4.0 描述
    DeviceDescriptor f103v25 = f103v23;   // 无 compileHeader
    DeviceIndex f1v25;
    f1v25.packName = QStringLiteral("Keil.STM32F1xx_DFP");
    f1v25.packVersion = QStringLiteral("2.5.0");
    f1v25.devices = {f103v25};

    // 包 4：空 family 的芯片（异常包但确有器件）→ 单独一组 "(无系列)"
    DeviceDescriptor orphan;
    orphan.name = QStringLiteral("ORPHAN1");
    orphan.vendor = QStringLiteral("SomeVendor:1");
    DeviceIndex orphanPack;
    orphanPack.packName = QStringLiteral("Some.OrphanPack");
    orphanPack.packVersion = QStringLiteral("1.0.0");
    orphanPack.devices = {orphan};

    const QVector<QPair<QString, DeviceIndex>> parsed = {
        {QStringLiteral("cmsis.pack"), cmsis},
        {QStringLiteral("f1v23.pack"), f1v23},
        {QStringLiteral("f1v24.pack"), f1v24},
        {QStringLiteral("f1v25.pack"), f1v25},
        {QStringLiteral("orphan.pack"), orphanPack},
    };

    const App::ChipCatalog catalog = App::buildChipCatalog(parsed);

    // CMSIS 被过滤；三个 F1 pack 都算芯片包
    QCOMPARE(catalog.chipPackCount, 4);
    QCOMPARE(catalog.filteredPacks, QStringList{QStringLiteral("ARM.CMSIS")});

    // 系列按 label 排序（QString 逐码元）：'T'(0x54) < 'o'(0x6F)
    QCOMPARE(catalog.series.size(), 2);
    QCOMPARE(catalog.series.at(0).label, QStringLiteral("STMicroelectronics · STM32F1 Series"));
    QCOMPARE(catalog.series.at(1).label, QStringLiteral("SomeVendor · (无系列)"));

    // F1 系列内按名字排序，且 STM32F103ZE 留带头文件的 2.4.0 描述（2.5.0
    // 无头不顶掉）、packVersion 不回退
    const QVector<App::ChipEntry> &f1 = catalog.series.at(0).entries;
    QCOMPARE(f1.size(), 2);
    QCOMPARE(f1.at(0).device.name, QStringLiteral("STM32F101RG"));
    QCOMPARE(f1.at(1).device.name, QStringLiteral("STM32F103ZE"));
    QCOMPARE(f1.at(1).device.compileHeader, QStringLiteral("stm32f1xx.h"));
    QCOMPARE(f1.at(1).packVersion, QStringLiteral("2.4.0"));
    QCOMPARE(f1.at(1).packPath, QStringLiteral("f1v24.pack"));

    QCOMPARE(catalog.deviceCount(), 3);
}

// ── v2.56 M70-③：OTA 槽判定 ──────────────────────────────────────────────────────

void TestUseCases::otaParsesGeneratedPartitionTable()
{
    // 生成物 src/partitions.c 的固定格式（project_renderer 渲染出来的样子）
    const QString src = QStringLiteral(
        "const mcupack_partition_t mcupack_partition_table[] = {\n"
        "    { MCUPACK_PARTITION_MAGIC, \"BOOT\", MCUPACK_PARTITION_KIND_BOOT, 0x08000000u, 0x4000u },\n"
        "    { MCUPACK_PARTITION_MAGIC, \"OTA_A\", MCUPACK_PARTITION_KIND_APP, 0x08004000u, 0x3C000u },\n"
        "    { MCUPACK_PARTITION_MAGIC, \"OTA_B\", MCUPACK_PARTITION_KIND_APP, 0x08040000u, 0x3C000u },\n"
        "    { MCUPACK_PARTITION_MAGIC, \"PARAM\", MCUPACK_PARTITION_KIND_PARAM, 0x0807C000u, 0x4000u },\n"
        "};\n");
    QString error;
    const QVector<App::OtaPartition> parts = App::parseGeneratedPartitionTable(src, &error);
    QCOMPARE(parts.size(), 4);
    QCOMPARE(parts[0].name, QStringLiteral("BOOT"));
    QCOMPARE(parts[0].kind, App::OtaPartitionKindBoot);
    QCOMPARE(parts[1].name, QStringLiteral("OTA_A"));
    QCOMPARE(parts[1].kind, App::OtaPartitionKindApp);
    QCOMPARE(parts[1].start, quint32(0x08004000));
    QCOMPARE(parts[1].size, quint32(0x3C000));
    QCOMPARE(parts[3].kind, App::OtaPartitionKindParam);
    QVERIFY(error.isEmpty());

    // 认不出格式：报人话（用户手改过/选错目录）
    QString error2;
    QVERIFY(App::parseGeneratedPartitionTable(QStringLiteral("int main(){}"), &error2).isEmpty());
    QVERIFY(!error2.isEmpty());
}

void TestUseCases::otaResolvesSlotsByRuntimeTable()
{
    using App::OtaPartition;
    QVector<App::OtaPartition> parts{
        {QStringLiteral("BOOT"), App::OtaPartitionKindBoot, 0x08000000u, 0x4000u},
        {QStringLiteral("OTA_A"), App::OtaPartitionKindApp, 0x08004000u, 0x3C000u},
        {QStringLiteral("OTA_B"), App::OtaPartitionKindApp, 0x08040000u, 0x3C000u},
        {QStringLiteral("PARAM"), App::OtaPartitionKindParam, 0x0807C000u, 0x4000u}};

    // 无表（全空）：回落第一个 App 活动、第二个备用，写槽 0、seq=1
    {
        QString error;
        const auto plan = App::resolveOtaSlots(parts, QStringLiteral("STM32F103ZET6"),
                                               QByteArray(), QByteArray(), &error);
        QVERIFY(plan.has_value());
        QCOMPARE(plan->activeName, QStringLiteral("OTA_A"));
        QCOMPARE(plan->backupName, QStringLiteral("OTA_B"));
        QCOMPARE(plan->backupBase, quint32(0x08040000));
        QCOMPARE(plan->writeSlot, 0);
        QCOMPARE(plan->writeAddress, quint32(0x0807C000));
        QCOMPARE(plan->nextSeq, 1u);
        QVERIFY(!plan->fromTable);
    }
    // 表有效（槽 1 更新、active=OTA_A）：备用 OTA_B、写最旧槽（槽 0）、seq+1
    {
        QString error;
        const QByteArray rec0 = Domain::assembleRtRecord(4u, QStringLiteral("OTA_B"));
        const QByteArray rec1 = Domain::assembleRtRecord(5u, QStringLiteral("OTA_A"));
        const auto plan = App::resolveOtaSlots(parts, QStringLiteral("STM32F103ZET6"),
                                               rec0, rec1, &error);
        QVERIFY(plan.has_value());
        QCOMPARE(plan->activeName, QStringLiteral("OTA_A"));
        QCOMPARE(plan->backupName, QStringLiteral("OTA_B"));
        QCOMPARE(plan->writeSlot, 0);
        QCOMPARE(plan->writeAddress, quint32(0x0807C000));
        QCOMPARE(plan->nextSeq, 6u);
        QVERIFY(plan->fromTable);
    }
    // 表有效（槽 0 更新、active=OTA_B）：备用 OTA_A、写槽 1
    {
        QString error;
        const QByteArray rec0 = Domain::assembleRtRecord(6u, QStringLiteral("OTA_B"));
        const QByteArray rec1 = Domain::assembleRtRecord(5u, QStringLiteral("OTA_A"));
        const auto plan = App::resolveOtaSlots(parts, QStringLiteral("STM32F103ZET6"),
                                               rec0, rec1, &error);
        QVERIFY(plan.has_value());
        QCOMPARE(plan->activeName, QStringLiteral("OTA_B"));
        QCOMPARE(plan->backupName, QStringLiteral("OTA_A"));
        QCOMPARE(plan->writeSlot, 1);
        QCOMPARE(plan->writeAddress, quint32(0x0807C800));   // 0x0807C000 + 2048
        QCOMPARE(plan->nextSeq, 7u);
    }
    // 表里 active 名认不出（被改过）：回落第一个 App，防呆不报错
    {
        QString error;
        const QByteArray rec = Domain::assembleRtRecord(9u, QStringLiteral("GHOST"));
        const auto plan = App::resolveOtaSlots(parts, QStringLiteral("STM32F103ZET6"),
                                               rec, QByteArray(), &error);
        QVERIFY(plan.has_value());
        QCOMPARE(plan->activeName, QStringLiteral("OTA_A"));
    }
    // 单 App：人话拒绝
    {
        QVector<App::OtaPartition> single = parts.mid(0, 2);
        single.append(parts[3]);
        QString error;
        QVERIFY(!App::resolveOtaSlots(single, QStringLiteral("STM32F103ZET6"),
                                      QByteArray(), QByteArray(), &error).has_value());
        QVERIFY(error.contains(QStringLiteral("未启用双分区")));
    }
    // 无参数区：人话拒绝
    {
        QVector<App::OtaPartition> noParam{parts[0], parts[1], parts[2]};
        QString error;
        QVERIFY(!App::resolveOtaSlots(noParam, QStringLiteral("STM32F103ZET6"),
                                      QByteArray(), QByteArray(), &error).has_value());
        QVERIFY(error.contains(QStringLiteral("参数分区")));
    }
}

#include "test_usecases.moc"

QTEST_GUILESS_MAIN(TestUseCases)
