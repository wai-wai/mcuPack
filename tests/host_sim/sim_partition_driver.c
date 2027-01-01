/* A52：F1 生成驱动运行期离线仿真（tests/host_sim -PartitionDrv）。
 *
 * A50/A51 的 -Partition 用模拟擦写钩子替代驱动；生成的驱动代码自身的寄存器
 * 序列（解锁顺序、页循环、锁恢复、错误位传播）从未在可执行层面跑过。A52 给
 * 生成驱动加 RT_* 寄存器访问双路宏：MCU 直访外设；host（MCUPACK_HOST_SIM）
 * 经本文件提供的 flash_ctl_* 控制器模型访问——模型在校验访存副作用里执行：
 *   - KEYR 解锁序列（0x45670123 → 0xCDEF89AB）：错序/错值不解锁；
 *     已解锁再写 KEYR 记为协议违例（真机为总线错误）。
 *   - 锁定时忽略 CR/AR 写并计数（真机：LOCK 时写 CR 无效）。
 *   - CR.STRT 触发页擦：要求 PER 置位且 PG 清零、AR 页对齐且在 Flash 内；
 *     写保护窗内返回 WRPRTERR 不擦；BSY 自旋模型（置 2，SR 读两次后清）。
 *   - 半字编程经 flash_ctl_prog_hword：须已解锁且 CR.PG 置位；
 *     「只能 1→0」（对非 0xFF 位写 1 → PGERR）；写保护窗内 WRPRTERR。
 * 被测代码 = 生成工程原样编译的 src/partition_store.c + src/partition_flash_f1.c，
 * 模拟 Flash = VirtualAlloc 固定 0x08000000 起 1MB（store 直读记录走真实地址）。
 *
 * 场景（D = driver）：
 *   D1 页循环取整：擦 (BASE+2048+100, 32) → 恰擦第 1 页 [BASE+2048, BASE+4096)
 *   D2 半字编程 + 尾落单补 0xFF：7 字节 → 4 个半字，内存逐字节核对
 *   D3 对非擦除区编程（0→1）→ PGERR → save 语义返回 -1 且内存不变、锁恢复
 *   D4 写保护窗：擦除 WRPRTERR 返回 -1、零页被擦、锁恢复；解除后可擦
 *   D5 解锁序列：每次驱动调用恰好一对 KEY，错序不解锁、锁定写零计数
 *   D6 store + 真实驱动端到端：三次 save → 页擦位图精确匹配双槽轮换，
 *      且第三次 save 后旧槽（slot1）记录完好无损（页擦不伤邻页）
 *
 * 退出码：0 通过；2 断言失败；4 环境/布局不满足（VirtualAlloc 失败等）。
 * 与 ARM 无关的纯 C，MSVC /W3 编译（见 run-sim.ps1）。
 */
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <windows.h>

#include "partitions.h"
#include "stm32f10x.h"

#ifndef MCUPACK_RT_BASE
#error "sim_partition_driver.c needs a generated partitions.h with a PARAM partition"
#endif
#ifndef MCUPACK_REGION_APP_BASE
#error "sim_partition_driver.c expects BOOT/APP/PARAM partition names"
#endif

#define SIM_FLASH_BASE  0x08000000u
#define SIM_FLASH_SIZE  0x00100000u

/* 页大小与生成驱动同条件（命令行 /DSTM32F10X_HD → 2KB 页） */
#if defined(STM32F10X_HD) || defined(STM32F10X_XL) || defined(STM32F10X_CL)
#define SIM_PAGE  2048u
#else
#define SIM_PAGE  1024u
#endif

#define SIM_PARAM_LO  ((uint32_t)MCUPACK_RT_BASE)
#define SIM_PARAM_HI  (SIM_PARAM_LO + 2u * (uint32_t)MCUPACK_RT_SLOT_SIZE)

FLASH_TypeDef sim_flash;   /* 桩头要求定义；驱动经 flash_ctl_* 走模型，本存储不再直访 */

