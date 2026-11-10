// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 `app/scan_devices`：后台扫描 / 刷新器件索引。
//
// 现在有两处入口需要它 —— 向导的"扫 pack 根目录"和"选中 pack 后拿器件索引"；
// 二者以前各自把"开 zip → 找 pdsc → parse"写了一遍（一处在 PackLocator 的
// 懒加载里、一处在 PackParseTask::run）。抽到用例层后线程类只是薄壳，
// 而这段编排终于能在单测里直接跑（不用起 GUI、不用起线程）。

#pragma once

#include "pack/pack_locator.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

struct PackScanOutcome
{
    QVector<Infra::PackEntry> packs;
    QStringList rootErrors;   // 根目录不存在 / 不可读这类"环境问题"，与单个 pack 的 error 分开
};

struct DeviceIndexOutcome
{
    bool ok = false;
    QString error;                 // ok=false 时的一句话原因
    Domain::DeviceIndex index;     // ok=true 时可用；find() 支持订购型号别名
    // 下面三个是"包本身长什么样"的事实，CLI/诊断要显示，顺手一并返回，
    // 免得调用方为了三个数字再开一次 zip
    QString pdsc;
    int pdscBytes = 0;
    int entryCount = 0;
    int deviceCount = 0;
};

// 扫全部根目录下的 *.pack（总是重新扫，调用方决定要不要缓存）
PackScanOutcome scanDevicePacks(const QStringList &roots);

// 打开单个 pack → 找 pdsc → 解析器件索引。
// 与 PackLocator::deviceIndex 的区别：这里不持有缓存、不依赖对象状态，
// 适合在 worker 线程里用独立实例跑（结果再由主线程 prime 进缓存）。
DeviceIndexOutcome loadDeviceIndex(const QString &packPath);

} // namespace McuPack::App
