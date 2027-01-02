/* A54：扇区擦系（F2/F4/F7/GD32F4）生成驱动运行期离线仿真（-PartitionSector）。
 *
 * A52/A53 的 -PartitionDrv 覆盖 F1 页擦系（FLASH->CR.PER + AR 逐页）；扇区擦系
 * 的寄存器序列完全不同：无 AR/PER，擦除 = SN 扇区号位域（bit3..7）+ CR.SER +
 * CR.STRT(bit16)，编程 = CR.PSIZE 字宽（0x2<<8）+ CR.PG + 32 位字写；状态在
 * SR.EOP(bit0)/错误位 + SR.BSY(bit16)。A54 给扇区驱动加同一套「寄存器角色 ID」
 * 双路宏（RT_RD/WR/OR/AND/PROG_W/DSB），host 分支只展开角色 ID（RT_REG_CR=1
 * SR=2 KEY=3）路由到本模型——F2/F4/F7（FLASH->CR/SR/KEYR）与 GD32F4
 * （FMC_CTL/FMC_STAT/FMC_KEY，REG32 宏式）共用同一模型：
 *   - KEY 解锁序列（0x45670123 → 0xCDEF89AB）：错序/错值不解锁；已解锁再写
 *     KEY 记协议违例；解锁成功硬件清 CR.LOCK。
 *   - 锁定时忽略 CR 写并计数（真机 LOCK 时写 CR 无效）。
 *   - CR 写是整寄存器写（组合写 SN/PSIZE/SER/PG）；CR.STRT 写 1 触发扇区擦
 *     （须 SER 置位、PG 清零、PSIZE 非 0、SN 在扇区图内）；写保护窗相交
 *     WRPRTERR(bit4) 不擦；完成后硬件清 STRT、置 EOP、BSY 自旋两次读后清。
 *   - SN 编码：ST 直映（F2/F4 5 位、F7 4 位）；GD32F4 bank1 非直映（驱动
 *     rt_sector_sn 编码：24..27→SN12..15、12..23→SN16..27），模型按
 *     SIM_SN_REMAP 反解回物理扇区号——若驱动编码错，擦错扇区会被断言抓到。
 *   - 字编程经 flash_ctl_prog_word：须已解锁、CR.PG 置位、SER 清零、PSIZE=
 *     字宽（SIM_PSIZE_WORD）、4 字节对齐；1→0 约束否则 PGERR(bit6)；
 *     写保护窗 WRPRTERR(bit4)。
 *   - F7 的 __DSB() 经 RT_DSB() 双路宏（host 记事件计数）——不依赖 CMSIS。
 * 被测代码 = 生成工程原样编译的 src/partition_store.c + src/partition_flash_
 * <f2|f4|f7|gd32f4>.c，模拟 Flash = VirtualAlloc 固定 0x08000000 起 1MB。
 *
 * 编译期参数（run-sim.ps1 传入，须与生成驱动的扇区图一致）：
 *   SIM_SEG1/SIM_SEG2/SIM_SEG3  扇区几何（4×SEG1 + 1×SEG2 + 余 SEG3）
 *   SIM_SN_MASK                 SN 位域宽度掩码（F2/F4/GD32F4=0x1F，F7=0xF）
 *   SIM_SN_REMAP                1=GD32F4 bank1 SN 非直映
 *   SIM_EXPECT_DSB              1=F7（每次擦除必须有一次 DSB 事件）
 *
 * 场景（E = erase-sector）：
 *   E1 扇区取整与跨槽循环：擦 (BASE+100,32) 恰擦槽 0 扇区；擦跨槽尾 32 字节
 *      恰依次擦槽 0/槽 1 两扇区；窗口外 0xA5 哨兵不动
 *   E2 编程 + 尾落单补 0xFF：7 字节 → 2 个 32 位字，内存逐字节核对
 *   E3 对非擦除区编程（0→1）→ 错误位 → 返回 -1 且内存不变、锁恢复
 *   E4 写保护窗：擦除/编程均 WRPRTERR 拒绝、零扇区被擦、锁恢复；解除后可擦
 *   E5 解锁序列：每次驱动调用恰一对 KEY，错序不解锁、锁定写零计数
 *   E6 store + 真实驱动端到端：三次 save → 擦除日志精确匹配双槽轮换（每槽
 *      一扇区），旧槽记录完好无损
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
#error "sim_partition_sector_drv.c needs a generated partitions.h with a PARAM partition"
#endif
#ifndef MCUPACK_REGION_APP_BASE
#error "sim_partition_sector_drv.c expects BOOT/APP/PARAM partition names"
#endif
#ifndef SIM_SEG1
#error "sim_partition_sector_drv.c needs /DSIM_SEG1=<bytes> (sector map seg1)"
#endif
#ifndef SIM_SEG2
#error "sim_partition_sector_drv.c needs /DSIM_SEG2=<bytes> (sector map seg2)"
#endif
#ifndef SIM_SEG3
#error "sim_partition_sector_drv.c needs /DSIM_SEG3=<bytes> (sector map seg3)"
#endif
#ifndef SIM_SN_MASK
#define SIM_SN_MASK 0x1Fu
#endif
#ifndef SIM_SN_REMAP
#define SIM_SN_REMAP 0
#endif
#ifndef SIM_EXPECT_DSB
#define SIM_EXPECT_DSB 0
#endif

#define SIM_FLASH_BASE 0x08000000u
#define SIM_FLASH_SIZE 0x00100000u
#define SIM_MAX_ERASE_LOG 16u

#define SIM_PARAM_LO ((uint32_t)MCUPACK_RT_BASE)
#define SIM_PARAM_HI (SIM_PARAM_LO + 2u * (uint32_t)MCUPACK_RT_SLOT_SIZE)

/* ---- 控制器模型状态 ---- */
/* 寄存器角色 ID：与生成驱动 host 分支 prelude 的枚举一致（CR=1 SR=2 KEY=3） */
enum { RT_REG_CR = 1, RT_REG_SR, RT_REG_KEY };

