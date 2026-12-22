/* FreeRTOS 最小工程验证配置（CM3 / heap_4 / GCC）。
 * 字段参考 tools/sdk/freertos/include/FreeRTOSConfig_template.h，
 * 时钟/堆按 F103ZE 验证环境设定，不预设为生成器最终配置口径。 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* Cortex-M3 中断优先级：F103 实现 4 位优先级（16 级）。 */
#define configPRIO_BITS                     (4)
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY     0xf
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5
#define configKERNEL_INTERRUPT_PRIORITY     ( configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS) )
#define configMAX_SYSCALL_INTERRUPT_PRIORITY ( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS) )

#define configUSE_PREEMPTION                1
#define configUSE_TIME_SLICING              1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configUSE_TICKLESS_IDLE             0
#define configCPU_CLOCK_HZ                  (72000000UL)
#define configTICK_RATE_HZ                  (1000)
#define configMAX_PRIORITIES                (7)
#define configMINIMAL_STACK_SIZE            ((uint16_t)128)
#define configMAX_TASK_NAME_LEN             (16)
#define configUSE_16_BIT_TICKS              0
#define configIDLE_SHOULD_YIELD             1
#define configUSE_TASK_NOTIFICATIONS        1
#define configUSE_MUTEXES                   1
#define configUSE_RECURSIVE_MUTEXES         1
#define configUSE_COUNTING_SEMAPHORES       1
#define configUSE_QUEUE_SETS                0
#define configQUEUE_REGISTRY_SIZE           0
#define configSUPPORT_STATIC_ALLOCATION     0
#define configSUPPORT_DYNAMIC_ALLOCATION    1
#define configTOTAL_HEAP_SIZE               ((size_t)(20 * 1024))
#define configUSE_MALLOC_FAILED_HOOK        0
#define configCHECK_FOR_STACK_OVERFLOW      0
#define configUSE_IDLE_HOOK                 0
#define configUSE_TICK_HOOK                 0
#define configUSE_TRACE_FACILITY            0
#define configUSE_STATS_FORMATTING_FUNCTIONS 0
#define configUSE_CO_ROUTINES               0
#define configMAX_CO_ROUTINE_PRIORITIES     (2)
#define configUSE_TIMERS                    1
#define configTIMER_TASK_PRIORITY           (2)
#define configTIMER_QUEUE_LENGTH            5
#define configTIMER_TASK_STACK_DEPTH        128

#define configASSERT(x)                     do { if (!(x)) { for (;;) {} } } while (0)
#define INCLUDE_vTaskDelay                  1
#define INCLUDE_vTaskDelete                 1
#define INCLUDE_xTaskGetSchedulerState      1

#endif /* FREERTOS_CONFIG_H */
