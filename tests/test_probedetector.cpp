// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "test_probedetector.h"

#include "probe/probe_detector.h"
#include "probe/probe_selector.h"
#include "environment_check.h"

#include <QFileInfo>
#include <QtTest>

using McuPack::Infra::ProbeBackend;
using McuPack::Infra::ProbeDetector;
using McuPack::Infra::ProbeInfo;
using McuPack::Infra::ProbeKind;
using McuPack::Infra::ProbeRole;
using McuPack::Infra::ProbeScanResult;
using McuPack::Infra::parseProbeListing;
using McuPack::Infra::probeRoleFor;
using McuPack::Infra::ProbeUidResolution;
using McuPack::Infra::selectProbe;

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

McuPack::Infra::ProbeInfo makeProbe(McuPack::Infra::ProbeKind kind,
                                    const QString &board, const QString &uid)
{
    McuPack::Infra::ProbeInfo p;
    p.kind = kind;
    p.board = board;
    p.uniqueId = uid;
    return p;
}

McuPack::Infra::ProbeScanResult okScan(McuPack::Infra::ProbeKind kind,
                                       const QList<McuPack::Infra::ProbeInfo> &probes)
{
    McuPack::Infra::ProbeScanResult r;
    r.kind = kind;
    r.ok = true;
    r.probes = probes;
    return r;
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

// 2026-11-10 真机事故（插上 DAP 探针后翻车）：自带 pyocd 0.46.1 在 GBK 控制台
// 列未知目标时，打完探针行就在 Target 列崩掉（UnicodeEncodeError，退出码 1）。
// 探针行数据已完整 —— 必须收回它并说明异常，而不是把真探针报成工具失败；
// 崩出来的 traceback 碎片也不许被当成第二根探针。
void TestProbeDetector::pyocdGbkCrashStillYieldsProbe()
{
    // crash 文本直接拼在探针行后面（runCapture 用 MergedChannels，真实形态如此）。
    // 夹具是 2026-11-10 本机真实输出的原文（列宽按 pyocd 0.46.1 的实际表）：
    // 48 字符的 Unique ID 恰好是列宽 —— 别用窄列重排，截断就不再是真数据。
    const QString merged = QStringLiteral(
        "#   Probe/Board           Unique ID                                          Target         \n"
        "----------------------------------------------------------------------------------------------\n"
        "  0   Arm Air32 CMSIS-DAP   070000011a5a5cc60000000000068900a5a5a5a597969908"
        "   0000646 C 'gbk' codec can't encode character '\\u2716' in position 0:"
        " illegal multibyte sequence [__main__]\n");
    const ProbeScanResult r = parseProbeListing(ProbeKind::PyOcd, merged, 1);
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(!r.noProbesReported);
    QCOMPARE(r.probes.size(), 1);
    QCOMPARE(r.probes.at(0).board, QStringLiteral("Arm Air32 CMSIS-DAP"));
    QCOMPARE(r.probes.at(0).uniqueId,
             QStringLiteral("070000011a5a5cc60000000000068900a5a5a5a597969908"));
    QVERIFY(r.toolNote.contains(QStringLiteral("异常退出")));
    QVERIFY(r.summary().contains(QStringLiteral("1 个探针")));

    // traceback 單独成行（stderr 分离的形态）：不许多出一根"探针"
    const QString split = merged
        + QStringLiteral("Traceback: UnicodeEncodeError: 'gbk' codec can't encode"
                         " character in position 0 [__main__]\n");
    const ProbeScanResult r2 = parseProbeListing(ProbeKind::PyOcd, split, 1);
    QVERIFY2(r2.ok, qPrintable(r2.error));
    QCOMPARE(r2.probes.size(), 1);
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

    // 探针在不在都必须给确定结论（2026-11-10 插上 DAP 探针后这条用例翻车修的）：
    //   有探针 → Ok + "N 个：…"；没探针 → Warn + "没有…"。
    // 唯一不许出现的是 Error / "失败" —— 工具坏了才是失败，没插探针不是。
    QVERIFY(item->detail.contains(QStringLiteral("pyocd")));
    QVERIFY2(item->level == CheckLevel::Ok || item->level == CheckLevel::Warn,
             qPrintable(item->oneLine()));
    QVERIFY2(!item->detail.contains(QStringLiteral("失败")), qPrintable(item->oneLine()));
    if (item->level == CheckLevel::Ok)
        QVERIFY2(item->detail.contains(QStringLiteral("个")), qPrintable(item->oneLine()));
    else
        QVERIFY2(item->detail.contains(QStringLiteral("没有")), qPrintable(item->oneLine()));
    qInfo("probes item -> %s", qPrintable(item->oneLine()));
}

void TestProbeDetector::probeRoleClassification()
{
    using McuPack::Infra::probeRoleName;
    QCOMPARE(probeRoleFor(makeProbe(ProbeKind::PyOcd, QStringLiteral("STLinkV2-1"),
                                    QStringLiteral("x"))),
             ProbeRole::StLink);
    QCOMPARE(probeRoleFor(makeProbe(ProbeKind::JLink, QStringLiteral("J-Link V9 compiled Nov  6 2020"),
                                    QStringLiteral("x"))),
             ProbeRole::JLink);
    // 本机真 DAP 的 board 名（2026-11-10 实测）
    QCOMPARE(probeRoleFor(makeProbe(ProbeKind::PyOcd, QStringLiteral("Arm Air32 CMSIS-DAP"),
                                    QStringLiteral("x"))),
             ProbeRole::CmsisDap);
    QCOMPARE(probeRoleFor(makeProbe(ProbeKind::PyOcd, QStringLiteral("DAPLink CMSIS-DAP v2"),
                                    QStringLiteral("x"))),
             ProbeRole::CmsisDap);
    QCOMPARE(probeRoleFor(makeProbe(ProbeKind::PyOcd, QString(), QStringLiteral("x"))),
             ProbeRole::Unknown);
    QCOMPARE(probeRoleFor(makeProbe(ProbeKind::PyOcd, QStringLiteral("Wierd Probe X"),
                                    QStringLiteral("x"))),
             ProbeRole::Unknown);
    QCOMPARE(probeRoleName(ProbeRole::JLink), QStringLiteral("J-Link"));
    QCOMPARE(probeRoleName(ProbeRole::Unknown), QStringLiteral("其他"));
}

void TestProbeDetector::selectorPrefersRememberedSerial()
{
    ProbeScanResult py = okScan(ProbeKind::PyOcd,
                                {makeProbe(ProbeKind::PyOcd, QStringLiteral("STLinkV2-1"),
                                           QStringLiteral("0668FF3030")),
                                 makeProbe(ProbeKind::PyOcd, QStringLiteral("Arm Air32 CMSIS-DAP"),
                                           QStringLiteral("070000011A5A"))});

    ProbeInfo picked;
    QString reason;
    // 记忆序列号小写也能命中：uid 比较不区分大小写（工具打印大小写不保证一致）
    QVERIFY2(selectProbe({py}, QStringLiteral("jlink-first"),
                         QStringLiteral("070000011a5a"), &picked, &reason),
             qPrintable(reason));
    QCOMPARE(picked.uniqueId, QStringLiteral("070000011A5A"));
    QVERIFY(reason.contains(QStringLiteral("上次使用的序列号")));

    // 记忆序列号不是前缀匹配：两个探针共享前缀时不能选错
    ProbeScanResult two = okScan(ProbeKind::PyOcd,
                                 {makeProbe(ProbeKind::PyOcd, QStringLiteral("Board A"),
                                            QStringLiteral("AAAA0001")),
                                  makeProbe(ProbeKind::PyOcd, QStringLiteral("Board B"),
                                            QStringLiteral("AAAA0002"))});
    QVERIFY(selectProbe({two}, QStringLiteral("jlink-first"), QStringLiteral("AAAA0002"),
                        &picked, &reason));
    QCOMPARE(picked.uniqueId, QStringLiteral("AAAA0002"));
}

void TestProbeDetector::selectorFallsBackWhenRememberedMissing()
{
    ProbeScanResult py = okScan(ProbeKind::PyOcd,
                                {makeProbe(ProbeKind::PyOcd, QStringLiteral("STLinkV2-1"),
                                           QStringLiteral("0668FF3030"))});
    ProbeScanResult jl = okScan(ProbeKind::JLink,
                                {makeProbe(ProbeKind::JLink, QStringLiteral("J-Link V9"),
                                           QStringLiteral("59701234"))});

    ProbeInfo picked;
    QString reason;
    QVERIFY2(selectProbe({py, jl}, QStringLiteral("jlink-first"),
                         QStringLiteral("FFFFFFFF"), &picked, &reason),
             qPrintable(reason));
    // jlink-first：记忆的序列号不在位 → 回落到类型优先级，J-Link 先
    QCOMPARE(picked.uniqueId, QStringLiteral("59701234"));
    QVERIFY(reason.contains(QStringLiteral("不在位")));
    QVERIFY(reason.contains(QStringLiteral("优先级")));
}

void TestProbeDetector::selectorOrdersByPreference()
{
    ProbeScanResult py = okScan(ProbeKind::PyOcd,
                                {makeProbe(ProbeKind::PyOcd, QStringLiteral("STLinkV2-1"),
                                           QStringLiteral("0668FF")),
                                 makeProbe(ProbeKind::PyOcd, QStringLiteral("Arm Air32 CMSIS-DAP"),
                                           QStringLiteral("07000001"))});
    ProbeScanResult jl = okScan(ProbeKind::JLink,
                                {makeProbe(ProbeKind::JLink, QStringLiteral("J-Link V9"),
                                           QStringLiteral("59701234"))});

    ProbeInfo picked;
    QString reason;
    QVERIFY(selectProbe({py, jl}, QStringLiteral("jlink-first"), QString(), &picked, &reason));
    QCOMPARE(picked.uniqueId, QStringLiteral("59701234"));
    QVERIFY(reason.contains(QStringLiteral("J-Link 优先")));

    QVERIFY(selectProbe({py, jl}, QStringLiteral("dap-first"), QString(), &picked, &reason));
    QCOMPARE(picked.uniqueId, QStringLiteral("07000001"));
    QVERIFY(reason.contains(QStringLiteral("CMSIS-DAP 优先")));

    QVERIFY(selectProbe({py, jl}, QStringLiteral("stlink-first"), QString(), &picked, &reason));
    QCOMPARE(picked.uniqueId, QStringLiteral("0668FF"));
    QVERIFY(reason.contains(QStringLiteral("ST-Link 优先")));
}

void TestProbeDetector::selectorSkipsFailedBackendsAndEmptyUids()
{
    ProbeScanResult failed;
    failed.kind = ProbeKind::JLink;
    failed.ok = false;
    failed.error = QStringLiteral("未找到 JLinkGDBServerCL.exe");

    ProbeScanResult py = okScan(ProbeKind::PyOcd,
                                {makeProbe(ProbeKind::PyOcd, QStringLiteral("No-Uid Probe"),
                                           QString()),
                                 makeProbe(ProbeKind::PyOcd, QStringLiteral("STLinkV2-1"),
                                           QStringLiteral("0668FF"))});

    ProbeInfo picked;
    QString reason;
    QVERIFY2(selectProbe({failed, py}, QStringLiteral("jlink-first"), QString(), &picked, &reason),
             qPrintable(reason));
    QCOMPARE(picked.uniqueId, QStringLiteral("0668FF"));

    // 全部失败也要说得清为什么，不能塌成"没插探针"
    QVERIFY(!selectProbe({failed}, QStringLiteral("jlink-first"), QString(), &picked, &reason));
    QVERIFY(reason.contains(QStringLiteral("扫描失败")));
    QVERIFY(reason.contains(QStringLiteral("JLinkGDBServerCL")));
}

void TestProbeDetector::selectorExplainsNoProbe()
{
    ProbeScanResult none;
    none.kind = ProbeKind::PyOcd;
    none.ok = true;
    none.noProbesReported = true;

    ProbeInfo picked;
    QString reason;
    QVERIFY(!selectProbe({none}, QStringLiteral("jlink-first"), QString(), &picked, &reason));
    QVERIFY(reason.contains(QStringLiteral("没有插探针")));

    // 工具坏了和没插探针是两种状态，必须分开报
    ProbeScanResult crashed;
    crashed.kind = ProbeKind::JLink;
    crashed.ok = false;
    crashed.error = QStringLiteral("JLinkGDBServerCL.exe 没能跑起来");
    QVERIFY(!selectProbe({none, crashed}, QStringLiteral("jlink-first"), QString(), &picked,
                         &reason));
    QVERIFY(reason.contains(QStringLiteral("没有插探针")));
    QVERIFY(reason.contains(QStringLiteral("扫描失败")));

    // 列出了探针但都没有序列号：没法按 D30 钉死，明确拒绝
    ProbeScanResult uidless = okScan(ProbeKind::PyOcd,
                                     {makeProbe(ProbeKind::PyOcd, QStringLiteral("Mystery"),
                                                QStringLiteral("  "))});
    QVERIFY(!selectProbe({uidless}, QStringLiteral("jlink-first"), QString(), &picked, &reason));
    QVERIFY(reason.contains(QStringLiteral("序列号")));
}

// ---- 2026-11-21 通用探针匹配 ----

// pylink 1.7 与 SEGGER V8.12+ 枚举结构不兼容：J-Link 行的 Unique ID 恒为 "0"、
// 型号恒 "(unknown)"（2026-11-21 真机实测）。这种行解析层直接滤掉——
// 它传给 --uid 只会让 pyocd 永远等，J-Link 该走 jlink 后端。
void TestProbeDetector::parseFiltersZeroUidArtifactRow()
{
    // 列宽按 pyocd 0.46.1 真实表（48 字符 uid 列）
    const QString text = QStringLiteral(
        "  #   Probe/Board               Unique ID                                          Target         \n"
        "--------------------------------------------------------------------------------------------------\n"
        "  0   Arm Air32 CMSIS-DAP       070000011a5a5cc60000000000068909a5a5a5a597969908   stm32f103ze    \n"
        "  1   Segger J-Link (unknown)   0                                                  n/a            \n");
    const ProbeScanResult r = parseProbeListing(ProbeKind::PyOcd, text, 0);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.probes.size(), 1);
    QCOMPARE(r.probes.at(0).uniqueId,
             QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"));
}

void TestProbeDetector::parseSkipsDualInterfaceContinuationRow()
{
    // 2026-11-21 真机输出：Air32 DAP 一个物理探针两个 USB 接口，pyocd 把
    // HID 接口打成无行号续行（# 列空、无 target）——不是独立探针
    const QString text = QStringLiteral(
        "  #   Probe/Board               Unique ID                                          Target         \n"
        "--------------------------------------------------------------------------------------------------\n"
        "  0   Arm Air32 CMSIS-DAP       070000011a5a5cc60000000000068909a5a5a5a597969908   ✖︎ stm32f103rb  \n"
        "      air                       smaller-F103CC                                                    \n"
        "                                                                                                 \n");
    const ProbeScanResult r = parseProbeListing(ProbeKind::PyOcd, text, 0);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.probes.size(), 1);
    QCOMPARE(r.probes.at(0).board, QStringLiteral("Arm Air32 CMSIS-DAP"));
    QCOMPARE(r.probes.at(0).uniqueId,
             QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"));
}

void TestProbeDetector::parseJLinkIgnoresZeroSerialArtifact()
{
    // 枚举坏态（USB 异常）时 Commander 自己也报 Serial number: 0——
    // PnP 层序列号正常但 DLL 读不出，uid 0 条目不可用，不进下拉
    const QString text = QStringLiteral(
        "SEGGER J-Link Commander V8.12g (Compiled Feb 19 2025 16:42:04)\n"
        "DLL version V8.12g, compiled Feb 19 2025 16:41:15\n"
        "J-Link>ShowEmuList\n"
        "J-Link[0]: Connection: USB, Serial number: 0, ProductName: J-Link (unknown)\n"
        "J-Link>Exit\n");
    const ProbeScanResult r = parseProbeListing(ProbeKind::JLink, text, 0);
    QVERIFY(r.ok);
    QVERIFY(r.noProbesReported);
    QCOMPARE(r.probes.size(), 0);
}

void TestProbeDetector::resolveUidExactAndPrefixPassThrough()
{
    using McuPack::Infra::resolveProbeUidFromList;
    const QList<ProbeInfo> probes{
        makeProbe(ProbeKind::PyOcd, QStringLiteral("Air32 DAP"),
                  QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908")),
    };

    // 精确命中：原样放行
    const ProbeUidResolution exact =
        resolveProbeUidFromList(QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"),
                                probes);
    QCOMPARE(exact.uid, QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"));
    QVERIFY(exact.passThrough);
    QVERIFY(exact.note.isEmpty());

    // 前缀命中（≥8 位）：原样放行，pyOCD 原生前缀匹配兜底 uid 漂移
    const ProbeUidResolution prefix = resolveProbeUidFromList(
        QStringLiteral("070000011a5a5cc600000000000689"), probes);
    QVERIFY(prefix.passThrough);
    QVERIFY(prefix.note.isEmpty());

    // 探针 uid 恰好是配置的前缀（只增不减式漂移）：pyocd 前缀匹配要求探针 uid
    // 以配置开头，配置更长时传下去必落空——唯一在线探针应自动切换而非放行
    const QList<ProbeInfo> shortProbe{
        makeProbe(ProbeKind::PyOcd, QStringLiteral("STLink"), QStringLiteral("0668FF30"))};
    const ProbeUidResolution grown =
        resolveProbeUidFromList(QStringLiteral("0668FF30303030303030303030303030"), shortProbe);
    QCOMPARE(grown.uid, QStringLiteral("0668FF30"));
    QVERIFY(!grown.note.isEmpty());
}

void TestProbeDetector::resolveUidEmptyConfiguredSelectsUniqueOrFail()
{
    using McuPack::Infra::resolveProbeUidFromList;
    const QList<ProbeInfo> one{
        makeProbe(ProbeKind::PyOcd, QStringLiteral("Air32 DAP"), QStringLiteral("07000001"))};
    const QList<ProbeInfo> two{
        makeProbe(ProbeKind::PyOcd, QStringLiteral("Air32 DAP"), QStringLiteral("07000001")),
        makeProbe(ProbeKind::PyOcd, QStringLiteral("STLink"), QStringLiteral("0668FF30"))};

    // 未配置 + 唯一探针：直接选定（老 autoSelect 行为收编进 resolver）
    const ProbeUidResolution auto1 = resolveProbeUidFromList(QString(), one);
    QCOMPARE(auto1.uid, QStringLiteral("07000001"));
    QVERIFY(!auto1.note.isEmpty());

    // 未配置 + 多探针：不猜，报清单要求选一个
    const ProbeUidResolution auto2 = resolveProbeUidFromList(QString(), two);
    QVERIFY(auto2.uid.isEmpty());
    QVERIFY(auto2.note.contains(QStringLiteral("07000001")));
    QVERIFY(auto2.note.contains(QStringLiteral("0668FF30")));

    // 未配置 + 无探针：放行交后端（pyOCD 有自己的报错路径）
    const ProbeUidResolution none = resolveProbeUidFromList(QString(), {});
    QVERIFY(none.uid.isEmpty());
    QVERIFY(none.passThrough);
}

void TestProbeDetector::resolveUidDriftAutoSwitches()
{
    using McuPack::Infra::resolveProbeUidFromList;
    // 真机事故形态：配置存的是重插前的 uid（…68900a5a5…），重插后变（…68909a5a5…）
    const QList<ProbeInfo> probes{
        makeProbe(ProbeKind::PyOcd, QStringLiteral("Air32 DAP"),
                  QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"))};
    const ProbeUidResolution r = resolveProbeUidFromList(
        QStringLiteral("070000011a5a5cc60000000000068900a5a5a5a597969908"), probes);
    QCOMPARE(r.uid, QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"));
    QVERIFY(!r.passThrough);
    QVERIFY(r.note.contains(QStringLiteral("自动切")));
    QVERIFY(r.note.contains(QStringLiteral("Air32 DAP")));

    // 配置是假条目 uid "0"（pylink/V8.12g 枚举产物）：同样自动切到唯一真探针
    const ProbeUidResolution zero = resolveProbeUidFromList(QStringLiteral("0"), probes);
    QCOMPARE(zero.uid, QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"));

    // 唯一探针都不在线：报清楚，不空手放行
    const ProbeUidResolution absent =
        resolveProbeUidFromList(QStringLiteral("1234567890abcdef"), {});
    QVERIFY(absent.uid.isEmpty());
    QVERIFY(!absent.passThrough);
    QVERIFY(!absent.note.isEmpty());
}

void TestProbeDetector::resolveUidDriftWithMultipleProbes()
{
    using McuPack::Infra::resolveProbeUidFromList;
    const QString driftedAir = QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908");
    const QList<ProbeInfo> two{
        makeProbe(ProbeKind::PyOcd, QStringLiteral("Air32 DAP"), driftedAir),
        makeProbe(ProbeKind::PyOcd, QStringLiteral("STLink"), QStringLiteral("0668FF3030303030"))};

    // 配置的是 Air32 重插前的 uid：与现 uid 公共前缀 30 位 → 唯一命中 Air32
    const ProbeUidResolution byCommon =
        resolveProbeUidFromList(
            QStringLiteral("070000011a5a5cc60000000000068900a5a5a5a597969908"), two);
    QCOMPARE(byCommon.uid, driftedAir);
    QVERIFY(!byCommon.passThrough);

    // 配置的是彻底不认识的 uid：两探针无法唯一区分 → 报清单失败，绝不猜
    const ProbeUidResolution ambiguous =
        resolveProbeUidFromList(QStringLiteral("deadbeefdeadbeef"), two);
    QVERIFY(ambiguous.uid.isEmpty());
    QVERIFY(!ambiguous.passThrough);
    QVERIFY(ambiguous.note.contains(QStringLiteral("0668FF3030303030")));
    QVERIFY(ambiguous.note.contains(driftedAir));
}

// 短配置（<8 位）永不走前缀放行——单字符 "0" 会前缀命中几乎所有长 uid，
// 假条目时代它就是"永远等"的根源；短 uid 必须落到唯一探针/清单失败分支。
void TestProbeDetector::resolveUidShortConfiguredNeverPrefixPasses()
{
    using McuPack::Infra::resolveProbeUidFromList;
    const QList<ProbeInfo> probes{
        makeProbe(ProbeKind::PyOcd, QStringLiteral("Air32 DAP"),
                  QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"))};
    const ProbeUidResolution r = resolveProbeUidFromList(QStringLiteral("0700"), probes);
    QCOMPARE(r.uid, QStringLiteral("070000011a5a5cc60000000000068909a5a5a5a597969908"));
    QVERIFY(!r.passThrough);
    QVERIFY(r.note.contains(QStringLiteral("自动切")));
}

QTEST_GUILESS_MAIN(TestProbeDetector)