#define RT_CR_PG      (1u << 0)
#define RT_CR_SER     (1u << 1)
#define RT_CR_PSIZE_MASK (0x3u << 8)
#define RT_CR_PSIZE_WORD (0x2u << 8)
#define RT_CR_STRT    (1u << 16)
#define RT_CR_LOCK    (1u << 31)
#define RT_SR_EOP     (1u << 0)
#define RT_SR_WRPRT   (1u << 4)   /* F2/F4/F7 WRPERR、GD32F4 WPERR */
#define RT_SR_PROGERR (1u << 6)   /* F2/F4 PGPERR、F7 PGPERR、GD32F4 PGMERR */
#define RT_SR_BSY     (1u << 16)

static uint32_t g_regCR, g_regSR;
static int g_unlocked;
static int g_keyPhase;
static unsigned g_keyWrites;
static unsigned g_keyErrors;
static unsigned g_keyWhileUnlocked;
static unsigned g_lockedWrites;
static unsigned g_protoErrors;
static unsigned g_busySpins;
static unsigned g_progErrs, g_wrprtErrs;
static unsigned g_progWrites;
static unsigned g_dsbCount;
static uint32_t g_eraseLog[SIM_MAX_ERASE_LOG];
static unsigned g_eraseCount;
static unsigned g_eraseAttempts;   /* STRT 触发的擦除尝试（含被写保护拒绝的） */
static uint32_t g_protLo, g_protHi;

static int g_fails;