/* ---- 控制器模型状态 ---- */
static uint32_t g_regCR, g_regSR, g_regAR;
static int g_unlocked;
static int g_keyPhase;                 /* 0 等 key1 / 1 等 key2 */
static unsigned g_keyWrites;           /* KEYR 写次数（应为 2×调用次数） */
static unsigned g_keyErrors;           /* 错值/错序 */
static unsigned g_keyWhileUnlocked;    /* 已解锁又写 KEYR（协议违例） */
static unsigned g_lockedWrites;        /* 锁定时对 CR/AR 的写（真机无效，驱动不该发生） */
static unsigned g_protoErrors;         /* 访问未知寄存器（模型自身健全性） */
static unsigned g_busySpins;           /* STRT 后 SR 返回 BSY 的次数 */
static unsigned g_pgErrs, g_wrprtErrs;
static unsigned g_halfwordWrites;
static unsigned g_erasedCount[2];      /* 双槽两页各被擦次数（页索引 = (addr-BASE)/SIM_PAGE） */
static uint32_t g_protLo, g_protHi;    /* 写保护窗（0=未启用） */

static int g_fails;

#define CHECK(cond, msg)                                                              \
    do {                                                                              \
        if (!(cond)) {                                                                \
            fprintf(stderr, "SIM-PART-DRV FAIL %s (line %d)\n", msg, __LINE__);       \
            g_fails++;                                                                \
        }                                                                             \
    } while (0)

/* switch_to 的合法名来自分区表：生成工程是 BOOT/APP/PARAM 三分区布局。 */
const mcupack_partition_table_t mcupack_partition_table = {
    MCUPACK_PARTITION_MAGIC,
    MCUPACK_PARTITION_VERSION,
    3u,
    {
        { MCUPACK_PARTITION_MAGIC, "BOOT", MCUPACK_PARTITION_KIND_BOOT,
          MCUPACK_REGION_BOOT_BASE, MCUPACK_REGION_BOOT_SIZE },
        { MCUPACK_PARTITION_MAGIC, "APP", MCUPACK_PARTITION_KIND_APP,
          MCUPACK_REGION_APP_BASE, MCUPACK_REGION_APP_SIZE },
        { MCUPACK_PARTITION_MAGIC, "PARAM", MCUPACK_PARTITION_KIND_PARAM,
          MCUPACK_REGION_PARAM_BASE, MCUPACK_REGION_PARAM_SIZE },
    }
};

static void sim_ctl_reset(void)
{
    /* 全片 0xA5 哨兵，参数区双槽窗口 0xFF（空白已擦） */
    memset((void *)(uintptr_t)SIM_FLASH_BASE, 0xA5, (size_t)SIM_FLASH_SIZE);
    memset((void *)(uintptr_t)SIM_PARAM_LO, 0xFF, (size_t)(SIM_PARAM_HI - SIM_PARAM_LO));
    g_regCR = 0u;   /* 真机复位态：LOCK 置位 */
    g_regCR = 1u << 7;
    g_regSR = 0u;
    g_regAR = 0u;
    g_unlocked = 0;
    g_keyPhase = 0;
    g_keyWrites = 0u;
    g_keyErrors = 0u;
    g_keyWhileUnlocked = 0u;
    g_lockedWrites = 0u;
    g_protoErrors = 0u;
    g_busySpins = 0u;
    g_pgErrs = 0u;
    g_wrprtErrs = 0u;
    g_halfwordWrites = 0u;
    memset(g_erasedCount, 0, sizeof(g_erasedCount));
    g_protLo = g_protHi = 0u;
}

static void sim_expect_lock_restored(const char *tag)
{
    CHECK((g_regCR & (1u << 7)) != 0u, tag);   /* rt_lock 后 CR.LOCK 必须置位 */
    CHECK(g_unlocked == 0, tag);
}

static void sim_expect_clean(const char *tag)
{
    CHECK(g_lockedWrites == 0u, tag);          /* 驱动从不该在锁定时写 CR/AR */
    CHECK(g_keyWhileUnlocked == 0u, tag);
    CHECK(g_protoErrors == 0u, tag);
}

/* ---- flash_ctl_* 控制器模型（生成驱动 host 分支的 extern 原型） ---- */
uint32_t flash_ctl_rd(volatile uint32_t *reg)
{
    if (reg == &sim_flash.SR) {
        if (g_busySpins > 0u) {
            --g_busySpins;
            if (g_busySpins > 0u)
                return g_regSR | (1u << 0);    /* BSY 仍忙 */
        }
        return g_regSR;
    }
    if (reg == &sim_flash.CR)
        return g_regCR;
    g_protoErrors++;
    return 0u;
}

