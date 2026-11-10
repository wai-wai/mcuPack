// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "environment_check_task.h"

namespace McuPack::App {

EnvironmentCheckTask::EnvironmentCheckTask(EnvironmentRequest request, QObject *parent)
    : QThread(parent)
    , m_request(std::move(request))
{
}

void EnvironmentCheckTask::run()
{
    m_report = EnvironmentCheck::run(m_request);
}


EnvironmentCheckTask::~EnvironmentCheckTask()
{
    if (!isFinished()) {
        requestInterruption();
        wait(10000);
    }
}

} // namespace McuPack::App
