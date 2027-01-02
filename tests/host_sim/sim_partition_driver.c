/* A52/A53：F1 与 F1 位布局克隆家族生成驱动运行期离线仿真（-PartitionDrv）。
 *
 * A50/A51 的 -Partition 用模拟擦写钩子替代驱动；生成的驱动代码自身的寄存器
 * 序列（解锁顺序、页循环、锁恢复、错误位传播）从未在可执行层面跑过。A52 给
 * 生成驱动加 RT_* 寄存器访问双路宏，A53 升级为「寄存器角色 ID」路由：host
 * （MCUPACK_HOST_SIM）分支只展开角色 ID（RT_REG_CR=1 SR=2 AR=3 KEY=4），寄存
 * 器表达式不出现在 host 展开里——F1 与 13 个克隆家族变体（FLASH->CTLR /
 * FMC_CTL0 / FMC->CTRL2 / FLASH->ctrl 等寄存器名各异）共用本控制器模型：
 *   - KEY 解锁序列（0x45670123 → 0xCDEF89AB）：错序/错值不解锁；
 *     已解锁再写 KEY 记为协议违例（真机为总线错误）。
 *   - 锁定时忽略 CR/AR 写并计数（真机：LOCK 时写 CR 无效）。
 *   - CR.STRT 触发页擦：要求 PER 置位且 PG 清零、AR 页对齐且在 Flash 内；
 *     写保护窗内返回 WRPRTERR 不擦；BSY 自旋模型（置 2，SR 读两次后清）。
 *   - 半字/32 位字编程经 flash_ctl_prog_hword / flash_ctl_prog_word：
 *     须已解锁且 CR.PG 置位；「只能 1→0」（对非 0xFF 位写 1 → PGERR）；
 *     写保护窗内 WRPRTERR。
 * 被测代码 = 生成工程原样编译的 src/partition_store.c + src/partition_flash_<家族>.c，
 * 模拟 Flash = VirtualAlloc 固定 0x08000000 起 1MB（store 直读记录走真实地址）。
 *
 * 编译期参数（run-sim.ps1 传入，须与生成驱动一致）：
 *   SIM_PAGE        擦除页大小（F1 高密度 2048；克隆按家族 RT_PAGE_SIZE）
 *   SIM_PROG_UNIT   编程单元 2=半字 / 4=32 位字（N32G430）
 *
 * 场景（D = driver）：
 *   D1 页循环取整：擦 (BASE+page+100, 32) → 恰擦第 1 页
 *   D2 编程 + 尾落单补 0xFF：7 字节 → ceil(7/unit) 次写入，内存逐字节核对
 *   D3 对非擦除区编程（0→1）→ PGERR → save 语义返回 -1 且内存不变、锁恢复
 *   D4 写保护窗：擦除 WRPRTERR 返回 -1、零页被擦、锁恢复；解除后可擦
 *   D5 解锁序列：每次驱动调用恰好一对 KEY，错序不解锁、锁定写零计数
 *   D6 store + 真实驱动端到端：三次 save → 页擦位图精确匹配双槽轮换，
 *      且第三次 save 后旧槽记录完好无损（页擦不伤邻页）
 *
 * 退出码：0 通过；2 断言失败；4 环境/布局不满足（VirtualAlloc 失败等）。
 * 与器件无关的纯 C，MSVC /W3 编译（见 run-sim.ps1）。
 */
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <windows.h>

#include "partitions.h"

#ifndef MCUPACK_RT_BASE
#error "sim_partition_driver.c needs a generated partitions.h with a PARAM partition"
#endif
#ifndef MCUPACK_REGION_APP_BASE
#error "sim_partition_driver.c expects BOOT/APP/PARAM partition names"
#endif
#ifndef SIM_PAGE
#error "sim_partition_driver.c needs /DSIM_PAGE=<erase page bytes> (match driver RT_PAGE_SIZE)"
#endif
#ifndef SIM_PROG_UNIT
#error "sim_partition_driver.c needs /DSIM_PROG_UNIT=2|4 (match driver program unit)"
#endif
#if SIM_PROG_UNIT != 2 && SIM_PROG_UNIT != 4
#error "SIM_PROG_UNIT must be 2 (halfword) or 4 (word)"
#endif

