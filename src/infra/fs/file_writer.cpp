// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "file_writer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace McuPack::Infra {

bool writeTextFile(const QString &path, const QString &text, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("写文件失败：%1（%2）").arg(path, f.errorString());
        return false;
    }

    const QByteArray bytes = text.toUtf8();
    if (f.write(bytes) != bytes.size()) {
        if (error)
            *error = QStringLiteral("写文件不完整：%1").arg(path);
        return false;
    }
    return true;
}

} // namespace McuPack::Infra
