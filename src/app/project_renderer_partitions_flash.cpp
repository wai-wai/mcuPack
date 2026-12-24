// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A28：从 project_renderer_partitions.cpp 拆出的 F1 内置分区 Flash 驱动渲染
//（纯函数）。layering 800 行护栏——A27 给 boot_deinit 增补 f7/h7/hc32f460
// 三家族分支后原 TU 到 812 行，按「先拆再合」纪律把最独立的
// partitionFlashF1Source 挪到这里。

#include "project_renderer.h"

#include <QString>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
}

// M68-③：F1 内置 Flash 驱动（src/partition_flash_f1.c，仅 F1 家族生成）——
// 页擦 + 半字编程，强符号覆盖 partition_store.c 的 weak 钩子。
// F1 页大小：高密度/互联/XL 2KB，其余 1KB（与 partitions.h 的 SLOT_SIZE 同条件，
// 保证「擦一槽不伤邻槽」）。代码与参数区同 bank，擦写期间 CPU 被总线停住，
// 轮询 BSY 的取指会在操作结束后恢复——ST 标准库同款写法。
QString partitionFlashF1Source(const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_f1.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * F1 内置 Flash 驱动（M68-③）：为 partition_store.c 的擦/写钩子供实现。");
    out << QStringLiteral(" * 寄存器结构来自 CMSIS 器件头，位掩码这里自带（器件头不含外设位定义）。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // IAR --require_prototypes：强符号覆盖的擦/写钩子必须在同一 TU 有原型，
    // 否则 Error[Pa045]；partitions.h 是这两个原型的唯一声明来源。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("#if defined(STM32F10X_HD) || defined(STM32F10X_XL) || defined(STM32F10X_CL)");
    out << QStringLiteral("#define RT_PAGE_SIZE 2048u");
    out << QStringLiteral("#else");
    out << QStringLiteral("#define RT_PAGE_SIZE 1024u");
    out << QStringLiteral("#endif");
    out << QString();
    out << QStringLiteral("#define RT_FLASH_CR_PG    (1u << 0)");
    out << QStringLiteral("#define RT_FLASH_CR_PER   (1u << 1)");
    out << QStringLiteral("#define RT_FLASH_CR_STRT  (1u << 6)");
    out << QStringLiteral("#define RT_FLASH_CR_LOCK  (1u << 7)");
    out << QStringLiteral("#define RT_FLASH_SR_BSY   (1u << 0)");
    out << QStringLiteral("#define RT_FLASH_SR_PGERR (1u << 2)      /* 编程/校验错误 */");
    out << QStringLiteral("#define RT_FLASH_SR_WRPRTERR (1u << 4) /* 写保护错误 */");
    out << QString();
    // A12：等 BSY 清后读 SR 错误位；出错时清标志并返回负值。
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_FLASH_SR_BSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t sr = FLASH->SR;");
    out << QStringLiteral("    if (sr & (RT_FLASH_SR_PGERR | RT_FLASH_SR_WRPRTERR)) {");
    out << QStringLiteral("        /* 写 1 清标志（F1 SR 错误位 rc_w1） */");
    out << QStringLiteral("        FLASH->SR = sr & (RT_FLASH_SR_PGERR | RT_FLASH_SR_WRPRTERR);");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_FLASH_SR_BSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    if (FLASH->CR & RT_FLASH_CR_LOCK) {");
    out << QStringLiteral("        FLASH->KEYR = 0x45670123u;");
    out << QStringLiteral("        FLASH->KEYR = 0xCDEF89ABu;");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_lock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    FLASH->CR |= RT_FLASH_CR_LOCK;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    /* 擦掉覆盖 [addr, addr+size) 的所有页（页起点向下取整到页边界） */");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    for (uint32_t page = addr - (addr % RT_PAGE_SIZE); page <= last;");
    out << QStringLiteral("         page += RT_PAGE_SIZE) {");
    out << QStringLiteral("        FLASH->CR |= RT_FLASH_CR_PER;");
    out << QStringLiteral("        FLASH->AR = page;");
    out << QStringLiteral("        FLASH->CR |= RT_FLASH_CR_STRT;");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        FLASH->CR &= ~RT_FLASH_CR_PER;");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* A12：擦除失败不再假装成功 */");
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
    out << QStringLiteral("    if (addr & 1u)");
    out << QStringLiteral("        return -1;   /* F1 只能半字编程 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    FLASH->CR |= RT_FLASH_CR_PG;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += 2u) {");
    out << QStringLiteral("        /* 尾部落单：高字节补 0xFF——对已擦区域写 1 是无操作，安全 */");
    out << QStringLiteral("        const uint16_t half = (uint16_t)data[i]");
    out << QStringLiteral("            | (uint16_t)((i + 1u < len) ? data[i + 1u] : 0xFFu) << 8;");
    out << QStringLiteral("        *(volatile uint16_t *)(uintptr_t)(addr + i) = half;");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            FLASH->CR &= ~RT_FLASH_CR_PG;");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* A12：写保护/校验错不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    FLASH->CR &= ~RT_FLASH_CR_PG;");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
