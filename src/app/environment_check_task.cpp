// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "thread_stop.h"
#include "environment_check_task.h"

namespace McuPack::App {

EnvironmentCheckTask::EnvironmentCheckTask(EnvironmentRequest request, QObject *parent)
    : QThread(parent)
    , m_request(std::move(request))
{
}

void EnvironmentCheckTask::run()
{
    // 编排在用例层（app/use_cases/run_selfcheck）：结论措辞与分级规则只在那里定
    m_outcome = runSelfCheck(m_request);
}


EnvironmentCheckTask::~EnvironmentCheckTask()
{
    App::stopThread(this);
}

} // namespace McuPack::App
