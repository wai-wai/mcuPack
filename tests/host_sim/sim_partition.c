/* A50：参数区存储运行期语义主机仿真（tests/host_sim -Partition）。
 *
 * 在 PC 上把生成工程的 src/partition_store.c 原样编进来，用一块低地址可写内存
 * （VirtualAlloc 固定在 0x08000000 起的 1MB）模拟参数区 Flash，由本文件提供
 * 强符号的 mcupack_partition_flash_erase / program 模拟钩子（按真实页/扇区
 * 擦除单元向下对齐擦成 0xFF、写前检查「只能 1→0」），逐场景验证：
 *
 *   安全布局（GEOM_OK 1 或 F1 未做几何校验）：
 *     S1 空片 load 返回 -1
 *     S2 首次 save 写 slot0，擦除范围恰为 [BASE, BASE+SLOT_SIZE)
 *     S3 第二次 save 写 slot1（旧槽不动），擦除范围恰为 [BASE+SLOT, +SLOT_SIZE)
 *     S4 写一半断电：save 返回 -1，load 仍取旧槽（断电只伤旧槽）
 *     S5 恢复后再写：仍写坏槽，seq+1
 *     S6 单槽 CRC 坏 → 回落旧槽；双槽坏 → load -1
 *     S7 seq 回绕 0xFFFFFFFF→0：带符号差仍判新
 *     S8 attempts 计数 / 达上限判定 / confirm 清零与二次幂等不写
 *     S9 switch_to 拒绝未知名与非 APP 分区且不写 Flash，合法名切换成功
 *   不安全布局（GEOM_OK 0）：
 *     G1 save / switch_to 全部返回 -1，擦写钩子零调用（A48 写保护生效）
 *     G2 读路径不受影响（空片 -1；手写有效记录可读回）
 *
 * A51 追加（几何矩阵化 + 越界哨兵）：
 *   - 擦除钩子按「擦除粒度」取整：扇区擦系（生成头带 MCUPACK_RT_SLOT_SECTOR，
 *     槽所在扇区 > 最小擦除单元）在参数区双槽窗口内按扇区起点向下取整、整扇区
 *     擦除，与真实驱动一致；均匀页系族与窗口外按最小擦除单元。
 *   - 哨兵：模拟 Flash 窗口外全部预置 0xA5，钩子记录任何越出双槽窗口的擦/写；
 *     每个场景收尾 sim_check_window() 逐字节扫全 1MB 并断言窗口外零改动。
 *   - S10 名字截断（23 字符 + NUL）；S11 槽位由 seq 决定（覆盖旧槽、新槽不动）；
 *     S12 attempts 在 CRC 覆盖内（单独改字段不改 CRC → 该槽作废回落旧槽）。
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

#ifndef MCUPACK_RT_BASE
#error "sim_partition.c needs a generated partitions.h with a PARAM partition"
#endif
#ifndef MCUPACK_REGION_APP_BASE
#error "sim_partition.c expects BOOT/APP/PARAM partition names"
#endif

#define SIM_FLASH_BASE  0x08000000u
#ifndef SIM_FLASH_SIZE
#define SIM_FLASH_SIZE  0x00100000u   /* 1MB 模拟区，覆盖 F1/F4 全部布局 */
#endif

#if defined(MCUPACK_RT_ERASE_UNIT)
#define SIM_ERASE_UNIT  ((uint32_t)MCUPACK_RT_ERASE_UNIT)
#elif defined(STM32F10X_HD) || defined(STM32F10X_XL) || defined(STM32F10X_CL)
#define SIM_ERASE_UNIT  2048u
#else
#define SIM_ERASE_UNIT  1024u
#endif

/* A51：槽所在扇区的擦除粒度（扇区擦系头带 MCUPACK_RT_SLOT_SECTOR；均匀页系族
 * 的扇区 = 最小擦除单元，无该宏时回落 SIM_ERASE_UNIT）。 */
