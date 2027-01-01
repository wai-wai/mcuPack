// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A52：从 project_renderer_partitions_flash.cpp 拆出的 PY32F0xx/AIR001 内置
// 分区 Flash 驱动渲染（纯函数）。layering 800 行护栏——A52 给
// partitionFlashF1Source 增补 RT_* 寄存器访问双路宏后原 TU 越线，按
// 「先拆再合」纪律把最独立的 partitionFlashPy32Source 挪到这里。

#include "project_renderer.h"

#include <QString>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
}

// A40：PY32F0xx（Puya）内置分区 Flash 驱动（src/partition_flash_py32.c）——
// 实盘头（py32f030x8/py32f003x8/py32f040cx8.h）无 ADDR/PNB 页号寄存器，与
// F1/F0 逐页地址模型不同：擦除 = CR.SER 置位后向扇区内地址写 0xFF 触发
//（Puya 官方 FlashPrg.c EraseSector 同款），粒度 FLASH_SECTOR_SIZE（头自带宏，
// f030/f003 4KB、f040 8KB）；编程 = CR.PG + 32 位字写入页缓冲，倒数第二个字
// 写完置 CR.PGSTRT 启动（官方 ProgramPage 同款），页 FLASH_PAGE_SIZE（头自带
// 宏，f030/f003 128B、f040 256B），区外字节补 0xFF（已擦态写 1 无操作）。
// SR 的 BSY 在 bit16（非 F1 的 bit0），EOP bit0 置位表示操作完成，错误位
// WRPERR bit4 / OPTVERR bit15；CR 的 LOCK 在 bit31。槽起点须扇区对齐
//（dualboot64 PARAM 8KB：f030/f003 两扇区、f040 一扇区，均对齐）。真编译
// 不验证运行期页/扇区语义（R 类需硬件在环）。
QString partitionFlashPy32Source(const QString &deviceHeader, const QString &variant)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_%1.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）").arg(variant);
    out << QStringLiteral(" * %1 内置 Flash 驱动（A40/A42）：为 partition_store.c 的擦/写钩子供实现。")
               .arg(variant == QLatin1String("air001") ? QStringLiteral("AIR001(M0+)") : QStringLiteral("PY32F0xx"));
    out << QStringLiteral(" * 擦除粒度 = 扇区 FLASH_SECTOR_SIZE（SER + 写 0xFF 触发，无 ADDR 寄存器）；");
    out << QStringLiteral(" * 编程 = 页缓冲 32 位字（FLASH_PAGE_SIZE）+ PGSTRT 启动（官方 FlashPrg.c 同款）。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // IAR --require_prototypes：强符号覆盖的擦/写钩子必须在同一 TU 有原型
    //（同 partition_flash_f1.c，partitions.h 是这两个原型的唯一声明来源）。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("#define RT_SR_BSY     (1u << 16)");
    out << QStringLiteral("#define RT_SR_EOP      (1u << 0)   /* 操作完成，rc_w1 清 */");
    out << QStringLiteral("#define RT_SR_WRPERR   (1u << 4)   /* 写保护错误 */");
    out << QStringLiteral("#define RT_SR_OPTVERR  (1u << 15)  /* 选项字节校验错误 */");
    out << QStringLiteral("#define RT_CR_PG       (1u << 0)");
    out << QStringLiteral("#define RT_CR_SER      (1u << 11)");
    out << QStringLiteral("#define RT_CR_PGSTRT   (1u << 19)");
    out << QStringLiteral("#define RT_CR_LOCK     (1u << 31)");
    out << QString();
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_SR_BSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t sr = FLASH->SR;");
    out << QStringLiteral("    if (sr & (RT_SR_WRPERR | RT_SR_OPTVERR)) {");
    out << QStringLiteral("        FLASH->SR = sr & (RT_SR_WRPERR | RT_SR_OPTVERR);");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (!(sr & RT_SR_EOP))");
    out << QStringLiteral("        return -1;   /* 官方 FlashPrg.c：无 EOP 视为失败 */");
    out << QStringLiteral("    FLASH->SR = RT_SR_EOP;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_SR_BSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    if (FLASH->CR & RT_CR_LOCK) {");
    out << QStringLiteral("        FLASH->KEYR = 0x45670123u;");
    out << QStringLiteral("        FLASH->KEYR = 0xCDEF89ABu;");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_lock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    FLASH->CR |= RT_CR_LOCK;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    if (addr % FLASH_SECTOR_SIZE)");
    out << QStringLiteral("        return -1;   /* PY32 无地址寄存器，须扇区对齐（槽起点均对齐） */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    /* 擦掉覆盖 [addr, addr+size) 的所有扇区（PY32：SER + 写 0xFF 触发） */");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    for (uint32_t sec = addr - (addr % FLASH_SECTOR_SIZE); sec <= last;");
    out << QStringLiteral("         sec += FLASH_SECTOR_SIZE) {");
    out << QStringLiteral("        FLASH->CR |= RT_CR_SER;");
    out << QStringLiteral("        *(volatile uint32_t *)(uintptr_t)sec = 0xFFu;   /* 向扇区内地址写 0xFF 触发 */");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        FLASH->CR &= ~RT_CR_SER;");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* 擦除失败不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (len == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    if (addr % FLASH_PAGE_SIZE)");
    out << QStringLiteral("        return -1;   /* 页缓冲整页写入，须页对齐（槽起点均对齐） */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    const uint32_t pageWords = FLASH_PAGE_SIZE / 4u;");
    out << QStringLiteral("    const uint32_t pages = (len + FLASH_PAGE_SIZE - 1u) / FLASH_PAGE_SIZE;");
    out << QStringLiteral("    for (uint32_t pg = 0u; pg < pages; pg++) {");
    out << QStringLiteral("        const uint32_t base = addr + pg * FLASH_PAGE_SIZE;");
    out << QStringLiteral("        FLASH->CR = (FLASH->CR & ~RT_CR_PGSTRT) | RT_CR_PG;");
    out << QStringLiteral("        for (uint32_t i = 0u; i < pageWords; i++) {");
    out << QStringLiteral("            /* 区外字节补 0xFF（已擦态写 1 无操作）；倒数第二字写完置 PGSTRT */");
    out << QStringLiteral("            uint32_t word = 0xFFFFFFFFu;");
    out << QStringLiteral("            for (uint32_t b = 0u; b < 4u; b++) {");
    out << QStringLiteral("                const uint32_t off = base - addr + i * 4u + b;");
    out << QStringLiteral("                if (off < len) {");
    out << QStringLiteral("                    word &= ~(0xFFu << (8u * b));");
    out << QStringLiteral("                    word |= (uint32_t)data[off] << (8u * b);");
    out << QStringLiteral("                }");
    out << QStringLiteral("            }");
    out << QStringLiteral("            *(volatile uint32_t *)(uintptr_t)(base + i * 4u) = word;");
    out << QStringLiteral("            if (i == pageWords - 2u)");
    out << QStringLiteral("                FLASH->CR |= RT_CR_PGSTRT;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            FLASH->CR &= ~(RT_CR_PG | RT_CR_PGSTRT);");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* 写保护/校验错不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    FLASH->CR &= ~(RT_CR_PG | RT_CR_PGSTRT);");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
