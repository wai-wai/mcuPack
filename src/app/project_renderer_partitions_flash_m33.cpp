// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A46：ST L5/U5/H5（Cortex-M33，TrustZone 非安全态）分区 Flash 驱动渲染
// （纯函数）。延续 A44/A45「先拆再合」纪律独立成 TU，主渲染函数只装配
// 头注释/include 与三段生成（prelude / 几何 / 擦写），守 ≤120 行护栏。

#include "project_renderer.h"

#include <QString>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

// A46：按 ST 官方 CMSIS/Flash/STM32{L5,U5,H5}xx/FlashPrg.c 与实盘
// CMSIS 器件头核值。L5/U5 共用 NSCR/NSSR/NSKEYR 与 PER+PNB+BKER+STRT，
// 差异在 OPTR.DBANK 位（22/21）、扇区几何（2K/4K 随 DBANK、恒 8K）、
// 编程 flash word（8B 双字 / 16B 四字）；H5 用 NSCCR 清错、CR 位布局
// 全不同（LOCK bit0、SER bit2、STRT bit5、PNB bit6..12、BKSEL bit31）。
struct M33FlashSpec {
    const char *variant;
    const char *cr;
    const char *sr;
    const char *ccr;         // 错误标志写 1 清寄存器
    const char *key;
    const char *errMask;
    const char *dbankReg;    // ""：恒双 bank（H5）
    const char *dbankBit;
    const char *crLock;
    const char *crPg;
    const char *crErase;
    const char *pnbMask;
    const char *pnbShift;
    const char *bankBit;
    const char *crStrt;
    const char *srBsy;
    unsigned progWords;      // 2（L5 8B）/ 4（U5/H5 16B）
    bool dualOnly;
};

const M33FlashSpec *m33FlashSpecFor(const QString &variant)
{
    static const M33FlashSpec kSpecs[] = {
        {"l5", "FLASH->NSCR", "FLASH->NSSR", "FLASH->NSSR", "FLASH->NSKEYR",
         "((1u << 1) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7) | (1u << 13))",
         "FLASH->OPTR", "(1u << 22)", "(1u << 31)", "(1u << 0)", "(1u << 1)",
         "(0xFFu << 3)", "3", "(1u << 11)", "(1u << 16)", "(1u << 16)", 2, false},
        {"u5", "FLASH->NSCR", "FLASH->NSSR", "FLASH->NSSR", "FLASH->NSKEYR",
         "((1u << 1) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7) | (1u << 13))",
         "FLASH->OPTR", "(1u << 21)", "(1u << 31)", "(1u << 0)", "(1u << 1)",
         "(0xFFu << 3)", "3", "(1u << 11)", "(1u << 16)", "(1u << 16)", 4, false},
        // H5：NSCCR 写 1 清标志；CR.LOCK bit0 / SER bit2 / STRT bit5 / BKSEL bit31。
        {"h5", "FLASH->NSCR", "FLASH->NSSR", "FLASH->NSCCR", "FLASH->NSKEYR",
         "((1u << 17) | (1u << 18) | (1u << 19) | (1u << 20) | (1u << 21) | (1u << 22) | (1u << 23))",
         "", "", "(1u << 0)", "(1u << 1)", "(1u << 2)",
         "(0x7Fu << 6)", "6", "(1u << 31)", "(1u << 5)", "(1u << 0)", 4, true},
    };
    for (const M33FlashSpec &s : kSpecs) {
        if (variant == QLatin1String(s.variant))
            return &s;
    }
    return nullptr;
}

