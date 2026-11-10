// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M61 / M31：pack 目录扫描（含每个包的 pdsc 解析）必须离开 UI 线程。
// 向导第 3 步将来接的就是本任务，别再让首扫卡住 IDE。

#pragma once

#include "pack/pack_locator.h"

#include <QThread>
#include <QVector>

namespace McuPack::App {

class PackScanTask : public QThread
{
    Q_OBJECT

public:
    explicit PackScanTask(QStringList roots, QObject *parent = nullptr);
    // 页面/任务持有者可能先于扫描结束被销毁：析构里等住，避免 QThread 运行中被析构
    ~PackScanTask() override;

    // 只在 finished 之后由主线程调用
    QVector<Infra::PackEntry> packs() const { return m_packs; }
    // 根目录层面的问题（不存在/不可读），与单个 pack 的 error 分开报
    QStringList rootErrors() const { return m_rootErrors; }

protected:
    void run() override;

private:
    QStringList m_roots;
    QVector<Infra::PackEntry> m_packs;
    QStringList m_rootErrors;
};

} // namespace McuPack::App
