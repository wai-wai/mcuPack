// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.12.3 / M1：LdBuilder —— 由器件事实（IROM/IRAM）生成 GCC 链接脚本。
//
// 三条实测得来的硬约束（§6.12.4）：
//   1. 内存常量必须写进脚本本体，不能用 --defsym 覆盖（实测无效，产物落在 0x0）
//   2. startup.c 用 __copy_table/__zero_table 驱动 .data/.bss 初始化，脚本必须产出这两张表
//   3. 栈顶符号 __StackTop 由脚本定义，startup 只引用
//
// 结构参考 CMSIS 5.9.0 的 gcc_arm.ld（Apache-2.0），但由本模块按器件参数重新生成。

#pragma once

#include "devicedescriptor.h"
#include "partitions.h"

#include <QString>

namespace McuPack::Domain {

struct LdConfig
{
    quint32 romStart = 0;
    quint32 romSize = 0;
    quint32 ramStart = 0;
    quint32 ramSize = 0;
    quint32 stackSize = 0x400;    // 1 KB，F103 默认；向导可改
    quint32 heapSize = 0xC00;     // 3 KB
    bool hasSecondRam = false;    // IRAM2（F4 才有）：默认只留注释；useRam2 时才落段
    quint32 ram2Start = 0;
    quint32 ram2Size = 0;
    // v2.48 M64-⑤：勾选第二 RAM 块 → ld 落 RAM2 区 + .data2/.bss2 段（CCM 不宜放栈，
    // 栈仍留 RAM；脚本里以注释形式给出 .stack2 样板，确需时用户重新生成后自取）。
    bool useRam2 = false;
};

class LdScriptBuilder
{
public:
    // 由器件的内存区推导；找不到可用的代码区/数据区时返回空串并置 error
    static LdConfig configFor(const DeviceDescriptor &dev, QString *error = nullptr);

    // 生成脚本文本（CRLF 行尾，Windows 下直接可读）
    static QString build(const LdConfig &cfg, const QString &sourceNote = {});

    // 便捷：configFor + build。v2.48 M64-④：ramSizeOverride > 0 时缩小 RAM
    //（只允许缩，超过 pack 容量按 pack 走——放大等于撒谎）。
    static QString buildFor(const DeviceDescriptor &dev, QString *error = nullptr,
                            quint32 stackSize = 0x400, quint32 heapSize = 0xC00,
                            quint32 ramSizeOverride = 0, bool useRam2 = false);

    // 带分区布局：每个分区一个 MEMORY 区（Boot/App 为 rx，Param 为 r），
    // 全部代码段落在 activeImage 区，__<NAME>_BASE/__<NAME>_SIZE 符号覆盖全部分区
    // （Param 区没有段，只有符号）。空布局与 buildFor 字节级一致。
    // 布局非法（见 PartitionLayoutValidator）时返回空串并置 error。
    static QString buildForLayout(const DeviceDescriptor &dev, const PartitionLayout &layout,
                                  QString *error = nullptr, quint32 stackSize = 0x400,
                                  quint32 heapSize = 0xC00, quint32 ramSizeOverride = 0,
                                  bool useRam2 = false);
};

} // namespace McuPack::Domain