static void sim_do_erase(void)
{
    const uint32_t page = g_regAR;
    if (!(g_regCR & (1u << 1)) || (g_regCR & (1u << 0))) {   /* 须 PER 置位且 PG 清零 */
        g_regSR |= (1u << 2);                                /* PGERR */
        g_pgErrs++;
        g_busySpins = 2u;
        return;
    }
    if ((page % SIM_PAGE) != 0u || page < SIM_FLASH_BASE
        || page >= SIM_FLASH_BASE + SIM_FLASH_SIZE) {
        g_regSR |= (1u << 2);                                /* PGERR */
        g_pgErrs++;
        g_busySpins = 2u;
        return;
    }
    if (g_protHi != 0u && page >= g_protLo && page < g_protHi) {
        g_regSR |= (1u << 4);                                /* WRPRTERR，不擦 */
        g_wrprtErrs++;
        g_busySpins = 2u;
        return;
    }
    memset((void *)(uintptr_t)page, 0xFF, (size_t)SIM_PAGE);
    if (page >= SIM_PARAM_LO && page < SIM_PARAM_HI
        && (page - SIM_PARAM_LO) / SIM_PAGE < 2u)
        g_erasedCount[(page - SIM_PARAM_LO) / SIM_PAGE]++;
    g_regCR &= ~(1u << 6);   /* RM0008：F1 STRT 操作完成由硬件清零 */
    g_busySpins = 2u;
}

void flash_ctl_wr(volatile uint32_t *reg, uint32_t v)
{
    if (reg == &sim_flash.KEYR) {
        g_keyWrites++;
        if (g_unlocked) {
            g_keyWhileUnlocked++;   /* 真机：总线错误 */
            return;
        }
        if (g_keyPhase == 0) {
            if (v == 0x45670123u)
                g_keyPhase = 1;
            else {
                g_keyErrors++;
                g_keyPhase = 0;
            }
        } else {
            if (v == 0xCDEF89ABu) {
                g_unlocked = 1;
                g_keyPhase = 0;
            } else {
                g_keyErrors++;
                g_keyPhase = 0;
            }
        }
        return;
    }
    if (reg == &sim_flash.SR) {
        g_regSR &= ~v;   /* F1 SR 错误位 rc_w1 */
        return;
    }
    if (reg == &sim_flash.CR || reg == &sim_flash.AR) {
        if (!g_unlocked) {
            g_lockedWrites++;   /* LOCK 时写 CR/AR 无效 */
            return;
        }
        if (reg == &sim_flash.CR) {
            g_regCR = v;
            if (v & (1u << 7))
                g_unlocked = 0;
        } else {
            g_regAR = v;
        }
        return;
    }
    g_protoErrors++;
}

void flash_ctl_or(volatile uint32_t *reg, uint32_t v)
{
    if (reg != &sim_flash.CR) {
        g_protoErrors++;
        return;
    }
    if (!g_unlocked) {
        g_lockedWrites++;
        return;
    }
    g_regCR |= v;
    if (v & (1u << 7))
        g_unlocked = 0;
    if (v & (1u << 6))   /* STRT */
        sim_do_erase();
}

void flash_ctl_and(volatile uint32_t *reg, uint32_t v)
{
    if (reg != &sim_flash.CR) {
        g_protoErrors++;
        return;
    }
    if (!g_unlocked) {
        g_lockedWrites++;
        return;
    }
    g_regCR &= v;
}

int flash_ctl_prog_hword(uint32_t addr, uint16_t v)
{
    if (!g_unlocked || !(g_regCR & (1u << 0)) || (g_regCR & (1u << 1))
        || (addr & 1u) != 0u || addr < SIM_FLASH_BASE
        || addr + 2u > SIM_FLASH_BASE + SIM_FLASH_SIZE) {
        g_regSR |= (1u << 2);   /* PGERR */
        g_pgErrs++;
        return -1;
    }
    if (g_protHi != 0u && addr >= g_protLo && addr < g_protHi) {
        g_regSR |= (1u << 4);   /* WRPRTERR */
        g_wrprtErrs++;
        return -1;
    }
    const uint16_t cur = *(volatile uint16_t *)(uintptr_t)addr;
    if ((uint16_t)(cur & v) != v) {   /* Flash 只能 1→0 */
        g_regSR |= (1u << 2);   /* PGERR */
        g_pgErrs++;
        return -1;
    }
    *(volatile uint16_t *)(uintptr_t)addr = v;
    g_halfwordWrites++;
    return 0;
}

