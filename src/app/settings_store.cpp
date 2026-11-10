// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SettingsStore 只剩后端适配、键前缀、快照与信号。字段级的东西都在 settings_groups.cpp。

#include "settings_store.h"

#include <QSettings>

namespace McuPack::App {

namespace {

constexpr const char *kPrefix = "McuPack/";

} // namespace

SettingsStore::SettingsStore(ISettingsBackend *backend, QObject *parent)
    : QObject(parent)
    , m_backend(backend)
{
}

SettingsStore::SettingsStore(QSettings *settings, QObject *parent)
    : QObject(parent)
{
    if (settings) {
        m_ownedBackend = new QSettingsBackend(settings);
        m_backend = m_ownedBackend;
    }
}

SettingsStore::~SettingsStore()
{
    delete m_ownedBackend;
}

// ---------------------------------------------------------------- 后端适配

QVariant QSettingsBackend::value(const QString &key, const QVariant &fallback) const
{
    return m_settings ? m_settings->value(key, fallback) : fallback;
}

void QSettingsBackend::setValue(const QString &key, const QVariant &value)
{
    if (m_settings)
        m_settings->setValue(key, value);
}

void QSettingsBackend::remove(const QString &key)
{
    if (m_settings)
        m_settings->remove(key);
}

bool QSettingsBackend::contains(const QString &key) const
{
    return m_settings && m_settings->contains(key);
}

QStringList QSettingsBackend::allKeys() const
{
    return m_settings ? m_settings->allKeys() : QStringList();
}

void QSettingsBackend::sync()
{
    if (m_settings)
        m_settings->sync();
}

// ---------------------------------------------------------------- 键与读写

QString SettingsStore::keyOf(const char *suffix)
{
    return QString::fromLatin1(kPrefix) + QString::fromLatin1(suffix);
}

QVariant SettingsStore::rawValue(const char *suffix) const
{
    if (!m_backend)
        return {};
    const QString k = keyOf(suffix);
    return m_backend->contains(k) ? m_backend->value(k) : QVariant();
}

void SettingsStore::rawPut(const char *suffix, const QVariant &value)
{
    if (!m_backend)
        return;
    const QString k = keyOf(suffix);

    // "空值" 一律落成"键不存在"。否则把界面 load 一遍再 save 一遍，会凭空多出三十几个
    // 值为空/默认的键，快照与脏检查都会把"什么都没改"判成"有改动"（v2.32 实测踩到）。
    const bool isEmpty = !value.isValid()
        || (value.typeId() == QMetaType::QString && value.toString().isEmpty())
        || (value.typeId() == QMetaType::QStringList && value.toStringList().isEmpty());
    auto notify = [this] {
        if (m_batchDepth > 0)
            m_batchDirty = true;
        else
            emit changed();
    };

    if (isEmpty) {
        if (m_backend->contains(k)) {
            m_backend->remove(k);
            notify();
        }
        return;
    }

    if (m_backend->value(k) == value)
        return;                       // 没变化就不写，也不发信号
    m_backend->setValue(k, value);
    notify();
}

SettingsBatch::SettingsBatch(SettingsStore *store)
    : m_store(store)
{
    if (m_store)
        ++m_store->m_batchDepth;
}

SettingsBatch::~SettingsBatch()
{
    if (!m_store)
        return;
    if (--m_store->m_batchDepth == 0 && m_store->m_batchDirty) {
        m_store->m_batchDirty = false;
        emit m_store->changed();     // 整组写完才发一次
    }
}

void SettingsStore::sync()
{
    if (m_backend)
        m_backend->sync();
}

QByteArray SettingsStore::snapshot() const
{
    if (!m_backend)
        return {};
    QByteArray out;
    for (const QString &k : m_backend->allKeys()) {
        if (k.startsWith(QString::fromLatin1(kPrefix)))
            out += k.toUtf8() + '\x1f' + m_backend->value(k).toString().toUtf8() + '\x1e';
    }
    return out;
}

} // namespace McuPack::App
