// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.2 / §6.13.5 / D22：全局设置的**唯一入口**。
//
// 纪律：
//   * 除本模块外，任何模块不许直接摸 QSettings（页面不拼键名，生成器不认识设置）。
//   * 键前缀统一 `McuPack/`，键名集中在 settings_groups.cpp，改键只改那一处。
//   * 构造时注入 QSettings：IDE 里传 Core::ICore::settings()，单测里传临时 INI，
//     所以本模块不依赖 Qt Creator，能脱机测（§5.4 第 7 条）。
//   * 这里只做"后端 + 快照 + 信号"，不做校验（校验在 app/EnvironmentCheck）。
//
// v2.33 的分工（§5.4 第 1 条：> 12 个公有方法必须先拆再合）：
//   * 本类只剩 10 个公有方法（2 个构造 + 析构 + 5 个分组 + snapshot + sync）；
//   * 76 个 getter/setter 按子页收进 5 个分组（settings_groups.h），每组 read/write 两个入口。
//   这不只是"分文件"：一组设置一次读完，写回也是一次 —— 界面和存储的对应关系变成可对照的。

#pragma once

#include "settings_groups.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>

class QSettings;

namespace McuPack::App {

// 最小设置后端接口。存在的理由：Qt Creator 的 Utils::QtcSettings 是 **私有继承** QSettings，
// 传不进 `QSettings*` 形参（实测 C2243）。用一个只有 5 个函数的接口把 IDE 与存储解耦：
//   * 单测/CLI 用 QSettingsBackend（临时 INI，完全脱机）
//   * 插件里用 QtcSettingsBackend（写进 IDE 自己的配置文件）
class ISettingsBackend
{
public:
    virtual ~ISettingsBackend() = default;

    virtual QVariant value(const QString &key, const QVariant &fallback = {}) const = 0;
    virtual void setValue(const QString &key, const QVariant &value) = 0;
    // 真删除键：`setValue(key, QVariant())` 在 QSettings 上等价于删除，但在内存后端上
    // 会留下一个"存在但无效"的键，快照照样看得见。所以显式给 remove（v2.33）。
    virtual void remove(const QString &key) = 0;
    virtual bool contains(const QString &key) const = 0;
    virtual QStringList allKeys() const = 0;
    virtual void sync() = 0;
};

class QSettingsBackend final : public ISettingsBackend
{
public:
    explicit QSettingsBackend(QSettings *settings) : m_settings(settings) {}

    QVariant value(const QString &key, const QVariant &fallback) const override;
    void setValue(const QString &key, const QVariant &value) override;
    void remove(const QString &key) override;
    bool contains(const QString &key) const override;
    QStringList allKeys() const override;
    void sync() override;

private:
    QSettings *m_settings;
};

class SettingsStore;

// RAII：把一组逐键写入合并成**一次** changed()。
// 存在的理由（v2.33 实测）：setter 时代一次保存只写 1 个键、发 1 次信号；
// 改成"整组 write"后一次会写十几个键，逐个 emit 会让向导页刷新十几遍，
// 测试里 QSignalSpy 也直接数到 11 次。
class SettingsBatch
{
public:
    explicit SettingsBatch(SettingsStore *store);
    ~SettingsBatch();
    SettingsBatch(const SettingsBatch &) = delete;
    SettingsBatch &operator=(const SettingsBatch &) = delete;

private:
    SettingsStore *m_store;
};

class SettingsStore : public QObject
{
    Q_OBJECT

public:
    explicit SettingsStore(ISettingsBackend *backend, QObject *parent = nullptr);
    // 便利构造：单测/CLI 直接给 QSettings
    explicit SettingsStore(QSettings *settings, QObject *parent = nullptr);
    ~SettingsStore() override;

    EnvironmentSettings &env() { return m_env; }
    GenerateSettings &generate() { return m_generate; }
    DebugSettings &debug() { return m_debug; }
    NetworkSettings &network() { return m_network; }
    LogSettings &log() { return m_log; }
    SerialSettings &serial() { return m_serial; }   // v2.64 M45
    GeneralSettings &general() { return m_general; }   // i18n：界面语言

    // 供页面判断"用户是否改过"：读一次全部键，比较用
    QByteArray snapshot() const;

    void sync();

signals:
    // 任一键被写入且值确实变化后触发（向导页据此刷新默认值）
    void changed();

private:
    friend class SettingsGroup;
    friend class SettingsBatch;

    // 键前缀：`McuPack/` + suffix
    static QString keyOf(const char *suffix);
    QVariant rawValue(const char *suffix) const;
    void rawPut(const char *suffix, const QVariant &value);

    ISettingsBackend *m_backend = nullptr;
    int m_batchDepth = 0;        // > 0 时把 changed() 攒到 SettingsBatch 析构再发
    bool m_batchDirty = false;
    QSettingsBackend *m_ownedBackend = nullptr;   // 由 QSettings 便利构造创建时才有

    // 分组与 store 同生共死；分组只存一个回指指针，构造时传 this 是安全的（不访问其他成员）
    EnvironmentSettings m_env{this};
    GenerateSettings m_generate{this};
    DebugSettings m_debug{this};
    NetworkSettings m_network{this};
    LogSettings m_log{this};
    SerialSettings m_serial{this};   // v2.64 M45
    GeneralSettings m_general{this};   // i18n：界面语言
};

} // namespace McuPack::App