/* ---- 场景 ---- */
static void d1_page_rounding(void)
{
    sim_ctl_reset();
    const int rc = mcupack_partition_flash_erase(SIM_PARAM_LO + SIM_PAGE + 100u, 32u);
    CHECK(rc == 0, "D1 erase across one page must succeed");
    CHECK(g_erasedCount[0] == 0u, "D1 page0 must be untouched");
    CHECK(g_erasedCount[1] == 1u, "D1 exactly page1 erased once");
    CHECK(g_keyWrites == 2u, "D1 unlock key pair written once");
    CHECK(g_regCR == (1u << 7), "D1 CR restored to LOCK-only");
    sim_expect_lock_restored("D1");
    sim_expect_clean("D1");
}

static void d2_program_tail(void)
{
    sim_ctl_reset();
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, SIM_PAGE) == 0, "D2 erase slot page");
    const uint8_t data[7] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77 };
    CHECK(mcupack_partition_flash_program(SIM_PARAM_LO + 8u, data, 7u) == 0,
          "D2 7-byte program with odd tail must succeed");
    const uint8_t *mem = (const uint8_t *)(uintptr_t)SIM_PARAM_LO;
    CHECK(mem[8] == 0x11 && mem[9] == 0x22 && mem[10] == 0x33 && mem[11] == 0x44
          && mem[12] == 0x55 && mem[13] == 0x66 && mem[14] == 0x77 && mem[15] == 0xFF,
          "D2 memory bytes incl 0xFF pad high byte must match");
    CHECK(g_halfwordWrites == 4u, "D2 exactly 4 halfword writes");
    CHECK(g_pgErrs == 0u && g_wrprtErrs == 0u, "D2 no controller errors");
    CHECK(g_regCR == (1u << 7), "D2 CR restored to LOCK-only (PG cleared)");
    sim_expect_lock_restored("D2");
    sim_expect_clean("D2");
}

static void d3_program_onto_non_erased(void)
{
    sim_ctl_reset();
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, SIM_PAGE) == 0, "D3 erase first");
    const uint8_t first[2] = { 0xA5, 0x5A };
    CHECK(mcupack_partition_flash_program(SIM_PARAM_LO, first, 2u) == 0, "D3 first program ok");
    const unsigned errsBefore = g_pgErrs;
    /* 对 0xA5 写 0xFF 需要 0→1：真机 PGERR，驱动必须返回 -1 且不假装成功 */
    const uint8_t bad[2] = { 0xFF, 0xFF };
    CHECK(mcupack_partition_flash_program(SIM_PARAM_LO, bad, 2u) == -1,
          "D3 0->1 program must fail with -1");
    CHECK(g_pgErrs == errsBefore + 1u, "D3 controller raised PGERR");
    const uint8_t *mem = (const uint8_t *)(uintptr_t)SIM_PARAM_LO;
    CHECK(mem[0] == 0xA5 && mem[1] == 0x5A, "D3 memory unchanged after failed program");
    sim_expect_lock_restored("D3");
    sim_expect_clean("D3");
}

static void d4_write_protect(void)
{
    sim_ctl_reset();
    g_protLo = SIM_PARAM_LO;
    g_protHi = SIM_PARAM_LO + SIM_PAGE;
    const unsigned wrprtBefore = g_wrprtErrs;
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, SIM_PAGE) == -1,
          "D4 erase inside write-protect window must fail");
    CHECK(g_wrprtErrs == wrprtBefore + 1u, "D4 controller raised WRPRTERR");
    CHECK(g_erasedCount[0] == 0u, "D4 no page erased while protected");
    sim_expect_lock_restored("D4");
    sim_expect_clean("D4");
    /* 解除写保护后恢复（真机：选项字节解除后可再擦） */
    g_protLo = g_protHi = 0u;
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, SIM_PAGE) == 0,
          "D4 erase succeeds after protection removed");
    CHECK(g_erasedCount[0] == 1u, "D4 page erased once");
    /* 写保护下编程同样被拒（WRPRTERR） */
    g_protLo = SIM_PARAM_LO + 16u;
    g_protHi = SIM_PARAM_LO + 32u;
    const uint8_t data[2] = { 0x12, 0x34 };
    CHECK(mcupack_partition_flash_program(SIM_PARAM_LO + 16u, data, 2u) == -1,
          "D4 program inside write-protect window must fail");
    CHECK(g_erasedCount[0] == 1u, "D4 no new erase from failed program");
    sim_expect_lock_restored("D4");
    sim_expect_clean("D4");
}

