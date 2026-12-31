// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A47：HDSC HC32F460（Cortex-M4F）分区 Flash 驱动渲染（纯函数）。
// 按官方 HDSC.HC32F460.1.0.7.pack 的 FlashARM/HC32F460_512K.FLM 反汇编
//（带 DWARF 符号：Init/EraseSector/ProgramPage）+ Device/Include/HC32F460JETA.h
// 实盘核值，延续 A44~A46「先拆再合」纪律独立成 TU，各段守 ≤120 行护栏。

#include "project_renderer.h"

#include <QString>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

// FLM 核值：零基 0x00000000、8KB 扇区、512B 编程页、32 位字编程；
// M4_EFM->FAPRT 解锁 0xFFFF0123/0xFFFF3210，FWMC.PEMODE bit0 / PEMOD bit4..6
//（0x20 编程、0x40 扇区擦）/ BUSHLDCTL bit8 启动并轮询归零，FSR 低 4 位错误。
void appendHc32Prelude(QStringList &out)
{
    out << QStringLiteral("#define RT_FLASH_BASE      0x00000000u   /* FLM DevDscr DevAdr */");
    out << QStringLiteral("#define RT_SECTOR_SIZE     0x00002000u   /* 8KB 扇区 */");
    out << QStringLiteral("#define RT_PAGE_SIZE       0x00000200u   /* 512B 编程页 */");
    out << QStringLiteral("#define RT_FAPRT_KEY1      0xFFFF0123u   /* FLM Init 解锁序列 */");
    out << QStringLiteral("#define RT_FAPRT_KEY2      0xFFFF3210u");
    out << QStringLiteral("#define RT_FWMC_PEMODE     (1u << 0)");
    out << QStringLiteral("#define RT_FWMC_PEMOD_MASK (0x70u)   /* PEMOD bit4..6 */");
    out << QStringLiteral("#define RT_FWMC_PEMOD_PGM  (0x20u)   /* 编程模式 */");
    out << QStringLiteral("#define RT_FWMC_PEMOD_SEC  (0x40u)   /* 扇区擦模式 */");
    out << QStringLiteral("#define RT_FWMC_BUSHLDCTL  (1u << 8) /* 启动/忙标志 */");
    out << QStringLiteral("#define RT_FSR_ERRORS      (0x0Fu)   /* PEWERR|PEPRTERR|PGSZERR|PGMISMTCH */");
    out << QStringLiteral("#define RT_FSCLR_ALL       (0x3Fu)   /* 写 1 清全部错误 */");
    out << QStringLiteral("#define RT_TIMEOUT         200000u   /* FLM 轮询上限 0x00030D40 */");
    out << QStringLiteral("#define RT_FAPRT           (M4_EFM->FAPRT)");
    out << QStringLiteral("#define RT_FWMC            (M4_EFM->FWMC)");
    out << QStringLiteral("#define RT_FSR             (M4_EFM->FSR)");
    out << QStringLiteral("#define RT_FSCLR           (M4_EFM->FSCLR)");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    RT_FAPRT = RT_FAPRT_KEY1;");
    out << QStringLiteral("    RT_FAPRT = RT_FAPRT_KEY2;");
    out << QStringLiteral("    RT_FSCLR = RT_FSCLR_ALL;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_arm(uint32_t mode)");
    out << QStringLiteral("{");
    out << QStringLiteral("    RT_FWMC = (RT_FWMC & ~RT_FWMC_PEMODE) | RT_FWMC_PEMODE;");
    out << QStringLiteral("    RT_FWMC = (RT_FWMC & ~RT_FWMC_PEMOD_MASK) | mode;");
    out << QStringLiteral("    RT_FWMC = (RT_FWMC & ~RT_FWMC_BUSHLDCTL) | RT_FWMC_BUSHLDCTL;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t busy = RT_FWMC & RT_FWMC_BUSHLDCTL;");
    out << QStringLiteral("    for (uint32_t n = 0u; n < RT_TIMEOUT; n++) {");
    out << QStringLiteral("        busy = RT_FWMC & RT_FWMC_BUSHLDCTL;");
    out << QStringLiteral("        if (busy == 0u)");
    out << QStringLiteral("            break;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    const uint32_t err = RT_FSR & RT_FSR_ERRORS;");
    out << QStringLiteral("    RT_FSCLR = err;");
    out << QStringLiteral("    RT_FWMC &= ~(RT_FWMC_PEMOD_MASK | RT_FWMC_PEMODE);");
    out << QStringLiteral("    return (busy == 0u && err == 0u) ? 0 : -1;");
    out << QStringLiteral("}");
    out << QString();
}

void appendHc32Erase(QStringList &out)
{
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    /* 擦掉覆盖 [addr, addr+size) 的所有 8KB 扇区 */");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    uint32_t cur = addr;");
    out << QStringLiteral("    while (cur <= last) {");
    out << QStringLiteral("        const uint32_t start = (cur / RT_SECTOR_SIZE) * RT_SECTOR_SIZE;");
    out << QStringLiteral("        rt_arm(RT_FWMC_PEMOD_SEC);");
    out << QStringLiteral("        /* 官方 EraseSector：向扇区首地址写 0 触发扇区擦 */");
    out << QStringLiteral("        *(volatile uint32_t *)(uintptr_t)start = 0u;");
    out << QStringLiteral("        if (rt_wait_done() != 0)");
    out << QStringLiteral("            return -1;");
    out << QStringLiteral("        cur = start + RT_SECTOR_SIZE;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
}

void appendHc32Program(QStringList &out)
{
    out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (len == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    if ((addr & 3u) != 0u || data == 0)");
    out << QStringLiteral("        return -1;   /* 32 位字编程，地址须 4 字节对齐 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    /* 官方 ProgramPage：逐 32 位字写目标地址，等 BUSHLDCTL 归零并查 FSR 错误 */");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += 4u) {");
    out << QStringLiteral("        uint32_t v = 0xFFFFFFFFu;   /* 尾部落单补 1，对已擦区写 1 无副作用 */");
    out << QStringLiteral("        for (uint32_t n = 0u; n < 4u; n++) {");
    out << QStringLiteral("            const uint32_t idx = i + n;");
    out << QStringLiteral("            if (idx < len) {");
    out << QStringLiteral("                v &= ~(0xFFu << (8u * n));");
    out << QStringLiteral("                v |= (uint32_t)data[idx] << (8u * n);");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("        rt_arm(RT_FWMC_PEMOD_PGM);");
    out << QStringLiteral("        *(volatile uint32_t *)(uintptr_t)(addr + i) = v;");
    out << QStringLiteral("        if (rt_wait_done() != 0)");
    out << QStringLiteral("            return -1;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
}
} // namespace

QString partitionFlashHc32Source(const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_hc32f460.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * HDSC HC32F460 分区 Flash 驱动（A47）：");
    out << QStringLiteral(" * 为 partition_store.c 的弱符号擦/写钩子供强符号实现。");
    out << QStringLiteral(" * 擦除 = FAPRT 解锁 + FWMC.PEMOD(0x40) + BUSHLDCTL + 写扇区首 0（8KB）；");
    out << QStringLiteral(" * 编程 = FAPRT 解锁 + FWMC.PEMOD(0x20) + BUSHLDCTL + 32 位字逐字编程。");
    out << QStringLiteral(" * 按官方 FLM 反汇编与 HC32F460JETA.h 核值；真编译不验证运行期时序。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // IAR --require_prototypes：强符号覆盖的擦/写钩子须在同 TU 有原型声明。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    appendHc32Prelude(out);
    appendHc32Erase(out);
    appendHc32Program(out);
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
