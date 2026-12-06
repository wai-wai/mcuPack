// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第十站：第十一份内核档案 —— Cortex-M33 + STM32U5（REG 模板，v2.81）。
//
// STM32U5（Keil.STM32U5xx_DFP 2.2.1；3.0.0+ 移除了 compile device header，
// 同 F7/H7 先例须取旧版）是 ST 第二代 M33（TrustZone + FPU + MPU + DSP，含 EPOD
// booster）。设备头是"壳 + 分发"结构：stm32u5xx.h 按 define（STM32U575xx）include
// stm32u575xx.h，双拷/向量抽取走 v2.76 泛化路径零改动。落地前离线真编译验证
// （tools/u5_exp，三源 C 形态 startup -Wall -Wextra 0 警告 + 11KB hard-float ELF，
// __ARM_ARCH_8M_MAIN__ + FPv5/FP-D16 + VFP hard-float ABI 实锤），与 L5 的差异：
//   * 内核 M33：同 L5（core_cm33.h + armv8-m.main + FPv5-SP FPU fpv5-sp-d16 hard、
//     有 VTOR 写 &__MCUPACK_ACTIVE_BASE（ld 锚点）、CPACR 开 CP10/CP11、TrustZone 关闭态外设全 _NS 别名、
//     向量 16 项 + SecureFault@槽7）；
//   * **时钟 160 MHz**（U5 上限，L5 是 110 MHz）：HSI16 ÷M(1) ×N(10) ÷R(1) = 160M
//     （ST 社区 CubeMX 生成代码实锤：PLLM=1/N=10/R=1/MBOOST=DIV4/RGE=1/SCALE1/
//     FLASH_LATENCY_4）。PLL 改成 **H7 家族式三输出 PLL1CFGR + PLL1DIVR**：
//     M 写 M-1@8、N 写 N-1@0、R 写 R-1@24（含 MBOOST@12/RGE@2/PLL1REN@18），
//     非 L5 的单 PLLCFGR + N 直接 + (R/2)-1；PLL1SRC=HSI(10b)；
//   * **电压档 PWR->VOSR.VOS** 且 SCALE1=VOS0|VOS1=0b11（L5 是 PWR_CR1.VOS 清零）；
//     PWR 时钟在 **AHB3ENR.PWREN**（L5 是 APB1ENR1）；等 VOSRDY=PWR_SVMSR.ACTVOSRDY
//     （L5 是 SR2_VOSF）；
//   * FLASH 有 **PRFTEN**（L5 无）；单段式直接 LATENCY_4WS（U5 单档 160MHz，
//     非 L5 的 3WS→5WS 两段式）；
//   * **CFGR1/CFGR2 分离**：SW/SWS 在 CFGR1（2 位，PLL=3，L5 是单 CFGR 4 值编码），
//     HPRE/PPRE1/PPRE2 在 CFGR2（U5 无 PPRE3 位宏，APB3 分频在 RCC_CFGR3）；
//   * GPIO 端口时钟 **AHB2ENR1**（L5 是 AHB2ENR，无 1）；
//     USART1 时钟 APB2ENR@14、USART2 在 APB1ENR1@17（同 L5）；
//   * USART 新式 ISR/TDR（同 L5/F7/G0），裸 TXE@7；引脚实盘（官方 HAL gpio_ex.h）：
//     USART1=PA9/PA10 AF7、USART2=PA2/PA3 AF3（同 L5）。
// U5 只做 REG——pack（DFP 2.2.1）带 CubeU5 资产但 LL/HAL 模板未扩，由
// deviceSupportError/cubeDeviceDefine 自动拒绝（与 F7/H7/G0/L5 同口径）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM33U5Profile : public ICoreProfile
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
