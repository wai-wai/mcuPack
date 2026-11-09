// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.1 Pack 解析：pdsc(XML) → DeviceIndex。
// 约束：纯函数、无 QObject、无 IDE 依赖、**不碰文件系统** —— 可脱机单测（§5.4 第 3 条）。
// 读文件由调用方负责：pack 内条目走 infra::PackArchive::read()，磁盘上的 .pdsc 由调用方读成字节再交进来。
// （M59：原 readFile() 已删除，domain 层不允许出现 QFile/QDir。）

#pragma once

#include "devicedescriptor.h"

#include <QByteArray>

namespace McuPack::Domain {

class PdscReader
{
public:
    // M40 的量化上限：畸形 pdsc（深度嵌套 / 海量元素 / 实体膨胀）不能把解析器拖死。
    // 正常 pdsc 实测：F1 210 KB、最深 6 层、约 2 万个元素 —— 下面的默认值留了 30 倍余量。
    struct Limits
    {
        int maxBytes = 64 << 20;       // 输入字节数
        int maxDepth = 32;             // XML 元素嵌套深度
        int maxElements = 5000000;     // 累计 StartElement 个数
    };

    // 从 pdsc 文本字节解析（唯一入口：读 pack 条目、读磁盘 .pdsc 都由调用方先取字节）
    static DeviceIndex parse(const QByteArray &xml,
                             QString *error = nullptr,
                             const Limits &limits = Limits());
};

} // namespace McuPack::Domain
