// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ld_script_builder.h"

#include <QStringList>

namespace McuPack::Domain {

namespace {

// 栈/堆不得超过 RAM 的 1/4，否则 64 KB 的 F103 很容易一生成就“链接期溢出”。
// v2.109 D2-L：同一钳制此前在三个构建入口逐字复制，收口成一个 helper。
void clampStackHeapToRamQuarter(LdConfig &cfg)
{
    const quint32 quarter = cfg.ramSize / 4;
    if (cfg.stackSize > quarter)
        cfg.stackSize = quarter;
    if (cfg.heapSize > quarter)
        cfg.heapSize = quarter;
}

} // namespace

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

    clampStackHeapToRamQuarter(cfg);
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
        if (cfg.useRam2) {
            // M64-⑤：IRAM2（如 F4 的 CCM）落 RAM2 区。注意 CCM 不能放栈——DMA
            // 不可达，把栈挪过去会让中断帧/局部变量在 DMA 场景被静默踩坏。
            add(QStringLiteral("__RAM2_BASE = 0x%1;").arg(hexAddr(cfg.ram2Start)));
            add(QStringLiteral("__RAM2_SIZE = 0x%1;").arg(hexAddr(cfg.ram2Size)));
        } else {
            add(QStringLiteral("/* 器件还有第二块 RAM：0x%1 / 0x%2（未勾选 IRAM2，未落段，需要时在向导里勾选） */")
                    .arg(hexAddr(cfg.ram2Start), hexAddr(cfg.ram2Size)));
        }
    }
    add(QString());
    add(QStringLiteral("MEMORY"));
    add(QStringLiteral("{"));
    s << memoryRegionLines;
    add(QStringLiteral("}"));
    add(QString());
    // v2.183：显式段映射——binutils ≥2.39 对「.text(RX) 与 .data 的初始化值
    // 载体(W) 被自动凑进同一个 LOAD 段」报 LOAD segment with RWX permissions
    // 警告（生成工程每次链接必带）。这里显式声明三个 PT_LOAD：
    //   text = Flash 里的代码/常量（R+X）；data = .data 的初始化值载体，
    //   VMA 在 RAM、LMA（AT(__etext)）紧跟 Flash 内容（R+W）；
    //   ram  = .bss/.noinit 的 RAM 占位段，p_filesz 恒 0（R+W）。
    // .heap/.stack 是 (COPY) 型非装载节，不进任何段。
    add(QStringLiteral("/* v2.183：显式 PHDRS 消 binutils ≥2.39 的 RWX 段警告；FLAGS 5=R+X，6=R+W */"));
    add(QStringLiteral("PHDRS"));
    add(QStringLiteral("{"));
    add(QStringLiteral("  text PT_LOAD FLAGS(5);"));
    add(QStringLiteral("  data PT_LOAD FLAGS(6);"));
    add(QStringLiteral("  ram  PT_LOAD FLAGS(6);"));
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
    add(QStringLiteral("  } > %1 :text").arg(flashRegion));
    add(QString());
    add(QStringLiteral("  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > %1 :text").arg(flashRegion));
    add(QStringLiteral("  __exidx_start = .;"));
    add(QStringLiteral("  .ARM.exidx : { *(.ARM.exidx* .gnu.linkonce.armexidx.*) } > %1 :text").arg(flashRegion));
    add(QStringLiteral("  __exidx_end = .;"));
    add(QString());
    // M68-②：分区表常量（src/partitions.c 落进本段，boot/app 共享同一份）。
    // KEEP 防链接器把「没被引用」的表优化掉——boot 的跳转样板靠它找 App。
    add(QStringLiteral("  .partition_table :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    KEEP(*(.partition_table))"));
    add(QStringLiteral("  } > %1 :text").arg(flashRegion));
    add(QString());
    add(QStringLiteral("  .copy.table :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __mcupack_copy_table_start__ = .;"));
    add(QStringLiteral("    LONG (__etext)"));
    add(QStringLiteral("    LONG (__data_start__)"));
    add(QStringLiteral("    LONG ((__data_end__ - __data_start__) / 4)"));
    if (cfg.useRam2) {
        add(QStringLiteral("    LONG (__etext2)"));
        add(QStringLiteral("    LONG (__data2_start__)"));
        add(QStringLiteral("    LONG ((__data2_end__ - __data2_start__) / 4)"));
    }
    add(QStringLiteral("    __mcupack_copy_table_end__ = .;"));
    add(QStringLiteral("  } > %1 :text").arg(flashRegion));
    add(QString());
    add(QStringLiteral("  .zero.table :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __mcupack_zero_table_start__ = .;"));
    add(QStringLiteral("    LONG (__bss_start__)"));
    add(QStringLiteral("    LONG ((__bss_end__ - __bss_start__) / 4)"));
    if (cfg.useRam2) {
        add(QStringLiteral("    LONG (__bss2_start__)"));
        add(QStringLiteral("    LONG ((__bss2_end__ - __bss2_start__) / 4)"));
    }
    add(QStringLiteral("    __mcupack_zero_table_end__ = .;"));
    add(QStringLiteral("  } > %1 :text").arg(flashRegion));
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
    add(QStringLiteral("  } > RAM :data"));
    add(QString());
    if (cfg.useRam2) {
        add(QStringLiteral("  __etext2 = ALIGN(4);"));
        add(QString());
        add(QStringLiteral("  /* M64-⑤：第二 RAM 块（IRAM2/CCM）。变量用 __attribute__((section(\".data2\")))"));
        add(QStringLiteral("   * 显式落进来；CCM 不宜放栈（DMA 不可达），栈仍留在主 RAM。 */"));
        add(QStringLiteral("  .data2 : AT (__etext2)"));
        add(QStringLiteral("  {"));
        add(QStringLiteral("    . = ALIGN(4);"));
        add(QStringLiteral("    __data2_start__ = .;"));
        add(QStringLiteral("    *(.data2)"));
        add(QStringLiteral("    *(.data2.*)"));
        add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __data2_end__ = .;"));
    add(QStringLiteral("  } > RAM2 :data"));
        add(QString());
    }
    add(QStringLiteral("  .bss :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __bss_start__ = .;"));
    add(QStringLiteral("    *(.bss)"));
    add(QStringLiteral("    *(.bss.*)"));
    add(QStringLiteral("    *(COMMON)"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __bss_end__ = .;"));
    add(QStringLiteral("  } > RAM AT > RAM :ram"));
    add(QString());
    if (cfg.useRam2) {
        add(QStringLiteral("  .bss2 :"));
        add(QStringLiteral("  {"));
        add(QStringLiteral("    . = ALIGN(4);"));
        add(QStringLiteral("    __bss2_start__ = .;"));
        add(QStringLiteral("    *(.bss2)"));
        add(QStringLiteral("    *(.bss2.*)"));
        add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __bss2_end__ = .;"));
    add(QStringLiteral("  } > RAM2 AT > RAM2 :ram"));
        add(QString());
    }
    // M64-⑥：无初始化段（NOLOAD：不进拷贝表、复位后不清零，内容保持原样）。
    // 用法见 main.c 尾部注释示例——变量加 __attribute__((section(".noinit")))。
    add(QStringLiteral("  .noinit (NOLOAD) :"));
    add(QStringLiteral("  {"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __noinit_start__ = .;"));
    add(QStringLiteral("    *(.noinit)"));
    add(QStringLiteral("    *(.noinit.*)"));
    add(QStringLiteral("    . = ALIGN(4);"));
    add(QStringLiteral("    __noinit_end__ = .;"));
    add(QStringLiteral("  } > RAM :ram"));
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
    if (cfg.useRam2) {
        add(QStringLiteral("  /* 样板（默认不启用）：CCM 不宜放栈（DMA 不可达），确需时取消注释"));
        add(QStringLiteral("   * 并把 startup.c 的 __StackTop 引用改到这里——后果自担。"));
        add(QStringLiteral("  .stack2 (ORIGIN(RAM2) + LENGTH(RAM2) - __STACK_SIZE) (COPY) :"));
        add(QStringLiteral("  {"));
        add(QStringLiteral("    . = ALIGN(8);"));
        add(QStringLiteral("    __StackLimit2 = .;"));
        add(QStringLiteral("    . = . + __STACK_SIZE;"));
        add(QStringLiteral("    . = ALIGN(8);"));
        add(QStringLiteral("    __StackTop2 = .;"));
        add(QStringLiteral("  } > RAM2 */"));
    }
    add(QStringLiteral("  PROVIDE(__stack = __StackTop);"));
    add(QString());
    add(QStringLiteral("  ASSERT(__StackLimit >= __HeapLimit, \"region RAM overflowed with stack\")"));
    add(QStringLiteral("}"));

    return s.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}
} // namespace

QString LdScriptBuilder::build(const LdConfig &cfg, const QString &sourceNote)
{
    QStringList memoryLines{
        QStringLiteral("  FLASH (rx)  : ORIGIN = __ROM_BASE, LENGTH = __ROM_SIZE"),
        QStringLiteral("  RAM   (rwx) : ORIGIN = __RAM_BASE, LENGTH = __RAM_SIZE"),
    };
    // M65：VTOR 的锚点。单镜像 = Flash 起始；system_clock.c 一律引用这个符号，
    // 分区工程的 APP（链接在非零地址）不再需要手改 VTOR。
    QStringList symbols{QStringLiteral("__MCUPACK_ACTIVE_BASE = __ROM_BASE;")};
    if (cfg.useRam2 && cfg.hasSecondRam) {
        memoryLines << QStringLiteral("  RAM2  (rwx) : ORIGIN = __RAM2_BASE, LENGTH = __RAM2_SIZE");
    }
    return assembleScript(cfg, sourceNote, symbols, memoryLines, QStringLiteral("FLASH"));
}

// M64-④：RAM 覆写只允许缩小（给 boot 共享 RAM 留口）。> pack 容量按 pack 走，
// 由调用方（project_generator）负责给人话 warning —— 这层只保证不放大。
void applyRamOverride(LdConfig &cfg, quint32 ramSizeOverride)
{
    if (ramSizeOverride > 0 && ramSizeOverride < cfg.ramSize)
        cfg.ramSize = ramSizeOverride;
}

QString LdScriptBuilder::buildForLayout(const DeviceDescriptor &dev, const PartitionLayout &layout,
                                        QString *error, quint32 stackSize, quint32 heapSize,
                                        quint32 ramSizeOverride, bool useRam2)
{
    if (layout.isEmpty())
        return buildFor(dev, error, stackSize, heapSize, ramSizeOverride, useRam2);

    if (!PartitionLayoutValidator::validate(layout, dev, error))
        return {};

    LdConfig cfg = configFor(dev, error);
    if (cfg.romSize == 0 || cfg.ramSize == 0)
        return {};
    applyRamOverride(cfg, ramSizeOverride);
    cfg.useRam2 = useRam2;
    cfg.stackSize = stackSize;
    cfg.heapSize = heapSize;
    clampStackHeapToRamQuarter(cfg);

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
        // 与校验器同口径：activeImage 匹配不区分大小写（partitions.cpp 查重已不区分）
        if (p.name.compare(layout.activeImage, Qt::CaseInsensitive) == 0)
            active = upper;
    }
    regionLines << QStringLiteral("  RAM   (rwx) : ORIGIN = __RAM_BASE, LENGTH = __RAM_SIZE");
    if (cfg.useRam2 && cfg.hasSecondRam)
        regionLines << QStringLiteral("  RAM2  (rwx) : ORIGIN = __RAM2_BASE, LENGTH = __RAM2_SIZE");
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
                                  quint32 heapSize, quint32 ramSizeOverride, bool useRam2)
{
    LdConfig cfg = configFor(dev, error);
    if (cfg.romSize == 0 || cfg.ramSize == 0)
        return {};
    applyRamOverride(cfg, ramSizeOverride);
    cfg.useRam2 = useRam2;
    cfg.stackSize = stackSize;
    cfg.heapSize = heapSize;
    clampStackHeapToRamQuarter(cfg);
    return build(cfg, QStringLiteral("%1 @ %2 %3").arg(dev.name, dev.packName, dev.packVersion));
}

} // namespace McuPack::Domain
