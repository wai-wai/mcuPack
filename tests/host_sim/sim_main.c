/* 主机桩仿真宿主：跑生成工程的 main()，用 __NOP 计数桩把 delay 循环变成可观测时间轴。
 *
 * 判定（全部要满足，退出码 0）：
 *   1. 每个 delay(SystemCoreClock/32) 结束的时刻采样一次 LED 端口 ODR 对应位，4 次采样必须两两不同（真的在翻转）
 *   2. 第一次采样为 0（低电平点亮 → 亮）
 *   3. mcupack_uart_baud 收到 115200
 *   4. GPIOE 的 RCC 时钟位已置
 * 失败退出码 2；main 返回（没进死循环）退出码 3。
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include "stm32f10x.h"

RCC_TypeDef sim_rcc;
GPIO_TypeDef sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiod, sim_gpioe, sim_gpiof, sim_gpiog;

uint32_t SystemCoreClock = 72000000u;
void SystemClock_Config(void) {}
/* main.c 会 extern 这个标志（M56 时钟降级时会打印）；桩里时钟视为正常，置 0 */
volatile unsigned char g_mcupack_clock_failed = 0u;

static uint32_t g_baud = 0;
void mcupack_uart_baud(uint32_t baud) { g_baud = baud; }

#define SIM_LED_PORT   (&sim_gpioe)
#define SIM_LED_PIN    5u
/* 采样周期 = 生成器 delay 的标定值 SystemCoreClock/32（72 MHz → 2250000）。
 * 生成器改标定，这里必须跟着改：不一致时 4 次采样会落在同一个 delay 周期内，
 * LED 看起来不翻转，SIM 会假报 FAIL（v2.45 闪烁修复时踩过）。 */
#define SIM_DELAY_LOOP 2250000u
#define SIM_SAMPLES    4u

static uint32_t g_nops = 0;
static int g_samp[SIM_SAMPLES];
static uint32_t g_sampCount = 0;

void sim_nop(void)
{
    g_nops++;
    if ((g_nops % SIM_DELAY_LOOP) == 0u) {
        if (g_sampCount < SIM_SAMPLES) {
            g_samp[g_sampCount] = (int)((SIM_LED_PORT->ODR >> SIM_LED_PIN) & 1u);
            g_sampCount++;
        }
        if (g_sampCount == SIM_SAMPLES) {
            int bad = 0;
            for (uint32_t i = 1; i < SIM_SAMPLES; ++i) {
                if (g_samp[i] == g_samp[i - 1]) bad++;
            }
            const int clockBit = (int)((sim_rcc.APB2ENR >> 6) & 1u);
            const int clockOk = (g_mcupack_clock_failed == 0u);
            const int ok = (bad == 0) && (g_samp[0] == 0) && (g_baud == 115200u) && (clockBit == 1) && clockOk;
            fprintf(stderr,
                    "SIM samples=%d%d%d%d bad=%d first=%d baud=%u clockBit=%d clockFailed=%u APB2ENR=0x%08X GPIOE_CRL=0x%08X\n",
                    g_samp[0], g_samp[1], g_samp[2], g_samp[3], bad, g_samp[0],
                    g_baud, clockBit, (unsigned)g_mcupack_clock_failed, sim_rcc.APB2ENR, sim_gpioe.CRL);
            exit(ok ? 0 : 2);
        }
    }
}

int mcupack_app_main(void);

int main(void)
{
    mcupack_app_main();   // main.c 里被 /Dmain=mcupack_app_main 改名
    fprintf(stderr, "SIM FAIL: main returned before 4 samples\n");
    return 3;
}
