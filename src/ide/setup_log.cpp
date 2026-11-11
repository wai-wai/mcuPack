// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "setup_log.h"

#include "mcupack_version.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTextStream>

namespace McuPack::Internal {

namespace {

// begin 之后才有值；为空表示当前会话没有落点，write 直接忽略。
QString s_projectDir;

QString logFilePath()
{
    if (s_projectDir.isEmpty())
        return {};
    return QDir(s_projectDir).filePath(QStringLiteral("mcupack/setup_log.txt"));
}

} // namespace

void SetupLog::begin(const QString &projectDir)
{
    s_projectDir = projectDir;
    if (s_projectDir.isEmpty())
        return;
    QDir(s_projectDir).mkpath(QStringLiteral("mcupack"));
    write(QStringLiteral("==== McuPack v%1 (built %2) ====")
              .arg(QLatin1String(McuPack::kPluginVersion),
                   QLatin1String(McuPack::kBuildStamp)));
}

void SetupLog::write(const QString &message)
{
    const QString path = logFilePath();
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << QDateTime::currentDateTime().toString(Qt::ISODateWithMs) << ' ' << message << '\n';
}

} // namespace McuPack::Internal
