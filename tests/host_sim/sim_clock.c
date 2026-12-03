/* 主机桩仿真：把生成工程的 src\system_clock.c 在 PC 上跑失败分支（M56 回归）。
 *
 * 背景：M56 的两处等待都要限时，而且第二处（等 SWS 切到 PLL）超时时 **必须把
 *       RCC_CFGR 的 SW 位写回 HSI** —— 否则硬件稍后真正锁定时实际跑 72 MHz，
 *       软件仍按 8 MHz 算波特率/延时，串口与延时全差 9 倍，现象像"芯片坏了"。
 *
 * 三个场景（都不需要真硬件，靠预置假 RCC 的位来制造故障）：
 *   A. PLL 永不锁定      CR 只有 HSERDY          → 第一处等待超时
 *   B. PLL 锁了但切不过   CR 有 HSERDY|PLLRDY，SWS 恒 0 → 第二处等待超时
 *   C. HSE 根本不起振     CR 无 HSERDY            → 直接早退（F8-1：必须也置降级标志）
 *
 * 判定（全部满足才算通过）：
 *   - g_mcupack_clock_failed == 1
 *   - SystemCoreClock == 8000000
 *   - RCC->CFGR 的 SW 位 == HSI（B 场景是修复的回归点：旧代码这里残留 SW=PLL）
 *   - 场景 C 再调 SystemCoreClockUpdate() 后 core 仍是 HSI（F8-1 的核心断言）
 * 失败退出码 2；编译不过退出码 4（见 run-sim.ps1）。
 */
#include <stdio.h>
#include <stdint.h>

#include "stm32f10x.h"

#define SIM_OK          0
#define SIM_ASSERT_FAIL 2

RCC_TypeDef sim_rcc;
FLASH_TypeDef sim_flash;
SCB_TypeDef sim_scb;
DBGMCU_TypeDef sim_dbgmcu;

extern uint32_t SystemCoreClock;
extern volatile unsigned char g_mcupack_clock_failed;
extern void SystemClock_Config(void);
extern void SystemCoreClockUpdate(void);
extern void SystemInit(void);

/* M65：ld 符号的主机桩定义（单镜像 = Flash 起始）。放这里既满足链接器，
 * 也让下面的 VTOR 断言可以直接对着它比。 */
uint32_t __MCUPACK_ACTIVE_BASE = 0x08000000u;

static int g_fails = 0;

static void check(const char *scene, int cond, const char *what)
{
    if (!cond) {
        fprintf(stderr, "SIM FAIL [%s] %s\n", scene, what);
        g_fails++;
    }
}

static void reset_state(void)
{
    sim_rcc.CR = 0u;
    sim_rcc.CFGR = 0u;
    sim_flash.ACR = 0u;
    sim_scb.VTOR = 0u;
    sim_dbgmcu.CR = 0u;
    SystemCoreClock = 0xFFFFFFFFu;
    g_mcupack_clock_failed = 0u;
}

/* 系统时钟源（SW[1:0]）：00 = HSI，01 = PLL */
static uint32_t sw_bits(void)
{
    return sim_rcc.CFGR & RCC_CFGR_SW;
}

int main(void)
{
    /* ---- 场景 A：HSE 起振了，但 PLL 永远不 ready ---- */
    reset_state();
    sim_rcc.CR = RCC_CR_HSERDY;            /* 晶振 OK，PLLRDY 恒 0 */
    SystemClock_Config();
    check("pll-never-ready", g_mcupack_clock_failed == 1u, "g_mcupack_clock_failed 应为 1");
    check("pll-never-ready", SystemCoreClock == 8000000u, "SystemCoreClock 应回退到 8 MHz");
    check("pll-never-ready", sw_bits() == RCC_CFGR_SW_HSI, "SW 应仍是 HSI（此时还没写过 PLL）");

    /* ---- 场景 B：PLL 锁上了，但 SWS 永远切不过去 ---- */
    reset_state();
    sim_rcc.CR = RCC_CR_HSERDY | RCC_CR_PLLRDY;   /* 第一处等待立即通过 */
    /* CFGR 初值 0 → 写完 SW=PLL 后 SWS 仍读回 0，第二处等待必然超时 */
    SystemClock_Config();
    check("sws-never-pll", g_mcupack_clock_failed == 1u, "g_mcupack_clock_failed 应为 1");
    check("sws-never-pll", SystemCoreClock == 8000000u, "SystemCoreClock 应回退到 8 MHz");
    check("sws-never-pll", sw_bits() == RCC_CFGR_SW_HSI,
          "超时后 SW 必须写回 HSI（旧代码残留 SW=PLL，会 72/8 MHz 不一致）");

    /* ---- 场景 C：HSE 根本不起振，Config 直接早退（F8-1 回归） ---- */
    reset_state();
    sim_rcc.CR = 0u;               /* HSERDY 恒 0：晶振没焊/坏了 */
    SystemClock_Config();
    check("hse-never-ready", g_mcupack_clock_failed == 1u,
          "HSE 不起振也必须置 g_mcupack_clock_failed=1");
    check("hse-never-ready", SystemCoreClock == 8000000u, "SystemCoreClock 应停在 8 MHz HSI");
    check("hse-never-ready", sw_bits() == RCC_CFGR_SW_HSI, "SW 应仍是 HSI");
    /* 关键：HAL/SysTick/用户代码常调 SystemCoreClockUpdate()，它按降级标志决定
     * 报 HSI 还是目标频率；旧代码这里标志漏置，一调就被改回 72 MHz → 串口差 9 倍。 */
    SystemCoreClockUpdate();
    check("hse-never-ready", SystemCoreClock == 8000000u,
          "SystemCoreClockUpdate() 后仍须保持 8 MHz（F8-1：标志漏置会被改回 72 MHz）");

    /* ---- M65：SystemInit 把 VTOR 指到本镜像基址（分区 APP 不再指错表） ---- */
    reset_state();
    SystemInit();
    check("vtor-anchor", sim_scb.VTOR == (uint32_t)&__MCUPACK_ACTIVE_BASE,
          "VTOR 应指向 __MCUPACK_ACTIVE_BASE（旧代码写死 FLASH_BASE）");

    /* ---- M48：SystemInit 末尾置 DBGMCU 冻结位（无条件注入，断点停核不喂狗） ---- */
    {
        const uint32_t expect = DBGMCU_CR_DBG_IWDG_STOP | DBGMCU_CR_DBG_WWDG_STOP
                                | DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;
        check("dbg-freeze", (sim_dbgmcu.CR & expect) == expect,
              "DBGMCU->CR 应置 IWDG/WWDG/STOP/STANDBY 四个冻结位");
    }

    if (g_fails != 0)
        return SIM_ASSERT_FAIL;

    printf("SIM OK: 两条超时分支 + HSE 不起振早退均回退 HSI 且置降级标志（含 Update 后保持）；VTOR 锚点指向 __MCUPACK_ACTIVE_BASE；DBGMCU 冻结位已置（M48）\n");
    return SIM_OK;
}
