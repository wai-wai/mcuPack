/* 主机桩仿真的假器件头 —— 只实现生成代码真正用到的那几个寄存器。
 *
 * 目的：在没有硬件、也装不上 Renode 的情况下，把生成工程的 main.c 原封不动地
 *       在 PC 上跑起来，验证「点灯极性与翻转 + 波特率参数 + 端口时钟」。
 * 用法：见 run-sim.ps1
 * 注意：这不是外设仿真（RCC/USART 不产生时序），只验证逻辑与寄存器写法。
 */
#ifndef SIM_STM32F10X_H
#define SIM_STM32F10X_H

#include <stdint.h>

/* M49：C++ 变体的 main.cpp 以 /TP 编译时也 include 本头——桩符号定义都在
 * sim_*.c（C TU），声明必须保 C 链接，否则 C++ 侧 mangle 出未解析引用。
 * C TU 里 #ifdef 不生效，零影响。 */
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    volatile uint32_t CRL, CRH, IDR, ODR, BSRR, BRR, LCKR;
} GPIO_TypeDef;

typedef struct {
    volatile uint32_t CR, CFGR, CIR, APB2RSTR, APB1RSTR, AHBENR, APB2ENR, APB1ENR, BDCR, CSR;
} RCC_TypeDef;

/* system_clock.c 还要写 Flash 等待周期与向量表偏移（sim_clock 用） */
typedef struct {
    volatile uint32_t ACR, KEYR, OPTKEYR, SR, CR, AR, RESERVED, OBR, WRPR;
} FLASH_TypeDef;

typedef struct {
    volatile uint32_t CPUID, ICSR, VTOR, AIRCR, SCR, CCR;
} SCB_TypeDef;

/* M48：system_clock.c 的 SystemInit 还要写 DBGMCU 冻结位（数值与 RM0008 一致） */
typedef struct {
    volatile uint32_t IDCODE, CR;
} DBGMCU_TypeDef;

extern RCC_TypeDef sim_rcc;
extern FLASH_TypeDef sim_flash;
extern SCB_TypeDef sim_scb;
extern DBGMCU_TypeDef sim_dbgmcu;

#define FLASH  (&sim_flash)
#define SCB    (&sim_scb)
#define DBGMCU (&sim_dbgmcu)

#define DBGMCU_CR_DBG_STOP      (1u << 1)
#define DBGMCU_CR_DBG_STANDBY   (1u << 2)
#define DBGMCU_CR_DBG_IWDG_STOP (1u << 8)
#define DBGMCU_CR_DBG_WWDG_STOP (1u << 9)

#define FLASH_BASE                 0x08000000u
#define FLASH_ACR_PRFTBE           (1u << 4)
#define FLASH_ACR_LATENCY_2        (2u << 0)
extern GPIO_TypeDef sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiod, sim_gpioe, sim_gpiof, sim_gpiog;

#define RCC    (&sim_rcc)
#define GPIOA  (&sim_gpioa)
#define GPIOB  (&sim_gpiob)
#define GPIOC  (&sim_gpioc)
#define GPIOD  (&sim_gpiod)
#define GPIOE  (&sim_gpioe)
#define GPIOF  (&sim_gpiof)
#define GPIOG  (&sim_gpiog)

#define RCC_APB2ENR_IOPAEN (1u << 2)
#define RCC_APB2ENR_IOPBEN (1u << 3)
#define RCC_APB2ENR_IOPCEN (1u << 4)
#define RCC_APB2ENR_IOPDEN (1u << 5)
#define RCC_APB2ENR_IOPEEN (1u << 6)
#define RCC_APB2ENR_IOPFEN (1u << 7)
#define RCC_APB2ENR_IOPGEN (1u << 8)

/* ---- RCC 时钟控制位（system_clock.c 用；数值与 RM0008 一致）---- */
#define RCC_CR_HSION        (1u << 0)
#define RCC_CR_HSIRDY       (1u << 1)
#define RCC_CR_HSEON        (1u << 16)
#define RCC_CR_HSERDY       (1u << 17)
#define RCC_CR_PLLON        (1u << 24)
#define RCC_CR_PLLRDY       (1u << 25)

#define RCC_CFGR_SW         (3u << 0)
#define RCC_CFGR_SW_HSI     (0u << 0)
#define RCC_CFGR_SW_PLL     (2u << 0)
#define RCC_CFGR_SWS        (3u << 2)
#define RCC_CFGR_SWS_HSI    (0u << 2)
#define RCC_CFGR_SWS_PLL    (2u << 2)
#define RCC_CFGR_HPRE_DIV1  (0u << 4)
/* RM0008：PPRE1 位域 [10:8]，100b（=4<<8）才是 ÷2 —— 与真实 stm32f10x.h 的 0x400 一致 */
#define RCC_CFGR_PPRE1_DIV2 (4u << 8)
#define RCC_CFGR_PPRE2_DIV1 (0u << 11)
#define RCC_CFGR_ADCPRE_DIV6 (2u << 14)
#define RCC_CFGR_PLLSRC     (1u << 16)
/* PLLMULL_N = (N-2)<<18，与真实 stm32f10x.h 一致；生成器按晶振选 2~16 倍 */
#define RCC_CFGR_PLLMULL2   (0u << 18)
#define RCC_CFGR_PLLMULL3   (1u << 18)
#define RCC_CFGR_PLLMULL4   (2u << 18)
#define RCC_CFGR_PLLMULL5   (3u << 18)
#define RCC_CFGR_PLLMULL6   (4u << 18)
#define RCC_CFGR_PLLMULL7   (5u << 18)
#define RCC_CFGR_PLLMULL8   (6u << 18)
#define RCC_CFGR_PLLMULL9   (7u << 18)
#define RCC_CFGR_PLLMULL10  (8u << 18)
#define RCC_CFGR_PLLMULL11  (9u << 18)
#define RCC_CFGR_PLLMULL12  (10u << 18)
#define RCC_CFGR_PLLMULL13  (11u << 18)
#define RCC_CFGR_PLLMULL14  (12u << 18)
#define RCC_CFGR_PLLMULL15  (13u << 18)
#define RCC_CFGR_PLLMULL16  (14u << 18)

/* ---- USART（sim_uart 用：syscalls.c 的波特率与发送路径）---- */
typedef struct {
    volatile uint32_t SR, DR, BRR, CR1;
} USART_TypeDef;

extern USART_TypeDef sim_usart1, sim_usart2, sim_usart3;

#define USART1 (&sim_usart1)
#define USART2 (&sim_usart2)
#define USART3 (&sim_usart3)

#define RCC_APB2ENR_USART1EN (1u << 4)
#define RCC_APB1ENR_USART2EN (1u << 17)
#define RCC_APB1ENR_USART3EN (1u << 18)

#define USART_SR_TXE        (1u << 7)
#define USART_CR1_RE        (1u << 2)
#define USART_CR1_TE        (1u << 3)
#define USART_CR1_UE        (1u << 13)

/* 生成代码的 delay() 用 CMSIS 的 __NOP() 做最小延时，这里换成计数桩：
 * sim_nop() 每被调用一次就前进一步，靠它把「delay 循环」变成可观测的时间轴。 */
void sim_nop(void);
#define __NOP() sim_nop()

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* SIM_STM32F10X_H */
