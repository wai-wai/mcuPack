// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "net_download_options.h"

namespace McuPack::App {

Infra::PackDownloader::Options packDownloaderOptions(const NetworkOptions &net)
{
    Infra::PackDownloader::Options opts;
    opts.offline = net.offline;
    opts.proxyMode = net.proxyMode;
    opts.proxyHost = net.proxyHost;
    opts.proxyPort = net.proxyPort;
    return opts;
}

} // namespace McuPack::App