#if defined(MCUPACK_RT_SLOT_SECTOR)
#define SIM_SLOT_SECTOR  ((uint32_t)MCUPACK_RT_SLOT_SECTOR)
#else
#define SIM_SLOT_SECTOR  SIM_ERASE_UNIT
#endif

/* 参数区双槽窗口：[BASE, BASE + 2×SLOT_SIZE)——擦写只允许落在这里，窗口外是
 * 哨兵区（预置 0xA5，代表相邻 Boot/App 固件）。 */
#define SIM_SLOT_LO  ((uint32_t)MCUPACK_RT_BASE)
#define SIM_SLOT_HI  (SIM_SLOT_LO + 2u * (uint32_t)MCUPACK_RT_SLOT_SIZE)

/* ---- 模拟 Flash 的观测状态 ---- */
static unsigned g_eraseCalls;
static unsigned g_progCalls;
static uint32_t g_lastEraseStart;
static uint32_t g_lastEraseEnd;
static uint32_t g_failAfterBytes = 0xFFFFFFFFu;   /* 断电注入点：program 写这么多字节后返回 -1 */
static unsigned g_oobTouch;   /* 擦/写实际触及双槽窗口之外的次数（粘滞，检查后清） */

static int g_fails;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "SIM-PART FAIL %s (line %d)\n", msg, __LINE__);   \
            g_fails++;                                                        \
        }                                                                     \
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

static void sim_reset_counters(void)
{
    g_eraseCalls = 0u;
    g_progCalls = 0u;
    g_lastEraseStart = 0u;
    g_lastEraseEnd = 0u;
    g_failAfterBytes = 0xFFFFFFFFu;
}

static void sim_reset_flash(void)
{
    /* A51：整片填 0xA5 作哨兵（代表邻分区固件/其他数据），再把参数区双槽窗口
     * 清成 0xFF 模拟已擦除的空白参数区。任何窗口外改动都会被哨兵抓到。 */
    memset((void *)(uintptr_t)SIM_FLASH_BASE, 0xA5, (size_t)SIM_FLASH_SIZE);
    memset((void *)(uintptr_t)SIM_SLOT_LO, 0xFF, (size_t)(SIM_SLOT_HI - SIM_SLOT_LO));
}

/* A51：擦除粒度——扇区擦系（SIM_SLOT_SECTOR > SIM_ERASE_UNIT）在参数区双槽窗口
 * 内按槽所在扇区取整（真实驱动按目标地址所在扇区起点向下取整擦整扇区）；
 * 均匀页系族与窗口外按最小擦除单元。 */
static uint32_t sim_granule_of(uint32_t addr)
{
    if (SIM_SLOT_SECTOR > SIM_ERASE_UNIT && addr >= SIM_SLOT_LO && addr < SIM_SLOT_HI)
        return SIM_SLOT_SECTOR;
    return SIM_ERASE_UNIT;
}

/* A51：越界哨兵——擦/写是否实际触及双槽窗口之外 + 全片逐字节扫描窗口外必须
 * 仍是 0xA5。g_oobTouch 粘滞到本次检查后清零（中途 sim_reset_flash 不洗掉证据）。 */
static void sim_check_window(const char *tag)
{
    const uint8_t *base = (const uint8_t *)(uintptr_t)SIM_FLASH_BASE;
    const uint32_t lo = SIM_SLOT_LO - SIM_FLASH_BASE;
    const uint32_t hi = SIM_SLOT_HI - SIM_FLASH_BASE;
    uint32_t bad = 0u;
    for (uint32_t i = 0u; i < SIM_FLASH_SIZE; ++i) {
        if (i >= lo && i < hi)
            continue;
        if (base[i] != 0xA5u)
            bad++;
    }
    if (bad != 0u) {
        fprintf(stderr, "SIM-PART FAIL %s: %u byte(s) outside slot window changed\n",
                tag, (unsigned)bad);
        g_fails++;
    }
    CHECK(g_oobTouch == 0u, tag);
    g_oobTouch = 0u;
}