#define SIM_FLASH_BASE  0x08000000u
#define SIM_FLASH_SIZE  0x00100000u
#define SIM_MAX_PAGES_PER_SLOT 8u

#define SIM_PARAM_LO  ((uint32_t)MCUPACK_RT_BASE)
#define SIM_PARAM_HI  (SIM_PARAM_LO + 2u * (uint32_t)MCUPACK_RT_SLOT_SIZE)

/* ---- 控制器模型状态 ---- */
/* 寄存器角色 ID：与生成驱动 host 分支 prelude 的枚举一致（CR=1 SR=2 AR=3 KEY=4） */
enum { RT_REG_CR = 1, RT_REG_SR, RT_REG_AR, RT_REG_KEY };

#define RT_CR_LOCK   (1u << 7)
#define RT_CR_PG     (1u << 0)
#define RT_CR_PER    (1u << 1)
#define RT_CR_STRT   (1u << 6)
#define RT_SR_BSY    (1u << 0)
#define RT_SR_PGERR  (1u << 2)
#define RT_SR_WRPRTERR (1u << 4)

static uint32_t g_regCR, g_regSR, g_regAR;
static int g_unlocked;
static int g_keyPhase;                 /* 0 等 key1 / 1 等 key2 */
static unsigned g_keyWrites;           /* KEY 写次数（应为 2×调用次数） */
static unsigned g_keyErrors;           /* 错值/错序 */
static unsigned g_keyWhileUnlocked;    /* 已解锁又写 KEY（协议违例） */
static unsigned g_lockedWrites;        /* 锁定时对 CR/AR 的写（真机无效，驱动不该发生） */
static unsigned g_protoErrors;         /* 访问未知寄存器/角色（模型自身健全性） */
static unsigned g_busySpins;           /* STRT 后 SR 返回 BSY 的次数 */
static unsigned g_pgErrs, g_wrprtErrs;
static unsigned g_progWrites;
static unsigned g_erasedCount[SIM_MAX_PAGES_PER_SLOT]; /* 双槽窗口各页被擦次数 */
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
    g_regCR = RT_CR_LOCK;   /* 真机复位态：LOCK 置位 */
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
    g_progWrites = 0u;
    memset(g_erasedCount, 0, sizeof(g_erasedCount));
    g_protLo = g_protHi = 0u;
}

static unsigned sim_pages_per_slot(void)
{
    return (unsigned)((uint32_t)MCUPACK_RT_SLOT_SIZE / (uint32_t)SIM_PAGE);
}

static void sim_expect_lock_restored(const char *tag)
{
    CHECK((g_regCR & RT_CR_LOCK) != 0u, tag);   /* rt_lock 后 CR.LOCK 必须置位 */
    CHECK(g_unlocked == 0, tag);
}

static void sim_expect_clean(const char *tag)
{
    CHECK(g_lockedWrites == 0u, tag);          /* 驱动从不该在锁定时写 CR/AR */
    CHECK(g_keyWhileUnlocked == 0u, tag);
    CHECK(g_protoErrors == 0u, tag);
}

/* ---- flash_ctl_* 控制器模型（生成驱动 host 分支的 extern 原型） ---- */
uint32_t flash_ctl_rd(unsigned reg)
{
    if (reg == RT_REG_SR) {
        if (g_busySpins > 0u) {
            --g_busySpins;
            if (g_busySpins > 0u)
                return g_regSR | RT_SR_BSY;    /* BSY 仍忙 */
        }
        return g_regSR;
    }
    if (reg == RT_REG_CR)
        return g_regCR;
    g_protoErrors++;
    return 0u;
}

