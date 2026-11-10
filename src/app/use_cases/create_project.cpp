// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "create_project.h"

#include <QDir>
#include <QFileInfo>

namespace McuPack::App {

namespace {

// "哪个文件算工程"的判断只在这里做一次。CMake 工程当然看 CMakeLists.txt，
// 但规则写在用例里，而不是写在向导工厂的回调里 —— 那样 CLI 想打开工程时就得抄一遍。
bool isProjectEntryFile(const QString &path)
{
    const QString name = QFileInfo(path).fileName();
    return name == QLatin1String("CMakeLists.txt")
        || name.endsWith(QLatin1String(".uvprojx"))
        || name.endsWith(QLatin1String(".ewp"));
}

} // namespace

CreatedProject createProject(const GenerationRequest &request)
{
    CreatedProject out;

    if (request.outputDir.isEmpty()) {
        out.error = QStringLiteral("输出目录为空");
        return out;
    }
    if (request.packPath.isEmpty() || request.deviceName.isEmpty()) {
        out.error = QStringLiteral("还没选 pack / 器件");
        return out;
    }

    const GenerationResult result = ProjectGenerator::generate(request);

    out.files = result.files;
    out.warnings = result.warnings;
    out.device = result.device;
    out.interruptCount = result.interruptCount;
    out.projectDirectory = QDir::cleanPath(request.outputDir);

    if (!result.ok) {
        out.error = result.message.isEmpty() ? QStringLiteral("生成失败（生成器未给出原因）")
                                             : result.message;
        return out;
    }

    for (const QString &path : std::as_const(out.files)) {
        if (isProjectEntryFile(path)) {
            out.projectFile = path;
            break;
        }
    }

    out.ok = true;
    return out;
}

} // namespace McuPack::App
