// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M61：诊断不得占用 UI 线程。
// 用法：主线程先 EnvironmentRequest::from(settings) 取快照，构造本任务并 start()，
// 连 QThread::finished 后在主线程读 report() 再弹窗。

#pragma once

#include "environment_check.h"
#include "use_cases/run_selfcheck.h"

#include <QThread>

namespace McuPack::App {

class EnvironmentCheckTask : public QThread
{
    Q_OBJECT

public:
    explicit EnvironmentCheckTask(EnvironmentRequest request, QObject *parent = nullptr);
    // 插件卸载/对象销毁时可能还在探测：等住，别让 QThread 在 run 中被析构
    ~EnvironmentCheckTask() override;

    // 只在 finished 之后由主线程调用
    SelfCheckOutcome outcome() const { return m_outcome; }
    EnvironmentReport report() const { return m_outcome.report; }   // 兼容旧调用

protected:
    void run() override;

private:
    EnvironmentRequest m_request;
    SelfCheckOutcome m_outcome;
};

} // namespace McuPack::App