static void sim_do_erase(void)
{
    const uint32_t page = g_regAR;
    if (!(g_regCR & RT_CR_PER) || (g_regCR & RT_CR_PG)) {   /* 须 PER 置位且 PG 清零 */
        g_regSR |= RT_SR_PGERR;
        g_pgErrs++;
        g_busySpins = 2u;
        return;
    }
    if ((page % (uint32_t)SIM_PAGE) != 0u || page < SIM_FLASH_BASE
        || page >= SIM_FLASH_BASE + SIM_FLASH_SIZE) {
        g_regSR |= RT_SR_PGERR;
        g_pgErrs++;
        g_busySpins = 2u;
        return;
    }
    if (g_protHi != 0u && page >= g_protLo && page < g_protHi) {
        g_regSR |= RT_SR_WRPRTERR;                /* WRPRTERR，不擦 */
        g_wrprtErrs++;
        g_busySpins = 2u;
        return;
    }
    memset((void *)(uintptr_t)page, 0xFF, (size_t)SIM_PAGE);
    if (page >= SIM_PARAM_LO && page < SIM_PARAM_HI) {
        const unsigned idx = (unsigned)((page - SIM_PARAM_LO) / (uint32_t)SIM_PAGE);
        if (idx < SIM_MAX_PAGES_PER_SLOT)
            g_erasedCount[idx]++;
    }
    g_regCR &= ~RT_CR_STRT;   /* F1 兼容 FPEC IP：STRT 操作完成由硬件清零 */
    g_busySpins = 2u;
}

