// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.1 Pack 解析：pdsc(XML) → DeviceIndex。
// 约束：纯函数、无 QObject、无 IDE 依赖 —— 可脱机单测（§5.4 第 3 条）。
// pack(zip) 的读取在 infra/pack_archive，本层只吃字节。

#pragma once

#include "devicedescriptor.h"

#include <QByteArray>

namespace McuPack::Domain {

class PdscReader
{
public:
    // 从 pdsc 文本字节解析（唯一入口，读文件/读 pack 都走这里）
    static DeviceIndex parse(const QByteArray &xml, QString *error = nullptr);

    // 便捷：直接从磁盘上的 .pdsc 文件解析
    static DeviceIndex readFile(const QString &pdscPath, QString *error = nullptr);
};

} // namespace McuPack::Domain
