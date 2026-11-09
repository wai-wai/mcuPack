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

QString LdScriptBuilder::build(const LdConfig &cfg, const QString &sourceNote)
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
    add(QStringLiteral("__ROM_BASE = 0x%1;").arg(QString::number(cfg.romStart, 16).toUpper().rightJustified(8, QLatin1Char('0'))));
    add(QStringLiteral("__ROM_SIZE = 0x%1;").arg(QString::number(cfg.romSize, 16).toUpper().rightJustified(8, QLatin1Char('0'))));
    add(QStringLiteral("__RAM_BASE = 0x%1;").arg(QString::number(cfg.ramStart, 16).toUpper().rightJustified(8, QLatin1Char('0'))));
    add(QStringLiteral("__RAM_SIZE = 0x%1;").arg(QString::number(cfg.ramSize, 16).toUpper().rightJustified(8, QLatin1Char('0'))));
    add(QStringLiteral("__STACK_SIZE = 0x%1;").arg(QString::number(cfg.stackSize, 16).toUpper().rightJustified(8, QLatin1Char('0'))));
    add(QStringLiteral("__HEAP_SIZE  = 0x%1;").arg(QString::number(cfg.heapSize, 16).toUpper().rightJustified(8, QLatin1Char('0'))));
    if (cfg.hasSecondRam) {
        add(QStringLiteral("/* 器件还有第二块 RAM：0x%1 / 0x%2（本期未落段，需要时在此加 RAM2 与 .data2/.bss2） */")
                .arg(QString::number(cfg.ram2Start, 16).toUpper().rightJustified(8, QLatin1Char('0')))
                .arg(QString::number(cfg.ram2Size, 16).toUpper().rightJustified(8, QLatin1Char('0'))));
    }
    add(QString());
    add(QStringLiteral("MEMORY"));
    add(QStringLiteral("{"));
    add(QStringLiteral("  FLASH (rx)  : ORIGIN = __ROM_BASE, LENGTH = __ROM_SIZE"));
    add(QStringLiteral("  RAM   (rwx) : ORIGIN = __RAM_BASE, LENGTH = __RAM_SIZE"));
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
    add(QStringLiteral("  } > FLASH"));
    add(QString());
    add(QStringLiteral("  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH"));
    add(QStringLiteral("  __exidx_start = .;"));
    add(QStringLiteral("  .ARM.exidx : { *(.ARM.exidx* .gnu.linkonce.armexidx.*) } > FLASH"));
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
    add(QStringLiteral("  } > FLASH"));
    add(QString());
    add(QStringLiteral("  .zero.table :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __mcupack_zero_table_start__ = .;"));
    add(QStringLiteral("    LONG (__bss_start__)"));
    add(QStringLiteral("    LONG ((__bss_end__ - __bss_start__) / 4)"));
    add(QStringLiteral("    __mcupack_zero_table_end__ = .;"));
    add(QStringLiteral("  } > FLASH"));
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