static void d5_unlock_sequence(void)
{
    sim_ctl_reset();
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, SIM_PAGE) == 0, "D5 first erase");
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO + SIM_PAGE, SIM_PAGE) == 0,
          "D5 second erase");
    CHECK(g_keyWrites == 4u, "D5 exactly one key pair per driver call");
    CHECK(g_keyErrors == 0u, "D5 no wrong keys");
    CHECK(g_unlocked == 0, "D5 ends locked");
    /* 错序：手工造一次错 key —— 直接调模型（驱动不会这么写，这里验证模型能抓） */
    flash_ctl_wr(&sim_flash.KEYR, 0xCDEF89ABu);   /* 先给 key2：错序 */
    CHECK(g_keyErrors == 1u, "D5 out-of-order key must not unlock");
    CHECK(g_unlocked == 0, "D5 still locked after wrong sequence");
    CHECK(g_keyWhileUnlocked == 0u, "D5 no key write while unlocked");
    sim_expect_clean("D5");
}

static void d6_store_end_to_end(void)
{
    sim_ctl_reset();
    mcupack_rt_record_t rec;
    CHECK(mcupack_rt_load(&rec) == -1, "D6 empty flash must load -1");
    CHECK(mcupack_rt_save("APP") == 0, "D6 first save via real driver");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 1u && strcmp(rec.active, "APP") == 0,
          "D6 load back first record");
    CHECK(g_erasedCount[0] == 1u && g_erasedCount[1] == 0u,
          "D6 first save erases exactly slot0 page");
    CHECK(mcupack_rt_save("APP_B") == 0, "D6 second save");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 2u && strcmp(rec.active, "APP_B") == 0,
          "D6 load back second record");
    CHECK(g_erasedCount[0] == 1u && g_erasedCount[1] == 1u,
          "D6 second save erases exactly slot1 page");
    CHECK(mcupack_rt_save("APP_C") == 0, "D6 third save rotates to slot0");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 3u && strcmp(rec.active, "APP_C") == 0,
          "D6 load back third record");
    CHECK(g_erasedCount[0] == 2u && g_erasedCount[1] == 1u,
          "D6 third save erases slot0 page again");
    /* 页擦取整为整页：slot0 页再擦一次后，slot1（同页不同页）记录必须完好 */
    mcupack_rt_record_t old;
    memcpy(&old, (const void *)(uintptr_t)(SIM_PARAM_LO + (uint32_t)MCUPACK_RT_SLOT_SIZE),
           sizeof(old));
    CHECK(old.magic == MCUPACK_RT_MAGIC && old.seq == 2u && strcmp(old.active, "APP_B") == 0,
          "D6 slot1 record intact after slot0 page erase");
    sim_expect_clean("D6");
}

int main(void)
{
    void *p = VirtualAlloc((void *)(uintptr_t)SIM_FLASH_BASE, (size_t)SIM_FLASH_SIZE,
                           MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!p) {
        fprintf(stderr, "SIM-PART-DRV FAIL VirtualAlloc(0x%08X, 0x%X) err=%lu\n",
                (unsigned)SIM_FLASH_BASE, (unsigned)SIM_FLASH_SIZE,
                (unsigned long)GetLastError());
        return 4;
    }
    fprintf(stderr, "SIM-PART-DRV base=0x%08X slot=%u page=%u param=[0x%08X, 0x%08X)\n",
            (unsigned)SIM_FLASH_BASE, (unsigned)MCUPACK_RT_SLOT_SIZE, (unsigned)SIM_PAGE,
            (unsigned)SIM_PARAM_LO, (unsigned)SIM_PARAM_HI);

    d1_page_rounding();
    d2_program_tail();
    d3_program_onto_non_erased();
    d4_write_protect();
    d5_unlock_sequence();
    d6_store_end_to_end();

    if (g_fails != 0) {
        fprintf(stderr, "SIM-PART-DRV FAILED (%d check(s))\n", g_fails);
        return 2;
    }
    fprintf(stderr, "SIM-PART-DRV OK (D1-D6)\n");
    return 0;
}
