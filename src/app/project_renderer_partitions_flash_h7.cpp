// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A46：ST H7（Cortex-M7，双 bank 独立控制/状态寄存器）分区 Flash 驱动渲染
// （纯函数）。延续 A44/A45「先拆再合」纪律独立成 TU，各段守 ≤120 行护栏。

#include "project_renderer.h"

#include <QString>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

// 位定义与双 bank 寄存器选择（A46：按官方
// CMSIS/Flash/STM32H7xx/FlashPrg.c 与 stm32h743xx.h 核值）。
void appendH7Prelude(QStringList &out)
{
    out << QStringLiteral("#define RT_FLASH_BASE   0x08000000u");
    out << QStringLiteral("#define RT_BANK_SIZE    0x00100000u   /* H7 官方 FlashPrg FLASH_BANK_SIZE */");
    out << QStringLiteral("#define RT_SECTOR_SIZE  0x00020000u   /* 128KB 扇区 */");
    out << QStringLiteral("#define RT_CR_LOCK      (1u << 0)");
    out << QStringLiteral("#define RT_CR_PG        (1u << 1)");
    out << QStringLiteral("#define RT_CR_SER       (1u << 2)");
    out << QStringLiteral("#define RT_CR_PSIZE_VAL (3u << 4)   /* 64-bit 编程宽度 */");
    out << QStringLiteral("#define RT_CR_START     (1u << 7)");
    out << QStringLiteral("#define RT_SR_BSY       (1u << 0)");
    out << QStringLiteral("#define RT_SR_QW        (1u << 2)   /* 官方 FLASH_BSY = QW */");
    out << QStringLiteral("#define RT_SR_ERRORS    ((1u << 17) | (1u << 18) | (1u << 19) | (1u << 21) \\");
    out << QStringLiteral("                        | (1u << 22) | (1u << 23) | (1u << 24) \\");
    out << QStringLiteral("                        | (1u << 25) | (1u << 26) | (1u << 28))");
    out << QStringLiteral("#define RT_WRITE_WORDS  8u   /* 256-bit flash word = 8 x 32 位字 */");
    out << QStringLiteral("#define RT_WRITE_BYTES  32u");
    out << QStringLiteral("#define RT_BANK_OF(a)   (((a) >= (RT_FLASH_BASE + RT_BANK_SIZE)) ? 1u : 0u)");
    out << QStringLiteral("#define RT_CR(b)        ((b) ? &FLASH->CR2  : &FLASH->CR1)");
    out << QStringLiteral("#define RT_SR(b)        ((b) ? &FLASH->SR2  : &FLASH->SR1)");
    out << QStringLiteral("#define RT_CCR(b)       ((b) ? &FLASH->CCR2 : &FLASH->CCR1)");
    out << QStringLiteral("#define RT_KEY(b)       ((b) ? &FLASH->KEYR2 : &FLASH->KEYR1)");
    out << QString();
    out << QStringLiteral("static int rt_wait_done(volatile uint32_t *cr,");
    out << QStringLiteral("                        volatile uint32_t *sr, volatile uint32_t *ccr)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (*sr & (RT_SR_BSY | RT_SR_QW))");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t stat = *sr;");
    out << QStringLiteral("    *ccr = stat & RT_SR_ERRORS;   /* 写 1 清标志（官方 FlashPrg 同款） */");
    out << QStringLiteral("    *cr = 0u;");
    out << QStringLiteral("    if (stat & RT_SR_ERRORS)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    for (uint32_t b = 0u; b < 2u; b++) {");
    out << QStringLiteral("        while (*RT_SR(b) & (RT_SR_BSY | RT_SR_QW))");
    out << QStringLiteral("            ;");
    out << QStringLiteral("        *RT_CCR(b) = RT_SR_ERRORS;");
    out << QStringLiteral("        if (*RT_CR(b) & RT_CR_LOCK) {");
    out << QStringLiteral("            *RT_KEY(b) = 0x45670123u;");
    out << QStringLiteral("            *RT_KEY(b) = 0xCDEF89ABu;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_lock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    *RT_CR(0u) |= RT_CR_LOCK;");
    out << QStringLiteral("    *RT_CR(1u) |= RT_CR_LOCK;");
    out << QStringLiteral("}");
    out << QString();
}

