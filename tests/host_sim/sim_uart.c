/* sim_uart：host_sim 的 -Uart 模式宿主（run-sim.ps1 -Uart）。
 *
 * 把生成工程的 src/syscalls.c 原样编进 PC（CRT 同名符号用 /D 改名，见 run-sim.ps1），
 * 断言 mcupack_uart_baud(115200) 写出的 BRR 等于「按 CFGR 的 PPRE1 分频后的 APB
 * 时钟」算出的分频值——审核问题 7 的回归：APB1 外设的时钟不是主频，时钟降级
 * （M56 写回 HSI 时 CFGR 仍保留 ÷2）时按主频硬算会差 2 倍。
 *
 * 场景（argv[1]，不传按 apb2）：
 *   apb2     CFGR=0，72 MHz                  —— USART1/2/3 期望 BRR=625
 *   apb1div2 CFGR=PPRE1_DIV2，72 MHz         —— USART1 期望 625；USART2/3 期望 313
 *   fallback CFGR=PPRE1_DIV2，主频退 8 MHz   —— USART1 期望 70；USART2/3 期望 35
 *
 * 生成代码不知道自己为哪个 USART 编的：宿主看哪个 USART 的 CR1.UE 被置位来识别。
 * BRR 期望值由宿主手算（APB2 恒 = 主频；APB1 按 PPRE1 位域 ÷2/÷4/÷8/÷16），
 * 不复用生成代码里的公式，否则错了也对不出错。
 *
 * 退出码：0 通过；2 断言失败；3 没识别到已使能的 USART。
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "stm32f10x.h"

RCC_TypeDef sim_rcc;
GPIO_TypeDef sim_gpioa, sim_gpiob, sim_gpioc, sim_gpiod, sim_gpioe, sim_gpiof, sim_gpiog;
USART_TypeDef sim_usart1, sim_usart2, sim_usart3;

uint32_t SystemCoreClock = 72000000u;
void SystemClock_Config(void) {}
volatile unsigned char g_mcupack_clock_failed = 0u;

/* 生成 syscalls.c 的 _sbrk 引用这两个符号；宿主没人真正调它，有地址可链接即可
 * （数组先后顺序 MSVC 不保证，这里无所谓）。 */
char __end__[8192];
char __HeapLimit[8192];

void mcupack_uart_baud(uint32_t baud);

/* 生成 syscalls.c 的 _write 被 /D_write=mcupack_sim_write 改名后从这里调进去 */
int mcupack_sim_write(int fd, char *ptr, int len);

static void check(const char *what, int ok, const char *detail)
{
    fprintf(stderr, "SIM %s: %s (%s)\n", ok ? "ok" : "FAIL", what, detail);
    if (!ok)
        exit(2);
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "apb2";

    memset(&sim_rcc, 0, sizeof(sim_rcc));
    memset(&sim_usart1, 0, sizeof(sim_usart1));
    memset(&sim_usart2, 0, sizeof(sim_usart2));
    memset(&sim_usart3, 0, sizeof(sim_usart3));
    sim_usart1.SR = USART_SR_TXE;
    sim_usart2.SR = USART_SR_TXE;
    sim_usart3.SR = USART_SR_TXE;

    SystemCoreClock = 72000000u;
    g_mcupack_clock_failed = 0u;
    if (strcmp(mode, "apb1div2") == 0) {
        sim_rcc.CFGR = RCC_CFGR_PPRE1_DIV2;
    } else if (strcmp(mode, "fallback") == 0) {
        sim_rcc.CFGR = RCC_CFGR_PPRE1_DIV2;
        SystemCoreClock = 8000000u;
        g_mcupack_clock_failed = 1u;
    }

    mcupack_uart_baud(115200u);

    USART_TypeDef *detected = 0;
    const char *who = "?";
    if (sim_usart1.CR1 & USART_CR1_UE) { detected = &sim_usart1; who = "USART1"; }
    else if (sim_usart2.CR1 & USART_CR1_UE) { detected = &sim_usart2; who = "USART2"; }
    else if (sim_usart3.CR1 & USART_CR1_UE) { detected = &sim_usart3; who = "USART3"; }
    if (!detected) {
        fprintf(stderr, "SIM FAIL: mcupack_uart_baud 没使能任何 USART\n");
        return 3;
    }

    /* 地面真值：APB2 恒 = 主频；APB1 按 CFGR[10:8] 分频（0xx=÷1，100=÷2 … 111=÷16） */
    uint32_t pclk = SystemCoreClock;
    if (detected != &sim_usart1) {
        const uint32_t ppre1 = (sim_rcc.CFGR >> 8) & 0x7u;
        if (ppre1 >= 0x4u)
            pclk >>= (ppre1 - 0x3u);
    }
    const uint32_t expected = (pclk + 115200u / 2u) / 115200u;
    char detail[96];
    snprintf(detail, sizeof(detail), "%s BRR=%u 期望=%u (mode=%s 主频=%u CFGR=0x%03X)",
             who, (unsigned)detected->BRR, (unsigned)expected, mode,
             (unsigned)SystemCoreClock, (unsigned)sim_rcc.CFGR);
    check("BRR", detected->BRR == expected, detail);

    const int n = mcupack_sim_write(1, (char *)"hi", 2);
    snprintf(detail, sizeof(detail), "_write 返回 %d（期望 2），DR=0x%02X（期望 0x69）",
             n, (unsigned)(uint8_t)detected->DR);
    check("_write", n == 2 && (uint8_t)detected->DR == 0x69u, detail);

    fprintf(stderr, "SIM PASS: %s\n", detail);
    return 0;
}