// 位定义 + wait/unlock/lock（擦/写共用序列）。拆出本段守 ≤120 行护栏。
void appendM33Prelude(QStringList &out, const M33FlashSpec &spec)
{
    const QString cr = QLatin1String(spec.cr);
    const QString sr = QLatin1String(spec.sr);
    const QString ccr = QLatin1String(spec.ccr);
    out << QStringLiteral("#define RT_FLASH_BASE   0x08000000u");
    out << QStringLiteral("#define RT_CR_LOCK      %1").arg(QLatin1String(spec.crLock));
    out << QStringLiteral("#define RT_CR_PG        %1").arg(QLatin1String(spec.crPg));
    out << QStringLiteral("#define RT_CR_ERASE     %1").arg(QLatin1String(spec.crErase));
    out << QStringLiteral("#define RT_CR_PNB_MASK  %1").arg(QLatin1String(spec.pnbMask));
    out << QStringLiteral("#define RT_PNB_SHIFT    %1u").arg(QLatin1String(spec.pnbShift));
    out << QStringLiteral("#define RT_CR_BANK_BIT  %1").arg(QLatin1String(spec.bankBit));
    out << QStringLiteral("#define RT_CR_STRT      %1").arg(QLatin1String(spec.crStrt));
    out << QStringLiteral("#define RT_SR_BSY       %1").arg(QLatin1String(spec.srBsy));
    out << QStringLiteral("#define RT_SR_ERRORS    %1").arg(QLatin1String(spec.errMask));
    out << QStringLiteral("#define RT_PROG_WORDS   %1u").arg(spec.progWords);
    out << QStringLiteral("#define RT_PROG_BYTES   (%1u * 4u)").arg(spec.progWords);
    if (!spec.dualOnly) {
        out << QStringLiteral("#define RT_DBANK_BIT    %1").arg(QLatin1String(spec.dbankBit));
        out << QStringLiteral("#define RT_SECTOR_SHIFT_DUAL   %1u")
                   .arg(spec.variant == QLatin1String("l5") ? "11" : "13");
        out << QStringLiteral("#define RT_SECTOR_SHIFT_SINGLE %1u")
                   .arg(spec.variant == QLatin1String("l5") ? "12" : "13");
    } else {
        out << QStringLiteral("#define RT_SECTOR_SHIFT 13u   /* H5 恒双 bank、8KB 扇区 */");
    }
    out << QString();
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (%1 & RT_SR_BSY)").arg(sr);
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t stat = %1;").arg(sr);
    out << QStringLiteral("    %1 = stat & RT_SR_ERRORS;   /* 写 1 清错误标志（官方 FlashPrg 同款） */").arg(ccr);
    out << QStringLiteral("    if (stat & RT_SR_ERRORS)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (%1 & RT_SR_BSY)").arg(sr);
    out << QStringLiteral("        ;");
    out << QStringLiteral("    %1 = RT_SR_ERRORS;").arg(ccr);
    out << QStringLiteral("    if (%1 & RT_CR_LOCK) {").arg(cr);
    out << QStringLiteral("        %1 = 0x45670123u;").arg(QLatin1String(spec.key));
    out << QStringLiteral("        %1 = 0xCDEF89ABu;").arg(QLatin1String(spec.key));
    out << QStringLiteral("        __DSB();");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_lock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    %1 = RT_CR_LOCK;").arg(cr);
    out << QStringLiteral("    __DSB();");
    out << QStringLiteral("    while (%1 & RT_SR_BSY)").arg(sr);
    out << QStringLiteral("        ;");
    out << QStringLiteral("}");
    out << QString();
}

// 扇区几何与 bank/PNB 编码：容量取实盘器件头 FLASH_SIZE（自 FLASHSIZE_BASE 读），
// bank 大小 FLASH_SIZE/2；L5 单 bank 4KB、双 bank 2KB，U5/H5 恒 8KB（H5 恒双 bank）。
void appendM33Geometry(QStringList &out, const M33FlashSpec &spec)
{
    out << QStringLiteral("/* 扇区几何：按官方 FlashPrg GetFlashBankNum/GetFlashPageNum 核值 */");
    out << QStringLiteral("static int rt_sector_of(uint32_t addr, uint32_t *start, uint32_t *size,");
    out << QStringLiteral("                        uint32_t *bank, uint32_t *pnb)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (addr < RT_FLASH_BASE || addr >= RT_FLASH_BASE + FLASH_SIZE)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    const uint32_t off = addr - RT_FLASH_BASE;");
    out << QStringLiteral("    const uint32_t bankSize = FLASH_SIZE / 2u;");
    if (spec.dualOnly) {
        out << QStringLiteral("    const uint32_t b = (off >= bankSize) ? 1u : 0u;");
        out << QStringLiteral("    const uint32_t local = (b != 0u) ? (off - bankSize) : off;");
        out << QStringLiteral("    const uint32_t secSize = 1u << RT_SECTOR_SHIFT;");
        out << QStringLiteral("    *bank = b;");
        out << QStringLiteral("    *size = secSize;");
        out << QStringLiteral("    *start = RT_FLASH_BASE + b * bankSize + (local / secSize) * secSize;");
        out << QStringLiteral("    *pnb = (local & (bankSize - 1u)) >> RT_SECTOR_SHIFT;");
    } else {
        out << QStringLiteral("    const uint32_t dual = (FLASH->OPTR & RT_DBANK_BIT) ? 1u : 0u;");
        out << QStringLiteral("    const uint32_t b = (dual != 0u && off >= bankSize) ? 1u : 0u;");
        out << QStringLiteral("    const uint32_t shift = dual ? RT_SECTOR_SHIFT_DUAL : RT_SECTOR_SHIFT_SINGLE;");
        out << QStringLiteral("    const uint32_t secSize = 1u << shift;");
        out << QStringLiteral("    const uint32_t local = (b != 0u) ? (off - bankSize) : off;");
        out << QStringLiteral("    *bank = b;");
        out << QStringLiteral("    *size = secSize;");
        out << QStringLiteral("    *start = RT_FLASH_BASE + b * bankSize + (local / secSize) * secSize;");
        out << QStringLiteral("    *pnb = (dual != 0u ? (local & (bankSize - 1u)) : off) >> shift;");
    }
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
}
} // namespace

