// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.1 的“集成解压”实现：不开外部进程、不整包解压，
// 用 Qt 自带的 QZipReader（Qt6Core 私有 API，Q_CORE_EXPORT）按需读取 pack 内单个文件。
//
// 为什么不用解压工具：
//   - 外部 unzip / 7z / Expand-Archive 要依赖用户机器（M19 离线场景不可控）
//   - 47MB 的 F1 pack 全解压 ≈ 200MB 磁盘 + 数秒等待，而首屏只需要 pdsc 一个文件
//   - 需要写单个资产时才落盘，且必须过 zip-slip 校验（M5）

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <memory>

class QZipReader;

namespace McuPack::Infra {

class PackArchive
{
public:
    explicit PackArchive(const QString &packPath);
    ~PackArchive();

    bool isOpen() const { return m_zip != nullptr; }
    QString errorString() const { return m_error; }
    QString packPath() const { return m_packPath; }

    // 全部文件条目（已剔除目录项），用于商店预览与“包含哪些器件”自检
    QStringList filePaths() const;
    bool contains(const QString &entry) const;

    // 按需读取单个文件到内存；条目不存在或解压失败返回空数组并置 error
    QByteArray read(const QString &entry);
    const QString &lastError() const { return m_error; }

    // pack 根目录的 .pdsc（CMSIS-Pack 规定根目录唯一，这里也兜底扫子目录）
    QString findPdsc() const;

    // 安全解压单个文件：拒绝绝对路径、盘符、.. 穿越、反斜杠混写（M5 zip-slip 防护）
    bool extractEntry(const QString &entry, const QString &destDir, QString *error = nullptr);

private:
    QString m_packPath;
    QString m_error;
    std::unique_ptr<QZipReader> m_zip;
};

} // namespace McuPack::Infra
