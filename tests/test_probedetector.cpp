// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "test_probedetector.h"

#include "probe/probe_detector.h"
#include "environment_check.h"

#include <QFileInfo>
#include <QtTest>

using McuPack::Infra::ProbeBackend;
using McuPack::Infra::ProbeDetector;
using McuPack::Infra::ProbeKind;
using McuPack::Infra::ProbeScanResult;
using McuPack::Infra::parseProbeListing;

namespace {

// 拼一张与 pyOCD 同构的等宽表：列起点由 header 决定，数据行按同一宽度生成。
// 这样测的是"按表头定位列"的解析逻辑，而不是某次输出里恰好几个空格。
QString pyocdTable(const QStringList &boards, const QStringList &ids,
                   const QStringList &targets)
{
    const QString hBoard = QStringLiteral("Probe/Board");
    const QString hId = QStringLiteral("Unique ID");
    const QString hTarget = QStringLiteral("Target");

    const QString header = QStringLiteral("  #   ") + hBoard.leftJustified(34)
                         + hId.leftJustified(34) + hTarget;
    QStringList lines{header, QString(header.size(), QLatin1Char('-'))};

    for (int i = 0; i < boards.size(); ++i) {
        const QString seq = QStringLiteral("  %1   ").arg(i);
        lines << seq + boards.at(i).leftJustified(34)
                     + ids.at(i).leftJustified(34)
                     + (i < targets.size() ? targets.at(i) : QString());
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace

void TestProbeDetector::parsesPyocdTable()
{
    const QString text = pyocdTable(
        {QStringLiteral("STLinkV2-1"), QStringLiteral("J-Link OB")},
        {QStringLiteral("0668FF30303030303030303030303030"),
         QStringLiteral("000683123456")},
        {QStringLiteral("stm32f103ze"), QStringLiteral("")});

    const ProbeScanResult r = parseProbeListing(ProbeKind::PyOcd, text, 0);
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(!r.noProbesReported);
    QCOMPARE(r.probes.size(), 2);

    QCOMPARE(r.probes.at(0).board, QStringLiteral("STLinkV2-1"));
    QCOMPARE(r.probes.at(0).uniqueId, QStringLiteral("0668FF30303030303030303030303030"));
    QCOMPARE(r.probes.at(0).target, QStringLiteral("stm32f103ze"));
    QCOMPARE(r.probes.at(0).kind, ProbeKind::PyOcd);

    // 第二行的 Target 是空的：列空不代表整行无效
    QCOMPARE(r.probes.at(1).board, QStringLiteral("J-Link OB"));
    QCOMPARE(r.probes.at(1).uniqueId, QStringLiteral("000683123456"));
    QVERIFY(r.probes.at(1).target.isEmpty());

    // describe 要能拼出一眼看出是哪个探针的字符串（D30 多探针选择要靠它）
    QVERIFY(r.probes.at(0).describe().contains(QStringLiteral("STLinkV2-1")));
    QVERIFY(r.probes.at(0).describe().contains(QStringLiteral("0668FF")));
}

void TestProbeDetector::pyocdNoProbesIsNotAnError()
{
    // 这句是本机 pyocd 0.46.1 的真实输出（不是编的）
    const ProbeScanResult r = parseProbeListing(
        ProbeKind::PyOcd,
        QStringLiteral("No available debug probes are connected\n"), 0);

    QVERIFY2(r.ok, "工具明确回答「没有探针」属于正常结果，不能当成失败");
    QVERIFY(r.noProbesReported);
    QCOMPARE(r.probes.size(), 0);
    QVERIFY(r.summary().contains(QStringLiteral("没有可用探针")));
}

void TestProbeDetector::unknownOutputIsAnError()
{
    // 认不出来必须报错。如果这里返回 ok+空列表，UI 就会把"解析崩了"显示成"没插探针"
    const ProbeScanResult r = parseProbeListing(
        ProbeKind::PyOcd, QStringLiteral("Traceback (most recent call last):\nboom\n"), 0);

    QVERIFY(!r.ok);
    QVERIFY(!r.noProbesReported);
    QVERIFY(r.error.contains(QStringLiteral("认不出")));
    QVERIFY(r.rawOutput.contains(QStringLiteral("Traceback")));
}

void TestProbeDetector::nonZeroExitIsAnError()
{
    const ProbeScanResult r = parseProbeListing(
        ProbeKind::PyOcd, QStringLiteral("ERROR: unknown option --foo"), 2);

    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("退出码 2")));
}

void TestProbeDetector::parsesJLinkEmuList()
{
    // SEGGER J-Link Commander 的典型输出片段
    const QString text = QStringLiteral(
        "SEGGER J-Link Commander V8.12g (Compiled ...)\n"
        "Firmware: J-Link V9 compiled Nov  6 2020 15:20:11\n"
        "S/N: 59701234\n"
        "Emulator connected\n"
        "Firmware: J-Link OB-SAM3U128-V2\n"
        "S/N: 000683123456\n");

    const ProbeScanResult r = parseProbeListing(ProbeKind::JLink, text, 0);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.probes.size(), 2);
    QCOMPARE(r.probes.at(0).uniqueId, QStringLiteral("59701234"));
    QCOMPARE(r.probes.at(0).board, QStringLiteral("J-Link V9 compiled Nov  6 2020 15:20:11"));
    QCOMPARE(r.probes.at(1).uniqueId, QStringLiteral("000683123456"));
    QCOMPARE(r.probes.at(1).board, QStringLiteral("J-Link OB-SAM3U128-V2"));
}