#define CHECK(cond, msg)                                                              \
    do {                                                                              \
        if (!(cond)) {                                                                \
            fprintf(stderr, "SIM-PART-SEC FAIL %s (line %d)\n", msg, __LINE__);       \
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

/* 扇区图：4×SEG1 + 1×SEG2 + 余 SEG3（RM0033/RM0090/RM0385/GD32F4） */
static int sim_sector_of_idx(unsigned idx, uint32_t *start, uint32_t *size)
{
    uint64_t off;
    const uint64_t s1 = 4ull * (uint64_t)SIM_SEG1;
    if (idx < 4u) {
        off = (uint64_t)idx * (uint64_t)SIM_SEG1;
        *size = (uint32_t)SIM_SEG1;
    } else if (idx == 4u) {
        off = s1;
        *size = (uint32_t)SIM_SEG2;
    } else {
        off = s1 + (uint64_t)SIM_SEG2 + (uint64_t)(idx - 5u) * (uint64_t)SIM_SEG3;
        *size = (uint32_t)SIM_SEG3;
    }
    if (off + (uint64_t)*size > (uint64_t)SIM_FLASH_SIZE)
        return -1;
    *start = SIM_FLASH_BASE + (uint32_t)off;
    return 0;
}

/* 按地址反查扇区（顺带校验扇区图自洽） */
static int sim_sector_of_addr(uint32_t addr, unsigned *idx, uint32_t *start, uint32_t *size)
{
    for (unsigned i = 0; i < 32u; i++) {
        uint32_t st = 0u, sz = 0u;
        if (sim_sector_of_idx(i, &st, &sz) != 0)
            break;
        if (addr >= st && addr < st + sz) {
            *idx = i;
            *start = st;
            *size = sz;
            return 0;
        }
    }
    return -1;
}

/* SN 编码反解：ST 直映；GD32F4 bank1 非直映（SN12..15→扇区24..27、
 * SN16..27→扇区12..23、SN0..11→扇区0..11，与 rt_sector_sn 互逆）。 */
static int sim_sn_to_idx(unsigned sn, unsigned *idx)
{
    if (SIM_SN_REMAP) {
        if (sn <= 11u) {
            *idx = sn;
        } else if (sn <= 15u) {
            *idx = sn + 12u;
        } else if (sn <= 27u) {
            *idx = sn - 4u;
        } else {
            return -1;
        }
        return 0;
    }
    *idx = sn;
    return 0;
}

static void sim_ctl_reset(void)
{
    memset((void *)(uintptr_t)SIM_FLASH_BASE, 0xA5, (size_t)SIM_FLASH_SIZE);
    memset((void *)(uintptr_t)SIM_PARAM_LO, 0xFF, (size_t)(SIM_PARAM_HI - SIM_PARAM_LO));
    g_regCR = RT_CR_LOCK;
    g_regSR = 0u;
    g_unlocked = 0;
    g_keyPhase = 0;
    g_keyWrites = 0u;
    g_keyErrors = 0u;
    g_keyWhileUnlocked = 0u;
    g_lockedWrites = 0u;
    g_protoErrors = 0u;
    g_busySpins = 0u;
    g_progErrs = 0u;
    g_wrprtErrs = 0u;
    g_progWrites = 0u;
    g_dsbCount = 0u;
    memset(g_eraseLog, 0, sizeof(g_eraseLog));
    g_eraseCount = 0u;
    g_eraseAttempts = 0u;
    g_protLo = g_protHi = 0u;
}

static void sim_expect_locked(const char *tag)
{
    CHECK((g_regCR & RT_CR_LOCK) != 0u, tag);
    CHECK(g_unlocked == 0, tag);
}

static void sim_expect_clean(const char *tag)
{
    CHECK(g_lockedWrites == 0u, tag);
    CHECK(g_keyWhileUnlocked == 0u, tag);
    CHECK(g_protoErrors == 0u, tag);
#if SIM_EXPECT_DSB
    CHECK(g_dsbCount == g_eraseAttempts, tag);   /* F7：每次擦除尝试恰一次 DSB（含被拒） */
#else
    CHECK(g_dsbCount == 0u, tag);             /* 非 F7 不应调用 DSB */
#endif
}

static void sim_do_sector_erase(void)
{
    const unsigned sn = (unsigned)((g_regCR >> 3) & (uint32_t)SIM_SN_MASK);
    unsigned idx = 0u;
    uint32_t start = 0u, size = 0u;

    g_eraseAttempts++;

    if (!(g_regCR & RT_CR_SER) || (g_regCR & RT_CR_PG)
        || (g_regCR & RT_CR_PSIZE_MASK) == 0u) {
        g_regSR |= RT_SR_PROGERR;    /* SER 未置位 / PG 未清 / PSIZE 无效 */
        g_progErrs++;
        g_busySpins = 2u;
        g_regCR &= ~RT_CR_STRT;
        return;
    }
    if (sim_sn_to_idx(sn, &idx) != 0 || sim_sector_of_idx(idx, &start, &size) != 0) {
        g_regSR |= RT_SR_PROGERR;    /* SN 不在扇区图内 */
        g_progErrs++;
        g_busySpins = 2u;
        g_regCR &= ~RT_CR_STRT;
        return;
    }
    if (g_protHi != 0u && start < g_protHi && start + size > g_protLo) {
        g_regSR |= RT_SR_WRPRT;
        g_wrprtErrs++;
        g_busySpins = 2u;
        g_regCR &= ~RT_CR_STRT;
        return;
    }
    memset((void *)(uintptr_t)start, 0xFF, (size_t)size);
    if (g_eraseCount < SIM_MAX_ERASE_LOG)
        g_eraseLog[g_eraseCount] = start;
    g_eraseCount++;
    g_regCR &= ~RT_CR_STRT;   /* STRT 操作完成由硬件清零 */
    g_regSR |= RT_SR_EOP;
    g_busySpins = 2u;
}

/* ---- flash_ctl_* 控制器模型（生成驱动 host 分支的 extern 原型） ---- */
uint32_t flash_ctl_rd(unsigned reg)
{
    if (reg == RT_REG_SR) {
        if (g_busySpins > 0u) {
            --g_busySpins;
            if (g_busySpins > 0u)
                return g_regSR | RT_SR_BSY;
        }
        return g_regSR;
    }
    if (reg == RT_REG_CR)
        return g_regCR;
    g_protoErrors++;
    return 0u;
}

void flash_ctl_wr(unsigned reg, uint32_t v)
{
    if (reg == RT_REG_KEY) {
        g_keyWrites++;
        if (g_unlocked) {
            g_keyWhileUnlocked++;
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
                g_regCR &= ~RT_CR_LOCK;   /* 解锁成功硬件清 LOCK */
                g_keyPhase = 0;
            } else {
                g_keyErrors++;
                g_keyPhase = 0;
            }
        }
        return;
    }
    if (reg == RT_REG_SR) {
        g_regSR &= ~v;   /* SR 标志 rc_w1（EOP/错误位写 1 清） */
        return;
    }
    if (reg == RT_REG_CR) {
        if (!g_unlocked) {
            g_lockedWrites++;
            return;
        }
        g_regCR = v;
        if (v & RT_CR_LOCK)
            g_unlocked = 0;
        if (v & RT_CR_STRT)
            sim_do_sector_erase();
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
    if (v & RT_CR_STRT)
        sim_do_sector_erase();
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

void flash_ctl_dsb(void)
{
    g_dsbCount++;
}

/* 32 位字编程：须已解锁、PG 置位、SER 清零、PSIZE=字宽、4 字节对齐且在
 * Flash 内；写保护窗内 WRPRTERR；Flash 只能 1→0（非 0xFF 位写 1 → PGERR）。 */
int flash_ctl_prog_word(uint32_t addr, uint32_t v)
{
    if (!g_unlocked || !(g_regCR & RT_CR_PG) || (g_regCR & RT_CR_SER)
        || (g_regCR & RT_CR_PSIZE_MASK) != RT_CR_PSIZE_WORD
        || (addr & 3u) != 0u || addr < SIM_FLASH_BASE
        || addr + 4u > SIM_FLASH_BASE + SIM_FLASH_SIZE) {
        g_regSR |= RT_SR_PROGERR;
        g_progErrs++;
        return -1;
    }
    if (g_protHi != 0u && addr >= g_protLo && addr < g_protHi) {
        g_regSR |= RT_SR_WRPRT;
        g_wrprtErrs++;
        return -1;
    }
    const uint32_t cur = *(volatile uint32_t *)(uintptr_t)addr;
    if ((cur & v) != v) {   /* Flash 只能 1→0 */
        g_regSR |= RT_SR_PROGERR;
        g_progErrs++;
        return -1;
    }
    *(volatile uint32_t *)(uintptr_t)addr = v;
    g_progWrites++;
    g_regSR |= RT_SR_EOP;
    g_busySpins = 2u;
    return 0;
}

/* ---- 场景 ---- */
static void e1_sector_rounding(void)
{
    sim_ctl_reset();
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO + 100u, 32u) == 0,
          "E1 erase inside slot0 must succeed");
    CHECK(g_eraseCount == 1u && g_eraseLog[0] == SIM_PARAM_LO,
          "E1 exactly slot0 sector erased (down-rounded to sector start)");
    CHECK(g_keyWrites == 2u, "E1 unlock key pair written once");
    sim_expect_locked("E1");
    sim_expect_clean("E1");

    /* 跨槽边界：区间从槽 0 末尾 16 字节起 32 字节 → 覆盖槽 0/槽 1 两扇区 */
    sim_ctl_reset();
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO + (uint32_t)MCUPACK_RT_SLOT_SIZE - 16u, 32u) == 0,
          "E1 erase crossing slot boundary must succeed");
    CHECK(g_eraseCount == 2u && g_eraseLog[0] == SIM_PARAM_LO
          && g_eraseLog[1] == SIM_PARAM_LO + (uint32_t)MCUPACK_RT_SLOT_SIZE,
          "E1 sector loop erases slot0 then slot1 in order");
    /* 窗口外 0xA5 哨兵不动（扇区擦不越出双槽窗口） */
    CHECK(*(const uint8_t *)(uintptr_t)(SIM_PARAM_LO - 1u) == 0xA5
          && *(const uint8_t *)(uintptr_t)(SIM_PARAM_HI) == 0xA5,
          "E1 sentinel outside double-slot window untouched");
    sim_expect_locked("E1b");
    sim_expect_clean("E1b");
}

