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

typedef struct {
    volatile uint32_t CRL, CRH, IDR, ODR, BSRR, BRR, LCKR;
} GPIO_TypeDef;

typedef struct {
    volatile uint32_t CR, CFGR, CIR, APB2RSTR, APB1RSTR, AHBENR, APB2ENR, APB1ENR, BDCR, CSR;
} RCC_TypeDef;

extern RCC_TypeDef sim_rcc;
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

/* 生成代码的 delay() 用 CMSIS 的 __NOP() 做最小延时，这里换成计数桩：
 * sim_nop() 每被调用一次就前进一步，靠它把「delay 循环」变成可观测的时间轴。 */
void sim_nop(void);
#define __NOP() sim_nop()

#endif /* SIM_STM32F10X_H */
