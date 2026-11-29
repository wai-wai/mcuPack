// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "thread_stop.h"
#include "regenerate_plan_task.h"

#include <utility>

namespace McuPack::App {

RegeneratePlanTask::RegeneratePlanTask(QString projectDir, RegenerationEnvironment env,
                                       bool computeDiff, QObject *parent)
    : QThread(parent)
    , m_projectDir(std::move(projectDir))
    , m_env(std::move(env))
    , m_computeDiff(computeDiff)
{
}

void RegeneratePlanTask::run()
{
    // 编排在用例层（use_cases/regenerate_project）：读事实 + 算计划都在 worker，
    // 磁盘读 / json 解析 / render / LCS 全部离开 UI 线程
    m_facts = readRegenerationFacts(m_projectDir, m_env);
    if (m_facts.ok)
        m_plan = planRegeneration(m_facts, m_computeDiff);
}

RegeneratePlanTask::~RegeneratePlanTask()
{
    App::stopThread(this);
}

} // namespace McuPack::App