static void e2_program_tail(void)
{
    sim_ctl_reset();
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, (uint32_t)MCUPACK_RT_SLOT_SIZE) == 0,
          "E2 erase slot0");
    const uint8_t data[7] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77 };
    CHECK(mcupack_partition_flash_program(SIM_PARAM_LO + 8u, data, 7u) == 0,
          "E2 7-byte word program with tail must succeed");
    const uint8_t *mem = (const uint8_t *)(uintptr_t)SIM_PARAM_LO;
    CHECK(mem[8] == 0x11 && mem[9] == 0x22 && mem[10] == 0x33 && mem[11] == 0x44
          && mem[12] == 0x55 && mem[13] == 0x66 && mem[14] == 0x77 && mem[15] == 0xFF,
          "E2 memory bytes incl 0xFF high-byte pad must match");
    CHECK(g_progWrites == 2u, "E2 exactly two 32-bit word writes for 7 bytes");
    CHECK(g_progErrs == 0u && g_wrprtErrs == 0u, "E2 no controller errors");
    sim_expect_locked("E2");
    sim_expect_clean("E2");
}

static void e3_program_onto_non_erased(void)
{
    sim_ctl_reset();
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, (uint32_t)MCUPACK_RT_SLOT_SIZE) == 0,
          "E3 erase first");
    const uint8_t first[1] = { 0xA5 };
    CHECK(mcupack_partition_flash_program(SIM_PARAM_LO, first, 1u) == 0, "E3 first program ok");
    const unsigned errsBefore = g_progErrs;
    /* 对已写 0xA5 的字写全 0xFF（需 0→1）：真机 PGERR，驱动必须返回 -1 */
    const uint8_t bad[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
    CHECK(mcupack_partition_flash_program(SIM_PARAM_LO, bad, 4u) == -1,
          "E3 0->1 program must fail with -1");
    CHECK(g_progErrs == errsBefore + 1u, "E3 controller raised programming error");
    const uint8_t *mem = (const uint8_t *)(uintptr_t)SIM_PARAM_LO;
    CHECK(mem[0] == 0xA5 && mem[1] == 0xFF && mem[2] == 0xFF && mem[3] == 0xFF,
          "E3 memory unchanged after failed program");
    sim_expect_locked("E3");
    sim_expect_clean("E3");
}