static mcupack_rt_record_t *sim_slot(uint32_t slot)
{
    return (mcupack_rt_record_t *)(uintptr_t)(MCUPACK_RT_BASE + slot * MCUPACK_RT_SLOT_SIZE);
}

static uint32_t sim_crc32(const uint8_t *data, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
    }
    return crc ^ 0xFFFFFFFFu;
}

static void sim_make_record(mcupack_rt_record_t *r, uint32_t seq, const char *name)
{
    memset(r, 0, sizeof(*r));
    r->magic = MCUPACK_RT_MAGIC;
    r->version = MCUPACK_RT_VERSION;
    r->seq = seq;
    strncpy(r->active, name, MCUPACK_PARTITION_NAME_LEN - 1u);
    r->attempts = 0u;
    r->crc = sim_crc32((const uint8_t *)r, MCUPACK_RT_CRC_LEN);
}

/* ---- 模拟擦写钩子（强符号，替代生成代码的 weak 默认实现） ---- */
int mcupack_partition_flash_erase(uint32_t addr, uint32_t size)
{
    if (size == 0u)
        return 0;
    if (addr < SIM_FLASH_BASE
        || (uint64_t)addr + (uint64_t)size > (uint64_t)SIM_FLASH_BASE + SIM_FLASH_SIZE)
        return -1;
    /* 模拟真实页/扇区擦除：起址按所在粒度向下取整，连续擦到覆盖 [addr, addr+size) */
    const uint32_t last = addr + size - 1u;
    uint32_t cur = addr - (addr % sim_granule_of(addr));
    const uint32_t start = cur;
    while (cur <= last) {
        const uint32_t g = sim_granule_of(cur);
        memset((void *)(uintptr_t)cur, 0xFF, (size_t)g);
        cur += g;
    }
    if (start < SIM_SLOT_LO || cur > SIM_SLOT_HI)
        g_oobTouch++;   /* 擦除越出参数区双槽窗口：哨兵场景应判失败 */
    g_eraseCalls++;
    g_lastEraseStart = start;
    g_lastEraseEnd = cur;
    return 0;
}

int mcupack_partition_flash_program(uint32_t addr, const uint8_t *data, uint32_t len)
{
    if (len == 0u)
        return 0;
    if (addr < SIM_FLASH_BASE
        || (uint64_t)addr + (uint64_t)len > (uint64_t)SIM_FLASH_BASE + SIM_FLASH_SIZE)
        return -1;
    if (addr < SIM_SLOT_LO || (uint64_t)addr + (uint64_t)len > (uint64_t)SIM_SLOT_HI)
        g_oobTouch++;   /* 写入越出双槽窗口 */
    uint32_t n = len;
    int fail = 0;
    if (g_failAfterBytes <= len) {
        n = g_failAfterBytes;
        fail = 1;
        g_failAfterBytes = 0xFFFFFFFFu;
    }
    uint8_t *dst = (uint8_t *)(uintptr_t)addr;
    for (uint32_t i = 0u; i < len; ++i) {
        if (i >= n)
            break;
        if ((dst[i] & data[i]) != data[i])
            return -1;   /* 只能 1→0：未擦净就写会失败（真实 NOR Flash 语义） */
        dst[i] = data[i];
    }
    g_progCalls++;
    return fail ? -1 : 0;
}

