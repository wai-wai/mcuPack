// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.134（审核 M1）：再生成规划不得占用 UI 线程。护栏（v2.132）之后内存有界，
// 但极端输入下 LCS 逐格比较仍可能让 UI 卡数秒——正是 v2.129 挂死事故的路径。
// 用法：主线程取 projectDir + RegenerationEnvironment 快照，构造本任务并 start()，
// 连 QThread::finished 后在主线程读 facts()/plan()，再弹预览对话框。

#pragma once

#include "use_cases/regenerate_project.h"

#include <QThread>

namespace McuPack::App {

class RegeneratePlanTask : public QThread
{
    Q_OBJECT

public:
    explicit RegeneratePlanTask(QString projectDir, RegenerationEnvironment env,
                                bool computeDiff, QObject *parent = nullptr);
    // 插件卸载/对象销毁时可能还在算：等住，别让 QThread 在 run 中被析构
    ~RegeneratePlanTask() override;

    // 只在 finished 之后由主线程调用
    RegenerationFacts facts() const { return m_facts; }
    RegenerationPlan plan() const { return m_plan; }

protected:
    void run() override;

private:
    QString m_projectDir;
    RegenerationEnvironment m_env;
    bool m_computeDiff = true;
    RegenerationFacts m_facts;
    RegenerationPlan m_plan;
};

} // namespace McuPack::App