static void e4_write_protect(void)
{
    sim_ctl_reset();
    g_protLo = SIM_PARAM_LO;
    g_protHi = SIM_PARAM_LO + (uint32_t)MCUPACK_RT_SLOT_SIZE;
    const unsigned wrprtBefore = g_wrprtErrs;
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, (uint32_t)MCUPACK_RT_SLOT_SIZE) == -1,
          "E4 erase inside write-protect window must fail");
    CHECK(g_wrprtErrs == wrprtBefore + 1u, "E4 controller raised WRPRTERR");
    CHECK(g_eraseCount == 0u, "E4 no sector erased while protected");
    sim_expect_locked("E4");
    sim_expect_clean("E4");
    /* 解除写保护后恢复（真机：选项字节解除后可再擦） */
    g_protLo = g_protHi = 0u;
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, (uint32_t)MCUPACK_RT_SLOT_SIZE) == 0,
          "E4 erase succeeds after protection removed");
    CHECK(g_eraseCount == 1u && g_eraseLog[0] == SIM_PARAM_LO, "E4 slot0 erased once");
    /* 写保护下编程同样被拒（WRPRTERR） */
    g_protLo = SIM_PARAM_LO + 16u;
    g_protHi = SIM_PARAM_LO + 32u;
    const uint8_t data[4] = { 0x12, 0x34, 0x56, 0x78 };
    CHECK(mcupack_partition_flash_program(SIM_PARAM_LO + 16u, data, 4u) == -1,
          "E4 program inside write-protect window must fail");
    CHECK(g_eraseCount == 1u, "E4 no new erase from failed program");
    sim_expect_locked("E4b");
    sim_expect_clean("E4b");
}