void flash_ctl_wr(unsigned reg, uint32_t v)
{
    if (reg == RT_REG_KEY) {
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
    if (reg == RT_REG_SR) {
        g_regSR &= ~v;   /* F1 SR 错误位 rc_w1 */
        return;
    }
    if (reg == RT_REG_CR || reg == RT_REG_AR) {
        if (!g_unlocked) {
            g_lockedWrites++;   /* LOCK 时写 CR/AR 无效 */
            return;
        }
        if (reg == RT_REG_CR) {
            g_regCR = v;
            if (v & RT_CR_LOCK)
                g_unlocked = 0;
        } else {
            g_regAR = v;
        }
        return;
    }
    g_protoErrors++;
}

void flash_ctl_or(unsigned reg, uint32_t v)
{
    if (reg != RT_REG_CR) {
        g_protoErrors++;
        return;
    }
    if (!g_unlocked) {
        g_lockedWrites++;
        return;
    }
    g_regCR |= v;
    if (v & RT_CR_LOCK)
        g_unlocked = 0;
    if (v & RT_CR_STRT)   /* STRT */
        sim_do_erase();
}

void flash_ctl_and(unsigned reg, uint32_t v)
{
    if (reg != RT_REG_CR) {
        g_protoErrors++;
        return;
    }
    if (!g_unlocked) {
        g_lockedWrites++;
        return;
    }
    g_regCR &= v;
}

/* 编程公共校验：须已解锁且 PG 置位、PER 清零、地址对齐且在 Flash 内；
 * 写保护窗内 WRPRTERR；Flash 只能 1→0（对非 0xFF 位写 1 → PGERR）。 */
static int sim_do_prog(uint32_t addr, uint32_t width, uint32_t v)
{
    if (!g_unlocked || !(g_regCR & RT_CR_PG) || (g_regCR & RT_CR_PER)
        || (addr % width) != 0u || addr < SIM_FLASH_BASE
        || addr + width > SIM_FLASH_BASE + SIM_FLASH_SIZE) {
        g_regSR |= RT_SR_PGERR;
        g_pgErrs++;
        return -1;
    }
    if (g_protHi != 0u && addr >= g_protLo && addr < g_protHi) {
        g_regSR |= RT_SR_WRPRTERR;
        g_wrprtErrs++;
        return -1;
    }
    const uint32_t cur = *(volatile uint32_t *)(uintptr_t)addr;
    if ((cur & v) != v) {   /* Flash 只能 1→0 */
        g_regSR |= RT_SR_PGERR;
        g_pgErrs++;
        return -1;
    }
    if (width == 2u)
        *(volatile uint16_t *)(uintptr_t)addr = (uint16_t)v;
    else
        *(volatile uint32_t *)(uintptr_t)addr = v;
    g_progWrites++;
    return 0;
}

int flash_ctl_prog_hword(uint32_t addr, uint16_t v)
{
    return sim_do_prog(addr, 2u, v);
}

int flash_ctl_prog_word(uint32_t addr, uint32_t v)
{
    return sim_do_prog(addr, 4u, v);
}

/* ---- 场景 ---- */
static void d1_page_rounding(void)
{
    sim_ctl_reset();
    const int rc = mcupack_partition_flash_erase(SIM_PARAM_LO + SIM_PAGE + 100u, 32u);
    CHECK(rc == 0, "D1 erase across one page must succeed");
    for (unsigned i = 0; i < sim_pages_per_slot(); i++)
        CHECK(g_erasedCount[i] == (i == 1u ? 1u : 0u),
              "D1 exactly page1 erased once, others untouched");
    CHECK(g_keyWrites == 2u, "D1 unlock key pair written once");
    CHECK(g_regCR == RT_CR_LOCK, "D1 CR restored to LOCK-only");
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
    /* 半字 4 次 / 32 位字 2 次（SIM_PAGE 起的 7 字节含尾补） */
    CHECK(g_progWrites == (7u + SIM_PROG_UNIT - 1u) / SIM_PROG_UNIT,
          "D2 exact program-write count for the unit");
    CHECK(g_pgErrs == 0u && g_wrprtErrs == 0u, "D2 no controller errors");
    CHECK(g_regCR == RT_CR_LOCK, "D2 CR restored to LOCK-only (PG cleared)");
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
    flash_ctl_wr(RT_REG_KEY, 0xCDEF89ABu);   /* 先给 key2：错序 */
    CHECK(g_keyErrors == 1u, "D5 out-of-order key must not unlock");
    CHECK(g_unlocked == 0, "D5 still locked after wrong sequence");
    CHECK(g_keyWhileUnlocked == 0u, "D5 no key write while unlocked");
    sim_expect_clean("D5");
}

static void d6_store_end_to_end(void)
{
    sim_ctl_reset();
    const unsigned pages = sim_pages_per_slot();
    mcupack_rt_record_t rec;
    CHECK(mcupack_rt_load(&rec) == -1, "D6 empty flash must load -1");
    CHECK(mcupack_rt_save("APP") == 0, "D6 first save via real driver");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 1u && strcmp(rec.active, "APP") == 0,
          "D6 load back first record");
    for (unsigned i = 0; i < pages; i++)
        CHECK(g_erasedCount[i] == 1u, "D6 first save erases slot0 pages exactly once");
    for (unsigned i = pages; i < SIM_MAX_PAGES_PER_SLOT; i++)
        CHECK(g_erasedCount[i] == 0u, "D6 first save must not touch slot1 pages");
    CHECK(mcupack_rt_save("APP_B") == 0, "D6 second save");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 2u && strcmp(rec.active, "APP_B") == 0,
          "D6 load back second record");
    for (unsigned i = 0; i < pages; i++)
        CHECK(g_erasedCount[i] == 1u, "D6 slot0 untouched by second save");
    for (unsigned i = pages; i < 2u * pages; i++)
        CHECK(g_erasedCount[i] == 1u, "D6 second save erases slot1 pages exactly once");
    CHECK(mcupack_rt_save("APP_C") == 0, "D6 third save rotates to slot0");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 3u && strcmp(rec.active, "APP_C") == 0,
          "D6 load back third record");
    for (unsigned i = 0; i < pages; i++)
        CHECK(g_erasedCount[i] == 2u, "D6 third save erases slot0 pages again");
    for (unsigned i = pages; i < 2u * pages; i++)
        CHECK(g_erasedCount[i] == 1u, "D6 slot1 not re-erased by third save");
    /* 页擦取整为整页：slot0 再擦一次后，slot1 记录必须完好无损 */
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
    if (((uint32_t)MCUPACK_RT_SLOT_SIZE % (uint32_t)SIM_PAGE) != 0u
        || sim_pages_per_slot() == 0u
        || 2u * sim_pages_per_slot() > SIM_MAX_PAGES_PER_SLOT) {
        fprintf(stderr, "SIM-PART-DRV FAIL slot=%u page=%u (slot must be a positive "
                        "multiple of page and cover <= %u pages per slot)\n",
                (unsigned)MCUPACK_RT_SLOT_SIZE, (unsigned)SIM_PAGE,
                SIM_MAX_PAGES_PER_SLOT);
        return 4;
    }
    fprintf(stderr, "SIM-PART-DRV base=0x%08X slot=%u page=%u unit=%u param=[0x%08X, 0x%08X)\n",
            (unsigned)SIM_FLASH_BASE, (unsigned)MCUPACK_RT_SLOT_SIZE, (unsigned)SIM_PAGE,
            (unsigned)SIM_PROG_UNIT, (unsigned)SIM_PARAM_LO, (unsigned)SIM_PARAM_HI);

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
