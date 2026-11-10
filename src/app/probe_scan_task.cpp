// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "probe_scan_task.h"

#include "thread_stop.h"

namespace McuPack::App {

ProbeScanTask::ProbeScanTask(const QList<Infra::ProbeBackend> &backends, QObject *parent)
    : QThread(parent)
    , m_backends(backends)
{
}

ProbeScanTask::~ProbeScanTask()
{
    App::stopThread(this);
}

void ProbeScanTask::run()
{
    m_results = Infra::ProbeDetector(m_backends).scanAll();
}

} // namespace McuPack::App
