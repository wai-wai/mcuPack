// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "template_catalog_py32.h"

namespace McuPack::App {

bool tryPy32f030Traits(const QString &deviceName, FamilyTraits &f)
{
    if (!deviceName.startsWith(QLatin1String("PY32F030"), Qt::CaseInsensitive))
        return false;
    // pdsc 器件名是 PY32F030x8（x 为占位），对应设备头 py32f030x8.h；x4/x6/x7 同理。
    // 兼容带封装后缀的写法（PY32F030C8T6 -> x8 档由 Flash 字母定），这里只处理 pdsc 原名。
    QString lower = deviceName.toLower();
    if (lower.size() < 10 || lower.at(8) != QLatin1Char('x'))
        return false;
    f.key = QStringLiteral("py32f030");
    f.deviceHeader = lower + QStringLiteral(".h");
    f.regDeviceHeader = f.deviceHeader;
    f.systemHeader = QStringLiteral("system_py32f0xx.h");
    f.supportsSpl = false;
    f.splPrefix = QStringLiteral("py32f0xx_");
    f.splConfHeader = QStringLiteral("py32f0xx_hal_conf.h");
    return true;
}

} // namespace McuPack::App