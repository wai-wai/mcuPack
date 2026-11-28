// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M61 同一条纪律：ToolchainProbe 每个子进程走 waitFinishedInterruptible
// （200ms 分片轮询，打断或到点都 kill + 收尸，见 toolchain_probe.cpp；
// 单次超时口径由调用方给，默认 15 s）。一次向导探测要跑十来个程序，
// 绝不能放在 GUI 线程。
// 注：注释口径曾在 v2.128 审核中被发现过期（声称"裸 waitForFinished"），
// 以本注释与 infra 实现为准；probe 循环级的打断检查见 ChipCatalogTask::run。

#pragma once

#include "toolchain_probe.h"

#include <QThread>

namespace McuPack::App {

class ToolchainProbeTask : public QThread
{
    Q_OBJECT

public:
    explicit ToolchainProbeTask(QString root, QObject *parent = nullptr);
    ~ToolchainProbeTask() override;

    // 只在 finished 之后由主线程调用
    Infra::ToolchainReport report() const { return m_report; }

protected:
    void run() override;

private:
    QString m_root;
    Infra::ToolchainReport m_report;
};

} // namespace McuPack::App
