/* FreeRTOS 最小工程验证：起两个任务，验证 GCC port + heap_4 + 内核能真编译链接。
 * 只验证工具链/资产可用性，不做硬件行为断言（真机运行属 R 类）。 */
#include "FreeRTOS.h"
#include "task.h"

/* CM3 GCC port 的异常入口（port.c 定义，CMSIS startup 未提供时在此声明向量）。 */
extern void vPortSVCHandler(void);
extern void xPortPendSVHandler(void);
extern void xPortSysTickHandler(void);

static volatile unsigned long g_ticks_a = 0;
static volatile unsigned long g_ticks_b = 0;

static void vTaskA(void *arg)
{
    (void)arg;
    for (;;) {
        ++g_ticks_a;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void vTaskB(void *arg)
{
    (void)arg;
    for (;;) {
        ++g_ticks_b;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

int main(void)
{
    BaseType_t ok;
    ok = xTaskCreate(vTaskA, "TaskA", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    if (ok != pdPASS)
        for (;;) {}
    ok = xTaskCreate(vTaskB, "TaskB", configMINIMAL_STACK_SIZE, NULL, 2, NULL);
    if (ok != pdPASS)
        for (;;) {}
    vTaskStartScheduler();
    for (;;) {}
    return 0;
}

/* CMSIS 设备/startup 未提供，最小工程只需给 FreeRTOS 的 SVC/PendSV/SysTick 向量留入口；
 * 链接脚本Vector放此处，真机运行需接 startup（本轮仅验证编译链接）。 */
void Reset_Handler(void);
__attribute__((section(".isr_vector"), used)) void (*const vector_table[])(void) = {
    (void (*)(void))0x20005000, /* initial SP */
    Reset_Handler,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    vPortSVCHandler,
    0,
    0,
    xPortPendSVHandler,
    xPortSysTickHandler,
};

void Reset_Handler(void)
{
    main();
    for (;;) {}
}
