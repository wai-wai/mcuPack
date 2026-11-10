// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M61/M47：探针枚举要真跑外部工具（pyocd list / J-Link ShowEmuList，秒级），
// 不能压在 UI 线程上。向导调试页的「探测探针」按钮接的就是本任务。

#pragma once

#include "probe/probe_detector.h"

#include <QThread>

namespace McuPack::App {

class ProbeScanTask : public QThread
{
    Q_OBJECT

public:
    explicit ProbeScanTask(const QList<Infra::ProbeBackend> &backends, QObject *parent = nullptr);
    // 页面销毁时扫描可能还在跑：析构里等住，避免 QThread 运行中被析构
    ~ProbeScanTask() override;

    // 只在 finished 之后由主线程调用
    QList<Infra::ProbeScanResult> results() const { return m_results; }

protected:
    void run() override;

private:
    QList<Infra::ProbeBackend> m_backends;
    QList<Infra::ProbeScanResult> m_results;
};

} // namespace McuPack::App
