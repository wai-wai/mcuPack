// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 用例层（v2.30）。
//
// 这一组存在的意义：以前 create_project / scan_devices / run_selfcheck 的编排
// 长在 UI 和线程壳里，只能靠点向导、点菜单来验。现在它们是一组同步函数，
// 可以脱机断言 —— 这是"把编排从 UI 里拉出来"的可验证回报，不是目录搬家。

#include "repo_root.h"
#include "use_cases/create_project.h"
#include "use_cases/chip_catalog.h"
#include "use_cases/adjust_partitions.h"
#include "use_cases/ota_slots.h"
#include "use_cases/render_project.h"
#include "use_cases/run_selfcheck.h"
#include "diagnostic_bundle.h"
#include "pack_report.h"
#include "project_renderer.h"
#include "project_layout_record.h"
#include "rt_table.h"
#include "use_cases/scan_devices.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QThread>
#include <QtCore/private/qzipreader_p.h>
#include <QtTest>

using namespace McuPack;

namespace {


QString miniPack()
{
    const QString env = qEnvironmentVariable("MCUPACK_F1_PACK");
    if (!env.isEmpty())
        return QDir::fromNativeSeparators(env);
    return mcupackRepoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack");
}

QString packsDir()
{
    return mcupackRepoRoot() + QStringLiteral("/tests/data/packs");
}

// v2.128：打断短路测试的载具。在 worker 自己的 run 里置打断标志——打断标志
// 只能置不能清（Qt 无 clearInterruption），用一次性线程天然隔离，主测试线程
// 的标志永远干净。outcome 在 finished 后读（线程收尾 → 主线程读，happens-before）。
class InterruptedScanThread : public QThread
{
public:
    QStringList roots;
    App::PackScanOutcome outcome;
    void run() override
    {
        QThread::currentThread()->requestInterruption();
        outcome = App::scanDevicePacks(roots);
    }
};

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
    void scanInterruptedShortCircuits();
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
    void adjustPartitionsReadsFactsAndComputesFiles();
    void adjustPartitionsSyncsLayoutWhenOnlyGeometryChanges();
    void adjustPartitionsRejectsStructureAndBadGeometry();
    void adjustPartitionsRewritesCMakeWhenTargetsChange();
    // L4 回归（stm321038888）：调整新增参数区必须补运行期表实现件 + CMakeLists 引用
    void adjustPartitionsAddsRtSourcesWhenParamAdded();
    void adjustPartitionsDeletesPartitionsAndCleansUp();
    // M51（v2.165）：旧生成物 PRIVATE 块里的 include/vendor 迁进 SYSTEM 块
    void adjustPartitionsMigratesVendorIncludeToSystemBlock();
    // M8 诊断包
    void diagnosticBundleZipsFilesWithManifest();
    void diagnosticBundleRejectsUnsafePaths();
    void diagnosticSnapshotRedactsSensitiveKeys();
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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tests/data/cmsis/Include");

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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tests/data/cmsis/Include");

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
    req.gccDir = mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3");
    req.toolchainFile = mcupackRepoRoot() + QStringLiteral("/cmake/arm-none-eabi.cmake");
    req.cmsisIncludeDir = mcupackRepoRoot() + QStringLiteral("/tests/data/cmsis/Include");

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

void TestUseCases::scanInterruptedShortCircuits()
{
    // v2.128：worker 线程打断时用例层要快速短路，不进定位器重扫。
    // 打断标志只能置不能清（Qt 无 clearInterruption），所以用一次性
    // worker 线程在自身 run 里置打断，主测试线程不受污染。
    InterruptedScanThread t;
    t.roots = {packsDir()};
    t.start();
    QVERIFY(t.wait());

    QVERIFY(t.outcome.packs.isEmpty());
    QVERIFY(t.outcome.rootErrors.isEmpty());   // 短路路径不产生伪错误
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

    // v2.168（M39，§6.6.27）：落败来源完整保留进 alternatives——依遍历序
    // （先 2.3.0 被 2.4.0 顶掉降级，后 2.5.0 无头落败追加），描述不丢
    const App::ChipEntry &ze = f1.at(1);
    QCOMPARE(ze.alternatives.size(), 2);
    QCOMPARE(ze.alternatives.at(0).packVersion, QStringLiteral("2.3.0"));
    QCOMPARE(ze.alternatives.at(0).packPath, QStringLiteral("f1v23.pack"));
    QVERIFY(ze.alternatives.at(0).device.compileHeader.isEmpty());
    QCOMPARE(ze.alternatives.at(1).packVersion, QStringLiteral("2.5.0"));
    QCOMPARE(ze.alternatives.at(1).packPath, QStringLiteral("f1v25.pack"));
    QVERIFY(ze.alternatives.at(1).device.compileHeader.isEmpty());
    // 备选来源不再嵌套备选（一层扁平）
    QVERIFY(ze.alternatives.at(0).alternatives.isEmpty());

    // 单来源器件（STM32F101RG）无备选
    QVERIFY(f1.at(0).alternatives.isEmpty());

    // 来源标签纯函数：胜者在前 + alternatives 依序（向导事实卡下拉同源）
    const QStringList labels = App::chipSourceLabels(ze);
    QCOMPARE(labels.size(), 3);
    QCOMPARE(labels.at(0), QStringLiteral("Keil.STM32F1xx_DFP 2.4.0"));
    QCOMPARE(labels.at(1), QStringLiteral("Keil.STM32F1xx_DFP 2.3.0"));
    QCOMPARE(labels.at(2), QStringLiteral("Keil.STM32F1xx_DFP 2.5.0"));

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

    // F11-3：超出 32 位的地址/容量不能静默归零成 0，整表拒绝
    const QString overflow = QStringLiteral(
        "const mcupack_partition_t mcupack_partition_table[] = {\n"
        "    { MCUPACK_PARTITION_MAGIC, \"BAD\", MCUPACK_PARTITION_KIND_APP, 0x100000000u, 0x1000u },\n"
        "};\n");
    QString error3;
    QVERIFY(App::parseGeneratedPartitionTable(overflow, &error3).isEmpty());
    QVERIFY(error3.contains(QStringLiteral("超出 32 位")));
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
    // F11-3：参数区容量不足以容纳双槽 / 基址为 0 → 人话拒绝，不给 0 地址计划
    {
        QVector<App::OtaPartition> tiny = parts;
        tiny[3].size = 16;
        QString error;
        QVERIFY(!App::resolveOtaSlots(tiny, QStringLiteral("STM32F103ZET6"),
                                      QByteArray(), QByteArray(), &error).has_value());
        QVERIFY(error.contains(QStringLiteral("参数分区")));
    }
    {
        QVector<App::OtaPartition> zeroBase = parts;
        zeroBase[3].start = 0;
        QString error;
        QVERIFY(!App::resolveOtaSlots(zeroBase, QStringLiteral("STM32F103ZET6"),
                                      QByteArray(), QByteArray(), &error).has_value());
        QVERIFY(error.contains(QStringLiteral("参数分区")));
    }
    // F11-3：App 分区几何无效（0 基址）→ 拒绝
    {
        QVector<App::OtaPartition> badApp = parts;
        badApp[1].start = 0;
        QString error;
        QVERIFY(!App::resolveOtaSlots(badApp, QStringLiteral("STM32F103ZET6"),
                                      QByteArray(), QByteArray(), &error).has_value());
        QVERIFY(error.contains(QStringLiteral("几何无效")));
    }
}

// ── v2.61 ⑦：调整分区（已有工程改几何，只重写生成物） ─────────────────────────────

namespace {

// 造一个最小 McuPack 工程：mcu_project.json + 分区生成物（+ 可选 ld/boot.ld）
// 现状布局固定 4 分区：BOOT/OTA_A/OTA_B/PARAM（F103ZE 512K）
void makeProjectTree(const QString &root, bool multiTarget, QVector<App::OtaPartition> *out)
{
    const QString packPath = miniPack();
    QDir().mkpath(root + QStringLiteral("/mcupack"));
    QDir().mkpath(root + QStringLiteral("/src"));
    QDir().mkpath(root + QStringLiteral("/ld"));
    {
        QFile f(root + QStringLiteral("/mcupack/mcu_project.json"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(QStringLiteral(R"({
  "schema": "mcupack/1",
  "projectName": "adjtest",
  "device": { "name": "STM32F103ZE", "pack": "Keil.STM32F1xx_DFP", "packPath": "%1", "svd": "" },
  "link": { "script": "ld/adjtest.ld", "stackSize": 1024, "heapSize": 512,
            "ramSizeOverride": 0, "useRam2": false }
})").arg(packPath).toUtf8());
    }
    {
        QFile f(root + QStringLiteral("/src/partitions.c"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(QStringLiteral(
            "const mcupack_partition_t mcupack_partition_table[] = {\n"
            "    { MCUPACK_PARTITION_MAGIC, \"BOOT\", MCUPACK_PARTITION_KIND_BOOT, 0x08000000u, 0x4000u },\n"
            "    { MCUPACK_PARTITION_MAGIC, \"OTA_A\", MCUPACK_PARTITION_KIND_APP, 0x08004000u, 0x3C000u },\n"
            "    { MCUPACK_PARTITION_MAGIC, \"OTA_B\", MCUPACK_PARTITION_KIND_APP, 0x08040000u, 0x3C000u },\n"
            "    { MCUPACK_PARTITION_MAGIC, \"PARAM\", MCUPACK_PARTITION_KIND_PARAM, 0x0807C000u, 0x4000u },\n"
            "};\n").toUtf8());
    }
    {
        QFile f(root + QStringLiteral("/src/partitions.h"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("#define MCUPACK_ACTIVE_IMAGE_OTA_A 1\n");
    }
    // 布局带参数区（M68-③）：真实生成物必带运行期表实现件，adjust 的
    // 「缺件才补」以它们存在为前提
    for (const QString &name : {QStringLiteral("src/partition_store.c"),
                                QStringLiteral("src/partition_flash_f1.c")}) {
        QFile f(root + QLatin1Char('/') + name);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("/* fake rt table implementation */\n");
    }
    // D20：adjust 现在要求 CMakeLists.txt 存在（读失败 fail-safe 拦停）——
    // 夹具补一份与真实生成物同形状的最小件：RWX 静音段（避免触发 v2.72
    // 兜底补丁改变 files.size）、rt 源挂载（避免触发 cmakeMissingRt），
    // 多 target 块供重渲染抽上下文
    {
        QFile f(root + QStringLiteral("/CMakeLists.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(QStringLiteral(
            "cmake_minimum_required(VERSION 3.20)\n"
            "project(adjtest C)\n"
            "set(CMAKE_EXE_LINKER_FLAGS \"${CMAKE_EXE_LINKER_FLAGS} "
            "-Wl,--no-warn-rwx-segments\")\n"
            "foreach(t boot app_a app_b app_c)\n"
            "    target_compile_definitions(${t} PRIVATE BOOTLOADER=1)\n"
            "    target_include_directories(${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)\n"
            "endforeach()\n"
            "add_executable(boot\n"
            "    src/boot/main.c\n"
            "    src/partitions.c\n"
            "    src/partition_store.c\n"
            "    src/partition_flash_f1.c\n"
            ")\n"
            "add_executable(app_a\n"
            "    src/app/main.c\n"
            "    src/partitions.c\n"
            "    src/partition_store.c\n"
            "    src/partition_flash_f1.c\n"
            ")\n"
            "add_executable(app_b\n"
            "    src/app/main.c\n"
            "    src/partitions.c\n"
            "    src/partition_store.c\n"
            "    src/partition_flash_f1.c\n"
            ")\n"
            "add_executable(app_c\n"
            "    src/app/main.c\n"
            "    src/partitions.c\n"
            "    src/partition_store.c\n"
            "    src/partition_flash_f1.c\n"
            ")\n").toUtf8());
    }
    if (multiTarget) {
        QFile f(root + QStringLiteral("/ld/boot.ld"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("/* fake boot ld */\n");
    }
    *out = {{QStringLiteral("BOOT"), App::OtaPartitionKindBoot, 0x08000000u, 0x4000u},
            {QStringLiteral("OTA_A"), App::OtaPartitionKindApp, 0x08004000u, 0x3C000u},
            {QStringLiteral("OTA_B"), App::OtaPartitionKindApp, 0x08040000u, 0x3C000u},
            {QStringLiteral("PARAM"), App::OtaPartitionKindParam, 0x0807C000u, 0x4000u}};
}

// 新几何：BOOT 32K、OTA_A 224K、OTA_B 240K、PARAM 16K（总量不变，512 对齐不重叠）
QVector<App::OtaPartition> resizedParts(const QVector<App::OtaPartition> &old)
{
    QVector<App::OtaPartition> next = old;
    next[0].size = 0x8000u;
    next[1].start = 0x08008000u;
    next[1].size = 0x38000u;
    return next;
}

} // namespace

void TestUseCases::adjustPartitionsReadsFactsAndComputesFiles()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString dir = root.path();

    // 单 target：facts 还原现状（布局 + 启动镜像 + 多 target 判定）
    QVector<App::OtaPartition> parts;
    makeProjectTree(dir, false, &parts);
    const App::AdjustPartitionsFacts facts = App::readAdjustPartitionsFacts(dir);
    QVERIFY(facts.ok);
    QVERIFY(!facts.multiTarget);
    QCOMPARE(facts.activeImage, QStringLiteral("OTA_A"));
    QCOMPARE(facts.partitions.size(), 4);
    QCOMPARE(facts.project.stackSize, quint32(1024));
    QCOMPARE(facts.project.ldScript, QStringLiteral("ld/adjtest.ld"));

    // compute：单 target 重写三件（ld 沿用 link.script 名 + partitions.h/.c），
    // 内容随新几何变，用户代码路径不进清单
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(miniPack());
    const Domain::DeviceDescriptor *device = dev.index.find(QStringLiteral("STM32F103ZE"));
    QVERIFY(device != nullptr);
    QString error;
    const auto plan = App::computeAdjustPartitionsFiles(dir, facts, *device,
                                                        resizedParts(parts), &error);
    QVERIFY(plan.has_value());
    QCOMPARE(plan->files.size(), 3);
    QCOMPARE(plan->files[0].relativePath, QStringLiteral("ld/adjtest.ld"));
    QCOMPARE(plan->files[1].relativePath, QStringLiteral("src/partitions.h"));
    QCOMPARE(plan->files[2].relativePath, QStringLiteral("src/partitions.c"));
    QVERIFY(plan->files[0].text.contains(QStringLiteral("__BOOT_SIZE = 0x00008000")));
    QVERIFY(plan->files[0].text.contains(QStringLiteral("__OTA_A_BASE = 0x08008000")));
    QVERIFY(plan->files[1].text.contains(QStringLiteral("MCUPACK_REGION_BOOT_SIZE 0x00008000")));
    QVERIFY(plan->files[1].text.contains(QStringLiteral("MCUPACK_ACTIVE_IMAGE_OTA_A 1")));
    QVERIFY(error.isEmpty());

    // 多 target：补 ld/boot.ld 即切形态——重写五件，锚点各指各的分区
    {
        QFile f(dir + QStringLiteral("/ld/boot.ld"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("/* fake boot ld */\n");
    }
    const App::AdjustPartitionsFacts multi = App::readAdjustPartitionsFacts(dir);
    QVERIFY(multi.ok);
    QVERIFY(multi.multiTarget);
    const auto multiPlan = App::computeAdjustPartitionsFiles(dir, multi, *device,
                                                             resizedParts(parts), &error);
    QVERIFY(multiPlan.has_value());
    // F11-2：多 target 下 JSON 独立同步（link.script 由 adjtest.ld → boot.ld），
    // 不再只在 target 集变化时才写，故清单从 5 件变 6 件
    QCOMPARE(multiPlan->files.size(), 6);
    int jsonAt = -1;
    for (int i = 0; i < multiPlan->files.size(); ++i) {
        if (multiPlan->files.at(i).relativePath == QLatin1String("mcupack/mcu_project.json"))
            jsonAt = i;
    }
    QVERIFY(jsonAt >= 0);
    QVERIFY(multiPlan->files.at(jsonAt).text.contains(QStringLiteral("ld/boot.ld")));
    QCOMPARE(multiPlan->files[0].relativePath, QStringLiteral("ld/boot.ld"));
    QCOMPARE(multiPlan->files[1].relativePath, QStringLiteral("ld/app_a.ld"));
    QCOMPARE(multiPlan->files[2].relativePath, QStringLiteral("ld/app_b.ld"));
    QVERIFY(multiPlan->files[0].text.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __BOOT_BASE")));
    QVERIFY(multiPlan->files[1].text.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __OTA_A_BASE")));
    QVERIFY(multiPlan->files[2].text.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __OTA_B_BASE")));

    // apply：落盘后文件真的变（BOOT 尺寸 0x4000 → 0x8000）
    QVERIFY(App::applyAdjustPartitions(dir, multiPlan->files, &error));
    QFile written(dir + QStringLiteral("/src/partitions.h"));
    QVERIFY(written.open(QIODevice::ReadOnly));
    const QString h = QString::fromUtf8(written.readAll());
    written.close();   // Windows 下开着不关，第二次 apply 备份会报占用
    QVERIFY(h.contains(QStringLiteral("MCUPACK_REGION_BOOT_SIZE 0x00008000")));

}

// M51（v2.165）：旧生成物（无 SYSTEM 块）的 include/vendor 混在 PRIVATE 块里，
// 分区调整重渲染时按固定名迁进 SYSTEM 分类；用户目录不陪跑。
// CMakeLists 只在 target 集变化时重写，所以走 adjustPartitionsRewritesCMakeWhenTargetsChange
// 同款「先落真实形状多 target CMakeLists → 新布局加 BOOT2」的路径。
void TestUseCases::adjustPartitionsMigratesVendorIncludeToSystemBlock()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString dir = root.path();
    QVector<App::OtaPartition> parts;
    makeProjectTree(dir, true, &parts);

    // 先落一份「旧版生成物形状」的多 target CMakeLists：include/vendor 与
    // 用户目录同在 PRIVATE 块（v2.164 及更早的渲染器行为）
    Domain::PartitionLayout base;
    base.activeImage = QStringLiteral("OTA_A");
    for (const auto &p : parts) {
        Domain::MemoryPartition mp;
        mp.name = p.name;
        mp.kind = p.kind == App::OtaPartitionKindBoot
                      ? Domain::PartitionKind::Boot
                      : p.kind == App::OtaPartitionKindParam ? Domain::PartitionKind::Param
                                                             : Domain::PartitionKind::App;
        mp.start = p.start;
        mp.size = p.size;
        base.partitions << mp;
    }
    const QVector<App::ProjectRenderer::MultiTargetSpec> baseSpecs =
        App::ProjectRenderer::multiTargetSpecs(base);
    const QString cmakeLists = App::ProjectRenderer::cmakeListsMultiTargetSource(
        QStringLiteral("adjtest"), QStringList{QStringLiteral("MCU_DEF=1")},
        QStringList{QStringLiteral("src"), QStringLiteral("include/vendor")},
        QStringList{QStringLiteral("src/partitions.c"), QStringLiteral("src/partition_store.c"),
                    QStringLiteral("src/partition_flash_f1.c")},
        QStringList{QStringLiteral("src/vendor.c")}, baseSpecs, false, QString());
    QVERIFY(!cmakeLists.isEmpty());
    {
        QFile f(dir + QStringLiteral("/CMakeLists.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(cmakeLists.toUtf8());
    }

    // 新布局：OTA_B 缩 16K 让位，新增 BOOT2（boot）→ target 集变化 → 重渲染
    QVector<App::OtaPartition> next = parts;
    next[2].size = 0x38000u;
    next.append({QStringLiteral("BOOT2"), App::OtaPartitionKindBoot,
                 0x08078000u, 0x4000u});

    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(miniPack());
    const Domain::DeviceDescriptor *device = dev.index.find(QStringLiteral("STM32F103ZE"));
    QVERIFY(device != nullptr);
    QString error;
    const auto plan = App::computeAdjustPartitionsFiles(dir,
        App::readAdjustPartitionsFacts(dir), *device, next, &error);
    QVERIFY2(plan.has_value(), qPrintable(error));

    QString cmake;
    for (const auto &file : plan->files) {
        if (file.relativePath == QLatin1String("CMakeLists.txt"))
            cmake = file.text;
    }
    QVERIFY2(!cmake.isEmpty(), "target 集变化必须重渲染 CMakeLists.txt");

    // 块内断言：SYSTEM 块含 include/vendor，PRIVATE 块不含；用户目录不陪跑
    // 块闭合行允许缩进（多 target 模板是 `    )`），按「trim 后 == ")"」找
    const auto blockText = [&cmake](const QString &head) {
        const int at = cmake.indexOf(head);
        if (at < 0)
            return QString();
        const QStringList lines = cmake.mid(at).split(QLatin1Char('\n'));
        QString block;
        for (int i = 1; i < lines.size(); ++i) {
            if (lines.at(i).trimmed() == QLatin1String(")"))
                break;
            block += lines.at(i) + QLatin1Char('\n');
        }
        return block;
    };
    const QString vendorDir = QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/include/vendor");
    const QString systemBlock = blockText(
        QStringLiteral("target_include_directories(${t} SYSTEM PRIVATE"));
    QVERIFY(!systemBlock.isEmpty());
    QVERIFY(systemBlock.contains(vendorDir));
    const QString plainBlock = blockText(
        QStringLiteral("target_include_directories(${t} PRIVATE"));
    QVERIFY(!plainBlock.isEmpty());
    QVERIFY(!plainBlock.contains(QStringLiteral("include/vendor")));
    QVERIFY(plainBlock.contains(QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/src")));
}

void TestUseCases::adjustPartitionsSyncsLayoutWhenOnlyGeometryChanges()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString dir = root.path();
    QVector<App::OtaPartition> parts;
    makeProjectTree(dir, true, &parts);   // 多 target：ld/boot.ld 存在，target 集不变

    const auto layoutOf = [](const QVector<App::OtaPartition> &ps) {
        Domain::PartitionLayout l;
        l.activeImage = QStringLiteral("OTA_A");
        for (const App::OtaPartition &p : ps) {
            Domain::MemoryPartition mp;
            mp.name = p.name;
            mp.kind = p.kind == App::OtaPartitionKindBoot  ? Domain::PartitionKind::Boot
                    : p.kind == App::OtaPartitionKindParam ? Domain::PartitionKind::Param
                                                           : Domain::PartitionKind::App;
            mp.start = p.start;
            mp.size = p.size;
            l.partitions.append(mp);
        }
        return l;
    };

    // 模拟升级流程写过的工程：JSON 带 layout 段，几何 = 现状
    const QString jsonPath = dir + QStringLiteral("/mcupack/mcu_project.json");
    QFile jf(jsonPath);
    QVERIFY(jf.open(QIODevice::ReadOnly));
    QJsonDocument jd = QJsonDocument::fromJson(jf.readAll());
    jf.close();
    QJsonObject jobj = jd.object();
    jobj.insert(QStringLiteral("layout"), App::layoutSectionToJson(layoutOf(parts), true));
    QJsonObject linkObj = jobj.value(QStringLiteral("link")).toObject();
    linkObj.insert(QStringLiteral("script"), QStringLiteral("ld/boot.ld"));
    jobj.insert(QStringLiteral("link"), linkObj);
    jd.setObject(jobj);
    QVERIFY(jf.open(QIODevice::WriteOnly | QIODevice::Text));
    jf.write(jd.toJson());
    jf.close();

    const App::AdjustPartitionsFacts facts = App::readAdjustPartitionsFacts(dir);
    QVERIFY(facts.ok);
    QVERIFY(facts.multiTarget);
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(miniPack());
    const Domain::DeviceDescriptor *device = dev.index.find(QStringLiteral("STM32F103ZE"));
    QVERIFY(device != nullptr);

    QString error;
    const auto changed = App::computeAdjustPartitionsFiles(dir, facts, *device,
                                                           resizedParts(parts), &error);
    QVERIFY(changed.has_value());
    int jsonIdx = -1;
    for (int i = 0; i < changed->files.size(); ++i) {
        if (changed->files.at(i).relativePath == QLatin1String("mcupack/mcu_project.json"))
            jsonIdx = i;
    }
    QVERIFY2(jsonIdx >= 0, "F11-2：只改几何也必须同步 JSON 的 layout 段");
    const QJsonObject written = QJsonDocument::fromJson(
        changed->files.at(jsonIdx).text.toUtf8()).object();
    const App::LayoutRecordResult rec = App::readLayoutSection(written);
    QVERIFY(rec.ok);
    QVERIFY(rec.record.present);
    QCOMPARE(rec.record.partitions.size(), parts.size());
    QCOMPARE(rec.record.partitions.at(0).size, quint32(0x8000));
    QCOMPARE(rec.record.partitions.at(1).start, quint32(0x08008000));
    QCOMPARE(written.value(QStringLiteral("link")).toObject()
                 .value(QStringLiteral("script")).toString(),
             QStringLiteral("ld/boot.ld"));

    // 几何没变 → 整份 JSON 不写，保持 v2.134「内容一致就不 touch」口径
    const auto same = App::computeAdjustPartitionsFiles(dir, facts, *device, parts, &error);
    QVERIFY(same.has_value());
    for (const Infra::TextFile &f : same->files)
        QVERIFY2(f.relativePath != QLatin1String("mcupack/mcu_project.json"),
                 "F11-2：无变化时不该无谓重写 JSON");
}

void TestUseCases::adjustPartitionsRejectsStructureAndBadGeometry()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString dir = root.path();
    QVector<App::OtaPartition> parts;
    makeProjectTree(dir, false, &parts);
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(miniPack());
    const Domain::DeviceDescriptor *device = dev.index.find(QStringLiteral("STM32F103ZE"));
    QVERIFY(device != nullptr);
    const App::AdjustPartitionsFacts facts = App::readAdjustPartitionsFacts(dir);
    QVERIFY(facts.ok);

    // 类型变了 → 人话拒绝（v2.67：类型仍锁死；删除/改名（= 删+增）已随
    // 删除开放放行，见 adjustPartitionsDeletesPartitionsAndCleansUp）
    QString error;
    QVector<App::OtaPartition> retyped = parts;
    retyped[1].kind = App::OtaPartitionKindBoot;
    QVERIFY(!App::computeAdjustPartitionsFiles(dir, facts, *device, retyped, &error).has_value());
    QVERIFY(error.contains(QStringLiteral("类型")));

    // 删空 BOOT/App → 删除守卫拦（多 target 产物链的最小形态）
    QVector<App::OtaPartition> noBoot;
    noBoot << parts.mid(1);
    QVERIFY(!App::computeAdjustPartitionsFiles(dir, facts, *device, noBoot,
                                               &error).has_value());
    QVERIFY(error.contains(QStringLiteral("至少要保留")));

    // 几何非法（OTA_A 起始撞进 BOOT）→ 校验器拦
    QVector<App::OtaPartition> overlapped = parts;
    overlapped[1].start = 0x08001000u;
    QVERIFY(!App::computeAdjustPartitionsFiles(dir, facts, *device, overlapped,
                                               &error).has_value());
    QVERIFY(error.contains(QStringLiteral("不合法")));

    // 非 McuPack 工程 → facts 人话
    QTemporaryDir empty;
    const App::AdjustPartitionsFacts none = App::readAdjustPartitionsFacts(empty.path());
    QVERIFY(!none.ok);
    QVERIFY(none.error.contains(QStringLiteral("McuPack")));
}

// v2.67 删除开放：删分区放行，产物链跟着收缩——删 PARAM 摘运行期表源（单
// target 定点摘行）、删 App 收 target 集（CMakeLists 重渲染 + 残留 ld 进
// deletes）、删启动镜像分区回落第一个 BOOT
void TestUseCases::adjustPartitionsDeletesPartitionsAndCleansUp()
{
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(miniPack());
    const Domain::DeviceDescriptor *device = dev.index.find(QStringLiteral("STM32F103ZE"));
    QVERIFY(device != nullptr);

    // ---- 单 target：删 PARAM → CMakeLists 定点摘运行期表源行 ----
    QVector<App::OtaPartition> parts;
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString dir = root.path();
        makeProjectTree(dir, false, &parts);
        const QString cmakeText = QStringLiteral(
            "cmake_minimum_required(VERSION 3.20)\n"
            "project(adjtest C)\n"
            "add_executable(${PROJECT_NAME}\n"
            "    src/user/main.c\n"
            "    src/startup.c\n"
            "    src/partitions.c\n"
            "    src/partition_store.c\n"
            "    src/partition_flash_f1.c\n"
            "    ${MCU_USER_SOURCES}\n"
            ")\n");
        {
            QFile f(dir + QStringLiteral("/CMakeLists.txt"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(cmakeText.toUtf8());
        }

        QString error;
        const auto plan = App::computeAdjustPartitionsFiles(
            dir, App::readAdjustPartitionsFacts(dir), *device, parts.mid(0, 3), &error);
        QVERIFY2(plan.has_value(), qPrintable(error));
        QStringList paths;
        for (const auto &f : plan->files)
            paths << f.relativePath;
        const int cmakeIdx = paths.indexOf(QStringLiteral("CMakeLists.txt"));
        QVERIFY2(cmakeIdx >= 0, "删 PARAM 必须定点摘 CMakeLists 的运行期表源行");
        const QString edited = plan->files[cmakeIdx].text;
        QVERIFY(!edited.contains(QStringLiteral("src/partition_store.c")));
        QVERIFY(!edited.contains(QStringLiteral("src/partition_flash_f1.c")));
        QVERIFY(edited.contains(QStringLiteral("    src/partitions.c\r\n"
                                               "    ${MCU_USER_SOURCES}")));
        QVERIFY(!plan->files.isEmpty());
        // partitions.h 不再定义 rt 宏（partitionsHeader 按布局渲染）
        const int hIdx = paths.indexOf(QStringLiteral("src/partitions.h"));
        QVERIFY(hIdx >= 0);
        QVERIFY(!plan->files[hIdx].text.contains(QStringLiteral("MCUPACK_RT_BASE")));
        // v2.72 存量迁移：RWX 静音段兜底（该夹具 CMakeLists 没有自愈段，
        // 锚点退回 project( 行）+ 盘上 rt 死文件扫除
        QVERIFY(edited.contains(QStringLiteral("--no-warn-rwx-segments")));
        QCOMPARE(plan->deletes.size(), 2);
        QVERIFY(plan->deletes.contains(QStringLiteral("src/partition_store.c")));
        QVERIFY(plan->deletes.contains(QStringLiteral("src/partition_flash_f1.c")));
        QVERIFY(App::applyAdjustPartitions(dir, plan->files, &error, plan->deletes));
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/src/partition_store.c")));
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/src/partition_flash_f1.c")));
        QVERIFY(error.isEmpty());
    }

    // ---- 多 target：删 OTA_B → CMakeLists 重渲染收缩 target + ld/app_b.ld 进 deletes ----
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString dir = root.path();
        QVector<App::OtaPartition> multiParts;
        makeProjectTree(dir, true, &multiParts);
        Domain::PartitionLayout base;
        base.activeImage = QStringLiteral("OTA_A");
        for (const auto &p : std::as_const(multiParts)) {
            Domain::MemoryPartition mp;
            mp.name = p.name;
            mp.kind = p.kind == App::OtaPartitionKindBoot
                          ? Domain::PartitionKind::Boot
                          : p.kind == App::OtaPartitionKindParam ? Domain::PartitionKind::Param
                                                                 : Domain::PartitionKind::App;
            mp.start = p.start;
            mp.size = p.size;
            base.partitions << mp;
        }
        const QVector<App::ProjectRenderer::MultiTargetSpec> baseSpecs =
            App::ProjectRenderer::multiTargetSpecs(base);
        QVERIFY(baseSpecs.size() == 3);
        // 现状三 target 的 ld 都在盘上（makeProjectTree 只造 boot.ld，
        // 残留 app_b.ld 的删除行为是本用例的验证点之一）；再放一个生成器
        // 命名形态的孤儿 ld（app_c.ld，target 不存在）和一个用户自放的
        // custom.ld——前者该被扫除，后者必须保留
        for (const QString &name : {QStringLiteral("ld/app_a.ld"),
                                    QStringLiteral("ld/app_b.ld"),
                                    QStringLiteral("ld/app_c.ld"),
                                    QStringLiteral("ld/custom.ld")}) {
            QFile f(dir + QLatin1Char('/') + name);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("/* fake ld */\n");
        }
        {
            QFile f(dir + QStringLiteral("/CMakeLists.txt"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(App::ProjectRenderer::cmakeListsMultiTargetSource(
                        QStringLiteral("adjtest"), {}, QStringList{QStringLiteral("src")},
                        QStringList{QStringLiteral("src/partitions.c")}, {}, baseSpecs,
                        false, QString())
                        .toUtf8());
        }

        // 删 OTA_B，PARAM 下移贴住 OTA_A 终点（不留缝，几何天然合法）
        QVector<App::OtaPartition> next;
        next << multiParts[0] << multiParts[1] << multiParts[3];
        next[2].start = 0x08040000u;
        QString error;
        const auto plan = App::computeAdjustPartitionsFiles(
            dir, App::readAdjustPartitionsFacts(dir), *device, next, &error);
        QVERIFY2(plan.has_value(), qPrintable(error));
        QStringList paths;
        for (const auto &f : plan->files)
            paths << f.relativePath;
        const int cmakeIdx = paths.indexOf(QStringLiteral("CMakeLists.txt"));
        QVERIFY2(cmakeIdx >= 0, "删 App 收缩 target 集必须重渲染 CMakeLists");
        const QString newCMake = plan->files[cmakeIdx].text;
        QVERIFY(newCMake.contains(QStringLiteral("add_executable(app_a")));
        QVERIFY(!newCMake.contains(QStringLiteral("app_b")));
        QCOMPARE(plan->deletes.size(), 2);
        QVERIFY(plan->deletes.contains(QStringLiteral("ld/app_b.ld")));
        QVERIFY(plan->deletes.contains(QStringLiteral("ld/app_c.ld")));
        QVERIFY(!plan->deletes.contains(QStringLiteral("ld/custom.ld")));
        // ld 清单里不再有 app_b
        QVERIFY(paths.contains(QStringLiteral("ld/app_a.ld")));
        QVERIFY(!paths.contains(QStringLiteral("ld/app_b.ld")));

        QVERIFY(App::applyAdjustPartitions(dir, plan->files, &error, plan->deletes));
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/ld/app_b.ld")));
        QVERIFY(QFileInfo::exists(dir + QStringLiteral("/ld/app_b.ld.adjust-del.bak")));
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/ld/app_c.ld")));
        QVERIFY(QFileInfo::exists(dir + QStringLiteral("/ld/custom.ld")));
    }

    // ---- 删启动镜像分区 → activeImage 回落第一个 BOOT ----
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString dir = root.path();
        QVector<App::OtaPartition> drop;
        makeProjectTree(dir, false, &drop);
        QVector<App::OtaPartition> next;
        next << drop[0] << drop[2] << drop[3];   // 删 OTA_A（当前启动镜像）
        next[1].start = 0x08004000u;             // OTA_B 贴住 BOOT 终点
        QString error;
        const auto plan = App::computeAdjustPartitionsFiles(
            dir, App::readAdjustPartitionsFacts(dir), *device, next, &error);
        QVERIFY2(plan.has_value(), qPrintable(error));
        // D46：循环内嵌 if 断言必须有「命中守卫」——否则 plan 清单缺 partitions.h
        // 时整个断言被跳过、测试静默绿。同文件 :804-805 是正确范式。
        bool foundPartitionsHeader = false;
        for (const auto &f : plan->files) {
            if (f.relativePath == QStringLiteral("src/partitions.h")) {
                foundPartitionsHeader = true;
                QVERIFY2(f.text.contains(QStringLiteral("MCUPACK_ACTIVE_IMAGE_BOOT 1")),
                         "启动镜像被删必须回落第一个 BOOT");
            }
        }
        QVERIFY2(foundPartitionsHeader, "plan 清单必须含 src/partitions.h（否则上面的断言形同虚设）");
    }

    // ---- 自愈段锚点：带自愈块的老 CMakeLists 只缺 RWX 段 → 补在 unset(_mcupack_ts) 后 ----
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString dir = root.path();
        QVector<App::OtaPartition> parts4;
        makeProjectTree(dir, false, &parts4);
        const QString cmakeText = QStringLiteral(
            "cmake_minimum_required(VERSION 3.20)\n"
            "project(adjtest C)\n"
            "\n"
            "# ---- McuPack 构建缓存自愈：剔除指向已不存在文件的 -T 链接参数 ----\n"
            "set(_mcupack_flags \"${CMAKE_EXE_LINKER_FLAGS}\")\n"
            "unset(_mcupack_ts)\n"
            "\n"
            "add_executable(${PROJECT_NAME}\n"
            "    src/user/main.c\n"
            ")\n");
        {
            QFile f(dir + QStringLiteral("/CMakeLists.txt"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(cmakeText.toUtf8());
        }
        QString error;
        const auto plan = App::computeAdjustPartitionsFiles(
            dir, App::readAdjustPartitionsFacts(dir), *device, resizedParts(parts4), &error);
        QVERIFY2(plan.has_value(), qPrintable(error));
        QStringList paths;
        for (const auto &f : plan->files)
            paths << f.relativePath;
        const int cmakeIdx = paths.indexOf(QStringLiteral("CMakeLists.txt"));
        QVERIFY2(cmakeIdx >= 0, "缺 RWX 段的存量 CMakeLists 必须被补丁");
        const QString patched = plan->files[cmakeIdx].text;
        QVERIFY(patched.contains(QStringLiteral("--no-warn-rwx-segments")));
        QVERIFY(patched.contains(QStringLiteral("unset(_mcupack_ts)\r\n"
                                                 "# ---- binutils 2.39+")));
        QVERIFY(plan->deletes.isEmpty());   // 几何调整 + 无残留 → 零删除
        // 已含静音段的（新模板产物）不再重复补
        bool changed = true;
        QVERIFY(App::ProjectRenderer::ensureRwxSilenceInCMake(patched, &changed).isEmpty());
        QVERIFY(!changed);
    }
}

// v2.66 泛化：新增 BOOT 分区 → boot target 改名（boot→boot_a）+ 新目标 boot_b
// → CMakeLists.txt 重渲染 + mcu_project.json 的 link.script 同步
void TestUseCases::adjustPartitionsRewritesCMakeWhenTargetsChange()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString dir = root.path();
    QVector<App::OtaPartition> parts;
    makeProjectTree(dir, true, &parts);
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(miniPack());
    const Domain::DeviceDescriptor *device = dev.index.find(QStringLiteral("STM32F103ZE"));
    QVERIFY(device != nullptr);

    // 先落一份真实形状的多 target CMakeLists（重渲染的输入必须像生成物）
    Domain::PartitionLayout base;
    base.activeImage = QStringLiteral("OTA_A");
    for (const auto &p : parts) {
        Domain::MemoryPartition mp;
        mp.name = p.name;
        mp.kind = p.kind == App::OtaPartitionKindBoot
                      ? Domain::PartitionKind::Boot
                      : p.kind == App::OtaPartitionKindParam ? Domain::PartitionKind::Param
                                                             : Domain::PartitionKind::App;
        mp.start = p.start;
        mp.size = p.size;
        base.partitions << mp;
    }
    const QVector<App::ProjectRenderer::MultiTargetSpec> baseSpecs =
        App::ProjectRenderer::multiTargetSpecs(base);
    const QString cmakeLists = App::ProjectRenderer::cmakeListsMultiTargetSource(
        QStringLiteral("adjtest"), QStringList{QStringLiteral("MCU_DEF=1")},
        QStringList{QStringLiteral("src")},
        QStringList{QStringLiteral("src/partitions.c"), QStringLiteral("src/partition_store.c"),
                    QStringLiteral("src/partition_flash_f1.c")},
        QStringList{QStringLiteral("src/vendor.c")}, baseSpecs, false, QString());
    QVERIFY(!cmakeLists.isEmpty());
    {
        QFile f(dir + QStringLiteral("/CMakeLists.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(cmakeLists.toUtf8());
    }

    // 新布局：OTA_B 缩 16K 让位，新增 BOOT2（boot）→ target 集变化
    QVector<App::OtaPartition> next = parts;
    next[2].size = 0x38000u;   // OTA_B 240K → 224K，尾部空出 16K
    next.append({QStringLiteral("BOOT2"), App::OtaPartitionKindBoot,
                 0x08078000u, 0x4000u});

    QString error;
    const auto plan = App::computeAdjustPartitionsFiles(dir,
        App::readAdjustPartitionsFacts(dir), *device, next, &error);
    QVERIFY2(plan.has_value(), qPrintable(error));

    // target 集变化：ld 四份（boot_a/boot_b/app_a/app_b）+ CMakeLists 重渲染 + json
    QStringList paths;
    for (const auto &f : plan->files)
        paths << f.relativePath;
    QVERIFY(paths.contains(QStringLiteral("ld/boot_a.ld")));
    QVERIFY(paths.contains(QStringLiteral("ld/boot_b.ld")));
    QVERIFY(paths.contains(QStringLiteral("ld/app_a.ld")));
    QVERIFY(paths.contains(QStringLiteral("ld/app_b.ld")));
    QVERIFY(paths.contains(QStringLiteral("src/partitions.h")));
    const int cmakeIdx = paths.indexOf(QStringLiteral("CMakeLists.txt"));
    QVERIFY(cmakeIdx >= 0);
    const QString newCMake = plan->files[cmakeIdx].text;
    QVERIFY(newCMake.contains(QStringLiteral("add_executable(boot_a")));
    QVERIFY(newCMake.contains(QStringLiteral("add_executable(boot_b")));
    QVERIFY(newCMake.contains(QStringLiteral("add_executable(app_a")));
    QVERIFY(newCMake.contains(QStringLiteral("add_executable(app_b")));
    QVERIFY(newCMake.contains(QStringLiteral("set(MCU_TARGETS boot_a boot_b app_a app_b)")));
    QVERIFY(newCMake.contains(QStringLiteral("MCUPACK_SLOT_NAME=\\\"BOOT2\\\"")));
    QVERIFY(newCMake.contains(QStringLiteral("MCU_DEF=1")));          // 共享 defines 保留
    QVERIFY(newCMake.contains(QStringLiteral("src/vendor.c")));        // app 额外源保留
    QVERIFY(newCMake.contains(QStringLiteral("src/partitions.c")));    // boot 额外源保留

    const int jsonIdx = paths.indexOf(QStringLiteral("mcupack/mcu_project.json"));
    QVERIFY(jsonIdx >= 0);
    QVERIFY(plan->files[jsonIdx].text.contains(QStringLiteral("ld/boot_a.ld")));

    // L4 回归：重写 CMakeLists（target 集变化）必须重置 build 缓存——
    // CMakeCache 是 sticky 的，残留 MCU_LD_SCRIPT / CMAKE_EXE_LINKER_FLAGS
    // 会让链接带已不存在的旧 -T 脚本 → Invalid argument
    QDir().mkpath(dir + QStringLiteral("/build/release"));
    QFile cache(dir + QStringLiteral("/build/release/CMakeCache.txt"));
    QVERIFY(cache.open(QIODevice::WriteOnly | QIODevice::Text));
    cache.write("MCU_LD_SCRIPT:UNINITIALIZED=C:/x/ld/stm32f103666aaa.ld\n");
    cache.close();
    QVERIFY2(App::applyAdjustPartitions(dir, plan->files, &error),
             qPrintable(error));
    QVERIFY2(!QFileInfo::exists(dir + QStringLiteral("/build/release/CMakeCache.txt")),
             "target 集变化的 apply 必须删掉 build/*/CMakeCache.txt");
}

// L4 回归（stm321038888）：旧布局无参数区（BOOT+双 App 占满），调整新增 PARAM
// → partitions.h 激活 MCUPACK_RT_BASE → main.c 的 rt 分支要链接
// mcupack_rt_load。生成器/升级都会带 partition_store.c（+F1 Flash 驱动）并挂进
// boot 目标源，调整此前漏了 → 链接报 undefined reference。
// 这里验：多 target 重渲染补引用 + 缺文件补文件；单 target 定点补行。
void TestUseCases::adjustPartitionsAddsRtSourcesWhenParamAdded()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString dir = root.path();
    QDir().mkpath(dir + QStringLiteral("/mcupack"));
    QDir().mkpath(dir + QStringLiteral("/src"));
    QDir().mkpath(dir + QStringLiteral("/ld"));
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(miniPack());
    const Domain::DeviceDescriptor *device = dev.index.find(QStringLiteral("STM32F103ZE"));
    QVERIFY(device != nullptr);

    // 旧布局：BOOT 16K + OTA_A 240K + OTA_B 240K（无参数区，占满 512K）
    QVector<App::OtaPartition> old = {
        {QStringLiteral("BOOT"), App::OtaPartitionKindBoot, 0x08000000u, 0x4000u},
        {QStringLiteral("OTA_A"), App::OtaPartitionKindApp, 0x08004000u, 0x3C000u},
        {QStringLiteral("OTA_B"), App::OtaPartitionKindApp, 0x08040000u, 0x3C000u}};
    // 新布局：OTA_B 缩 16K 让位，尾部补 PARAM 16K（参数区从无到有）
    QVector<App::OtaPartition> next = old;
    next[2].size = 0x38000u;
    next.append({QStringLiteral("PARAM"), App::OtaPartitionKindParam,
                 0x08078000u, 0x4000u});

    auto writeJson = [dir]() {
        QFile f(dir + QStringLiteral("/mcupack/mcu_project.json"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write(QStringLiteral(R"({
  "schema": "mcupack/1",
  "projectName": "adjtest",
  "device": { "name": "STM32F103ZE", "pack": "Keil.STM32F1xx_DFP", "packPath": "%1", "svd": "" },
  "link": { "script": "ld/adjtest.ld", "stackSize": 1024, "heapSize": 512,
            "ramSizeOverride": 0, "useRam2": false }
})")
                     .arg(miniPack())
                     .toUtf8());
    };

    // ---- 多 target：boot/app_a/app_b 三目标、boot 源缺运行期表件（现状 = L4 现场）----
    {
        QDir(dir).remove(QStringLiteral("src/partition_store.c"));
        QDir(dir).remove(QStringLiteral("src/partition_flash_f1.c"));
        writeJson();
        {
            QFile f(dir + QStringLiteral("/src/partitions.c"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(QStringLiteral(
                "const mcupack_partition_t mcupack_partition_table[] = {\n"
                "    { MCUPACK_PARTITION_MAGIC, \"BOOT\", MCUPACK_PARTITION_KIND_BOOT, 0x08000000u, 0x4000u },\n"
                "    { MCUPACK_PARTITION_MAGIC, \"OTA_A\", MCUPACK_PARTITION_KIND_APP, 0x08004000u, 0x3C000u },\n"
                "    { MCUPACK_PARTITION_MAGIC, \"OTA_B\", MCUPACK_PARTITION_KIND_APP, 0x08040000u, 0x3C000u },\n"
                "};\n").toUtf8());
        }
        {
            QFile f(dir + QStringLiteral("/src/partitions.h"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("#define MCUPACK_ACTIVE_IMAGE_BOOT 1\n");
        }
        {
            QFile f(dir + QStringLiteral("/ld/boot.ld"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("/* fake boot ld */\n");
        }
        Domain::PartitionLayout base;
        base.activeImage = QStringLiteral("BOOT");
        for (const auto &p : old) {
            Domain::MemoryPartition mp;
            mp.name = p.name;
            mp.kind = p.kind == App::OtaPartitionKindBoot
                          ? Domain::PartitionKind::Boot
                          : p.kind == App::OtaPartitionKindParam ? Domain::PartitionKind::Param
                                                                 : Domain::PartitionKind::App;
            mp.start = p.start;
            mp.size = p.size;
            base.partitions << mp;
        }
        const QVector<App::ProjectRenderer::MultiTargetSpec> baseSpecs =
            App::ProjectRenderer::multiTargetSpecs(base);
        QVERIFY(baseSpecs.size() == 3);
        const QString cmakeLists = App::ProjectRenderer::cmakeListsMultiTargetSource(
            QStringLiteral("adjtest"), {}, QStringList{QStringLiteral("src")},
            QStringList{QStringLiteral("src/partitions.c")}, {}, baseSpecs, false, QString());
        QVERIFY(!cmakeLists.contains(QStringLiteral("partition_store")));
        {
            QFile f(dir + QStringLiteral("/CMakeLists.txt"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(cmakeLists.toUtf8());
        }

        QString error;
        const auto plan = App::computeAdjustPartitionsFiles(
            dir, App::readAdjustPartitionsFacts(dir), *device, next, &error);
        QVERIFY2(plan.has_value(), qPrintable(error));

        QStringList paths;
        for (const auto &f : plan->files)
            paths << f.relativePath;
        // 缺实现件 → 补文件（F1 家族两件都补）
        QVERIFY(paths.contains(QStringLiteral("src/partition_store.c")));
        QVERIFY(paths.contains(QStringLiteral("src/partition_flash_f1.c")));
        // CMakeLists 缺引用 → 重渲染补引用，且只进 boot 目标
        const int cmakeIdx = paths.indexOf(QStringLiteral("CMakeLists.txt"));
        QVERIFY2(cmakeIdx >= 0, "参数区跃迁必须重渲染 CMakeLists（target 集没变也要补源）");
        const QString newCMake = plan->files[cmakeIdx].text;
        QVERIFY(newCMake.contains(QStringLiteral("src/partition_store.c")));
        QVERIFY(newCMake.contains(QStringLiteral("src/partition_flash_f1.c")));
        QVERIFY(newCMake.contains(QStringLiteral("add_executable(boot\r\n    src/boot/main.c\r\n"
                                                 "    src/partitions.c\r\n"
                                                 "    src/partition_store.c")));
        // M70-⑤：app 目标同样挂 rt 源（confirm/switch_to 写表），partitions.c 连带
        QVERIFY(newCMake.contains(QStringLiteral("add_executable(app_a\r\n"
                                                 "    src/app/main.c\r\n"
                                                 "    src/partitions.c\r\n"
                                                 "    src/partition_store.c")));
        // 新头激活 rt 分支
        const int hIdx = paths.indexOf(QStringLiteral("src/partitions.h"));
        QVERIFY(hIdx >= 0);
        QVERIFY(plan->files[hIdx].text.contains(QStringLiteral("MCUPACK_RT_BASE")));

        QVERIFY(App::applyAdjustPartitions(dir, plan->files, &error));
        QVERIFY(QFileInfo::exists(dir + QStringLiteral("/src/partition_store.c")));
        QVERIFY(QFileInfo::exists(dir + QStringLiteral("/src/partition_flash_f1.c")));
    }

    // ---- 单 target：add_executable(${PROJECT_NAME} 块定点补行 ----
    // （独立目录：上一个块 apply 过 ld/boot.ld，会污染 multiTarget 判定）
    {
        QTemporaryDir root2;
        QVERIFY(root2.isValid());
        const QString dir2 = root2.path();
        QDir().mkpath(dir2 + QStringLiteral("/mcupack"));
        QDir().mkpath(dir2 + QStringLiteral("/src"));
        QDir().mkpath(dir2 + QStringLiteral("/ld"));
        QFile jsonOut(dir2 + QStringLiteral("/mcupack/mcu_project.json"));
        QVERIFY(jsonOut.open(QIODevice::WriteOnly | QIODevice::Text));
        jsonOut.write(QStringLiteral(R"({
  "schema": "mcupack/1",
  "projectName": "adjtest",
  "device": { "name": "STM32F103ZE", "pack": "Keil.STM32F1xx_DFP", "packPath": "%1", "svd": "" },
  "link": { "script": "ld/adjtest.ld", "stackSize": 1024, "heapSize": 512,
            "ramSizeOverride": 0, "useRam2": false }
})")
                         .arg(miniPack())
                         .toUtf8());
        jsonOut.close();
        {
            QFile f(dir2 + QStringLiteral("/src/partitions.c"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(QStringLiteral(
                "const mcupack_partition_t mcupack_partition_table[] = {\n"
                "    { MCUPACK_PARTITION_MAGIC, \"BOOT\", MCUPACK_PARTITION_KIND_BOOT, 0x08000000u, 0x4000u },\n"
                "    { MCUPACK_PARTITION_MAGIC, \"OTA_A\", MCUPACK_PARTITION_KIND_APP, 0x08004000u, 0x3C000u },\n"
                "    { MCUPACK_PARTITION_MAGIC, \"OTA_B\", MCUPACK_PARTITION_KIND_APP, 0x08040000u, 0x3C000u },\n"
                "};\n").toUtf8());
        }
        {
            QFile f(dir2 + QStringLiteral("/src/partitions.h"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write("#define MCUPACK_ACTIVE_IMAGE_OTA_A 1\n");
        }
        // 单 target 无 boot*.ld → facts.multiTarget = false
        //（写入用 \n，QFile Text 模式落盘自动转 CRLF；断言的是 plan 文本，恒 CRLF）
        const QString cmakeText = QStringLiteral(
            "cmake_minimum_required(VERSION 3.20)\n"
            "project(adjtest C)\n"
            "add_executable(${PROJECT_NAME}\n"
            "    src/user/main.c\n"
            "    src/startup.c\n"
            "    src/partitions.c\n"
            "    ${MCU_USER_SOURCES}\n"
            ")\n");
        {
            QFile f(dir2 + QStringLiteral("/CMakeLists.txt"));
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
            f.write(cmakeText.toUtf8());
        }

        QString error;
        const auto plan = App::computeAdjustPartitionsFiles(
            dir2, App::readAdjustPartitionsFacts(dir2), *device, next, &error);
        QVERIFY2(plan.has_value(), qPrintable(error));
        QStringList paths;
        for (const auto &f : plan->files)
            paths << f.relativePath;
        QVERIFY(paths.contains(QStringLiteral("src/partition_store.c")));
        QVERIFY(paths.contains(QStringLiteral("src/partition_flash_f1.c")));
        const int cmakeIdx = paths.indexOf(QStringLiteral("CMakeLists.txt"));
        QVERIFY2(cmakeIdx >= 0, "单 target 参数区跃迁必须定点补 CMakeLists 源行");
        const QString edited = plan->files[cmakeIdx].text;
        QVERIFY(edited.contains(QStringLiteral("    src/partition_store.c\r\n"
                                               "    src/partition_flash_f1.c\r\n"
                                               "    ${MCU_USER_SOURCES}")));
        QVERIFY(!edited.contains(QStringLiteral("    src/partition_store.c\r\n"
                                                "    src/startup.c")));
    }
}

#include "test_usecases.moc"

void TestUseCases::diagnosticBundleZipsFilesWithManifest()
{
    QVector<Infra::DiagnosticFile> files;
    files << Infra::DiagnosticFile{QStringLiteral("logs/setup_log.txt"), "setup log line\n"};
    files << Infra::DiagnosticFile{QStringLiteral("config/settings.snapshot"), "McuPack/Key\037val\036"};

    const Infra::DiagnosticBundleResult r =
        Infra::buildDiagnosticBundle(files, QStringLiteral("2.72.0"), QStringLiteral("win64"));
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(!r.zipBytes.isEmpty());
    QCOMPARE(r.entries.size(), 3);
    QCOMPARE(r.entries.first(), QStringLiteral("manifest.txt"));

    // 用 QZipReader 读回，逐条断言内容与 manifest
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString path = tmp.filePath(QStringLiteral("diag.zip"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(r.zipBytes);
    f.close();

    QZipReader zip(path);
    QVERIFY(zip.exists());
    const QByteArray manifest = zip.fileData(QStringLiteral("manifest.txt"));
    QVERIFY(manifest.contains("plugin-version: 2.72.0"));
    QVERIFY(manifest.contains("platform: win64"));
    QVERIFY(manifest.contains("logs/setup_log.txt"));
    QVERIFY(zip.fileData(QStringLiteral("logs/setup_log.txt")) == "setup log line\n");
    QVERIFY(zip.fileData(QStringLiteral("config/settings.snapshot")) == "McuPack/Key\037val\036");
    zip.close();
}

void TestUseCases::diagnosticBundleRejectsUnsafePaths()
{
    const QVector<QVector<Infra::DiagnosticFile>> badSets{
        {{QStringLiteral("../evil.txt"), "x"}},
        {{QStringLiteral("/abs.txt"), "x"}},
        {{QStringLiteral("a\\b.txt"), "x"}},
        {{QStringLiteral("a/../b.txt"), "x"}},
        {{QStringLiteral("manifest.txt"), "x"}},  // 保留名不可占用
        {{QStringLiteral("C:/evil.txt"), "x"}},   // D75：盘符绝对路径
        {{QStringLiteral("d:evil.txt"), "x"}},    // D75：盘符无斜杠形态
        // D75：重复条目名（QZipWriter 会覆盖，manifest 与内容不符）
        {{QStringLiteral("a.txt"), "x"}, {QStringLiteral("a.txt"), "y"}},
    };
    for (const auto &files : badSets) {
        const Infra::DiagnosticBundleResult r =
            Infra::buildDiagnosticBundle(files, QStringLiteral("2.72.0"), QStringLiteral("win64"));
        QVERIFY(!r.ok);
        QVERIFY(!r.error.isEmpty());
        QVERIFY(r.zipBytes.isEmpty());
    }
}

void TestUseCases::diagnosticSnapshotRedactsSensitiveKeys()
{
    const QByteArray raw = "McuPack/ApiToken\037SUPERSECRET123\036"
                           "McuPack/Password\037hunter2\036"
                           "McuPack/ToolsRoot\037D:/tools\036";
    const QByteArray out = Infra::redactSettingsSnapshot(raw);
    QVERIFY(!out.contains("SUPERSECRET123"));
    QVERIFY(!out.contains("hunter2"));
    QVERIFY(out.contains("<redacted>"));
    QVERIFY(out.contains("D:/tools"));   // 非敏感键值保留（排障要看路径）
    QVERIFY(out.contains("McuPack/ApiToken"));
    QVERIFY(out.contains("McuPack/ToolsRoot"));
}

QTEST_GUILESS_MAIN(TestUseCases)
