// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第十五站：第十六份内核档案 —— Cortex-M4F + HC32F460（REG 模板，v2.169）。
//
// HC32F460（HDSC.HC32F460 1.0.7，pack 已在 tools/，小华/华大国产 CM4F 主力）是本项目
// **第三份非 ST 寄存器 API 档案**（GD32E23x/GD32F4 两站先例同构）：寄存器 API 是
// HDSC 自有体系 —— M4_XXX 实例宏 + 寄存器 union（uint8/16/32 正身 + stc_*_field_t
// 位段族），无 RCC->/GPIOx-> 的 ST 结构体写法，也无 GD 的 REG32 函数宏。离线真编译
// 验证（tools/hc32f460_exp，三源 0 警告 + hard-float ELF，-mcpu=cortex-m4
// -mfpu=fpv4-sp-d16 -mfloat-abi=hard）：
//   * 内核 M4F：core_cm4.h、armv7e-m + FPv4-SP FPU、multilib thumb/v7e-m+fp/hard、
//     hard-float ABI（与 F4/GD32F4 同档）；有 VTOR（写 &__MCUPACK_ACTIVE_BASE）；
//   * 设备头自包含：HC32F460JETA.h 只 include <core_cm4.h> + <stdint.h>，无 GD 式
//     "壳 + 全家桶" → 无需 extraHeaderDirs；IRQn_Type 枚举 Int000..Int143（144 项
//     设备向量，向量抽取走 header 路径，SVD 无 <interrupt> 条目）；
//   * 实例宏：时钟/电源全在 M4_SYSREG（0x40054000，CMU/PWR/RMU 字节寄存器 + CMU_PLLCFGR
//     32 位）、时钟门控在 M4_MSTP（FCG0..FCG3，位=1 停时钟）、GPIO 在 M4_PORT
//     （PCRxy/PFSRxy 每脚一对 16 位）、USART1..4 是 M4_USART_TypeDef（ST 风格
//     SR/DR/BRR/CR1）；
//   * 时钟 200 MHz = XTAL 8M ÷1(M=0) ×50(N=49) ÷2(P=1)：PFD 输入 1~25 MHz、倍频
//     20~480、VCO 240~480 MHz、P/Q/R 分频 2~16（M/N/P 寄存值 = 系数−1，RM §4.3）；
//     复位默认系统时钟 = MRC 8 MHz（CKSWR 复位 0x01）；
//   * 200 MHz 属"超高速运行模式"：PWC_PWRC2.DVS=00+DDAS=1111 → 写 PWC_MDSWCR=0x10
//     等 30 us（复位默认是高速模式 ≤168 MHz，DVS=11，RM §5.4.1 表 5-6）；
//   * FLASH 等待 FRMC.FLWT[3:0]（≤33 MHz=0 … ≤200 MHz=5，切换时钟前先配，RM 表 7-1）；
//   * 总线分频在 CMU_SCFGR：PCLK0S@0..2 / PCLK1S@4..6 / PCLK2S@8..10 / PCLK3S@12..14 /
//     PCLK4S@16..18 / EXCKS@20..22 / HCLKS@24..26，编码 = 二进制连续（0=÷1 1=÷2 …
//     6=÷64，非 GD/ST 的跳码）；USART1~4 挂 PCLK1（≤100 MHz，RM 表 4-1）；
//   * 时钟门控 FCG 位**=1 停时钟、=0 供时钟**（RM 时钟切换流程图 FCG 全 1=全停），
//     USART1@FCG1 bit24..USART4@bit27；GPIO 挂 HCLK 无门控（FCG0/1 无 GPIO 位）；
//   * GPIO：功能选择 PFSRxy.FSEL[5:0]（0=GPO），输出许可 PCRxy.POUTE、电平 PCRxy.POUT
//     / PODRx、翻转 POTRx（写 1 翻转）、上拉 PCRxy.PUU、开漏 PCRxy.NOD；复位后除
//     JTAG/SWD 与 XTAL32 脚外全部 GPO+高阻（RM §9.3.1）；
//   * 通信功能任意映射（RM/Datasheet 表 2-2）：Func32~63 按 Grp1/Grp2 分组，Grp1 引脚
//     全配 USART1_TX=Func32/USART1_RX=Func33（PA2/PA3 均为 Grp1），Grp2 引脚全配
//     USART4_TX=Func36/USART4_RX=Func37（PB6/PB7 均为 Grp2）；
//   * USART：SR.TXE@7/RXNE@5/TC@6、DR 共享 TDR@0..8/RDR@16..24、CR1.TE@3/RE@2（无独立
//     UE 位，TE/RE 即使能）；波特率（FBME=0 小数分频无效）B = C/(8×(2−OVER8)×
//     (DIV_INTEGER+1))，16 过采样寄存值 = 商−1（RM §25.5.4 表 25-9）；
//   * 调试冻结：M4_DBGC.MCUSTPCTL.SWDTSTP/WDTSTP（b0/b1）——非 ST 的 DBGMCU 结构体。
// HC32F460 只做 REG——HDSC 固件库（hc32f460_*.c）是自有 API 体系，模板不兼容，
// LL/HAL 由 deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM4Hc32F460Profile : public ICoreProfile
{
public:
    QString id() const override;
    CoreSupport evaluate(const DeviceDescriptor &dev) const override;
    QString coreHeader() const override;
    ProcessorProfile processor() const override;
    QString systemHeaderName() const override;
    QString systemHeaderSource(const QString &deviceHeader) const override;
    QString systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const override;
    quint32 maxClockHz() const override;
    QString gpioPortRange() const override;
    QStringList gpioInitLines(const QString &portLetter, const QString &portExpr,
                              int pin, unsigned mode) const override;
    QVector<UartPlan> uartPlans() const override;
    UartCode uartCode(const UartPlan &plan) const override;
};

} // namespace McuPack::Domain
