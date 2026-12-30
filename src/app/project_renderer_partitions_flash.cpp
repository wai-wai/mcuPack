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

// A39/A40/A43：F1 位布局兼容克隆家族（AIR32F103/MM32F103 与 F1 寄存器名及位布局
// 一致；CH32F103/F203 同位布局但寄存器成员改名 CTLR/STATR/ADDR；APM32F103
// 同布局改叫 CTRL2/STS/ADDR/KEY；GD32F303 无 RCC/FLASH 结构体、GD 宏式
// REG32 位带（FMC_CTL0 等，经 gd32f30x.h 无条件 libopt 引入 gd32f30x_fmc.h）；
// AT32F403 小写成员 ctrl/sts/addr/unlock；HK32F103A 与 F1 完全同构；
// N32G430 成员 CTRL/STS/ADD/KEY、位布局同 F1 但仅支持 32 位字编程）的分区
// Flash 驱动——强符号覆盖 partition_store.c 的 weak 擦/写钩子。位掩码自带
//（与各家族器件头核值一致：PG bit0/PER bit1/START bit6/LOCK bit7/BSY bit0/
// 出错位 bit2、bit4，FPEC key 序列同 ST 0x45670123/0xCDEF89AB，AT32/APM32/
// GD32 手册一致）。页大小按各官方手册/CMSIS FLM：AIR32F103 2KB、MM32F103
// 1KB、CH32 128B、APM32/GD32/AT32/HK32/N32 2KB——真编译不验证运行期页语义。
namespace {

struct F1CloneRegs {
    const char *variant;
    const char *cr;   // 控制寄存器（可写）表达式
    const char *sr;   // 状态寄存器表达式
    const char *ar;   // 擦除地址寄存器表达式
    const char *key;  // 解锁 key 寄存器表达式
    const char *page; // 页大小（字节，字面量）
    const char *pageAlt; // 非空时：满足该 #if 条件用 2048u 页，否则用 page
    bool wordProgram; // true：32 位字编程（N32G430），false：16 位半字
};

const F1CloneRegs *f1CloneRegsFor(const QString &variant)
{
    static const F1CloneRegs kRegs[] = {
        {"air32f103", "FLASH->CR",   "FLASH->SR",    "FLASH->AR",    "FLASH->KEYR",   "2048u", nullptr, false},
        {"mm32f103",  "FLASH->CR",   "FLASH->SR",    "FLASH->AR",    "FLASH->KEYR",   "1024u", nullptr, false},
        {"ch32f1",    "FLASH->CTLR", "FLASH->STATR", "FLASH->ADDR",  "FLASH->KEYR",   "128u",  nullptr, false},
        {"apm32f1",   "FMC->CTRL2",  "FMC->STS",     "FMC->ADDR",    "FMC->KEY",      "2048u", nullptr, false},
        {"gd32f30x",  "FMC_CTL0",    "FMC_STAT0",    "FMC_ADDR0",    "FMC_KEY0",      "2048u", nullptr, false},
        {"at32f403",  "FLASH->ctrl", "FLASH->sts",   "FLASH->addr",  "FLASH->unlock", "2048u", nullptr, false},
        {"hk32f103a", "FLASH->CR",   "FLASH->SR",    "FLASH->AR",    "FLASH->KEYR",   "2048u", nullptr, false},
        {"n32g430",   "FLASH->CTRL", "FLASH->STS",   "FLASH->ADD",   "FLASH->KEY",    "2048u", nullptr, true},
        // A42：GD32F10x/F1x0/E23x 宏式 FMC 寄存器（主头无条件 libopt 引入 fmc.h），
        // APM32E103 位域式 FMC_T（成员与 APM32F103 同名，页 1KB）；四家 F1 位布局、
        // FPEC key 同 ST、半字编程，页大小按 CMSIS FLM szPage=1024 实盘核值。
        {"gd32f10x",  "FMC_CTL0",    "FMC_STAT0",    "FMC_ADDR0",    "FMC_KEY0",      "1024u", nullptr, false},
        {"gd32f1x0",  "FMC_CTL",     "FMC_STAT",     "FMC_ADDR",     "FMC_KEY",       "1024u", nullptr, false},
        {"gd32e23",   "FMC_CTL",     "FMC_STAT",     "FMC_ADDR",     "FMC_KEY",       "1024u", nullptr, false},
        {"apm32e1",   "FMC->CTRL2",  "FMC->STS",     "FMC->ADDR",    "FMC->KEY",      "1024u", nullptr, false},
        // A43：STM32F0 与 F1 同寄存器名/位布局（PG bit0/PER bit1/STRT bit6/LOCK
        // bit7，SR BSY bit0/PGERR bit2/WRPRTERR bit4，FPEC key 同 ST，半字编程）；
        // 页大小按 ST HAL stm32f0xx_hal_flash_ex.h：小容量 1KB、F07x/F09x/F030xC 2KB。
        {"f0",        "FLASH->CR",   "FLASH->SR",    "FLASH->AR",    "FLASH->KEYR",
         "1024u",
         "defined(STM32F071xB) || defined(STM32F072xB) || defined(STM32F078xx) || "
         "defined(STM32F070xB) || defined(STM32F091xC) || defined(STM32F098xx) || "
         "defined(STM32F030xC)",
         false},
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
    out << (spec->pageAlt
                ? QStringLiteral("#if %1\r\n#define RT_PAGE_SIZE  2048u\r\n#else\r\n"
                                 "#define RT_PAGE_SIZE  %2\r\n#endif")
                      .arg(QLatin1String(spec->pageAlt), QLatin1String(spec->page))
                : QStringLiteral("#define RT_PAGE_SIZE  %1").arg(QLatin1String(spec->page)));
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
    const QString unit = spec->wordProgram ? QStringLiteral("4u") : QStringLiteral("2u");
    const QString type = spec->wordProgram ? QStringLiteral("uint32_t") : QStringLiteral("uint16_t");
    const QString allOnes = spec->wordProgram ? QStringLiteral("0xFFFFFFFFu") : QStringLiteral("0xFFFFu");
    out << QStringLiteral("    if (addr & %1)").arg(spec->wordProgram ? QStringLiteral("3u") : QStringLiteral("1u"));
    out << QStringLiteral("        return -1;   /* 只能 %1 编程 */")
        .arg(spec->wordProgram ? QStringLiteral("32 位字") : QStringLiteral("半字"));
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    %1 |= RT_FLASH_CR_PG;").arg(cr);
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += %1) {").arg(unit);
    out << QStringLiteral("        /* 尾部落单：高位补 0xFF——对已擦区域写 1 是无操作，安全 */");
    out << QStringLiteral("        %1 v = %2;").arg(type, allOnes);
    out << QStringLiteral("        for (uint32_t b = 0u; b < %1; b++) {").arg(unit);
    out << QStringLiteral("            if (i + b < len) {");
    out << QStringLiteral("                v &= ~((%1)0xFFu << (8u * b));").arg(type);
    out << QStringLiteral("                v |= (%1)data[i + b] << (8u * b);").arg(type);
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("        *(volatile %1 *)(uintptr_t)(addr + i) = v;").arg(type);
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

// A41：CW32F030（武汉芯源）内置分区 Flash 驱动（src/partition_flash_cw32f030.c）——
// 与 F1 模型完全不同：控制器宏 CW_FLASH（= M0P_FLASH，0x40022000），CR1/CR2/
// PAGELOCK 每次写入须在高 16 位带 KEY 0x5A5A；页 512B（128 页，官方
// cw32f030_flash.c 与 CMSIS FlashCW32F030.FLM szPage 均 512）；页擦 = CR1.MODE
// 0x02 + 向页内地址写 0x00 触发，页写 = CR1.MODE 0x01 + 逐字节写并等 BUSY 清
//（官方 FLASH_ErasePages / FLASH_WriteBytes 同款）；写前关 CR2 FETCH/CACHE；
// PAGELOCK 每 bit 管 8 页，操作时解锁全部页、结束恢复原锁位。ISR 错误位
// PGERR bit4 / WRPRTERR bit1 / PCERR bit0，ICR 写 0x00 清标志。真编译不验证
// 运行期页语义与擦写时序（R 类需硬件在环）。
QString partitionFlashCw32Source(const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_cw32f030.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * CW32F030 内置 Flash 驱动（A41）：为 partition_store.c 的擦/写钩子供实现。");
    out << QStringLiteral(" * 页 512B；CR1.MODE 页擦/页写 + 写地址触发，高 16 位 KEY 0x5A5A。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    // IAR --require_prototypes：强符号覆盖的擦/写钩子必须在同一 TU 有原型
    //（同 partition_flash_f1.c，partitions.h 是这两个原型的唯一声明来源）。
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("#define RT_PAGE_SIZE       512u");
    out << QStringLiteral("#define RT_KEY            0x5A5A0000u");
    out << QStringLiteral("#define RT_CR1_BUSY       (1u << 5)");
    out << QStringLiteral("#define RT_CR1_MODE_ERASE 0x02u");
    out << QStringLiteral("#define RT_CR1_MODE_WRITE 0x01u");
    out << QStringLiteral("#define RT_CR2_FETCH_CACHE 0x18u   /* FETCH bit3 + CACHE bit4 */");
    out << QStringLiteral("#define RT_ISR_ERRORS     ((1u << 4) | (1u << 1) | (1u << 0))");
    out << QString();
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (CW_FLASH->CR1 & RT_CR1_BUSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    if (CW_FLASH->ISR & RT_ISR_ERRORS) {");
    out << QStringLiteral("        CW_FLASH->ICR = 0x00u;   /* 写 0 清全部中断/错误标志 */");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_begin(uint32_t mode, uint32_t *cr1bak, uint32_t *cr2bak)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (CW_FLASH->CR1 & RT_CR1_BUSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    CW_FLASH->ICR = 0x00u;");
    out << QStringLiteral("    *cr2bak = CW_FLASH->CR2;");
    out << QStringLiteral("    *cr1bak = CW_FLASH->CR1;");
    out << QStringLiteral("    CW_FLASH->CR2 = RT_KEY | (*cr2bak & ~RT_CR2_FETCH_CACHE);");
    out << QStringLiteral("    CW_FLASH->CR1 = RT_KEY | (*cr1bak & ~3u) | mode;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_end(uint32_t cr1bak, uint32_t cr2bak)");
    out << QStringLiteral("{");
    out << QStringLiteral("    CW_FLASH->CR1 = RT_KEY | (cr1bak & ~3u);");
    out << QStringLiteral("    CW_FLASH->CR2 = RT_KEY | cr2bak;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    const uint32_t lock = CW_FLASH->PAGELOCK;");
    out << QStringLiteral("    CW_FLASH->PAGELOCK = RT_KEY | 0xFFFFu;   /* 解锁全部 128 页 */");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    for (uint32_t page = addr - (addr % RT_PAGE_SIZE); page <= last;");
    out << QStringLiteral("         page += RT_PAGE_SIZE) {");
    out << QStringLiteral("        uint32_t cr1, cr2;");
    out << QStringLiteral("        rt_begin(RT_CR1_MODE_ERASE, &cr1, &cr2);");
    out << QStringLiteral("        *(volatile uint8_t *)(uintptr_t)page = 0x00u;   /* 写 0x00 触发页擦 */");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        rt_end(cr1, cr2);");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            CW_FLASH->PAGELOCK = RT_KEY | (lock & 0xFFFFu);");
    out << QStringLiteral("            return rc;   /* 擦除失败不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CW_FLASH->PAGELOCK = RT_KEY | (lock & 0xFFFFu);");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (len == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    const uint32_t lock = CW_FLASH->PAGELOCK;");
    out << QStringLiteral("    CW_FLASH->PAGELOCK = RT_KEY | 0xFFFFu;");
    out << QStringLiteral("    uint32_t off = 0u;");
    out << QStringLiteral("    while (off < len) {");
    out << QStringLiteral("        /* 官方 FLASH_WriteBytes 单次限一页内（1..512B），按页边界切块 */");
    out << QStringLiteral("        const uint32_t cur = addr + off;");
    out << QStringLiteral("        uint32_t chunk = RT_PAGE_SIZE - (cur % RT_PAGE_SIZE);");
    out << QStringLiteral("        if (chunk > len - off)");
    out << QStringLiteral("            chunk = len - off;");
    out << QStringLiteral("        uint32_t cr1, cr2;");
    out << QStringLiteral("        rt_begin(RT_CR1_MODE_WRITE, &cr1, &cr2);");
    out << QStringLiteral("        for (uint32_t i = 0u; i < chunk; i++) {");
    out << QStringLiteral("            *(volatile uint8_t *)(uintptr_t)(cur + i) = data[off + i];");
    out << QStringLiteral("            const int rc = rt_wait_done();");
    out << QStringLiteral("            if (rc != 0) {");
    out << QStringLiteral("                rt_end(cr1, cr2);");
    out << QStringLiteral("                CW_FLASH->PAGELOCK = RT_KEY | (lock & 0xFFFFu);");
    out << QStringLiteral("                return rc;   /* 写保护/校验错不再假装成功 */");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("        rt_end(cr1, cr2);");
    out << QStringLiteral("        off += chunk;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CW_FLASH->PAGELOCK = RT_KEY | (lock & 0xFFFFu);");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// A43：STM32G0/C0（ST M0+）分区 Flash 驱动（src/partition_flash_g0.c / c0.c）——
// 与 F1/F0 不同：无 AR 地址寄存器，页擦用 CR.PNB bit3..7 指定页号（2KB 页，
// 单 bank / 0x08000000 起）+ PER bit1 + STRT bit16；SR.BSY1 bit16、EOP bit0，
// 错误位 PROGERR bit3 / WRPERR bit4 / PGAERR bit5 / SIZERR bit6 / PGSERR bit7 /
// MISERR bit8 / FASTERR bit9 / OPTVERR bit15（rc_w1 清）；CR.LOCK bit31、
// FPEC key 0x45670123/0xCDEF89AB。编程为 64 位双字（两次 32 位写 + __ISB()
// 屏障，ST HAL FLASH_Program_DoubleWord 同款），尾端补 0xFF。真编译不验证
// 运行期页语义与双字时序（R 类需硬件在环）。
QString partitionFlashStm32g0Source(const QString &deviceHeader, const QString &variant)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_%1.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）").arg(variant);
    out << QStringLiteral(" * STM32%1 内置 Flash 驱动（A43）：为 partition_store.c 的擦/写钩子供实现。")
               .arg(variant == QLatin1String("c0") ? QStringLiteral("C0") : QStringLiteral("G0"));
    out << QStringLiteral(" * 2KB 页、CR.PNB 页号 + PER/STRT bit16、SR.BSY1 bit16，64 位双字编程。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("#define RT_PAGE_SIZE   2048u");
    out << QStringLiteral("#define RT_FLASH_BASE  0x08000000u   /* Bank1 起始；单 bank 器件 */");
    out << QStringLiteral("#define RT_SR_EOP      (1u << 0)");
    out << QStringLiteral("#define RT_SR_PROGERR  (1u << 3)");
    out << QStringLiteral("#define RT_SR_WRPERR   (1u << 4)");
    out << QStringLiteral("#define RT_SR_PGAERR   (1u << 5)");
    out << QStringLiteral("#define RT_SR_SIZERR   (1u << 6)");
    out << QStringLiteral("#define RT_SR_PGSERR   (1u << 7)");
    out << QStringLiteral("#define RT_SR_MISERR   (1u << 8)");
    out << QStringLiteral("#define RT_SR_FASTERR  (1u << 9)");
    out << QStringLiteral("#define RT_SR_OPTVERR  (1u << 15)");
    out << QStringLiteral("#define RT_SR_BSY1     (1u << 16)");
    out << QStringLiteral("#define RT_SR_ERRORS   ((1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7) | (1u << 8) | (1u << 9) | (1u << 15))");
    out << QStringLiteral("#define RT_CR_PG       (1u << 0)");
    out << QStringLiteral("#define RT_CR_PER      (1u << 1)");
    out << QStringLiteral("#define RT_CR_PNB      (0x1Fu << 3)");
    out << QStringLiteral("#define RT_CR_STRT     (1u << 16)");
    out << QStringLiteral("#define RT_CR_LOCK     (1u << 31)");
    out << QString();
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_SR_BSY1)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t sr = FLASH->SR;");
    out << QStringLiteral("    FLASH->SR = sr & (RT_SR_EOP | RT_SR_ERRORS);   /* rc_w1 清标志 */");
    out << QStringLiteral("    if (sr & RT_SR_ERRORS)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_SR_BSY1)");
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
    out << QStringLiteral("    if (addr < RT_FLASH_BASE)");
    out << QStringLiteral("        return -1;   /* 仅 Bank1 页号编码 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    for (uint32_t page = addr - (addr % RT_PAGE_SIZE); page <= last;");
    out << QStringLiteral("         page += RT_PAGE_SIZE) {");
    out << QStringLiteral("        const uint32_t pn = (page - RT_FLASH_BASE) / RT_PAGE_SIZE;");
    out << QStringLiteral("        FLASH->CR = (FLASH->CR & ~RT_CR_PNB) | (pn << 3) | RT_CR_PER | RT_CR_STRT;");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        FLASH->CR &= ~RT_CR_PER;");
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
    out << QStringLiteral("    if (addr & 7u)");
    out << QStringLiteral("        return -1;   /* 64 位双字编程，须 8 字节对齐 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    FLASH->CR |= RT_CR_PG;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += 8u) {");
    out << QStringLiteral("        /* 尾部落单：高位补 0xFF——对已擦区域写 1 是无操作，安全 */");
    out << QStringLiteral("        uint64_t v = 0xFFFFFFFFFFFFFFFFULL;");
    out << QStringLiteral("        for (uint32_t b = 0u; b < 8u; b++) {");
    out << QStringLiteral("            if (i + b < len) {");
    out << QStringLiteral("                v &= ~((uint64_t)0xFFu << (8u * b));");
    out << QStringLiteral("                v |= (uint64_t)data[i + b] << (8u * b);");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("        *(volatile uint32_t *)(uintptr_t)(addr + i) = (uint32_t)v;");
    out << QStringLiteral("        __ISB();   /* ST HAL FLASH_Program_DoubleWord：保证两次 32 位写有序 */");
    out << QStringLiteral("        *(volatile uint32_t *)(uintptr_t)(addr + i + 4u) = (uint32_t)(v >> 32);");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            FLASH->CR &= ~RT_CR_PG;");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* 写保护/校验错不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    FLASH->CR &= ~RT_CR_PG;");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

// A43：STM32L0（M0+）分区 Flash 驱动（src/partition_flash_l0.c）——
// 与 G0/C0 完全不同：双解锁 PEKEYR (0x89ABCDEF/0x02030405) + PRGKEYR
// (0x8C9DAEBF/0x13141516) 清 PECR.PELOCK bit0 / PRGLOCK bit1；128B 页；
// 页擦 = PECR.ERASE bit9 + PROG bit3 后置 0x00000000 到页首字（官方 HAL
// FLASH_PageErase 同款）；编程 = PECR.PROG 置位、FPRG bit10 清零，32 位字写
//（官方 HAL_FLASH_Program 同款）。SR.BSY bit0、EOP bit1（rc_w1）、错误位
// WRPERR bit8 / PGAERR bit9 / SIZERR bit10 / OPTVERR bit11 / RDERR bit13 /
// NOTZEROERR bit16 / FWWERR bit17。真编译不验证运行期页语义与擦写时序。
QString partitionFlashStm32l0Source(const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * partition_flash_l0.c —— 由 McuPack 生成，请勿手改（重新生成会覆盖）");
    out << QStringLiteral(" * STM32L0 内置 Flash 驱动（A43）：为 partition_store.c 的擦/写钩子供实现。");
    out << QStringLiteral(" * 128B 页、PECR.ERASE+PROG 写页首 0 触发页擦、双 KEY 解锁、32 位字编程。");
    out << QStringLiteral(" */");
    out << QStringLiteral("#include <stdint.h>");
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QStringLiteral("#include \"partitions.h\"");
    out << QString();
    out << QStringLiteral("#define RT_PAGE_SIZE   128u");
    out << QStringLiteral("#define RT_SR_BSY      (1u << 0)");
    out << QStringLiteral("#define RT_SR_EOP      (1u << 1)");
    out << QStringLiteral("#define RT_SR_ERRORS   ((1u << 8) | (1u << 9) | (1u << 10) | (1u << 11) | (1u << 13) | (1u << 16) | (1u << 17))");
    out << QStringLiteral("#define RT_PECR_PELOCK  (1u << 0)");
    out << QStringLiteral("#define RT_PECR_PRGLOCK (1u << 1)");
    out << QStringLiteral("#define RT_PECR_PROG    (1u << 3)");
    out << QStringLiteral("#define RT_PECR_ERASE   (1u << 9)");
    out << QStringLiteral("#define RT_PECR_FPRG    (1u << 10)");
    out << QString();
    out << QStringLiteral("static int rt_wait_done(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (FLASH->SR & RT_SR_BSY)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    const uint32_t sr = FLASH->SR;");
    out << QStringLiteral("    FLASH->SR = sr & (RT_SR_EOP | RT_SR_ERRORS);   /* rc_w1 清标志 */");
    out << QStringLiteral("    if (sr & RT_SR_ERRORS)");
    out << QStringLiteral("        return -1;");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_unlock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* ST HAL HAL_FLASH_Unlock：解锁序列关中断，避免 KEY 写入被打断 */");
    out << QStringLiteral("    const uint32_t primask = __get_PRIMASK();");
    out << QStringLiteral("    __disable_irq();");
    out << QStringLiteral("    if (FLASH->PECR & RT_PECR_PELOCK) {");
    out << QStringLiteral("        FLASH->PEKEYR = 0x89ABCDEFu;");
    out << QStringLiteral("        FLASH->PEKEYR = 0x02030405u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (FLASH->PECR & RT_PECR_PRGLOCK) {");
    out << QStringLiteral("        FLASH->PRGKEYR = 0x8C9DAEBFu;");
    out << QStringLiteral("        FLASH->PRGKEYR = 0x13141516u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    __set_PRIMASK(primask);");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("static void rt_lock(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    FLASH->PECR |= RT_PECR_PELOCK | RT_PECR_PRGLOCK;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (size == 0u)");
    out << QStringLiteral("        return 0;");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    const uint32_t last = addr + size - 1u;");
    out << QStringLiteral("    for (uint32_t page = addr - (addr % RT_PAGE_SIZE); page <= last;");
    out << QStringLiteral("         page += RT_PAGE_SIZE) {");
    out << QStringLiteral("        FLASH->PECR |= RT_PECR_ERASE | RT_PECR_PROG;");
    out << QStringLiteral("        *(volatile uint32_t *)(uintptr_t)page = 0x00000000u;   /* 写页首字触发页擦 */");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        FLASH->PECR &= ~(RT_PECR_ERASE | RT_PECR_PROG);");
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
    out << QStringLiteral("    if (addr & 3u)");
    out << QStringLiteral("        return -1;   /* L0 只能 32 位字编程 */");
    out << QStringLiteral("    rt_unlock();");
    out << QStringLiteral("    FLASH->PECR = (FLASH->PECR & ~RT_PECR_FPRG) | RT_PECR_PROG;");
    out << QStringLiteral("    for (uint32_t i = 0u; i < len; i += 4u) {");
    out << QStringLiteral("        /* 尾部落单：高位补 0xFF——对已擦区域写 1 是无操作，安全 */");
    out << QStringLiteral("        uint32_t v = 0xFFFFFFFFu;");
    out << QStringLiteral("        for (uint32_t b = 0u; b < 4u; b++) {");
    out << QStringLiteral("            if (i + b < len) {");
    out << QStringLiteral("                v &= ~(0xFFu << (8u * b));");
    out << QStringLiteral("                v |= (uint32_t)data[i + b] << (8u * b);");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("        *(volatile uint32_t *)(uintptr_t)(addr + i) = v;");
    out << QStringLiteral("        const int rc = rt_wait_done();");
    out << QStringLiteral("        if (rc != 0) {");
    out << QStringLiteral("            FLASH->PECR &= ~RT_PECR_PROG;");
    out << QStringLiteral("            rt_lock();");
    out << QStringLiteral("            return rc;   /* 写保护/校验错不再假装成功 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    FLASH->PECR &= ~RT_PECR_PROG;");
    out << QStringLiteral("    rt_lock();");
    out << QStringLiteral("    return 0;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::App::ProjectRenderer
