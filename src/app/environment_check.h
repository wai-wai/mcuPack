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

class EnvironmentCheck
{
public:
    // 纯查询：设置页点「诊断」、插件自检菜单、CLI 都走这里
    static EnvironmentReport run(const SettingsStore &settings);
};

} // namespace McuPack::App
