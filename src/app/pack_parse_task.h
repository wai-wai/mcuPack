// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M61：单个 pack 的打开 + pdsc 解析也可能走外部解压（F4 的 zip 变体实测 1 秒以上），
// 同样搬到 worker 线程；UI 只拿结构化结果拼文案。

#pragma once

#include <QString>
#include <QStringList>
#include <QThread>

namespace McuPack::App {

struct PackParseResult
{
    QString error;          // 非空 = 失败（打不开 / 没 pdsc / 解析失败）
    QString packName;
    QString packVersion;
    QString vendor;
    QString pdsc;           // 包内 pdsc 条目名
    int pdscBytes = 0;
    int entryCount = 0;
    int deviceCount = 0;
    QStringList deviceSummaries;   // 前几个器件的一行摘要（给人看的）
};

class PackParseTask : public QThread
{
    Q_OBJECT

public:
    explicit PackParseTask(QString packPath, QObject *parent = nullptr);
    // 同 PackScanTask：向导关掉时解析可能还在跑
    ~PackParseTask() override;

    // 只在 finished 之后由主线程调用
    PackParseResult result() const { return m_result; }

protected:
    void run() override;

private:
    QString m_packPath;
    PackParseResult m_result;
};

} // namespace McuPack::App
