// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "settings_scratch.h"

namespace McuPack::App {

QVariant InMemorySettingsBackend::value(const QString &key, const QVariant &fallback) const
{
    const auto it = m_values.constFind(key);
    return it == m_values.constEnd() ? fallback : it.value();
}

void InMemorySettingsBackend::remove(const QString &key)
{
    m_values.remove(key);
}

void InMemorySettingsBackend::setValue(const QString &key, const QVariant &value)
{
    m_values.insert(key, value);
}

bool InMemorySettingsBackend::contains(const QString &key) const
{
    return m_values.contains(key);
}

QStringList InMemorySettingsBackend::allKeys() const
{
    return m_values.keys();
}

ScratchSettingsStore::ScratchSettingsStore()
    : m_store(&m_backend)
{
}

ScratchSettingsStore::~ScratchSettingsStore() = default;

} // namespace McuPack::App
