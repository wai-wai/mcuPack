// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M8 · 一键诊断包（远程排障）：把「版本 + 平台 + 设置快照 + 环境诊断缓存
// + 日志」收进一个 zip，用户点一下导出即可发给支持，不再靠截图描述环境。
//
// 放在 infra：zip I/O 是基础设施能力（与 pack_archive 同层），app/UI 只负责
// 采集数据与弹保存框。纯函数、无 QObject、不碰网络、不摸 QSettings——输入输出
// 全是内存数据，打包结果可离线逐条断言（zip 条目名、manifest 内容、脱敏）。
//
// 脱敏：设置快照是 `key\x1fvalue\x1e` 序列，按 key 黑名单过滤 token/password/
// secret/apikey 一类敏感键（值整段替换为 <redacted>），路径类保留（排障要看路径）。

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

namespace McuPack::Infra {

// 诊断包的一个待写入文件：archivePath 是 zip 内相对路径，content 是内容。
struct DiagnosticFile
{
    QString archivePath;
    QByteArray content;
};

struct DiagnosticBundleResult
{
    bool ok = false;
    QByteArray zipBytes;                 // ok 时为完整 zip 字节
    QVector<QString> entries;            // 实际写入的 zip 条目名（顺序稳定）
    QString error;                       // 不 ok 时的人话原因
};

// 生成诊断包：files 原样写入；另自动生成 manifest.txt（含 pluginVersion /
// platform / 生成时间 / 条目清单）。archivePath 必须是安全相对路径（无 .. /
// 绝对路径 / 反斜杠），否则整包拒绝并给出可读错误。
DiagnosticBundleResult buildDiagnosticBundle(const QVector<DiagnosticFile> &files,
                                             const QString &pluginVersion,
                                             const QString &platform);

// 设置快照脱敏：输入 snapshot() 的原始字节，输出把敏感键的值替换为
// "<redacted>" 的字节；非敏感键值原样保留。纯函数，可逐条断言。
QByteArray redactSettingsSnapshot(const QByteArray &rawSnapshot);

// 生成 manifest.txt 内容（纯函数，便于单测逐行断言）。
QByteArray diagnosticManifest(const QVector<QString> &entryNames,
                              const QString &pluginVersion,
                              const QString &platform,
                              const QString &timestampIso);

} // namespace McuPack::Infra
