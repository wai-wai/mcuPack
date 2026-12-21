// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段五 T5.2：IAR/ILINK 链接配置（.icf）纯函数（domain 层，不碰 IO/IDE）。
//
// 与 LdScriptBuilder（GNU ld）/ ScatterScriptBuilder（AC6 armlink）同源同参：
// 同一份 LdConfig/DeviceDescriptor 出三种方言。纪律（D27 延续）：
//   * Gcc 的 .ld 与 AC6 的 .sct 路径逐字节不变，本模块只在 iar 方言被调用；
//   * 栈符号 __StackTop 用 IAR DLIB 原生符号（实测 = CSTACK 顶），不自定义 define；
//   * VTOR 锚点 __MCUPACK_ACTIVE_BASE 用 icf `define symbol` + `export symbol`，
//     C 侧纯 extern 取址拿到的是符号绝对值（实测 = activeImage 区基址）。
// 协议依据：IAR ILINK 链接器配置（EWARM 8.32.1，.icf 语法）。

#pragma once

#include "ld_script_builder.h"
#include "partitions.h"

#include <QString>

namespace McuPack::Domain {

class IcfScriptBuilder
{
public:
    // 单镜像 icf（无分区）。LdConfig 来源与 LdScriptBuilder::buildFor 相同。
    static QString build(const LdConfig &cfg, const QString &sourceNote = {});

    // 便捷：configFor + build（与 LdScriptBuilder::buildFor 同参语义）。
    static QString buildFor(const DeviceDescriptor &dev, QString *error = nullptr,
                            quint32 stackSize = 0x400, quint32 heapSize = 0xC00,
                            quint32 ramSizeOverride = 0, bool useRam2 = false);

    // 带分区布局：activeImage 分区承载向量表（place at start）与全部 readonly，
    // 其余分区以 define region 占位；__MCUPACK_ACTIVE_BASE 导出为 activeImage 基址。
    // 空布局与 buildFor 字节级一致（与 LdScriptBuilder::buildForLayout 同口径）。
    static QString buildForLayout(const DeviceDescriptor &dev, const PartitionLayout &layout,
                                  QString *error = nullptr, quint32 stackSize = 0x400,
                                  quint32 heapSize = 0xC00, quint32 ramSizeOverride = 0,
                                  bool useRam2 = false);
};

} // namespace McuPack::Domain
