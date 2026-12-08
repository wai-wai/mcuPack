// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.175 §6.6.36：CM0Swm201 档案的时钟树半边 —— SWM201 的 REG 固定档，
// **内部 HRC 60 MHz**（SYS->HRCCR ON|DBL → SYSCLK=HRC），与 SWM190 的 48M 档
// 同代寄存器但主频不同。结构照抄官方 system_SWM201.c：
//   * SYS->HRCCR ON@0 / DBL@1（0=30M、1=60M；
//     __HSI=30M，官方 switchTo30MHz / switchTo60MHz 只写 HRCCR + SYS@0）；
//   * SYS->CLKSEL SYS@0（0=CLK_DIVx / 1=HRC）、CLK@2（0 LRC/2 LSE/3 HSE/
//     4 HRC，注意**没有 case 1**）、CLKDIVx@1（0=÷1 / 1=÷8）——60M 档只写
//     HRCCR + SYS@0，不写 CLKDIVx_ON（那是 3M75/7M5 档的活）；
//   * SystemCoreClockUpdate 在 >48M 时写 *(volatile uint32_t*)0x4004A010
//     的 Flash 适应位（官方实锤，60M 必需，不写会跑飞）——这是与 SWM190 时钟
//     档案最关键的区别；
//   * M0 无向量表重定位寄存器 —— SystemInit 不写该锚点；
//   * SystemInit 官方只做 SYS->CLKEN0 |= ANAC@25（模拟单元供电）；
//   * HSE 参数仅留痕（内部 RC 入口，忽略外部晶振）。

#include "cm0_swm201_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Swm201Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                             const QString &deviceName) const
{
    // 单主频档：60M。hseHz/deviceName 不参与计算（内部 HRC 入口），只进注释留痕
    // ——避免"传了 HSE 8M 却按外部晶振生成"的误读。
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * SWM201 REG 固定档：内部 HRC 60 MHz（SYS->HRCCR ON|DBL →");
    out << QStringLiteral(" * SYSCLK=HRC），官方 system_SWM201.c 的 switchTo60MHz 同款；");
    out << QStringLiteral(" * pdsc Dclock=60M 即上限，首版不碰 DIVx/XTAL/PLL（SWM201 无 PLL）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数仅留痕——本档案时钟源是内部 HRC，忽略外部晶振。")
               .arg(hseHz);
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QStringLiteral("uint32_t SystemCoreClock = 30000000u;   /* 官方 __HSI 初值，由 SystemClock_Config 切到 60M */");
    out << QStringLiteral("uint32_t CyclesPerUs = 30u;");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：内部 RC 无起振失败路径，恒 0——保留给渲染器/其它档案同口径 */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // ---- SystemCoreClockUpdate：按 CLKSEL/HRCCR/CLKDIVx 实际位回读（官方同款分支表）----
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (SYS->CLKSEL & SYS_CLKSEL_SYS_Msk) {                 /* SYSCLK <= HRC */");
    out << QStringLiteral("        SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 60000000u : 30000000u;");
    out << QStringLiteral("    } else {                                               /* SYSCLK <= CLK_DIVx */");
    out << QStringLiteral("        switch ((SYS->CLKSEL & SYS_CLKSEL_CLK_Msk) >> SYS_CLKSEL_CLK_Pos) {");
    out << QStringLiteral("        case 0:  SystemCoreClock = 32000u; break;            /* LRC */");
    out << QStringLiteral("        case 2:  SystemCoreClock = 32000u; break;            /* LSE */");
    out << QStringLiteral("        case 3:  SystemCoreClock = MCU_HSE_HZ; break;        /* HSE */");
    out << QStringLiteral("        case 4:                                              /* HRC */");
    out << QStringLiteral("            SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 60000000u : 30000000u;");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        default: SystemCoreClock = 30000000u; break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        if (SYS->CLKSEL & SYS_CLKSEL_CLK_DIVx_Msk)");
    out << QStringLiteral("            SystemCoreClock /= 8u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 官方实锤：>48M 时写 Flash 适应位，60M 档必需 */");
    out << QStringLiteral("    if (SystemCoreClock > 48000000u) {");
    out << QStringLiteral("        *((volatile uint32_t *)0x4004A010u) |= (2u << 16);");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CyclesPerUs = SystemCoreClock / 1000000u;");
    out << QStringLiteral("}");
    out << QString();
    // ---- 30/60M 双档（官方 switchTo30MHz / switchTo60MHz 逐句照抄）----
    out << QStringLiteral("void switchTo30MHz(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_ON_Pos) | (0u << SYS_HRCCR_DBL_Pos);   /* HRC = 30 MHz */");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos);   /* SYSCLK <= HRC */");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void switchTo60MHz(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_ON_Pos) | (1u << SYS_HRCCR_DBL_Pos);   /* HRC = 60 MHz */");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos);   /* SYSCLK <= HRC */");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemInit：M0 无重定位寄存器，只做官方的 ANAC 时钟使能 ----
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M0 无向量表重定位寄存器——不写锚点（与 M3/M4/M7 档案的关键差异） */");
    out << QStringLiteral("    SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);   /* 官方 SystemInit 同款：模拟单元供电 */");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemClock_Config：main 调用的入口，目标 60M ----
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    volatile uint32_t i;");
    out << QStringLiteral("    switchTo60MHz();   /* 60 MHz = HRC 30M ×2（SYS_HRCCR_DBL@1） */");
    out << QStringLiteral("    for (i = 0; i < 10000u; ++i) {   /* 官方稳定等待（HRC 无 LOCK 位） */");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClockUpdate();   /* >48M 分支会写 0x4004A010 Flash 适应位 */");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
