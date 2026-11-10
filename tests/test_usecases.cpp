// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 用例层（v2.30）。
//
// 这一组存在的意义：以前 create_project / scan_devices / run_selfcheck 的编排
// 长在 UI 和线程壳里，只能靠点向导、点菜单来验。现在它们是一组同步函数，
// 可以脱机断言 —— 这是"把编排从 UI 里拉出来"的可验证回报，不是目录搬家。

#include "use_cases/create_project.h"
#include "use_cases/run_selfcheck.h"
#include "pack_report.h"
#include "use_cases/scan_devices.h"

#include <QCoreApplication>
#include <QDir>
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
    void scanFindsMiniPack();
    void scanReportsBadRoot();
    void loadIndexFindsDeviceByVariant();
    void loadIndexFailsOnMissingPack();
    void selfCheckHeadlineAgreesWithCounts();
    void selfCheckPlainTextCarriesHeadline();
    void packSummaryListsCounts();
    void packSummaryReportsErrorAlone();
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

QTEST_GUILESS_MAIN(TestUseCases)
#include "test_usecases.moc"
