// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 分区布局（boot + app + 参数区，允许多 boot / 多 app / 多参数区）的领域模型。
// 纯数据 + 纯校验，供生成器（app）与向导页（ui）共用同一套事实与规则。

#pragma once

#include "devicedescriptor.h"

#include <QString>
#include <QVector>

namespace McuPack::Domain {

enum class PartitionKind
{
    Boot,   // 引导镜像（可多个：双区 OTA 的 BL1/BL2）
    App,    // 应用镜像（至少一个；布局里必须指定哪个是启动镜像）
    Param,  // 参数区（出厂参数/标定数据，只读数据段，不落 section）
};

struct MemoryPartition
{
    QString name;    // 标识符；链接脚本 MEMORY 区名与 __<NAME>_BASE 符号取大写形式
    PartitionKind kind = PartitionKind::App;
    quint32 start = 0;
    quint32 size = 0;
};

struct PartitionLayout
{
    QVector<MemoryPartition> partitions;
    QString activeImage;    // 设为启动镜像的 Boot/App 分区名；空布局必须留空
    bool isEmpty() const { return partitions.isEmpty(); }
};

class PartitionLayoutValidator
{
public:
    // 空布局合法（生成器按无分区处理）。非空布局的规则：
    //   1. 名称是合法标识符且不区分大小写唯一（要当 C 符号与 MEMORY 区名）
    //   2. 至少一个 App；activeImage 必须指向其中的 Boot/App 分区
    //   3. 起止 512 字节对齐（写入/擦除的最小共识粒度），size > 0
    //   4. 全部落在器件代码区（IROM1/startup）内且互不重叠——参数区也放 Flash，
    //      RAM 整块留给 .data/.bss/栈/堆，避免脚本层面再做 RAM 让位
    static bool validate(const PartitionLayout &layout, const DeviceDescriptor &dev,
                         QString *error = nullptr);

    // 名称的符号/区名形式（大写）；名称非法时返回空串
    static QString regionName(const QString &name);
};

} // namespace McuPack::Domain
