// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第十一站：第十二份内核档案 —— Cortex-M33 + STM32H5（REG 模板，v2.82）。
//
// STM32H5（Keil.STM32H5xx_DFP 1.3.0；2.0.0 changelog 明确 "Removed compile device
// header"，同 U5/F7/H7 先例须取 2.0.0 前的旧版）是 ST 第三代 M33（TrustZone +
// FPU + MPU + DSP）。设备头是"壳 + 分发"结构：stm32h5xx.h 按 define（STM32H563xx）
// include stm32h563xx.h，双拷/向量抽取走 v2.76 泛化路径零改动。落地前离线真编译
// 验证（tools/h5_exp，三源 C 形态 startup -Wall -Wextra 0 警告 + 11KB hard-float
// ELF，armv8-m.main + FPv5/FP-D16 + VFP hard-float ABI 实锤），与 U5 的差异：
//   * 内核 M33：同 U5/L5（core_cm33.h + armv8-m.main + FPv5-SP FPU fpv5-sp-d16 hard、
//     有 VTOR 写 &__MCUPACK_ACTIVE_BASE（ld 锚点）、CPACR 开 CP10/CP11、TrustZone 关闭态外设全 _NS 别名、
//     向量 16 项 + SecureFault@槽7）；设备异常名 PVD_AVD（U5 是 PVD_PVM）、有 RAMCFG；
//   * **时钟 250 MHz**（H5 上限，U5 是 160 MHz）：HSE25 ÷M(5) ×N(100) ÷P(2) = 250M
//     （VCO=500MHz WIDE。官方 system_stm32h5xx_s.c 的 SystemCoreClockUpdate 实锤编码：
//     M 直接写值 5（U5 是 M-1）、N 写 N-1=99、SYSCLK 走 P 输出=P-1=1（U5 走 R）；
//     PLL1SRC=HSE(11b)（U5 是 HSI(10b)）；新增 VCOSEL 位=WIDE(0)。ST 社区 CubeMX
//     250MHz 达标解 SCALE0 + FLASH_LATENCY_5 同款）；
//   * **电压档 PWR->VOSCR.VOS=SCALE0=0b11@bit4**（U5 是 VOSR.VOS）；等 VOSSR.ACTVOSRDY@13
//     （U5 是 SVMSR.ACTVOSRDY）；**H5 无 PWR 时钟使能位**（U5 是 AHB3ENR.PWREN）；
//   * FLASH **LATENCY_5WS** + PRFTEN（U5 是 LATENCY_4WS）；单段式一步到位；
//   * **CFGR1/CFGR2 分离**同 U5，但 H5 CFGR2 **有 PPRE3 位宏@12**（U5 无 PPRE3 位宏）；
//   * GPIO 端口时钟 **AHB2ENR**（U5 是 AHB2ENR1；L5 也是 AHB2ENR）；
//     USART1 时钟 APB2ENR@14（同 U5）、USART2 在 **APB1LENR@17**（U5 是 APB1ENR1）；
//   * USART 新式 ISR/TDR（同 U5/L5/F7），裸 TXE@7；引脚实盘（官方 HAL gpio_ex.h）：
//     USART1=PA9/PA10 AF7、USART2=PA2/PA3 **AF7**（U5 是 AF3）；
//   * USART 时钟源默认 PCLK（CCIPR1.USARTxSEL 复位 0），无需选 PLL2Q/3Q。
// H5 只做 REG——pack（DFP 1.3.0）带 CubeH5 HAL 资产但 LL/HAL 模板未扩，由
// deviceSupportError/cubeDeviceDefine 自动拒绝（与 F7/H7/G0/L5/U5 同口径）。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM33H5Profile : public ICoreProfile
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
