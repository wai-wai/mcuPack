// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QVector>

namespace McuPack::Infra {

struct TextFile
{
    QString relativePath;
    QString text;
};

bool writeTextFiles(const QString &root, const QVector<TextFile> &files, bool overwrite,
                    QString *error = nullptr);

} // namespace McuPack::Infra
