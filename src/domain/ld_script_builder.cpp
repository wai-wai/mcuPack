// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ld_script_builder.h"

#include <QStringList>

namespace McuPack::Domain {

LdConfig LdScriptBuilder::configFor(const DeviceDescriptor &dev, QString *error)
{
    LdConfig cfg;

    const MemoryRegion *code = dev.codeMemory();
    const MemoryRegion *data = dev.dataMemory();
    if (!code || code->size == 0) {
        if (error)
            *error = QStringLiteral("器件 %1 没有可用的代码区（IROM1/startup）").arg(dev.name);
        return cfg;
    }
    if (!data || data->size == 0) {
        if (error)
            *error = QStringLiteral("器件 %1 没有可用的数据区（IRAM1）").arg(dev.name);
        return cfg;
    }

    cfg.romStart = code->start;
    cfg.romSize = code->size;
    cfg.ramStart = data->start;
    cfg.ramSize = data->size;

    // 第二块 RAM（如 F4 的 IRAM2）：本期不落段，只记录，供脚本注释提示
    for (const auto &m : dev.memories) {
        if (m.id.compare(data->id, Qt::CaseInsensitive) == 0)
            continue;
        const bool isWritable =
            m.id.startsWith(QLatin1String("IRAM"), Qt::CaseInsensitive) && m.size > 0;
        if (isWritable && m.start != data->start) {
            cfg.hasSecondRam = true;
            cfg.ram2Start = m.start;
            cfg.ram2Size = m.size;
            break;
        }
    }

    // 栈/堆不得超过 RAM 的 1/4，否则 64 KB 的 F103 很容易一生成就“链接期溢出”
    const quint32 quarter = cfg.ramSize / 4;
    if (cfg.stackSize > quarter)
        cfg.stackSize = quarter;
    if (cfg.heapSize > quarter)
        cfg.heapSize = quarter;
    return cfg;
}

namespace {
QString hexAddr(quint32 v)
{
    return QString::number(v, 16).toUpper().rightJustified(8, QLatin1Char('0'));
}

// 脚本本体的唯一组装点：memoryRegionLines 是 MEMORY {} 的内部行，flashRegion 是
// 代码段落点（无分区时 FLASH，有分区时活动镜像的大写分区名）。无分区布局下
// 产出与历史版本逐字节一致。
QString assembleScript(const LdConfig &cfg, const QString &sourceNote,
                       const QStringList &partitionSymbols, const QStringList &memoryRegionLines,
                       const QString &flashRegion)
{
    QStringList s;
    auto add = [&s](const QString &line) { s << line; };

    add(QStringLiteral("/*"));
    add(QStringLiteral(" * GNU Linker Script —— 由 McuPack 依据器件内存映射生成"));
    if (!sourceNote.isEmpty())
        add(QStringLiteral(" * 来源：%1").arg(sourceNote));
    add(QStringLiteral(" *"));
    add(QStringLiteral(" * 注意：内存常量写死在脚本里。实测 --defsym 覆盖无效，"));
    add(QStringLiteral(" *       所以换器件/换容量必须重新生成脚本，不要手改链接参数。"));
    add(QStringLiteral(" *"));
    add(QStringLiteral(" * 拷贝/清零表用 __mcupack_ 前缀：CMSIS 的 cmsis_gcc.h 已经声明了"));
    add(QStringLiteral(" * __copy_table_start__ 等保留符号，同名重复声明会报类型冲突（实测）。"));
    add(QStringLiteral(" */"));
    add(QString());
    add(QStringLiteral("__ROM_BASE = 0x%1;").arg(hexAddr(cfg.romStart)));
    add(QStringLiteral("__ROM_SIZE = 0x%1;").arg(hexAddr(cfg.romSize)));
    add(QStringLiteral("__RAM_BASE = 0x%1;").arg(hexAddr(cfg.ramStart)));
    add(QStringLiteral("__RAM_SIZE = 0x%1;").arg(hexAddr(cfg.ramSize)));
    add(QStringLiteral("__STACK_SIZE = 0x%1;").arg(hexAddr(cfg.stackSize)));
    add(QStringLiteral("__HEAP_SIZE  = 0x%1;").arg(hexAddr(cfg.heapSize)));
    s << partitionSymbols;
    if (cfg.hasSecondRam) {
        add(QStringLiteral("/* 器件还有第二块 RAM：0x%1 / 0x%2（本期未落段，需要时在此加 RAM2 与 .data2/.bss2） */")
                .arg(hexAddr(cfg.ram2Start), hexAddr(cfg.ram2Size)));
    }
    add(QString());
    add(QStringLiteral("MEMORY"));
    add(QStringLiteral("{"));
    s << memoryRegionLines;
    add(QStringLiteral("}"));
    add(QString());
    add(QStringLiteral("ENTRY(Reset_Handler)"));
    add(QString());
    add(QStringLiteral("SECTIONS"));
    add(QStringLiteral("{"));
    add(QStringLiteral("  .text :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    KEEP(*(.isr_vector))      /* startup.c 的向量表 */"));
    add(QStringLiteral("    *(.text*)"));
    add(QStringLiteral("    KEEP(*(.init))"));
    add(QStringLiteral("    KEEP(*(.fini))"));
    add(QStringLiteral("    *(.rodata*)"));
    add(QStringLiteral("    KEEP(*(.eh_frame*))"));
    add(QStringLiteral("  } > %1").arg(flashRegion));
    add(QString());
    add(QStringLiteral("  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > %1").arg(flashRegion));
    add(QStringLiteral("  __exidx_start = .;"));
    add(QStringLiteral("  .ARM.exidx : { *(.ARM.exidx* .gnu.linkonce.armexidx.*) } > %1").arg(flashRegion));
    add(QStringLiteral("  __exidx_end = .;"));
    add(QString());
    add(QStringLiteral("  .copy.table :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __mcupack_copy_table_start__ = .;"));
    add(QStringLiteral("    LONG (__etext)"));
    add(QStringLiteral("    LONG (__data_start__)"));
    add(QStringLiteral("    LONG ((__data_end__ - __data_start__) / 4)"));
    add(QStringLiteral("    __mcupack_copy_table_end__ = .;"));
    add(QStringLiteral("  } > %1").arg(flashRegion));
    add(QString());
    add(QStringLiteral("  .zero.table :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __mcupack_zero_table_start__ = .;"));
    add(QStringLiteral("    LONG (__bss_start__)"));
    add(QStringLiteral("    LONG ((__bss_end__ - __bss_start__) / 4)"));
    add(QStringLiteral("    __mcupack_zero_table_end__ = .;"));
    add(QStringLiteral("  } > %1").arg(flashRegion));
    add(QString());
    add(QStringLiteral("  __etext = ALIGN (4);"));
    add(QString());
    add(QStringLiteral("  .data : AT (__etext)"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    __data_start__ = .;"));
    add(QStringLiteral("    *(.data)"));
    add(QStringLiteral("    *(.data.*)"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    PROVIDE_HIDDEN (__preinit_array_start = .);"));
    add(QStringLiteral("    KEEP(*(.preinit_array))"));
    add(QStringLiteral("    PROVIDE_HIDDEN (__preinit_array_end = .);"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    PROVIDE_HIDDEN (__init_array_start = .);"));
    add(QStringLiteral("    KEEP(*(SORT(.init_array.*)))"));
    add(QStringLiteral("    KEEP(*(.init_array))"));
    add(QStringLiteral("    PROVIDE_HIDDEN (__init_array_end = .);"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    PROVIDE_HIDDEN (__fini_array_start = .);"));
    add(QStringLiteral("    KEEP(*(SORT(.fini_array.*)))"));
    add(QStringLiteral("    KEEP(*(.fini_array))"));
    add(QStringLiteral("    PROVIDE_HIDDEN (__fini_array_end = .);"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __data_end__ = .;"));
    add(QStringLiteral("  } > RAM"));
    add(QString());
    add(QStringLiteral("  .bss :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __bss_start__ = .;"));
    add(QStringLiteral("    *(.bss)"));
    add(QStringLiteral("    *(.bss.*)"));
    add(QStringLiteral("    *(COMMON)"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __bss_end__ = .;"));
    add(QStringLiteral("  } > RAM AT > RAM"));
    add(QString());
    add(QStringLiteral("  .heap (COPY) :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(8);"));
    add(QStringLiteral("    __end__ = .;"));
    add(QStringLiteral("    PROVIDE(end = .);"));
    add(QStringLiteral("    . = . + __HEAP_SIZE;"));
    add(QStringLiteral("    . = ALIGN(8);"));
    add(QStringLiteral("    __HeapLimit = .;"));
    add(QStringLiteral("  } > RAM"));
    add(QString());
    add(QStringLiteral("  .stack (ORIGIN(RAM) + LENGTH(RAM) - __STACK_SIZE) (COPY) :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(8);"));
    add(QStringLiteral("    __StackLimit = .;"));
    add(QStringLiteral("    . = . + __STACK_SIZE;"));
    add(QStringLiteral("    . = ALIGN(8);"));
    add(QStringLiteral("    __StackTop = .;"));
    add(QStringLiteral("  } > RAM"));
    add(QStringLiteral("  PROVIDE(__stack = __StackTop);"));
    add(QString());
    add(QStringLiteral("  ASSERT(__StackLimit >= __HeapLimit, \"region RAM overflowed with stack\")"));
    add(QStringLiteral("}"));

    return s.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}
} // namespace

QString LdScriptBuilder::build(const LdConfig &cfg, const QString &sourceNote)
{
    const QStringList memoryLines{
        QStringLiteral("  FLASH (rx)  : ORIGIN = __ROM_BASE, LENGTH = __ROM_SIZE"),
        QStringLiteral("  RAM   (rwx) : ORIGIN = __RAM_BASE, LENGTH = __RAM_SIZE"),
    };
    // M65：VTOR 的锚点。单镜像 = Flash 起始；system_clock.c 一律引用这个符号，
    // 分区工程的 APP（链接在非零地址）不再需要手改 VTOR。
    const QStringList symbols{QStringLiteral("__MCUPACK_ACTIVE_BASE = __ROM_BASE;")};
    return assembleScript(cfg, sourceNote, symbols, memoryLines, QStringLiteral("FLASH"));
}

QString LdScriptBuilder::buildForLayout(const DeviceDescriptor &dev, const PartitionLayout &layout,
                                        QString *error, quint32 stackSize, quint32 heapSize)
{
    if (layout.isEmpty())
        return buildFor(dev, error, stackSize, heapSize);

    if (!PartitionLayoutValidator::validate(layout, dev, error))
        return {};

    LdConfig cfg = configFor(dev, error);
    if (cfg.romSize == 0 || cfg.ramSize == 0)
        return {};
    cfg.stackSize = stackSize;
    cfg.heapSize = heapSize;
    const quint32 quarter = cfg.ramSize / 4;
    if (cfg.stackSize > quarter)
        cfg.stackSize = quarter;
    if (cfg.heapSize > quarter)
        cfg.heapSize = quarter;

    // Boot/App 为可执行区（rx）；Param 是只读数据区（r）。全部已被校验落在
    // 代码区内，RAM 不参与分区。
    QStringList symbols;
    QStringList regionLines;
    QStringList names;
    QString active;
    for (const MemoryPartition &p : layout.partitions) {
        const QString upper = PartitionLayoutValidator::regionName(p.name);
        const QString attrs = p.kind == PartitionKind::Param ? QStringLiteral("(r)")
                                                             : QStringLiteral("(rx)");
        regionLines << QStringLiteral("  %1 %2  : ORIGIN = 0x%3, LENGTH = 0x%4")
                           .arg(upper.leftJustified(4), attrs.leftJustified(4), hexAddr(p.start),
                                hexAddr(p.size));
        symbols << QStringLiteral("__%1_BASE = 0x%2;").arg(upper, hexAddr(p.start));
        symbols << QStringLiteral("__%1_SIZE = 0x%2;").arg(upper, hexAddr(p.size));
        names << upper;
        if (p.name == layout.activeImage)
            active = upper;
    }
    regionLines << QStringLiteral("  RAM   (rwx) : ORIGIN = __RAM_BASE, LENGTH = __RAM_SIZE");
    // M65：system_clock.c 的 VTOR 锚点——指向启动镜像的向量表，分区 APP 一开
    // 中断不再跳进 boot 的向量表。校验器保证 activeImage 指向某个 Boot/App。
    symbols << QStringLiteral("__MCUPACK_ACTIVE_BASE = __%1_BASE;").arg(active);
    symbols << QString();

    const QString note = QStringLiteral("%1 @ %2 %3（分区 %4，启动镜像 = %5）")
                             .arg(dev.name, dev.packName, dev.packVersion,
                                  names.join(QLatin1Char('/')), active);
    return assembleScript(cfg, note, symbols, regionLines, active);
}

QString LdScriptBuilder::buildFor(const DeviceDescriptor &dev, QString *error, quint32 stackSize,
                                  quint32 heapSize)
{
    LdConfig cfg = configFor(dev, error);
    if (cfg.romSize == 0 || cfg.ramSize == 0)
        return {};
    cfg.stackSize = stackSize;
    cfg.heapSize = heapSize;
    const quint32 quarter = cfg.ramSize / 4;
    if (cfg.stackSize > quarter)
        cfg.stackSize = quarter;
    if (cfg.heapSize > quarter)
        cfg.heapSize = quarter;
    return build(cfg, QStringLiteral("%1 @ %2 %3").arg(dev.name, dev.packName, dev.packVersion));
}

} // namespace McuPack::Domain