void TestProbeDetector::jlinkNoEmulatorsIsNotAnError()
{
    const ProbeScanResult r = parseProbeListing(
        ProbeKind::JLink, QStringLiteral("No emulators connected via USB.\n"), 0);

    QVERIFY(r.ok);
    QVERIFY(r.noProbesReported);
    QCOMPARE(r.probes.size(), 0);
}

void TestProbeDetector::missingExecutableIsReportedNotCrash()
{
    ProbeBackend b;
    b.kind = ProbeKind::PyOcd;
    b.exe = QStringLiteral("C:/definitely/not/here/pyocd.exe");
    b.args = {QStringLiteral("list")};

    ProbeDetector det({b});
    const ProbeScanResult r = det.scan(b);

    QVERIFY(!r.ok);
    QVERIFY(r.error.contains(QStringLiteral("未找到")));
    QVERIFY(r.error.contains(QStringLiteral("pyocd.exe")));
}

void TestProbeDetector::describeAllCountsProbes()
{
    ProbeScanResult a;
    a.kind = ProbeKind::PyOcd;
    a.ok = true;
    a.noProbesReported = true;

    ProbeScanResult b;
    b.kind = ProbeKind::JLink;
    b.ok = true;
    McuPack::Infra::ProbeInfo p;
    p.kind = ProbeKind::JLink;
    p.board = QStringLiteral("J-Link V9");
    p.uniqueId = QStringLiteral("59701234");
    b.probes.append(p);

    ProbeScanResult c;
    c.kind = ProbeKind::PyOcd;
    c.ok = false;
    c.error = QStringLiteral("未找到 pyocd.exe");

    const QString text = ProbeDetector::describeAll({a, b, c});
    QVERIFY(text.contains(QStringLiteral("合计: 1 个探针")));
    QVERIFY(text.contains(QStringLiteral("J-Link V9")));
    QVERIFY(text.contains(QStringLiteral("未找到 pyocd.exe")));
    QVERIFY(text.contains(QStringLiteral("pyocd: 没有可用探针")));
}

void TestProbeDetector::livePyocdScanAgreesWithItsOwnOutput()
{
    // 真跑一次本机的 pyOCD。两种环境都要给出确定结论，不允许 skip：
    //   装了 → ok，且"有探针"与"明确报 0 个"必须二选一（不能两个都真/都假）
    //   没装 → !ok 且 error 有内容
    const QString repo = qEnvironmentVariable("MCUPACK_REPO");
    const QString py = repo + QStringLiteral("/tools/sdk/pyocd/pyocd.exe");

    ProbeBackend b;
    b.kind = ProbeKind::PyOcd;
    b.exe = py;
    b.args = {QStringLiteral("list")};
    b.timeoutMs = 30000;

    ProbeDetector det({b});
    const ProbeScanResult r = det.scan(b);

    if (!QFileInfo::exists(py)) {
        QVERIFY(!r.ok);
        QVERIFY(!r.error.isEmpty());
        return;
    }

    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY2(r.noProbesReported != !r.probes.isEmpty(),
             "ok 之后必须二选一：列出探针，或明确报 0 个");
    qInfo("live pyocd -> %s", qPrintable(r.summary()));
}

void TestProbeDetector::environmentReportCarriesProbeItem()
{
    using McuPack::App::CheckItem;
    using McuPack::App::CheckLevel;
    using McuPack::App::EnvironmentCheck;
    using McuPack::App::EnvironmentReport;
    using McuPack::App::EnvironmentRequest;

    const QString repo = qEnvironmentVariable("MCUPACK_REPO");
    if (repo.isEmpty()) {
        QFAIL("MCUPACK_REPO 没设：这条用例要真跑仓库自带的 pyOCD");
    }

    EnvironmentRequest req;
    req.toolsRoot = repo + QStringLiteral("/tools");
    req.pyocdDir = repo + QStringLiteral("/tools/sdk/pyocd");
    req.gccDir = repo + QStringLiteral("/tools/sdk/gcc-12.3");

    const EnvironmentReport report = EnvironmentCheck::run(req);
    const CheckItem *item = report.find(QStringLiteral("probes"));
    QVERIFY2(item != nullptr, "诊断报告里没有 probes 项 —— ProbeDetector 没接进 EnvironmentCheck");

    // 本机装了 pyOCD 且没有探针：必须是 Warn + 说清"0 个"，而不是 OK 或 Error
    QCOMPARE(item->level, CheckLevel::Warn);
    QVERIFY(item->detail.contains(QStringLiteral("pyocd")));
    QVERIFY(item->detail.contains(QStringLiteral("没有可用探针")) || item->detail.contains(QStringLiteral("个")));
    qInfo("probes item -> %s", qPrintable(item->oneLine()));
}

QTEST_GUILESS_MAIN(TestProbeDetector)
