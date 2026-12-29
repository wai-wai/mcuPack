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

// A39/A40：F1 位布局兼容克隆家族（AIR32F103/MM32F103 与 F1 寄存器名及位布局
// 一致；CH32F103/F203 同位布局但寄存器成员改名 CTLR/STATR/ADDR；APM32F103
// 同布局改叫 CTRL2/STS/ADDR/KEY；GD32F303 无 RCC/FLASH 结构体、GD 宏式
// REG32 位带（FMC_CTL0 等，经 gd32f30x.h 无条件 libopt 引入 gd32f30x_fmc.h）；
// AT32F403 小写成员 ctrl/sts/addr/unlock）的分区 Flash 驱动——强符号覆盖
// partition_store.c 的 weak 擦/写钩子。位掩码自带（与各家族器件头核值一致：
// PG bit0/PER bit1/START bit6/LOCK bit7/BSY bit0/出错位 bit2、bit4，FPEC key
// 序列同 ST 0x45670123/0xCDEF89AB，AT32/APM32/GD32 手册一致）。页大小按各
// 官方手册：AIR32F103 2KB、MM32F103 1KB、CH32 128B、APM32/GD32/AT32 2KB——
// 真编译不验证运行期页语义。
namespace {

struct F1CloneRegs {
    const char *variant;
    const char *cr;   // 控制寄存器（可写）表达式
    const char *sr;   // 状态寄存器表达式
    const char *ar;   // 擦除地址寄存器表达式
    const char *key;  // 解锁 key 寄存器表达式
    const char *page; // 页大小（字节，字面量）
};

const F1CloneRegs *f1CloneRegsFor(const QString &variant)
{
    static const F1CloneRegs kRegs[] = {
        {"air32f103", "FLASH->CR",   "FLASH->SR",    "FLASH->AR",    "FLASH->KEYR",  "2048u"},
        {"mm32f103",  "FLASH->CR",   "FLASH->SR",    "FLASH->AR",    "FLASH->KEYR",  "1024u"},
        {"ch32f1",    "FLASH->CTLR", "FLASH->STATR", "FLASH->ADDR",  "FLASH->KEYR",  "128u"},
        {"apm32f1",   "FMC->CTRL2",  "FMC->STS",     "FMC->ADDR",    "FMC->KEY",     "2048u"},
        {"gd32f30x",  "FMC_CTL0",    "FMC_STAT0",    "FMC_ADDR0",    "FMC_KEY0",     "2048u"},
        {"at32f403",  "FLASH->ctrl", "FLASH->sts",   "FLASH->addr",  "FLASH->unlock","2048u"},
    };
    for (const F1CloneRegs &r : kRegs) {
        if (variant == QLatin1String(r.variant))
            return &r;
    }
    return nullptr;
}

} // namespace

QString partitionFlashF1CloneSource(const QString &deviceHeader, const QString &variant)
{
    const F1CloneRegs *spec = f1CloneRegsFor(variant);
    if (!spec)
        return {};
    const QString cr = QLatin1String(spec->cr);
    const QString sr = QLatin1String(spec->sr);
    const QString ar = QLatin1String(spec->ar);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_%1.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）").arg(variant);
    out << QStringLiteral(" * F1 位布局兼容克隆家族内置 Flash 驱动（A39/A40）：为 partition_store.c 的");
    out << QStringLiteral(" * 擦/写钩子供实现。位掩码自带（与器件头核值一致）；页大小按官方手册，");
    out << QStringLiteral(" * 真编译不验证运行期页语义。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // IAR --require_prototypes：强符号覆盖的擦/写钩子必须在同一 TU 有原型
    //（同 partition_flash_f1.c，partitions.h 是这两个原型的唯一声明来源）。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("#define RT_PAGE_SIZE  %1").arg(QLatin1String(spec->page));
    out << QString();
    out << QStringLiteral("#define RT_FLASH_CR_PG    (1u << 0)");
    out << QStringLiteral("#define RT_FLASH_CR_PER   (1u << 1)");
    out << QStringLiteral("#define RT_FLASH_CR_STRT  (1u << 6)");
    out << QStringLiteral("#define RT_FLASH_CR_LOCK  (1u << 7)");
    out << QStringLiteral("#define RT_FLASH_SR_BSY   (1u << 0)");
    out << QStringLiteral("#define RT_FLASH_SR_PGERR (1u << 2)      /* 编程/校验错误：F1 PGERR/APM32 PEF/GD32 PGERR/AT32 prgmerr */");
    out << QStringLiteral("#define RT_FLASH_SR_WRPRTERR (1u << 4) /* 写保护错误：F1 WRPRTERR/APM32 WPEF/GD32 WPERR/AT32 epperr */");
    out << QString();
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (%1 & RT_FLASH_SR_BSY)").arg(sr);
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t stat = %1;").arg(sr);
    out << QStringLiteral("    if (stat & (RT_FLASH_SR_PGERR | RT_FLASH_SR_WRPRTERR)) {");
    out << QStringLiteral("        %1 = stat & (RT_FLASH_SR_PGERR | RT_FLASH_SR_WRPRTERR);").arg(sr);
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (%1 & RT_FLASH_SR_BSY)").arg(sr);
    out << QStringLiteral("        ;");
    out << QStringLiteral("    if (%1 & RT_FLASH_CR_LOCK) {").arg(cr);
    out << QStringLiteral("        %1 = 0x45670123u;").arg(QLatin1String(spec->key));
    out << QStringLiteral("        %1 = 0xCDEF89ABu;").arg(QLatin1String(spec->key));
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_lock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    %1 |= RT_FLASH_CR_LOCK;").arg(cr);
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
    out << QStringLiteral("        %1 |= RT_FLASH_CR_PER;").arg(cr);
    out << QStringLiteral("        %1 = page;").arg(ar);
    out << QStringLiteral("        %1 |= RT_FLASH_CR_STRT;").arg(cr);
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        %1 &= ~RT_FLASH_CR_PER;").arg(cr);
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
    out << QStringLiteral("    if (addr & 1u)");
    out << QStringLiteral("        return -1;   /* 只能半字编程 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    %1 |= RT_FLASH_CR_PG;").arg(cr);
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += 2u) {");
    out << QStringLiteral("        /* 尾部落单：高字节补 0xFF——对已擦区域写 1 是无操作，安全 */");
    out << QStringLiteral("        const uint16_t half = (uint16_t)data[i]");
    out << QStringLiteral("            | (uint16_t)((i + 1u < len) ? data[i + 1u] : 0xFFu) << 8;");
    out << QStringLiteral("        *(volatile uint16_t *)(uintptr_t)(addr + i) = half;");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            %1 &= ~RT_FLASH_CR_PG;").arg(cr);
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* 写保护/校验错不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    %1 &= ~RT_FLASH_CR_PG;").arg(cr);
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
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
QString partitionFlashPy32Source(const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_py32.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * PY32F0xx 内置 Flash 驱动（A40）：为 partition_store.c 的擦/写钩子供实现。");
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
