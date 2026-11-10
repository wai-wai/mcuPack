// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "toolchain_probe_task.h"
#include "thread_stop.h"

#include "toolchain_profile.h"

namespace McuPack::App {

ToolchainProbeTask::ToolchainProbeTask(QString root, QObject *parent)
    : QThread(parent)
    , m_root(std::move(root))
{
}

ToolchainProbeTask::~ToolchainProbeTask()
{
    stopThread(this);
}

void ToolchainProbeTask::run()
{
    m_report = Infra::ToolchainProbe::probe(m_root, Domain::ToolchainProfile::gccArm(), 15000);
}

} // namespace McuPack::App
