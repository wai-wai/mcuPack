// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "download_engine.h"

#include "aria2_downloader.h"
#include "pack_downloader.h"

namespace McuPack::Infra {

DownloadEngineChoice chooseDownloadEngine(const QUrl &official, const QString &mirrorPrefix,
                                          qint64 expectedSize, const QString &aria2Path,
                                          const QString &toolsRoot, bool offline,
                                          qint64 thresholdBytes)
{
    DownloadEngineChoice choice;
    choice.urls = PackDownloader::candidateUrls(official, mirrorPrefix);

    // 离线模式：aria2 无离线闸门，强制走 Qt 引擎（其 downloadUrls 里有离线检查）
    if (offline)
        return choice;

    // 未知大小（< 0）或未达阈值：Qt 原生（内部按大小自行升级双连接）
    if (expectedSize < 0 || expectedSize < thresholdBytes)
        return choice;

    const QString exe = Aria2Downloader::resolveAria2Executable(aria2Path, toolsRoot);
    if (exe.isEmpty())
        return choice;

    choice.engine = DownloadEngine::Aria2;
    choice.aria2Executable = exe;
    return choice;
}

} // namespace McuPack::Infra