static void run_safe_scenarios(void)
{
    mcupack_rt_record_t rec;
    const uint32_t base = (uint32_t)MCUPACK_RT_BASE;
    const uint32_t slotSz = (uint32_t)MCUPACK_RT_SLOT_SIZE;

    CHECK(slotSz >= SIM_ERASE_UNIT && (slotSz % SIM_ERASE_UNIT) == 0u,
          "slot size must be a multiple of erase unit (A48/A49)");
    CHECK(SIM_SLOT_SECTOR >= SIM_ERASE_UNIT && (SIM_SLOT_SECTOR % SIM_ERASE_UNIT) == 0u,
          "slot sector must be a multiple of erase unit (A51)");
    CHECK(slotSz >= SIM_SLOT_SECTOR && (slotSz % SIM_SLOT_SECTOR) == 0u,
          "slot size must be a multiple of slot sector (A51)");

    /* S1 空片 */
    sim_reset_flash();
    CHECK(mcupack_rt_load(&rec) == -1, "S1 empty flash load must fail");

    /* S2 首次 save 写 slot0 */
    sim_reset_counters();
    CHECK(mcupack_rt_save("APP_A") == 0, "S2 save(APP_A) must succeed");
    CHECK(mcupack_rt_load(&rec) == 0, "S2 load must succeed");
    CHECK(strcmp(rec.active, "APP_A") == 0, "S2 active must be APP_A");
    CHECK(rec.attempts == 0u && rec.seq == 1u, "S2 attempts=0 seq=1");
    CHECK(g_eraseCalls == 1u && g_progCalls == 1u, "S2 exactly one erase and one program");
    CHECK(g_lastEraseStart == base && g_lastEraseEnd == base + slotSz,
          "S2 erase range must be exactly [base, base+SLOT_SIZE)");

    /* S3 第二次 save 写 slot1，slot0 不动 */
    sim_reset_counters();
    CHECK(mcupack_rt_save("APP_B") == 0, "S3 save(APP_B) must succeed");
    CHECK(mcupack_rt_load(&rec) == 0 && strcmp(rec.active, "APP_B") == 0 && rec.seq == 2u,
          "S3 load must be APP_B seq=2");
    CHECK(g_eraseCalls == 1u && g_lastEraseStart == base + slotSz
          && g_lastEraseEnd == base + 2u * slotSz,
          "S3 must erase only slot1 with SLOT_SIZE span");
    CHECK(strcmp(sim_slot(0u)->active, "APP_A") == 0, "S3 slot0 record must stay untouched");

    /* S4 写一半断电：只伤旧槽 */
    sim_reset_counters();
    g_failAfterBytes = 8u;
    CHECK(mcupack_rt_save("APP_A") == -1, "S4 power-loss save must return -1");
    CHECK(mcupack_rt_load(&rec) == 0 && strcmp(rec.active, "APP_B") == 0 && rec.seq == 2u,
          "S4 load must still return old slot APP_B");
    CHECK(g_progCalls == 1u, "S4 power-loss path must reach program");

    /* S5 恢复后再写（仍写旧槽 slot0） */
    sim_reset_counters();
    CHECK(mcupack_rt_save("APP_A") == 0, "S5 save(APP_A) after recovery must succeed");
    CHECK(mcupack_rt_load(&rec) == 0 && strcmp(rec.active, "APP_A") == 0 && rec.seq == 3u,
          "S5 load must be APP_A seq=3");

    /* S6 单槽 CRC 坏回落旧槽；双槽坏 load -1 */
    sim_slot(0u)->active[0] = 'X';
    CHECK(mcupack_rt_load(&rec) == 0 && strcmp(rec.active, "APP_B") == 0,
          "S6 corrupted best slot must fall back to APP_B");
    sim_slot(1u)->active[0] = 'Y';
    CHECK(mcupack_rt_load(&rec) == -1, "S6 both slots corrupted load must return -1");

    /* S7 seq 回绕 0xFFFFFFFF -> 0 */
    sim_reset_flash();
    {
        mcupack_rt_record_t wrap;
        sim_make_record(&wrap, 0xFFFFFFFFu, "APP_A");
        *sim_slot(0u) = wrap;
    }
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 0xFFFFFFFFu,
          "S7 pre-wrap load must return seq=0xFFFFFFFF");
    CHECK(mcupack_rt_save("APP_B") == 0, "S7 save(APP_B) after wrap must succeed");
    CHECK(mcupack_rt_load(&rec) == 0 && strcmp(rec.active, "APP_B") == 0 && rec.seq == 0u,
          "S7 wrapped seq=0 must beat 0xFFFFFFFF by signed delta");

    /* S8 attempts / confirm */
    sim_reset_flash();
    CHECK(mcupack_rt_save("APP_A") == 0, "S8 save(APP_A) must succeed");
    CHECK(mcupack_rt_bump_attempts() == 0, "S8 bump #1 must succeed");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.attempts == 1u, "S8 attempts must be 1");
    CHECK(mcupack_rt_bump_attempts() == 0 && mcupack_rt_bump_attempts() == 0,
          "S8 bump #2/#3 must succeed");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.attempts == 3u, "S8 attempts must be 3");
    CHECK(mcupack_rt_attempts_ge_limit() == 1, "S8 must report limit reached");
    CHECK(mcupack_rt_confirm() == 0, "S8 confirm must succeed");
    CHECK(mcupack_rt_load(&rec) == 0 && rec.attempts == 0u, "S8 confirm must clear attempts");
    sim_reset_counters();
    CHECK(mcupack_rt_confirm() == 0, "S8 second confirm must succeed");
    CHECK(g_eraseCalls == 0u && g_progCalls == 0u, "S8 second confirm must be a no-op");
    CHECK(mcupack_rt_attempts_ge_limit() == 0, "S8 confirmed image must not hit limit");

    /* S9 switch_to */
    sim_reset_counters();
    CHECK(mcupack_rt_switch_to("NO_SUCH") == -1, "S9 unknown name must be rejected");
    CHECK(mcupack_rt_switch_to("PARAM") == -1, "S9 non-APP partition must be rejected");
    CHECK(mcupack_rt_switch_to("BOOT") == -1, "S9 BOOT partition must be rejected");
    CHECK(g_eraseCalls == 0u && g_progCalls == 0u, "S9 rejected names must not write flash");
    CHECK(mcupack_rt_switch_to("APP") == 0, "S9 switch_to(APP) must succeed");
    CHECK(mcupack_rt_load(&rec) == 0 && strcmp(rec.active, "APP") == 0,
          "S9 load must return APP after switch_to");

    /* S10 名字超长（26 字符）：截断到 23 字符 + NUL，不越界、记录仍可通过 CRC */
    sim_reset_flash();
    sim_reset_counters();
    CHECK(mcupack_rt_save("ABCDEFGHIJKLMNOPQRSTUVWXYZ") == 0, "S10 long name save must succeed");
    CHECK(mcupack_rt_load(&rec) == 0
          && strcmp(rec.active, "ABCDEFGHIJKLMNOPQRSTUVW") == 0,
          "S10 long name must truncate to 23 chars");
    CHECK(sim_crc32((const uint8_t *)&rec, MCUPACK_RT_CRC_LEN) == rec.crc,
          "S10 truncated record checksum must verify");

    /* S11 槽位由 seq 决定（不是固定轮转）：预置 slot0 seq=5 / slot1 seq=100，
     * 再 save 必须覆盖较旧的 slot0（目标 slot1-1=0）、新槽 slot1 原样保留 */
    sim_reset_flash();
    sim_reset_counters();
    {
        mcupack_rt_record_t r0, r1;
        sim_make_record(&r0, 5u, "APP_A");
        sim_make_record(&r1, 100u, "APP_B");
        *sim_slot(0u) = r0;
        *sim_slot(1u) = r1;
    }
    CHECK(mcupack_rt_save("APP_C") == 0, "S11 save must succeed");
    CHECK(mcupack_rt_load(&rec) == 0 && strcmp(rec.active, "APP_C") == 0 && rec.seq == 101u,
          "S11 new record must be seq=101 APP_C");
    CHECK(strcmp(sim_slot(1u)->active, "APP_B") == 0,
          "S11 newest slot1 must stay untouched");
    CHECK(g_eraseCalls == 1u && g_lastEraseStart == base
          && g_lastEraseEnd == base + slotSz,
          "S11 older slot0 must be the overwrite target");

    /* S12 attempts 在 CRC 覆盖内：只改 attempts 不重算 CRC → 该槽作废回落旧槽 */
    sim_reset_flash();
    sim_reset_counters();
    CHECK(mcupack_rt_save("APP_A") == 0 && mcupack_rt_save("APP_B") == 0,
          "S12 two saves must succeed");
    sim_slot(1u)->attempts = 2u;   /* 最新槽（APP_B seq2）改字段但 CRC 保持旧值 */
    CHECK(mcupack_rt_load(&rec) == 0 && strcmp(rec.active, "APP_A") == 0 && rec.seq == 1u,
          "S12 tampered attempts must invalidate slot and fall back to slot0");

    sim_check_window("S1-S12 slot-window sentinel");
}

