// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "create_project.h"

#include "mcupacktr.h"

#include <QDir>
#include <QFileInfo>

namespace McuPack::App {

// "哪个文件算工程"的判断只在这里做一次。CMake 工程当然看 CMakeLists.txt，
// 但规则写在用例里，而不是写在向导工厂的回调里 —— 那样 CLI 想打开工程时就得抄一遍。
QString projectEntryFile(const QStringList &paths)
{
    for (const QString &path : paths) {
        const QString name = QFileInfo(path).fileName();
        if (name == QLatin1String("CMakeLists.txt")
            || name.endsWith(QLatin1String(".uvprojx"))
            || name.endsWith(QLatin1String(".ewp")))
            return path;
    }
    return QString();
}

CreatedProject createProject(const GenerationRequest &request)
{
    CreatedProject out;

    if (request.outputDir.isEmpty()) {
        out.error = Tr::tr("输出目录为空");
        return out;
    }
    if (request.packPath.isEmpty() || request.deviceName.isEmpty()) {
        out.error = Tr::tr("还没选 pack / 器件");
        return out;
    }

    const GenerationResult result = ProjectGenerator::generate(request);

    out.files = result.files;
    out.warnings = result.warnings;
    out.device = result.device;
    out.interruptCount = result.interruptCount;
    out.projectDirectory = QDir::cleanPath(request.outputDir);

    if (!result.ok) {
        out.error = result.message.isEmpty() ? Tr::tr("生成失败（生成器未给出原因）")
                                             : result.message;
        return out;
    }

    out.projectFile = projectEntryFile(out.files);

    out.ok = true;
    return out;
}

} // namespace McuPack::App
