// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M35 ProbeDetector：探针枚举 + M47/D30 探针选择。
// 解析与选择都是纯函数，所以没插板子也能测"表格长什么样/该选谁"；
// 最后两条真跑本机环境：pyOCD 与诊断接线 —— 探针在/不在都必须给确定结论，
// 不能把"解析崩了"显示成"没插探针"，也不能假设探针一定不在。

#pragma once

#include <QObject>

class TestProbeDetector : public QObject
{
    Q_OBJECT

private slots:
    void parsesPyocdTable();
    void pyocdNoProbesIsNotAnError();
    void pyocdGbkCrashStillYieldsProbe();
    void unknownOutputIsAnError();
    void nonZeroExitIsAnError();
    void parsesJLinkEmuList();
    void jlinkNoEmulatorsIsNotAnError();
    void missingExecutableIsReportedNotCrash();
    void describeAllCountsProbes();
    void livePyocdScanAgreesWithItsOwnOutput();

    // 接线验证：诊断报告里必须真有 probes 这一项，否则 ProbeDetector 就是死代码
    void environmentReportCarriesProbeItem();

    // M47/D30 选择：「默认零点击，异常时手选」里的"默认"半边
    void probeRoleClassification();
    void selectorPrefersRememberedSerial();
    void selectorFallsBackWhenRememberedMissing();
    void selectorOrdersByPreference();
    void selectorSkipsFailedBackendsAndEmptyUids();
    void selectorExplainsNoProbe();

    // 2026-11-21 通用探针匹配：uid 漂移自适应 / 多探针唯一化 / 假条目过滤
    void parseFiltersZeroUidArtifactRow();
    void parseSkipsDualInterfaceContinuationRow();
    void parseJLinkIgnoresZeroSerialArtifact();
    void resolveUidExactAndPrefixPassThrough();
    void resolveUidEmptyConfiguredSelectsUniqueOrFail();
    void resolveUidDriftAutoSwitches();
    void resolveUidDriftWithMultipleProbes();
    void resolveUidShortConfiguredNeverPrefixPasses();
};
