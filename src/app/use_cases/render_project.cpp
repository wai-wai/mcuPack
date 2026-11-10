// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "render_project.h"

#include "project_generator.h"
#include "project_renderer.h"

#include <QDir>

namespace McuPack::App {

RenderedProjectOutcome renderProject(const GenerationRequest &request)
{
    RenderedProjectOutcome out;

    if (request.outputDir.isEmpty()) {
        out.error = QStringLiteral("输出目录为空");
        return out;
    }
    if (request.packPath.isEmpty() || request.deviceName.isEmpty()) {
        out.error = QStringLiteral("还没选 pack / 器件");
        return out;
    }

    const ProjectGenerator::RenderedProject rendered = ProjectGenerator::render(request);

    out.warnings = rendered.warnings;
    if (!rendered.ok) {
        out.error = rendered.message.isEmpty() ? QStringLiteral("生成失败（生成器未给出原因）")
                                               : rendered.message;
        return out;
    }

    const QString outDir = QDir::cleanPath(request.outputDir);
    for (const Infra::TextFile &file : rendered.files) {
        out.files.append({ProjectRenderer::toSlash(QDir(outDir).filePath(file.relativePath)),
                          file.text});
    }

    // "哪个文件算工程"是 createProject 写下的规则，这里复用，别处不该再判一次
    QStringList paths;
    for (const RenderedFile &file : std::as_const(out.files))
        paths << file.path;
    out.projectFile = projectEntryFile(paths);

    out.ok = true;
    return out;
}

} // namespace McuPack::App
