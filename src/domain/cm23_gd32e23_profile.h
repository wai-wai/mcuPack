// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.4.4 家族落地第八站：第九份内核档案 —— Cortex-M23 + GD32E23x（REG 模板，v2.79）。
//
// GD32E23x（GigaDevice.GD32E23x_DFP 2.6.0，官网 AddOn 直链取）是本项目**第一个
// 非 ST 寄存器 API 体系的档案**：全部外设寄存器是 GD 宏式（REG32(base+offset)
// 函数宏 + RCU_xxx_EN 位宏），没有 RCC->/USART-> 结构体写法。与 APM32E1 的
// "证伪"（v2.73 实验回退）不同——那次是想复用 ST 风格生成代码而设备头不兼容；
// 这次明确按 GD 宏式写专属三件套，离线真编译验证（tools/gd32e23_exp，三源
// 0 警告 + 链接 940B armv8-m.base ELF，-mcpu=cortex-m23）：
//   * 内核 M23：core_cm23.h（CMSIS 5.9 独立头）、armv8-m.base、无 FPU 无 MPU
//     无 TrustZone（pdsc Dfpu=0/Dmpu=0/Dtz=NO_TZ）；multilib thumb/v8-m.base/nofp；
//   * M23 有 VTOR（core_cm23.h SCB_Type 有该字段，设备头 __VTOR_PRESENT=1）——
//     SystemInit 写 SCB->VTOR = &__MCUPACK_ACTIVE_BASE（ld 锚点）；
//   * startup 核心异常 16 项 = M0+ 布局（官方 startup_gd32e23x.s 实锤：
//     HardFault 与 SVC 间 7 保留、SVC 后 2 保留）；
//   * 时钟 72 MHz = HXTAL(8M) ×9（RCU_CFG0：PLLMF 5 位编码 = 倍频-2，
//     RCU_PLL_MUL9 = CFG0_PLLMF(7)；PLLSEL@16 选 HXTAL）；SCS 3 值编码
//     IRC8M=0/HXTAL=1/PLL=2（官方序列切 PLL 后等 SCSS=0x8）；AHB 先 DIV4
//     再官方 RCU_MODIFY_UP_2 逐步 DIV2→DIV1；APB1=APB2=DIV1（GD32E230 无
//     F1 的 APB1 36M 上限，两口 APB 都跑 72M）；
//   * FLASH 等待：FMC_WS WSCNT 3 位@0..2（72M=WS_WSCNT_2）+ PFEN@4 预取
//     （寄存器名 FMC_WS，非 ST 的 FLASH_ACR）；
//   * 调试外设宏叫 DBG_CTL0/DBG_CTL1（无结构体），位宏带下划线
//     DBG_CTL0_WWDGT_HOLD/DBG_CTL0_FWDGT_HOLD；
//   * GPIO 宏式：模式 2bit/pin 在 GPIO_CTL（IN=0/OUT=1/AF=2/ANA=3）、上下拉
//     2bit/pin 在 GPIO_PUD、AF 4bit/pin 在 GPIO_AFSEL0/1（pin<8→AFSEL0）、
//     翻转用 GPIO_TG（寄存器式翻转，非 ODR 异或）、输出电平在 GPIO_OCTL；
//     端口时钟在 RCU_AHBEN（PAEN@17/PBEN@18/PCEN@19/PFEN@22——端口 A/B/C/F）；
//   * USART：USART0 在 RCU_APB2EN@14、USART1 在 RCU_APB1EN@17；发送轮询位
//     USART_STAT_TBE@7（经典 SR 风格）、数据口 USART_TDATA/USART_RDATA（分离）；
//     波特率 16 过采样 USART_BAUD(x) = (uclk + baud/2) / baud（官方
//     usart_baudrate_set 实锤）；USART0 时钟源 RCU_CFG2_USART0SEL 默认 = APB2；
//   * 引脚实盘（GD32E230 datasheet + 官方固件库 demo）：USART0 TX=PA9/RX=PA10
//     AF1；USART1 TX=PA2/RX=PA3 AF4（datasheet 括号编号 USART1_TX(4)——
//     网上部分博客写 AF1 是错的，以 datasheet 为准）；
//   * 设备头是"壳 + 全家桶"：gd32e23x.h include gd32e23x_libopt.h（在 pack
//     Device/Template，不在 Include）→ FamilyTraits.extraHeaderDirs 补拷
//     Template + Peripherals/inc 两目录（本项目拷贝机制首用）。
// GD32E23x 只做 REG——固件库是 GD 自有 API 体系（gd32e23x_*.c），模板不兼容，
// LL/HAL 由 deviceSupportError 自动拒绝。

#pragma once

#include "core_profile.h"

namespace McuPack::Domain {

class CM23Gd32e23Profile : public ICoreProfile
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
