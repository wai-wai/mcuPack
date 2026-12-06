// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第九站：第十份内核档案 —— Cortex-M33 + STM32L5（REG 模板，v2.80）。
//
// STM32L5（Keil.STM32L5xx_DFP 1.4.0）是 ST 首款 M33（TrustZone + FPU + MPU + DSP）。
// 设备头是"壳 + 分发"结构：stm32l5xx.h 按 define（STM32L552xx）include
// stm32l552xx.h，双拷/向量抽取走 v2.76 泛化路径零改动。落地前离线真编译验证
// （tools/l5_exp，三源 C 形态 startup -Wall -Wextra 0 警告 + 1132B hard-float ELF，
// __ARM_ARCH_8M_MAIN__ + __ARM_FP 实锤），与 G0/F7 的一批真实差异：
//   * 内核 M33：core_cm33.h + armv8-m.main + FPv5-SP FPU（fpv5-sp-d16 hard，
//     multilib thumb/v8-m.main+fp/hard）；**有 VTOR**（SCB->VTOR 写 0x08000000）；
//     SystemInit 里 CPACR |= (3<<20)|(3<<22) 开 CP10/CP11（官方 system 同款）；
//   * **TrustZone 关闭态**：device header 未定义 __ARM_FEATURE_CMSE=3 → RCC/FLASH/
//     GPIOA/PWR/USART2 全别名到 _NS（默认非安全区 FLASH 0x08000000 / SRAM
//     0x20000000）；pdsc 里另有 secure 别名 0x0C000000/0x30000000，生成代码只走 NS。
//   * 向量布局：M33 核心异常 = v7-M 16 项 **+ SecureFault@槽7**（官方
//     startup_stm32l552xx.S 实锤：UsageFault 后是 SecureFault，再 3 保留、SVC@11、
//     DebugMon@12、保留、PendSV、SysTick）——coreVectorLayoutFor 需加 M33 专属分支。
//   * 时钟 110 MHz（L5 上限）：MSI 4M ÷M(1) ×N(55) ÷R(2) = 110M（官方 pack 自带
//     stm32l5xx_helper.c 达标解）；PLL 在 RCC_PLLCFGR 单寄存器且编码三方向——
//     PLLM 写 M-1@4、PLLN 写**直接值**@8、PLLR 写 **(R/2)-1**@25 + PLLREN@24
//     （非 G0 的 R-1！HAL 读回 pllm+1/plln/(pllr+1)*2 实锤）；VCO∈[64,344] MHz；
//   * >80 MHz 必需 VOS Range 0：先开 PWR 时钟（APB1ENR1@28）、PWR_CR1_VOS 清零
//     （VOS0=0U）、等 PWR_SR2_VOSF 清零、关 PWR 时钟；
//   * 两段式提速：AHB 先 DIV2 + FLASH 3WS 切 PLL，再 DIV1 + 5WS（官方 helper 同款，
//     避免超过 110M 下冲）；L5 的 FLASH_ACR 只有 LATENCY 4 位（**无 PRFTEN**，
//     与 F0/G0/F4 都不同）；调试外设 DBGMCU 存在（成员 APB1FZR1 带 R，位宏
//     DBGMCU_APB1FZR1_DBG_*，同 F0 非 G0）；
//   * GPIO 端口时钟 **AHB2ENR**（非 F0 的 AHBENR / G0 的 IOPENR / F4 的 AHB1ENR）；
//     USART1 时钟 APB2ENR@14、USART2 在 APB1ENR1@17；
//   * USART 新式 ISR/TDR（同 F7/G0），但**裸 TXE 位 USART_ISR_TXE@7**（G0 是
//     TXE_TXFNF 合并位）；引脚实盘（官方 HAL gpio_ex.h）：USART1=PA9/PA10 AF7、
//     USART2=PA2/PA3 AF3。
// L5 只做 REG——pack（DFP 1.4.0）带完整 CubeL5 资产但 LL/HAL 模板未扩，由
// deviceSupportError/cubeDeviceDefine 自动拒绝（与 F7/H7/G0 同口径）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM33L5Profile : public ICoreProfile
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