static void run_geom_disabled_scenarios(void)
{
    mcupack_rt_record_t rec;
    sim_reset_flash();
    sim_reset_counters();
    CHECK(mcupack_rt_save("APP_A") == -1, "G1 GEOM_OK=0 save must return -1");
    CHECK(mcupack_rt_switch_to("APP") == -1, "G1 GEOM_OK=0 switch_to must return -1");
    CHECK(g_eraseCalls == 0u && g_progCalls == 0u, "G1 disabled write must not touch flash");
    CHECK(mcupack_rt_load(&rec) == -1, "G2 empty flash load must return -1");

    /* 读路径不受写保护影响：手写一条有效记录能读回 */
    {
        mcupack_rt_record_t r;
        sim_make_record(&r, 7u, "APP");
        *sim_slot(1u) = r;
    }
    CHECK(mcupack_rt_load(&rec) == 0 && rec.seq == 7u && strcmp(rec.active, "APP") == 0,
          "G2 read path must still work with GEOM_OK=0");
    sim_check_window("G1-G2 slot-window sentinel");
}

int main(void)
{
    void *p = VirtualAlloc((void *)(uintptr_t)SIM_FLASH_BASE, (size_t)SIM_FLASH_SIZE,
                           MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (p == NULL) {
        fprintf(stderr, "SIM-PART FAIL VirtualAlloc(0x%08X, 0x%X) err=%lu\n",
                SIM_FLASH_BASE, SIM_FLASH_SIZE, (unsigned long)GetLastError());
        return 4;
    }
    CHECK(offsetof(mcupack_rt_record_t, crc) == MCUPACK_RT_CRC_LEN,
          "record layout: offsetof(crc) must equal MCUPACK_RT_CRC_LEN");

#if defined(MCUPACK_RT_PARAM_GEOM_OK) && !MCUPACK_RT_PARAM_GEOM_OK
    fprintf(stderr, "SIM-PART geom=unsafe base=0x%08X slot=%u unit=%u sector=%u\n",
            (unsigned)MCUPACK_RT_BASE, (unsigned)MCUPACK_RT_SLOT_SIZE,
            (unsigned)SIM_ERASE_UNIT, (unsigned)SIM_SLOT_SECTOR);
    run_geom_disabled_scenarios();
#else
    {
        const unsigned geomOk =
#if defined(MCUPACK_RT_PARAM_GEOM_OK)
            1u;
#else
            0u;   /* F1 未做家族几何校验 */
#endif
        fprintf(stderr, "SIM-PART geom=ok(flag=%u) base=0x%08X slot=%u unit=%u sector=%u\n",
                geomOk, (unsigned)MCUPACK_RT_BASE, (unsigned)MCUPACK_RT_SLOT_SIZE,
                (unsigned)SIM_ERASE_UNIT, (unsigned)SIM_SLOT_SECTOR);
    }
    run_safe_scenarios();
#endif
    if (g_fails != 0) {
        fprintf(stderr, "SIM-PART FAILED (%d check(s))\n", g_fails);
        return 2;
    }
    fprintf(stderr, "SIM-PART OK\n");
    return 0;
}
