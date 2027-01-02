// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A44：从 project_renderer_partitions_flash.cpp 再拆出的扇区擦系分区 Flash
// 驱动渲染（纯函数）。主 flash TU 已贴 800 行护栏，按「先拆再合」纪律独立
// 成 TU（同 A28 拆法）；函数 ≤120 行护栏由 prelude / 擦写两段分担。

#include "project_renderer.h"

#include <QString>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
}

// A44：ST F2/F4/F7 + GD32F4（Cortex-M3/M4F）分区 Flash 驱动——与 F1 页擦模型
// 完全不同：无逐页 AR/PER，擦除按扇区（SN/SNB 位域选扇区 + SER + STRT bit16），
// 编程按 CR.PSIZE 选宽（字编程 0x2<<8）。四家寄存器布局逐位对齐：
//   F2/F4/F7（CMSIS FLASH_TypeDef）：CR.PG bit0/SER bit1/SNB bit3..7/PSIZE
//   bit8..9/STRT bit16/LOCK bit31；SR.EOP bit0/BSY bit16；FPEC key 同 F1
//   0x45670123/0xCDEF89AB（ST 官方 HAL FLASH_Erase_Sector /
//   FLASH_Program_Word 同款）。差异：SNB 宽度 F2/F4 5 位（0x1F，兼容双 bank
//   器件）、F7 4 位（0xF）；SR 错误位 F2/F4 WRPERR4/PGAERR5/PGPERR6/PGSERR7、
//   F7 OPERR1/WRPERR4/PGAERR5/PGPERR6（F746 无 PGSERR）；F7 HAL STRT 写后补
//   __DSB()。扇区几何按 RM0033/RM0090/RM0385：F2/F4 4×16K+1×64K+余 128K、
//   F7 4×32K+1×128K+余 256K。
//   GD32F4（gd32f4xx.h 无条件 libopt 引入 gd32f4xx_fmc.h，REG32 宏式）：
//   FMC_CTL.PG bit0/SER bit1/SN bit3..7/PSZ bit8..9/START bit16/LK bit31；
//   FMC_STAT.END bit0/BUSY bit16；FMC_KEY 同 ST key（GD 固件库
//   fmc_sector_erase / fmc_word_program / fmc_flag_clear(写 1 清) 同款）。
//   几何 4×16K+1×64K+余 128K（GD32F407 3MB）；SN 编码按头文件
//   CTL_SECTOR_NUMBER_* 常量：bank0 0..11 直映、12..23 → SN 16..27、
//   24..27 → SN 12..15。
// 强符号覆盖 partition_store.c 的 weak 擦/写钩子；位掩码自带（器件头不含
// 外设位定义）。真编译不验证运行期扇区几何/SN 编码/擦写时序（R 类需硬件在环）。
namespace {

struct SectorFlashSpec {
    const char *variant;   // f2 / f4 / f7 / gd32f4
    const char *cr;        // 控制寄存器（可写）表达式
    const char *sr;        // 状态寄存器表达式
    const char *key;       // 解锁 key 寄存器表达式
    const char *snMask;    // 扇区号位域掩码（SN/SNB，bit3..7 或 bit3..6）
    const char *errMask;   // SR 错误位组合（rc_w1 清）
    const char *seg1;      // 第一段扇区大小（字节）
    const char *seg2;      // 第二段扇区大小（字节）
    const char *seg3;      // 第三段扇区大小（字节，覆盖其余）
    bool gdSnRemap;        // true：GD32F4 bank1 SN 非直映（按头文件常量重映射）
    bool dsb;              // true：STRT 写后补 __DSB()（F7 HAL 同款）
};

const SectorFlashSpec *sectorFlashSpecFor(const QString &variant)
{
    static const SectorFlashSpec kSpecs[] = {
        // ST 官方 HAL FLASH_VOLTAGE_RANGE_3（字宽）擦/写同款；几何按 RM。
        {"f2", "FLASH->CR", "FLASH->SR", "FLASH->KEYR",
         "(0x1Fu << 3)", "(1u << 4) | (1u << 5) | (1u << 6) | (1u << 7)",
         "16384u", "65536u", "131072u", false, false},
        {"f4", "FLASH->CR", "FLASH->SR", "FLASH->KEYR",
         "(0x1Fu << 3)", "(1u << 4) | (1u << 5) | (1u << 6) | (1u << 7)",
         "16384u", "65536u", "131072u", false, false},
        // F746 SR 无 PGSERR（bit7），多 OPERR bit1；SNB 4 位。
        {"f7", "FLASH->CR", "FLASH->SR", "FLASH->KEYR",
         "(0xFu << 3)", "(1u << 1) | (1u << 4) | (1u << 5) | (1u << 6)",
         "32768u", "131072u", "262144u", false, true},
        // GD32F4：FMC_STAT 错误位 WPERR bit4/PGMERR bit6/PGSERR bit7/RDDERR bit8。
        {"gd32f4", "FMC_CTL", "FMC_STAT", "FMC_KEY",
         "(0x1Fu << 3)", "(1u << 4) | (1u << 6) | (1u << 7) | (1u << 8)",
         "16384u", "65536u", "131072u", true, false},
    };
    for (const SectorFlashSpec &s : kSpecs) {
        if (variant == QLatin1String(s.variant))
            return &s;
    }
    return nullptr;
}

// A54：寄存器访问双路宏（寄存器角色 ID 路由，同 A53 F1 体系）——MCU 分支
// 只展开寄存器表达式（与直接访问同语义，三方言真编译门验证）；host 仿真
//（MCUPACK_HOST_SIM）只展开角色 ID（RT_REG_CR/SR/KEY）：寄存器表达式不出现在
// host 展开里，仿真 TU 不依赖厂商器件头——F2/F4/F7（FLASH->CR/SR/KEYR）与
// GD32F4（FMC_CTL/FMC_STAT/FMC_KEY，REG32 宏式）共用同一控制器模型
//（tests/host_sim/sim_partition_sector_drv.c）。DSB 也走双路（仅 F7：host 记
// 协议事件；其余家族不输出，保持 F7 HAL 独有 __DSB() 的生成文本语义）。
void appendSectorCtlMacros(QStringList &out, bool dsb)
{
    out << QStringLiteral("#if defined(MCUPACK_HOST_SIM)");
    out << QStringLiteral("/* 寄存器角色 ID（与控制器模型一致）：CR=1 SR=2 KEY=3 */");
    out << QStringLiteral("enum { RT_REG_CR = 1, RT_REG_SR, RT_REG_KEY };");
    out << QStringLiteral("uint32_t flash_ctl_rd(unsigned reg);");
    out << QStringLiteral("void flash_ctl_wr(unsigned reg, uint32_t v);");
    out << QStringLiteral("void flash_ctl_or(unsigned reg, uint32_t v);");
    out << QStringLiteral("void flash_ctl_and(unsigned reg, uint32_t v);");
    out << QStringLiteral("int flash_ctl_prog_word(uint32_t addr, uint32_t v);");
    if (dsb)
        out << QStringLiteral("void flash_ctl_dsb(void);");
    out << QStringLiteral("#define RT_RD(reg, id)     flash_ctl_rd(RT_REG_##id)");
    out << QStringLiteral("#define RT_WR(reg, id, v)  flash_ctl_wr(RT_REG_##id, (uint32_t)(v))");
    out << QStringLiteral("#define RT_OR(reg, id, v)  flash_ctl_or(RT_REG_##id, (v))");
    out << QStringLiteral("#define RT_AND(reg, id, v) flash_ctl_and(RT_REG_##id, (v))");
    out << QStringLiteral("#define RT_PROG_W(addr, v) flash_ctl_prog_word((addr), (v))");
    if (dsb)
        out << QStringLiteral("#define RT_DSB()           flash_ctl_dsb()");
    out << QStringLiteral("#else");
    out << QStringLiteral("#define RT_RD(reg, id)     (reg)");
    out << QStringLiteral("#define RT_WR(reg, id, v)  ((reg) = (v))");
    out << QStringLiteral("#define RT_OR(reg, id, v)  ((reg) |= (v))");
    out << QStringLiteral("#define RT_AND(reg, id, v) ((reg) &= (v))");
    out << QStringLiteral("#define RT_PROG_W(addr, v) (*(volatile uint32_t *)(uintptr_t)(addr) = (v))");
    if (dsb)
        out << QStringLiteral("#define RT_DSB()           __DSB()");
    out << QStringLiteral("#endif");
    out << QString();
}

// 位定义 + wait/unlock/lock（擦/写共用序列）。拆出本段是为守函数 ≤120 行
// 护栏（主函数只渲染头注释/include/几何 + 擦/写钩子）。
void appendSectorFlashPrelude(QStringList &out, const SectorFlashSpec &spec)
{
    const QString cr = QLatin1String(spec.cr);
    const QString sr = QLatin1String(spec.sr);
    out << QStringLiteral("#define RT_FLASH_BASE   0x08000000u");
    out << QStringLiteral("#define RT_SEG1_SIZE    %1").arg(QLatin1String(spec.seg1));
    out << QStringLiteral("#define RT_SEG2_SIZE    %1").arg(QLatin1String(spec.seg2));
    out << QStringLiteral("#define RT_SEG3_SIZE    %1").arg(QLatin1String(spec.seg3));
    out << QStringLiteral("#define RT_CR_PG       (1u << 0)");
    out << QStringLiteral("#define RT_CR_SER      (1u << 1)");
    out << QStringLiteral("#define RT_SN_MASK     %1   /* SN/SNB bit3..7（F7 bit3..6） */")
               .arg(QLatin1String(spec.snMask));
    out << QStringLiteral("#define RT_PSIZE_MASK  (0x3u << 8)");
    out << QStringLiteral("#define RT_PSIZE_WORD  (0x2u << 8)   /* 字编程（HAL FLASH_PSIZE_WORD / GD CTL_PSZ(2)） */");
    out << QStringLiteral("#define RT_CR_STRT     (1u << 16)");
    out << QStringLiteral("#define RT_CR_LOCK     (1u << 31)");
    out << QStringLiteral("#define RT_SR_EOP      (1u << 0)   /* F746 EOP/GD END */");
    out << QStringLiteral("#define RT_SR_ERRORS   (%1)").arg(QLatin1String(spec.errMask));
    out << QStringLiteral("#define RT_SR_BSY      (1u << 16)");
    out << QString();
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (RT_RD(%1, SR) & RT_SR_BSY)").arg(sr);
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t stat = RT_RD(%1, SR);").arg(sr);
    out << QStringLiteral("    RT_WR(%1, SR, stat & (RT_SR_EOP | RT_SR_ERRORS));   /* 写 1 清标志（HAL/GD 固件库同款） */").arg(sr);
    out << QStringLiteral("    if (stat & RT_SR_ERRORS)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (RT_RD(%1, SR) & RT_SR_BSY)").arg(sr);
    out << QStringLiteral("        ;");
    out << QStringLiteral("    if (RT_RD(%1, CR) & RT_CR_LOCK) {").arg(cr);
    out << QStringLiteral("        RT_WR(%1, KEY, 0x45670123u);").arg(QLatin1String(spec.key));
    out << QStringLiteral("        RT_WR(%1, KEY, 0xCDEF89ABu);").arg(QLatin1String(spec.key));
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_lock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    RT_OR(%1, CR, RT_CR_LOCK);").arg(cr);
    out << QStringLiteral("}");
    out << QString();
}

// 扇区几何（4×SEG1 + 1×SEG2 + 余 SEG3）与 SN 编码。ST 直映；GD32F4 bank1
// 非直映，按头文件 CTL_SECTOR_NUMBER_* 常量重映射（12..23→SN16..27、
// 24..27→SN12..15）。deviceHeader 由主函数注入（本段不涉及）。
void appendSectorFlashGeometry(QStringList &out, const SectorFlashSpec &spec)
{
    out << QStringLiteral("/* 扇区几何：4×SEG1 + 1×SEG2 + 余 SEG3；返回扇区起始地址与大小 */");
    out << QStringLiteral("static int rt_sector_of(uint32_t addr, uint32_t *start, uint32_t *size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (addr < RT_FLASH_BASE)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    const uint32_t off = addr - RT_FLASH_BASE;");
    out << QStringLiteral("    const uint32_t s1 = 4u * RT_SEG1_SIZE;");
    out << QStringLiteral("    if (off < s1) {");
    out << QStringLiteral("        *start = RT_FLASH_BASE + (off / RT_SEG1_SIZE) * RT_SEG1_SIZE;");
    out << QStringLiteral("        *size = RT_SEG1_SIZE;");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (off < s1 + RT_SEG2_SIZE) {");
    out << QStringLiteral("        *start = RT_FLASH_BASE + s1;");
    out << QStringLiteral("        *size = RT_SEG2_SIZE;");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    const uint32_t rel = off - s1 - RT_SEG2_SIZE;");
    out << QStringLiteral("    *start = RT_FLASH_BASE + s1 + RT_SEG2_SIZE + (rel / RT_SEG3_SIZE) * RT_SEG3_SIZE;");
    out << QStringLiteral("    *size = RT_SEG3_SIZE;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    if (spec.gdSnRemap) {
        out << QStringLiteral("/* SN 编码：GD32F4 bank1 非直映（gd32f4xx_fmc.h CTL_SECTOR_NUMBER_*） */");
        out << QStringLiteral("static uint32_t rt_sector_sn(uint32_t start)");
        out << QStringLiteral("{");
        out << QStringLiteral("    const uint32_t off = start - RT_FLASH_BASE;");
        out << QStringLiteral("    const uint32_t s1 = 4u * RT_SEG1_SIZE;");
        out << QStringLiteral("    uint32_t sec;");
        out << QStringLiteral("    if (off < s1)");
        out << QStringLiteral("        sec = off / RT_SEG1_SIZE;");
        out << QStringLiteral("    else if (off < s1 + RT_SEG2_SIZE)");
        out << QStringLiteral("        sec = 4u;");
        out << QStringLiteral("    else");
        out << QStringLiteral("        sec = 5u + (off - s1 - RT_SEG2_SIZE) / RT_SEG3_SIZE;");
        out << QStringLiteral("    if (sec >= 24u)");
        out << QStringLiteral("        return sec - 12u;   /* 扇区 24..27 → SN 12..15 */");
        out << QStringLiteral("    if (sec >= 12u)");
        out << QStringLiteral("        return sec + 4u;    /* 扇区 12..23 → SN 16..27 */");
        out << QStringLiteral("    return sec;             /* bank0 0..11 直映 */");
        out << QStringLiteral("}");
    } else {
        out << QStringLiteral("/* SN 编码：ST 直映——SNB 位域值 = 扇区号（RM0033/RM0090/RM0385） */");
        out << QStringLiteral("static uint32_t rt_sector_sn(uint32_t start)");
        out << QStringLiteral("{");
        out << QStringLiteral("    const uint32_t off = start - RT_FLASH_BASE;");
        out << QStringLiteral("    const uint32_t s1 = 4u * RT_SEG1_SIZE;");
        out << QStringLiteral("    if (off < s1)");
        out << QStringLiteral("        return off / RT_SEG1_SIZE;");
        out << QStringLiteral("    if (off < s1 + RT_SEG2_SIZE)");
        out << QStringLiteral("        return 4u;");
        out << QStringLiteral("    return 5u + (off - s1 - RT_SEG2_SIZE) / RT_SEG3_SIZE;");
        out << QStringLiteral("}");
    }
    out << QString();
}

} // namespace

QString partitionFlashSectorSource(const QString &deviceHeader, const QString &variant)
{
    const SectorFlashSpec *spec = sectorFlashSpecFor(variant);
    if (!spec)
        return {};
    const QString cr = QLatin1String(spec->cr);
    const QString sr = QLatin1String(spec->sr);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_%1.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）").arg(variant);
    out << QStringLiteral(" * 扇区擦系内置 Flash 驱动（A44）：为 partition_store.c 的擦/写钩子供实现。");
    out << QStringLiteral(" * 擦除 = SN 扇区号 + SER + STRT；编程 = PSIZE 字宽 + PG + 32 位字写入。");
    out << QStringLiteral(" * 位掩码自带（与器件头/官方手册核值一致）；真编译不验证运行期扇区语义。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#if !defined(MCUPACK_HOST_SIM)");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#endif");
    // IAR --require_prototypes：强符号覆盖的擦/写钩子必须在同一 TU 有原型
    //（同 partition_flash_f1.c，partitions.h 是这两个原型的唯一声明来源）。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    // A54：寄存器角色 ID 双路宏（host 仿真路由控制器模型；MCU 分支直访展开）
    appendSectorCtlMacros(out, spec->dsb);
    // 扇区几何（RM0033/RM0090/RM0385/GD32F4xx 手册）：4×seg1 + 1×seg2 + 余 seg3。
    appendSectorFlashPrelude(out, *spec);
    appendSectorFlashGeometry(out, *spec);
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    /* 擦掉覆盖 [addr, addr+size) 的所有扇区（扇区起点向下取整） */");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    uint32_t cur = addr;");
    out << QStringLiteral("    while (cur <= last) {");
    out << QStringLiteral("        uint32_t start, secSize;");
    out << QStringLiteral("        if (rt_sector_of(cur, &start, &secSize) != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return -1;   /* flash 基址以下无扇区 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("        RT_WR(%1, CR, (RT_RD(%1, CR) & ~(RT_SN_MASK | RT_PSIZE_MASK))").arg(cr);
    out << QStringLiteral("            | RT_CR_SER | (rt_sector_sn(start) << 3) | RT_PSIZE_WORD);");
    out << QStringLiteral("        RT_OR(%1, CR, RT_CR_STRT);").arg(cr);
    if (spec->dsb)
        out << QStringLiteral("        RT_DSB();   /* F7 HAL：STRT 写后补 Data Synchronization Barrier */");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        RT_AND(%1, CR, ~(RT_CR_SER | RT_SN_MASK));").arg(cr);
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* 擦除失败不再假装成功 */");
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
    out << QStringLiteral("        return -1;   /* 扇区擦系只能 32 位字编程 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    RT_WR(%1, CR, (RT_RD(%1, CR) & ~RT_PSIZE_MASK) | RT_PSIZE_WORD);").arg(cr);
    out << QStringLiteral("    RT_OR(%1, CR, RT_CR_PG);").arg(cr);
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += 4u) {");
    out << QStringLiteral("        /* 尾部落单：高位补 0xFF——对已擦区域写 1 是无操作，安全 */");
    out << QStringLiteral("        uint32_t v = 0xFFFFFFFFu;");
    out << QStringLiteral("        for (uint32_t b = 0u; b < 4u; b++) {");
    out << QStringLiteral("            if (i + b < len) {");
    out << QStringLiteral("                v &= ~(0xFFu << (8u * b));");
    out << QStringLiteral("                v |= (uint32_t)data[i + b] << (8u * b);");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("        RT_PROG_W(addr + i, v);");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            RT_AND(%1, CR, ~RT_CR_PG);").arg(cr);
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* 写保护/校验错不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RT_AND(%1, CR, ~RT_CR_PG);").arg(cr);
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
