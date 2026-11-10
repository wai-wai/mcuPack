// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 临时（内存）设置存储 —— v2.32 从设置页里抽出来的。
//
// 为什么抽：设置页有两处需要"把界面上的待生效值灌进一个临时存储再拿去用"——
// 一次是脏检查（比 snapshot），一次是诊断（喂 EnvironmentRequest）。两处各自
// `QTemporaryDir + QSettings`，结果是 ui 层直接依赖了存储实现，也绕过了
// SettingsStore 这个单一入口（README 与 §5.1 都写着"设置只经 SettingsStore"）。
//
// 现在存储归 app 层：UI 只说"给我一个临时存储"，不认识 QSettings、也不需要临时目录。

#pragma once

#include "settings_store.h"

#include <QMap>
#include <QVariant>

namespace McuPack::App {

// 纯内存后端：不碰磁盘。拷进 IDE 的配置里它会真的写盘，
// 而这里的目标恰恰是"诊断一个还没 Apply 的界面状态"。
class InMemorySettingsBackend final : public ISettingsBackend
{
public:
    QVariant value(const QString &key, const QVariant &fallback) const override;
    void setValue(const QString &key, const QVariant &value) override;
    void remove(const QString &key) override;
    bool contains(const QString &key) const override;
    QStringList allKeys() const override;
    void sync() override {}

private:
    QMap<QString, QVariant> m_values;
};

// RAII 包装：后端与 store 同生共死。
// 不提供拷贝：两者都是"一次性草稿"，拷贝出去只会让人误以为共享了同一份草稿。
class ScratchSettingsStore
{
public:
    ScratchSettingsStore();
    ~ScratchSettingsStore();
    ScratchSettingsStore(const ScratchSettingsStore &) = delete;
    ScratchSettingsStore &operator=(const ScratchSettingsStore &) = delete;

    SettingsStore &store() { return m_store; }
    // 只读上下文拿不到分组访问器（分组不是 const 的），所以这里也不提供 const 版 ——
    // 想要只读快照请用 store().snapshot()。
    const SettingsStore &store() const { return m_store; }

private:
    InMemorySettingsBackend m_backend;   // 声明在前，保证先构造
    SettingsStore m_store;
};

} // namespace McuPack::App
