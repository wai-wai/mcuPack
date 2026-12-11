// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.185：PackDownloader::Options 的组装收口。此前"NetworkOptions → 下载器
// Options（offline/proxyMode/proxyHost/proxyPort）"在 pack_store_dialog、
// tool_center_dialog、gcc_download_dialog 三处各自手拼——漏一处字段就是隐性
// 不一致（比如 v2.109 D2-H3：大包 + aria2 绕过离线闸门的那类事故的温床）。
// 今后所有 UI/任务层要起 PackDownloader，一律走这里；引擎选择（aria2/Qt）
// 仍走 Infra::chooseDownloadEngine（那是"选哪个引擎"，这是"引擎怎么配置"）。

#pragma once

#include "infra/net/pack_downloader.h"

#include "settings_options.h"

namespace McuPack::App {

// NetworkOptions → PackDownloader::Options（离线闸门 + 代理三元组原样透传）
Infra::PackDownloader::Options packDownloaderOptions(const NetworkOptions &net);

} // namespace McuPack::App
