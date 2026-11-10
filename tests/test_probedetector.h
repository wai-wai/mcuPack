// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M35 ProbeDetector：探针枚举。
// 解析部分是纯函数，所以没插板子也能测"表格长什么样"；
// 只有最后一条真跑本机的 pyOCD（本机没探针时它必须明确报 0 个，而不是崩/空）。

#pragma once

#include <QObject>

class TestProbeDetector : public QObject
{
    Q_OBJECT

private slots:
    void parsesPyocdTable();
    void pyocdNoProbesIsNotAnError();
    void unknownOutputIsAnError();
    void nonZeroExitIsAnError();
    void parsesJLinkEmuList();
    void jlinkNoEmulatorsIsNotAnError();
    void missingExecutableIsReportedNotCrash();
    void describeAllCountsProbes();
    void livePyocdScanAgreesWithItsOwnOutput();

    // 接线验证：诊断报告里必须真有 probes 这一项，否则 ProbeDetector 就是死代码
    void environmentReportCarriesProbeItem();
};
