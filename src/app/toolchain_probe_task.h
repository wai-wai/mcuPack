// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M61 同一条纪律：ToolchainProbe 内部是 QProcess::waitForFinished（单次默认 15 s），
// 一次向导探测要跑十来个程序，绝不能放在 GUI 线程。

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
