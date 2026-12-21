// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 工程生成器「工具链文件拷贝」分相（从 project_generator_assets.cpp 拆出，
// 该函数依赖 T5.1 方言分支，独立成 TU 避免 assets.cpp 越过 800 行护栏）。
// 声明见 project_generator_internal.h。

#include "project_generator_internal.h"

#include "project_generator.h"
#include "error_codes.h"
#include "mcupacktr.h"
#include "project_renderer.h"

#include "fs/file_writer.h"

#include <QFile>
#include <QFileInfo>

namespace McuPack::App {

// ---------------------------------------------------------------- 分相 7：工具链文件拷贝（缺它 preset 当场失败，宁可拒绝生成）
bool copyToolchainFile(RenderCtx &c)
{
    const GenerationRequest &req = c.req;
    auto &res = c.res;
    QVector<Infra::TextFile> &files = c.files;
    // 审核问题 8：工具链文件是必需资产——没有它 preset 指向的文件不存在，当场失败。
    // 阶段五 T5.1：AC6 用纯函数渲染工具链文件（同路径）；Gcc 读静态文件零回归。
    const bool ac6 = c.dialect == Domain::CompilerDialect::ArmClang
                     || c.dialect == Domain::CompilerDialect::Clang;
    if (ac6) {
        files.append({QStringLiteral("cmake/arm-none-eabi.cmake"),
                      Domain::ArmToolchainFile::renderAc6()});
        return true;
    }
    // 阶段五 T5.2：IAR 用纯函数渲染工具链文件（同路径）；Gcc 读静态文件零回归。
    if (c.dialect == Domain::CompilerDialect::Iar) {
        files.append({QStringLiteral("cmake/arm-none-eabi.cmake"),
                      Domain::ArmToolchainFile::renderIar()});
        return true;
    }
    if (!req.toolchainFile.isEmpty() && QFileInfo::exists(req.toolchainFile)) {
        QFile in(req.toolchainFile);
        if (!in.open(QIODevice::ReadOnly)) {
            res.message = Tr::tr("读工具链文件失败：%1（%2）").arg(req.toolchainFile, in.errorString());
            return false;
        }
        const QByteArray data = in.readAll();
        if (in.error() != QFileDevice::NoError) {
            res.message = Tr::tr("读工具链文件失败：%1（%2）").arg(req.toolchainFile, in.errorString());
            return false;
        }
        files.append({QStringLiteral("cmake/arm-none-eabi.cmake"), QString::fromUtf8(data)});
    } else {
        res.message = Tr::tr("%1工具链文件缺失（%2）：没有它生成的工程无法交叉编译")
                          .arg(Domain::errorTag(QStringLiteral("MCU-E002")), req.toolchainFile);
        return false;
    }
    return true;
}

} // namespace McuPack::App
