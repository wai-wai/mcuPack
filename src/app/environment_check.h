// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.6 第 1 步的验收物：设置页「诊断」按钮背后的检查器。
//
// 纪律：
//   * 只读设置、只检查文件与进程，不改任何东西（apply 由页面负责）。
//   * 分级：Error = 缺了就跑不了；Warn = 缺了某功能不可用（可后补）。
//   * 不做版本比较（D27）：gcc 版本只用于显示。

#pragma once

#include <QString>
#include <QVector>

namespace McuPack::App {

class SettingsStore;

enum class CheckLevel
{
    Ok,
    Warn,
    Error
};

struct CheckItem
{
    QString id;        // 稳定标识（单测断言用）
    QString label;     // 人读标题
    CheckLevel level = CheckLevel::Ok;
    QString detail;    // 具体结论：路径、版本、缺什么

    QString levelText() const;
    QString oneLine() const;   // "[OK] 标题：详情"
};

struct EnvironmentReport
{
    QVector<CheckItem> items;

    int errors() const;
    int warnings() const;
    bool ok() const { return errors() == 0; }   // Warn 不阻断
    QString toPlainText() const;

    const CheckItem *find(const QString &id) const;
};

// M61：诊断要能在 worker 线程跑，而 SettingsStore 背后是 QSettings（无跨线程保证）。
// 所以主线程先取一份纯数据快照，线程里只碰文件系统与 QProcess。
struct EnvironmentRequest
{
    QString toolsRoot;
    QString gccDir;
    QString cmsisIncludeDir;
    QStringList packRoots;
    QString pyocdDir;
    QString jlinkDir;
    QString openocdDir;

    // 只在主线程调用（触 QSettings）
    static EnvironmentRequest from(const SettingsStore &settings);
};

class EnvironmentCheck
{
public:
    // 兼容入口：内部先取快照再走 run(request)
    static EnvironmentReport run(const SettingsStore &settings);
    // 纯数据入口：可在线程里跑（不碰 QSettings）
    static EnvironmentReport run(const EnvironmentRequest &request);
};

} // namespace McuPack::App
