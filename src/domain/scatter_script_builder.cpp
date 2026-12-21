// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "scatter_script_builder.h"

#include <QStringList>

namespace McuPack::Domain {

namespace {

const QString kCrLf = QStringLiteral("\r\n");

QString hexAddr(quint32 v)
{
    return QStringLiteral("0x") + QString::number(v, 16).toUpper().rightJustified(8, QLatin1Char('0'));
}

QString hexSize(quint32 v)
{
    return QStringLiteral("0x") + QString::number(v, 16).toUpper();
}

void clampStackHeap(LdConfig &cfg)
{
    const quint32 quarter = cfg.ramSize / 4;
    if (cfg.stackSize > quarter)
        cfg.stackSize = quarter;
    if (cfg.heapSize > quarter)
        cfg.heapSize = quarter;
}

void applyRamOverride(LdConfig &cfg, quint32 ramSizeOverride)
{
    if (ramSizeOverride > 0 && ramSizeOverride < cfg.ramSize)
        cfg.ramSize = ramSizeOverride;
}

// loadLines 全部由调用方构造：每个成员是一整块执行区（含 { } 与段选择）。
// 栈堆/RAM2 区是公共尾部，统一在此追加，避免两条路径各自漂移。
QString assembleScatter(const LdConfig &cfg, const QString &sourceNote,
                        const QStringList &loadLines)
{
    QStringList s;
    s << QStringLiteral("; AC6/armlink scatter script —— 由 McuPack 依据器件内存映射生成");
    if (!sourceNote.isEmpty())
        s << QStringLiteral("; 来源：%1").arg(sourceNote);
    s << QStringLiteral(";");
    s << QStringLiteral("; 内存常量写死在脚本里；换器件/换容量必须重新生成。");
    s << QStringLiteral("; armlib 的 __main 自动完成 .data/.bss 初始化，故不像 GNU .ld 产出");
    s << QStringLiteral("; GNU 风格的 copy/zero 表（startup 的 AC6 方言也不引用它们）。");
    s << QStringLiteral("; startup.c / system_clock.c 用 __asm 标签直接绑定 scatter 的");
    s << QStringLiteral("; Image$$ARM_LIB_STACK$$ZI$$Limit / Image$$<ER>$$Base 符号。");
    s << QStringLiteral("; 不要手改——重新生成会覆盖。");
    s << QString();
    s << QStringLiteral("LR_IROM1 %1 %2  {").arg(hexAddr(cfg.romStart), hexSize(cfg.romSize));
    s << loadLines;
    s << QStringLiteral("  RW_IRAM1 %1 %2  {").arg(hexAddr(cfg.ramStart), hexSize(cfg.ramSize));
    s << QStringLiteral("   .ANY (+RW +ZI)");
    s << QStringLiteral("  }");
    // 栈从 RAM 顶端满降，堆紧随栈底向下；两处基址与 armSymbolsSource 的 __StackTop 同源。
    const quint32 stackTop = cfg.ramStart + cfg.ramSize;
    s << QStringLiteral("  ARM_LIB_STACK %1 EMPTY -%2  { }")
             .arg(hexAddr(stackTop), hexSize(cfg.stackSize));
    s << QStringLiteral("  ARM_LIB_HEAP  +0 EMPTY %1  { }").arg(hexSize(cfg.heapSize));
    if (cfg.useRam2 && cfg.hasSecondRam) {
        // CCM 不宜放栈（DMA 不可达）；独立执行区只收显式 .data2/.bss2 段。
        s << QStringLiteral("  RW_IRAM2 %1 %2  {")
                 .arg(hexAddr(cfg.ram2Start), hexSize(cfg.ram2Size));
        s << QStringLiteral("   *(.data2)");
        s << QStringLiteral("   *(.bss2)");
        s << QStringLiteral("  }");
    }
    s << QStringLiteral("}");
    return s.join(kCrLf) + kCrLf;
}

// 承载向量表与 RO 代码的执行区（activeImage 或单镜像 ER_IROM1）。
QStringList codeRegion(const QString &name, quint32 start, quint32 size)
{
    return {
        QStringLiteral("  %1 %2 %3  {").arg(name, hexAddr(start), hexSize(size)),
        QStringLiteral("   *.o (.isr_vector, +First)"),
        QStringLiteral("   *(InRoot$$Sections)"),
        QStringLiteral("   .ANY (+RO)"),
        QStringLiteral("   .ANY (+XO)"),
        QStringLiteral("  }"),
    };
}

// 单镜像的 RAM 尾部（RW +ZI / stack / heap），分区场景复用，缩进与单镜像一致。
QStringList ramTailLines(const LdConfig &cfg)
{
    QStringList s;
    s << QStringLiteral("  RW_IRAM1 %1 %2  {").arg(hexAddr(cfg.ramStart), hexSize(cfg.ramSize));
    s << QStringLiteral("   .ANY (+RW +ZI)");
    s << QStringLiteral("  }");
    const quint32 stackTop = cfg.ramStart + cfg.ramSize;
    s << QStringLiteral("  ARM_LIB_STACK %1 EMPTY -%2  { }")
             .arg(hexAddr(stackTop), hexSize(cfg.stackSize));
    s << QStringLiteral("  ARM_LIB_HEAP  +0 EMPTY %1  { }").arg(hexSize(cfg.heapSize));
    if (cfg.useRam2 && cfg.hasSecondRam) {
        s << QStringLiteral("  RW_IRAM2 %1 %2  {")
                 .arg(hexAddr(cfg.ram2Start), hexSize(cfg.ram2Size));
        s << QStringLiteral("   *(.data2)");
        s << QStringLiteral("   *(.bss2)");
        s << QStringLiteral("  }");
    }
    return s;
}

// 分区版 scatter：每个分区一个 load region；activeImage 的 load region 把 RW/stack/heap
// 一并收进去，使其成为 load region 的第一个执行区（root region）。
// 关键（真机 L6202E/L6203E 坐实）：armlink 要求 InRoot$$Sections 与入口点所在执行区
// 必须是 root region；若沿用单镜像把 BOOT 当第一个执行区，activeImage(如 app_a @
// 0x08010000) 会变成非 root region，链接失败。独立 load region 让 activeImage 天然 root。
QString assembleScatterLayout(const LdConfig &cfg, const QString &sourceNote,
                              const PartitionLayout &layout)
{
    QStringList s;
    s << QStringLiteral("; AC6/armlink scatter script —— 由 McuPack 依据器件内存映射生成");
    if (!sourceNote.isEmpty())
        s << QStringLiteral("; 来源：%1").arg(sourceNote);
    s << QStringLiteral(";");
    s << QStringLiteral("; 内存常量写死在脚本里；换器件/换容量必须重新生成。");
    s << QStringLiteral("; armlib 的 __main 自动完成 .data/.bss 初始化，故不像 GNU .ld 产出");
    s << QStringLiteral("; GNU 风格的 copy/zero 表（startup 的 AC6 方言也不引用它们）。");
    s << QStringLiteral("; 每个分区一个 load region；activeImage 的 load region 首个执行区为 root；");
    s << QStringLiteral("; startup.c / system_clock.c 用 __asm 标签绑定 Image$$<执行区>$$Base 符号。");
    s << QStringLiteral("; 不要手改——重新生成会覆盖。");
    s << QString();
    const QString activeUpper = PartitionLayoutValidator::regionName(layout.activeImage);
    for (const MemoryPartition &p : layout.partitions) {
        const QString upper = PartitionLayoutValidator::regionName(p.name);
        const QString lr = QStringLiteral("LR_%1").arg(upper);
        if (upper == activeUpper) {
            s << QStringLiteral("%1 %2 %3  {").arg(lr, hexAddr(p.start), hexSize(p.size));
            s << codeRegion(upper, p.start, p.size);
            s << ramTailLines(cfg);
            s << QStringLiteral("}");
        } else {
            // 非启动分区：EMPTY 占位 load region（size 紧跟 EMPTY，避免 L6228E）。
            s << QStringLiteral("%1 %2 %3  {").arg(lr, hexAddr(p.start), hexSize(p.size));
            s << QStringLiteral("  %1 %2 EMPTY %3  { }").arg(upper, hexAddr(p.start), hexSize(p.size));
            s << QStringLiteral("}");
        }
    }
    return s.join(kCrLf) + kCrLf;
}

} // namespace

QString ScatterScriptBuilder::build(const LdConfig &cfg, const QString &sourceNote)
{
    return assembleScatter(cfg, sourceNote, codeRegion(QStringLiteral("ER_IROM1"),
                                                       cfg.romStart, cfg.romSize));
}

QString ScatterScriptBuilder::buildFor(const DeviceDescriptor &dev, QString *error,
                                       quint32 stackSize, quint32 heapSize,
                                       quint32 ramSizeOverride, bool useRam2)
{
    LdConfig cfg = LdScriptBuilder::configFor(dev, error);
    if (cfg.romSize == 0 || cfg.ramSize == 0)
        return {};
    applyRamOverride(cfg, ramSizeOverride);
    cfg.useRam2 = useRam2;
    cfg.stackSize = stackSize;
    cfg.heapSize = heapSize;
    clampStackHeap(cfg);
    return build(cfg, QStringLiteral("%1 @ %2 %3").arg(dev.name, dev.packName, dev.packVersion));
}

QString ScatterScriptBuilder::buildForLayout(const DeviceDescriptor &dev,
                                              const PartitionLayout &layout, QString *error,
                                              quint32 stackSize, quint32 heapSize,
                                              quint32 ramSizeOverride, bool useRam2)
{
    if (layout.isEmpty())
        return buildFor(dev, error, stackSize, heapSize, ramSizeOverride, useRam2);

    if (!PartitionLayoutValidator::validate(layout, dev, error))
        return {};

    LdConfig cfg = LdScriptBuilder::configFor(dev, error);
    if (cfg.romSize == 0 || cfg.ramSize == 0)
        return {};
    applyRamOverride(cfg, ramSizeOverride);
    cfg.useRam2 = useRam2;
    cfg.stackSize = stackSize;
    cfg.heapSize = heapSize;
    clampStackHeap(cfg);

    // 每个分区一个 load region；activeImage 独占一个 root region 承载入口点与 InRoot$$Sections。
    // 详见 assembleScatterLayout 注释（L6202E/L6203E 真机根因）。
    const QString note = QStringLiteral("%1 @ %2 %3（分区 %4，启动镜像 = %5）")
                             .arg(dev.name, dev.packName, dev.packVersion,
                                  QString::number(layout.partitions.size()), layout.activeImage);
    return assembleScatterLayout(cfg, note, layout);
}

QString ScatterScriptBuilder::armSymbolsSource(const LdConfig &cfg, quint32 activeBase)
{
    const quint32 stackTop = cfg.ramStart + cfg.ramSize;
    QStringList s;
    s << QStringLiteral("; armasm 符号定义 —— 由 McuPack 生成，请勿手改");
    s << QStringLiteral("; 导出 startup.c / system_clock.c 引用的两个链接期符号。");
    s << QStringLiteral("; 值与 scatter 的 ARM_LIB_STACK 基址 / activeImage 向量表基址一致。");
    s << QStringLiteral("        PRESERVE8");
    s << QStringLiteral("        THUMB");
    s << QStringLiteral("        AREA    |.mcupack.symbols|, DATA, READONLY");
    s << QStringLiteral("        EXPORT  __MCUPACK_ACTIVE_BASE");
    s << QStringLiteral("        EXPORT  __StackTop");
    s << QStringLiteral("__MCUPACK_ACTIVE_BASE   DCD     %1").arg(hexAddr(activeBase));
    s << QStringLiteral("__StackTop              DCD     %1").arg(hexAddr(stackTop));
    s << QStringLiteral("        END");
    return s.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