void appendH7Erase(QStringList &out)
{
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    /* 擦掉覆盖 [addr, addr+size) 的所有 128KB 扇区 */");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    uint32_t cur = addr;");
    out << QStringLiteral("    while (cur <= last) {");
    out << QStringLiteral("        const uint32_t b = RT_BANK_OF(cur);");
    out << QStringLiteral("        const uint32_t local = cur - RT_FLASH_BASE - b * RT_BANK_SIZE;");
    out << QStringLiteral("        const uint32_t start = RT_FLASH_BASE + b * RT_BANK_SIZE");
    out << QStringLiteral("                             + (local / RT_SECTOR_SIZE) * RT_SECTOR_SIZE;");
    out << QStringLiteral("        /* SNB 位域 = bank 内扇区号（官方 GetSecNum：((adr & (BANK-1)) >> 17) & 0xF） */");
    out << QStringLiteral("        const uint32_t sn = ((start - RT_FLASH_BASE) & (RT_BANK_SIZE - 1u)) >> 17;");
    out << QStringLiteral("        volatile uint32_t *cr = RT_CR(b);");
    out << QStringLiteral("        volatile uint32_t *sr = RT_SR(b);");
    out << QStringLiteral("        volatile uint32_t *ccr = RT_CCR(b);");
    out << QStringLiteral("        *ccr = RT_SR_ERRORS;");
    out << QStringLiteral("        *cr = RT_CR_SER | RT_CR_PSIZE_VAL | (sn << 8);");
    out << QStringLiteral("        *cr |= RT_CR_START;");
    out << QStringLiteral("        __ISB();");
    out << QStringLiteral("        __DSB();");
    out << QStringLiteral("        const int rc = rt_wait_done(cr, sr, ccr);");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        cur = start + RT_SECTOR_SIZE;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
}

void appendH7Program(QStringList &out)
{
    out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (len == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    if (addr & 3u)");
    out << QStringLiteral("        return -1;   /* 256-bit flash word 按 32 位字写入 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += RT_WRITE_BYTES) {");
    out << QStringLiteral("        const uint32_t b = RT_BANK_OF(addr + i);");
    out << QStringLiteral("        volatile uint32_t *cr = RT_CR(b);");
    out << QStringLiteral("        volatile uint32_t *sr = RT_SR(b);");
    out << QStringLiteral("        volatile uint32_t *ccr = RT_CCR(b);");
    out << QStringLiteral("        *ccr = RT_SR_ERRORS;");
    out << QStringLiteral("        *cr = RT_CR_PG | RT_CR_PSIZE_VAL;");
    out << QStringLiteral("        __ISB();");
    out << QStringLiteral("        __DSB();");
    out << QStringLiteral("        for (uint32_t w = 0u; w < RT_WRITE_WORDS; w++) {");
    out << QStringLiteral("            uint32_t v = 0xFFFFFFFFu;   /* 尾部落单补 1，对已擦区写 1 无副作用 */");
    out << QStringLiteral("            for (uint32_t n = 0u; n < 4u; n++) {");
    out << QStringLiteral("                const uint32_t idx = i + w * 4u + n;");
    out << QStringLiteral("                if (idx < len) {");
    out << QStringLiteral("                    v &= ~(0xFFu << (8u * n));");
    out << QStringLiteral("                    v |= (uint32_t)data[idx] << (8u * n);");
    out << QStringLiteral("                }");
    out << QStringLiteral("            }");
    out << QStringLiteral("            *(volatile uint32_t *)(uintptr_t)(addr + i + w * 4u) = v;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        __ISB();");
    out << QStringLiteral("        __DSB();");
    out << QStringLiteral("        const int rc = rt_wait_done(cr, sr, ccr);");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
}
} // namespace

QString partitionFlashH7Source(const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_h7.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * ST H7（Cortex-M7，双 bank）分区 Flash 驱动（A46）：");
    out << QStringLiteral(" * 为 partition_store.c 的弱符号擦/写钩子供强符号实现。");
    out << QStringLiteral(" * 擦除 = SER + SNB + PSIZE(64bit) + START + ISB/DSB（128KB 扇区）；");
    out << QStringLiteral(" * 编程 = PG + PSIZE(64bit) + 8 个 32 位字（256-bit flash word）+ ISB/DSB。");
    out << QStringLiteral(" * 位掩码自带（器件头不含外设位定义）；真编译不验证运行期几何/时序。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // IAR --require_prototypes：强符号覆盖的擦/写钩子须在同 TU 有原型声明。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    appendH7Prelude(out);
    appendH7Erase(out);
    appendH7Program(out);
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
