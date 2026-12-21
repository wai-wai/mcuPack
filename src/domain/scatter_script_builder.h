// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段五 T5.1：AC6/armlink scatter 链接脚本纯函数（domain 层，不碰 IO/IDE）。
//
// 与 LdScriptBuilder（GNU ld）同源同参：同一份 LdConfig/DeviceDescriptor 出两种方言。
// 纪律（D27 延续）：
//   * Gcc 的 .ld 路径逐字节不变，本模块只在非 Gcc 方言被调用；
//   * armlib 自带 __main 做 .data/.bss 初始化，scatter 不产出 GNU 的
//     __mcupack_copy_table/__mcupack_zero_table（startup 的 AC6 方言也不引用）；
//   * 栈/堆用 ARM_LIB_STACK / ARM_LIB_HEAP 执行区；__StackTop 与
//     __MCUPACK_ACTIVE_BASE 由 mcupack_symbols.s 导出（armasm 汇编），
//     见 armSymbolsSource()。
// 协议依据：Arm Linker User Guide (armlink 6.16) scatter 文件语法。

#pragma once

#include "ld_script_builder.h"
#include "partitions.h"

#include <QString>

namespace McuPack::Domain {

class ScatterScriptBuilder
{
public:
    // 单镜像 scatter（无分区）。LdConfig 来源与 LdScriptBuilder::buildFor 相同。
    static QString build(const LdConfig &cfg, const QString &sourceNote = {});

    // 便捷：configFor + build（与 LdScriptBuilder::buildFor 同参语义）。
    static QString buildFor(const DeviceDescriptor &dev, QString *error = nullptr,
                            quint32 stackSize = 0x400, quint32 heapSize = 0xC00,
                            quint32 ramSizeOverride = 0, bool useRam2 = false);

    // 带分区布局：每个 Boot/App 分区一个 ER 执行区，代码段落 activeImage 区。
    // 空布局与 buildFor 字节级一致（与 LdScriptBuilder::buildForLayout 同口径）。
    static QString buildForLayout(const DeviceDescriptor &dev, const PartitionLayout &layout,
                                  QString *error = nullptr, quint32 stackSize = 0x400,
                                  quint32 heapSize = 0xC00, quint32 ramSizeOverride = 0,
                                  bool useRam2 = false);

    // armasm 符号定义文件：导出 startup.c/system_clock.c 引用的两个链接期符号。
    //   __StackTop            = RAM 起始 + RAM 大小（满降栈）
    //   __MCUPACK_ACTIVE_BASE = 启动镜像向量表基址（VTOR 锚点）
    // 值来自 LdConfig 与 activeImage 分区；无分区时 activeBase = romStart。
    static QString armSymbolsSource(const LdConfig &cfg, quint32 activeBase);
};

} // namespace McuPack::Domain