static void e5_unlock_sequence(void)
{
    sim_ctl_reset();
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO, (uint32_t)MCUPACK_RT_SLOT_SIZE) == 0,
          "E5 first erase");
    CHECK(mcupack_partition_flash_erase(SIM_PARAM_LO + (uint32_t)MCUPACK_RT_SLOT_SIZE,
                                        (uint32_t)MCUPACK_RT_SLOT_SIZE) == 0,
          "E5 second erase");
    CHECK(g_keyWrites == 4u, "E5 exactly one key pair per driver call");
    CHECK(g_keyErrors == 0u, "E5 no wrong keys");
    CHECK(g_unlocked == 0, "E5 ends locked");
    /* 错序：手工造一次错 key —— 直接调模型（驱动不会这么写，这里验证模型能抓） */
    flash_ctl_wr(RT_REG_KEY, 0xCDEF89ABu);
    CHECK(g_keyErrors == 1u, "E5 out-of-order key must not unlock");
    CHECK(g_unlocked == 0, "E5 still locked after wrong sequence");
    CHECK(g_keyWhileUnlocked == 0u, "E5 no key write while unlocked");
    sim_expect_clean("E5");
}

static void e6_store_end_to_end(void)
{
    sim_ctl_reset();
    const uint32_t slot = (uint32_t)MCUPACK_RT_SLOT_SIZE;
    mcupack_rt_record_t rec;
    CHECK(mcupack_rt_load(&rec) == -1, "E6 empty flash must load -1");
    CHECK(mcupack_rt_save("APP") == 0, "E6 first save via real driver");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 1u && strcmp(rec.active, "APP") == 0,
          "E6 load back first record");
    CHECK(g_eraseCount == 1u && g_eraseLog[0] == SIM_PARAM_LO,
          "E6 first save erases slot0 sector exactly once");
    CHECK(mcupack_rt_save("APP_B") == 0, "E6 second save");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 2u && strcmp(rec.active, "APP_B") == 0,
          "E6 load back second record");
    CHECK(g_eraseCount == 2u && g_eraseLog[1] == SIM_PARAM_LO + slot,
          "E6 second save erases slot1 sector exactly once");
    CHECK(mcupack_rt_save("APP_C") == 0, "E6 third save rotates to slot0");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 3u && strcmp(rec.active, "APP_C") == 0,
          "E6 load back third record");
    CHECK(g_eraseCount == 3u && g_eraseLog[2] == SIM_PARAM_LO,
          "E6 third save erases slot0 sector again");
    /* 扇区擦取整为整扇区：slot0 再擦后 slot1 记录必须完好无损 */
    mcupack_rt_record_t old;
    memcpy(&old, (const void *)(uintptr_t)(SIM_PARAM_LO + slot), sizeof(old));
    CHECK(old.magic == MCUPACK_RT_MAGIC && old.seq == 2u && strcmp(old.active, "APP_B") == 0,
          "E6 slot1 record intact after slot0 sector erase");
    sim_expect_clean("E6");
}