QString partitionFlashM33Source(const QString &deviceHeader, const QString &variant)
{
    const M33FlashSpec *spec = m33FlashSpecFor(variant);
    if (!spec)
        return {};
    const QString cr = QLatin1String(spec->cr);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_%1.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）").arg(variant);
    out << QStringLiteral(" * ST L5/U5/H5（Cortex-M33，非安全态）分区 Flash 驱动（A46）：");
    out << QStringLiteral(" * 为 partition_store.c 的弱符号擦/写钩子供强符号实现。");
    out << QStringLiteral(" * 擦除 = PER/SER + PNB + BKER/BKSEL + STRT + DSB；");
    out << QStringLiteral(" * 编程 = PG + 8B 双字（L5）/16B 四字（U5/H5）逐 32 位字写入 + DSB 等 BSY。");
    out << QStringLiteral(" * 位掩码自带（器件头不含外设位定义）；真编译不验证运行期几何/DBANK/时序。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // IAR --require_prototypes：强符号覆盖的擦/写钩子须在同 TU 有原型声明。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    appendM33Prelude(out, *spec);
    appendM33Geometry(out, *spec);

    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    /* 擦掉覆盖 [addr, addr+size) 的所有扇区（扇区起点向下取整） */");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    uint32_t cur = addr;");
    out << QStringLiteral("    while (cur <= last) {");
    out << QStringLiteral("        uint32_t start, secSize, bank, pnb;");
    out << QStringLiteral("        if (rt_sector_of(cur, &start, &secSize, &bank, &pnb) != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return -1;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        %1 = RT_CR_ERASE | (pnb << RT_PNB_SHIFT)").arg(cr);
    out << QStringLiteral("            | (bank != 0u ? RT_CR_BANK_BIT : 0u);");
    out << QStringLiteral("        %1 |= RT_CR_STRT;").arg(cr);
    out << QStringLiteral("        __DSB();");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        %1 = 0u;").arg(cr);
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        cur = start + secSize;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (len == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    if (addr & 3u)");
    out << QStringLiteral("        return -1;   /* flash word 按 32 位字写入 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    %1 = RT_CR_PG;").arg(cr);
    out << QStringLiteral("    __DSB();");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += RT_PROG_BYTES) {");
    out << QStringLiteral("        if (addr + i >= RT_FLASH_BASE + FLASH_SIZE) {");
    out << QStringLiteral("            %1 = 0u;").arg(cr);
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return -1;   /* 越过器件容量 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("        for (uint32_t w = 0u; w < RT_PROG_WORDS; w++) {");
    out << QStringLiteral("            uint32_t v = 0xFFFFFFFFu;   /* 尾部落单补 1，对已擦区写 1 无副作用 */");
    out << QStringLiteral("            for (uint32_t b = 0u; b < 4u; b++) {");
    out << QStringLiteral("                const uint32_t idx = i + w * 4u + b;");
    out << QStringLiteral("                if (idx < len) {");
    out << QStringLiteral("                    v &= ~(0xFFu << (8u * b));");
    out << QStringLiteral("                    v |= (uint32_t)data[idx] << (8u * b);");
    out << QStringLiteral("                }");
    out << QStringLiteral("            }");
    out << QStringLiteral("            *(volatile uint32_t *)(uintptr_t)(addr + i + w * 4u) = v;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        __DSB();");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            %1 = 0u;").arg(cr);
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    %1 = 0u;").arg(cr);
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
