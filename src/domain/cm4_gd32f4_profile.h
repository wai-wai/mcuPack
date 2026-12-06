// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第十四站：第十五份内核档案 —— Cortex-M4F + GD32F4xx（REG 模板，v2.85）。
//
// GD32F4xx（GigaDevice.GD32F4xx_DFP 3.5.0，pack 已在 tools/）是本项目**第二份
// GD 宏式寄存器档案**（第一份是 GD32E23x/v2.79）：全部外设寄存器是 GD 宏式
// （REG32(base+offset) 函数宏 + RCU_xxx_EN 位宏），无 RCC->/USART-> 结构体写法。
// 与 GD32E23x 同 API 体系但内核/时钟/外设差异大，离线真编译验证（tools/gd32f4_exp，
// 三源 0 警告 + 1408B hard-float ELF，-mcpu=cortex-m4 -mfpu=fpv4-sp-d16）：
//   * 内核 M4F：core_cm4.h、armv7e-m + FPv4-SP FPU、multilib thumb/v7e-m+fp/hard、
//     hard-float ABI（与 ST F4 档案同档）；有 VTOR（写 &__MCUPACK_ACTIVE_BASE，ld 锚点）；
//   * startup 核心异常 16 项 = v7-M 布局（同 F4/F7），设备向量 GD32F407 82 项；
//   * 时钟 200 MHz = HXTAL 25 MHz / PSC25 × N400 / P2 —— 独立 RCU_PLL 寄存器
//     （F4 家族式：PSC 低 6 位直写、N<<6、P 写 (P>>1)-1<<16、Q<<24、PLLSEL@22），
//     非 E23x 的 CFG0 PLLMF 查表；SYSCLK 走 PLLP（RCU_CKSYSSRC_PLLP=CFG0_SCS(2)，
//     等 RCU_SCSS_PLLP），非 E23x 的 3 值 PLL=2；
//   * 升压三步（>200MHz 必需）：PMU_CTL_LDOVS → PLL 后 HDEN 等 HDRF → HDS 等
//     HDSRF（PMU 外设，E23x 无此流程）——PMU 时钟在 RCU_APB1EN_PMUEN；
//   * 总线分频在 CFG0：AHBPSC@4..7、APB1PSC@10..12、APB2PSC@13..15（位宽/位置
//     与 E23x 的 APB1@8..10/APB2@11..13 不同）；168M 档 AHB=DIV1/APB1=DIV4/APB2=DIV2；
//   * FLASH：GD32F4 官方 system 文件**不配等待周期**（FMC_WS 复位值覆盖全频段，
//     且 FMC 无 PFEN 预取位——与 E23x 有 PFEN 不同），严格跟随官方不碰 FMC；
//   * 端口时钟在 RCU_AHB1EN（PAEN@0..PIEN@8，端口 A~I——GD32F407 LQFP144 全端口），
//     E23x 是 RCU_AHBEN（仅 A/B/C/F）；
//   * GPIO 宏式同 E23x：GPIO_CTL 2bit/pin、GPIO_PUD 2bit/pin、GPIO_AFSEL0/1
//     4bit/pin、翻转 GPIO_TG；
//   * USART：USART0 在 RCU_APB2EN_USART0EN@4、USART1 在 RCU_APB1EN_USART1EN@17；
//     状态寄存器叫 USART_STAT0（TBE@7，E23x 叫 USART_STAT）、数据口是共享
//     USART_DATA（同 STM32F4/F1 经典 DR，非 E23x 的 TDATA/RDATA 分离）；
//     波特率 16 过采样 USART_BAUD(x) = (uclk + baud/2) / baud；
//   * 引脚：USART0=PA9/PA10 AF7、USART1=PA2/PA3 AF7（GD32F407 与 STM32F407
//     引脚兼容，标准 AF7；E23x 是 AF1/AF4）；
//   * 设备头是"壳 + 全家桶"：gd32f4xx.h include gd32f4xx_libopt.h → libopt include
//     Firmware/Peripherals/inc 的 20+ 外设头，但都在 Include 同目录（已随 pack 拷齐，
//     与 E23x 的 libopt 在 Device/Template 不同）——无需 extraHeaderDirs；
//   * 器件选择宏 GD32F407（设备头第 56 行 #error 强制；pdsc compile@define 提供）。
// GD32F4 只做 REG——GD 固件库是自有 API 体系（gd32f4xx_*.c），模板不兼容，
// LL/HAL 由 deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM4Gd32f4Profile : public ICoreProfile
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
