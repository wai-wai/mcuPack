// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M61：诊断不得占用 UI 线程。
// 用法：主线程先 EnvironmentRequest::from(settings) 取快照，构造本任务并 start()，
// 连 QThread::finished 后在主线程读 report() 再弹窗。

#pragma once

#include "environment_check.h"

#include <QThread>

namespace McuPack::App {

class EnvironmentCheckTask : public QThread
{
    Q_OBJECT

public:
    explicit EnvironmentCheckTask(EnvironmentRequest request, QObject *parent = nullptr);

    // 只在 finished 之后由主线程调用
    EnvironmentReport report() const { return m_report; }

protected:
    void run() override;

private:
    EnvironmentRequest m_request;
    EnvironmentReport m_report;
};

} // namespace McuPack::App
