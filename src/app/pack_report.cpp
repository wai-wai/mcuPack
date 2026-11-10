// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_report.h"

#include "mcupacktr.h"

namespace McuPack::App {

QStringList packParseSummary(const PackParseResult &result)
{
    if (!result.error.isEmpty())
        return {result.error};          // 失败不掺成功行的空壳

    QStringList lines;
    lines << Tr::tr("pack：%1 %2（vendor=%3）")
                 .arg(result.packName, result.packVersion, result.vendor)
          << Tr::tr("pdsc：%1（%2 字节）").arg(result.pdsc).arg(result.pdscBytes)
          << Tr::tr("文件条目：%1").arg(result.entryCount)
          << Tr::tr("器件数：%1").arg(result.deviceCount)
          << QString();
    lines << result.deviceSummaries;
    return lines;
}

} // namespace McuPack::App
