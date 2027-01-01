/* A50：参数区存储语义主机仿真的强制包含头（tests/host_sim -Partition）。
 *
 * run-sim.ps1 用 MSVC 的 /FI 把它强塞进生成工程的 src/partition_store.c：
 *   - MCUPACK_HOST_SIM：让生成的 partition_store.c 走「x86 主机分支」——无
 *     Cortex-M 内联汇编的 PRIMASK 空实现、不带 __attribute__((weak)) 钩子
 *     （擦/写模拟钩子由 sim_partition.c 的强符号提供）。
 *   - MCUPACK_SLOT_NAME：App 自报告名，让 mcupack_rt_confirm() 走真实实现。
 * MCU 编译（GCC/AC6/IAR）从不定义这两个宏，生成产物零影响。
 */
#ifndef SIM_PARTITION_DEFS_H
#define SIM_PARTITION_DEFS_H

#ifndef MCUPACK_HOST_SIM
#define MCUPACK_HOST_SIM 1
#endif
#ifndef MCUPACK_SLOT_NAME
#define MCUPACK_SLOT_NAME "APP_A"
#endif

#endif /* SIM_PARTITION_DEFS_H */