int main(void)
{
    void *p = VirtualAlloc((void *)(uintptr_t)SIM_FLASH_BASE, (size_t)SIM_FLASH_SIZE,
                           MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!p) {
        fprintf(stderr, "SIM-PART-SEC FAIL VirtualAlloc(0x%08X, 0x%X) err=%lu\n",
                (unsigned)SIM_FLASH_BASE, (unsigned)SIM_FLASH_SIZE,
                (unsigned long)GetLastError());
        return 4;
    }
    /* 布局前提：参数区起点在扇区起点、槽大小 == 该扇区大小（每槽独占一个扇区）、
       双槽窗口不越出模拟 Flash */
    unsigned idx0 = 0u;
    uint32_t st0 = 0u, sz0 = 0u;
    if (sim_sector_of_addr(SIM_PARAM_LO, &idx0, &st0, &sz0) != 0
        || st0 != SIM_PARAM_LO
        || sz0 != (uint32_t)MCUPACK_RT_SLOT_SIZE
        || SIM_PARAM_HI > SIM_FLASH_BASE + SIM_FLASH_SIZE) {
        fprintf(stderr, "SIM-PART-SEC FAIL layout slot=%u param=[0x%08X,0x%08X) "
                        "sector0=(0x%08X,%u) seg=%u/%u/%u\n",
                (unsigned)MCUPACK_RT_SLOT_SIZE, (unsigned)SIM_PARAM_LO,
                (unsigned)SIM_PARAM_HI, (unsigned)st0, (unsigned)sz0,
                (unsigned)SIM_SEG1, (unsigned)SIM_SEG2, (unsigned)SIM_SEG3);
        return 4;
    }
    fprintf(stderr, "SIM-PART-SEC base=0x%08X slot=%u seg=%u/%u/%u snmask=0x%X remap=%u dsb=%u "
                    "param=[0x%08X, 0x%08X)\n",
            (unsigned)SIM_FLASH_BASE, (unsigned)MCUPACK_RT_SLOT_SIZE,
            (unsigned)SIM_SEG1, (unsigned)SIM_SEG2, (unsigned)SIM_SEG3,
            (unsigned)SIM_SN_MASK, (unsigned)SIM_SN_REMAP, (unsigned)SIM_EXPECT_DSB,
            (unsigned)SIM_PARAM_LO, (unsigned)SIM_PARAM_HI);

    e1_sector_rounding();
    e2_program_tail();
    e3_program_onto_non_erased();
    e4_write_protect();
    e5_unlock_sequence();
    e6_store_end_to_end();

    if (g_fails != 0) {
        fprintf(stderr, "SIM-PART-SEC FAILED (%d check(s))\n", g_fails);
        return 2;
    }
    fprintf(stderr, "SIM-PART-SEC OK (E1-E6)\n");
    return 0;
}
