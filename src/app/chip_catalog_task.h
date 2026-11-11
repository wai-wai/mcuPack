// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.39 P2 重构：逐包 open zip → parse pdsc → 按芯片系列聚合。F4 实测单包解析
// 1 秒以上，必须整体留在 worker 线程；UI 只拿聚合结果填下拉。

#pragma once

#include "use_cases/chip_catalog.h"

#include <QStringList>
#include <QThread>

namespace McuPack::App {

class ChipCatalogTask : public QThread
{
    Q_OBJECT

public:
    explicit ChipCatalogTask(QStringList packPaths, QObject *parent = nullptr);
    // 向导关掉时聚合可能还在跑：析构里等住，避免 QThread 运行中被析构
    ~ChipCatalogTask() override;

    // 只在 finished 之后由主线程调用
    const ChipCatalog &catalog() const { return m_catalog; }
    // 解析失败的包（与"非芯片包被过滤"分开），key=路径 value=原因
    const QVector<QPair<QString, QString>> &parseErrors() const { return m_parseErrors; }

protected:
    void run() override;

private:
    QStringList m_packPaths;
    ChipCatalog m_catalog;
    QVector<QPair<QString, QString>> m_parseErrors;
};

} // namespace McuPack::App
