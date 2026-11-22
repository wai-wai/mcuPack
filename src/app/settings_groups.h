// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 设置的五个分组（v2.33）。每个分组 = 「一个子页的字段 + 这些字段的默认值和归一化」。
//
// 键名、默认值、钳制全部集中在这里，`SettingsStore` 只负责后端、快照、信号。
// 这样"这个键的默认值是多少"和"它在界面上归哪一页"是同一个文件里的事，
// 不用再在 300 行里上下对照。

#pragma once

#include "settings_options.h"

namespace McuPack::App {

class SettingsStore;

// autoResume 的全键（组前缀 McuPack/ 已拼好）。ide 层断点武装实时读同一键
// （C2），用共享常量而不是复制魔法串——改键只动 settings_groups.cpp 一处。
extern const char kDebugAutoResumeFullKey[];

// 分组的基类：只提供"读写某个键"的受保护助手，本身不持任何数据。
// 刻意不继承 QObject —— 分组没有信号，`changed()` 由 SettingsStore 统一发。
class SettingsGroup
{
public:
    virtual ~SettingsGroup() = default;

protected:
    explicit SettingsGroup(SettingsStore *store) : m_store(store) {}

    QVariant value(const char *suffix) const;   // 原始值；键不存在时返回无效 QVariant
    QString str(const char *suffix, const QString &fallback = QString()) const;
    bool flag(const char *suffix, bool fallback) const;
    int number(const char *suffix, int fallback) const;
    void put(const char *suffix, const QVariant &value);
    // 只在「与默认值不同」时落盘。存储里只保留用户显式偏离的项 ——
    // 否则默认值一旦改版（比如 portBase 默认从 3333 换掉），老用户会被自己历史里那串
    // 「值为老默认」的键锁住，永远看不到新默认。
    void putIfNotDefault(const char *suffix, const QVariant &value, const QVariant &def);

    SettingsStore *m_store;
};

// 子页 1：环境与路径。除了 read/write，还提供四个**有效值**访问器（带工具根推导）。
class EnvironmentSettings final : public SettingsGroup
{
public:
    explicit EnvironmentSettings(SettingsStore *store) : SettingsGroup(store) {}

    EnvironmentOptions read() const;
    void write(const EnvironmentOptions &opt);

    // 有效值：显式值 → MCUPACK_TOOLS_ROOT → 自动探测；空目录按工具根推导
    QString toolsRoot() const;
    QStringList packRoots() const;
    QString gccDir() const;
    QString cmsisIncludeDir() const;
    QString cubeDir() const;   // LL/HAL 模板的 STM32Cube 资产根（tools/sdk/cube）

    // 探测工具根：要求目录下有 sdk/gcc-*/bin/arm-none-eabi-gcc.exe，不写死盘符（D27）
    static QString guessToolsRoot();

private:
    QString deriveUnderToolsRoot(const QString &relative) const;
};

// 子页 2：生成默认
class GenerateSettings final : public SettingsGroup
{
public:
    explicit GenerateSettings(SettingsStore *store) : SettingsGroup(store) {}

    GenerateOptions read() const;
    void write(const GenerateOptions &opt);
};

// 子页 3：调试与烧录
class DebugSettings final : public SettingsGroup
{
public:
    explicit DebugSettings(SettingsStore *store) : SettingsGroup(store) {}

    DebugOptions read() const;
    void write(const DebugOptions &opt);
};

// 子页 4：网络与下载
class NetworkSettings final : public SettingsGroup
{
public:
    explicit NetworkSettings(SettingsStore *store) : SettingsGroup(store) {}

    NetworkOptions read() const;
    void write(const NetworkOptions &opt);
};

// 子页 5：诊断与日志
class LogSettings final : public SettingsGroup
{
public:
    explicit LogSettings(SettingsStore *store) : SettingsGroup(store) {}

    LogOptions read() const;
    void write(const LogOptions &opt);
};

// 串口终端（v2.64 M45）：不设子页，只落 lastPort/lastBaud/autoScroll 供窗格回填
class SerialSettings final : public SettingsGroup
{
public:
    explicit SerialSettings(SettingsStore *store) : SettingsGroup(store) {}

    SerialOptions read() const;
    void write(const SerialOptions &opt);
};

// 界面语言（i18n）：不在五个子页里单开一页，挂在「环境与路径」页顶部
class GeneralSettings final : public SettingsGroup
{
public:
    explicit GeneralSettings(SettingsStore *store) : SettingsGroup(store) {}

    GeneralOptions read() const;
    void write(const GeneralOptions &opt);
};

} // namespace McuPack::App
