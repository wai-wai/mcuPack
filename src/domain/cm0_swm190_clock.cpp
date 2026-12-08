// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.174 §6.6.33：CM0Swm190 档案的时钟树半边 —— SWM190 的 REG 固定档，
// **内部 HRC 48 MHz**（官方 system_SWM190.c 的 SYS_CLK=SYS_CLK_48MHz 默认档），
// pdsc Dclock=64M 仅记上限（PLL 输出，首版不碰）。结构照抄官方：
//   * SYS->HRCCR ON@0 / DBL@1（0=24M、1=48M）；
//   * SYS->CLKSEL SYS@0（0=CLK_DIVx / 1=HRC）、CLK@2（0 LRC/1 PLL/
//     2 XTAL_32K/3 XTAL/4 HRC）、CLKDIVx@1（0=÷1 / 1=÷8）——48M 档只写
//     HRCCR + SYS@0，不写 CLKDIVx_ON（那是 3M/6M 档的活）；
//   * 官方 switchTo24/48MHz 直接写 HRCCR 再把 SYS 切到 HRC，不先切 LRC
//     （与 SWM181 的 switchToRC24/48MHz 纪律不同，照抄官方）；
//   * M0 无向量表重定位寄存器 —— SystemInit 不写该锚点；
//   * SystemInit 官方只做 SYS->CLKEN0 |= ANAC@25（模拟单元供电）；
//   * SystemCoreClockUpdate 按 CLKSEL/HRCCR/CLKDIVx 实际位回读，分支表与
//     官方同款（__HSI=24M / __LSI=32K / __HSE=24M / PLL 公式按本地常量）。

#include "cm0_swm190_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Swm190Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                             const QString &deviceName) const
{
    // 单主频档：48M。hseHz/deviceName 不参与计算（内部 HRC 入口），只进注释留痕
    // ——避免"传了 HSE 8M 却按外部晶振生成"的误读。
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * SWM190 REG 固定档：内部 HRC 48 MHz（SYS->HRCCR ON|DBL →");
    out << QStringLiteral(" * SYSCLK=HRC），官方 system_SWM190.c 默认 SYS_CLK_48MHz 同款；");
    out << QStringLiteral(" * pdsc Dclock=64M 是 PLL 上限，首版不碰 PLL/XTAL/DIVx。");
    out << QStringLiteral(" * HSE=%1 Hz 参数仅留痕——本档案时钟源是内部 HRC，忽略外部晶振。")
               .arg(hseHz);
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QStringLiteral("#define MCU_PLL_IN_DIV  6u    /* 官方 PLL_IN_DIV */");
    out << QStringLiteral("#define MCU_PLL_FB_DIV  30u   /* 官方 PLL_FB_DIV */");
    out << QStringLiteral("#define MCU_PLL_OUT_DIV 0u    /* 0=8 分频，官方 PLL_OUT_DIV8 */");
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 24000000u;   /* 官方 __HSI 初值，由 SystemClock_Config 切到 48M */");
    out << QStringLiteral("uint32_t CyclesPerUs = 24u;");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：内部 RC 无起振失败路径，恒 0——保留给渲染器/其它档案同口径 */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // ---- SystemCoreClockUpdate：按 CLKSEL/HRCCR/CLKDIVx 实际位回读（官方同款分支表）----
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (SYS->CLKSEL & SYS_CLKSEL_SYS_Msk) {                 /* SYSCLK <= HRC */");
    out << QStringLiteral("        SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 48000000u : 24000000u;");
    out << QStringLiteral("    } else {                                               /* SYSCLK <= CLK_DIVx */");
    out << QStringLiteral("        switch ((SYS->CLKSEL & SYS_CLKSEL_CLK_Msk) >> SYS_CLKSEL_CLK_Pos) {");
    out << QStringLiteral("        case 0:  SystemCoreClock = 32000u; break;            /* LRC */");
    out << QStringLiteral("        case 1:                                              /* PLL（首版不启用，保留回读公式） */");
    out << QStringLiteral("            SystemCoreClock = (SYS->PLLCR & SYS_PLLCR_INSEL_Msk)");
    out << QStringLiteral("                              ? ((SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 48000000u : 24000000u)");
    out << QStringLiteral("                              : MCU_HSE_HZ;");
    out << QStringLiteral("            SystemCoreClock = SystemCoreClock / MCU_PLL_IN_DIV * MCU_PLL_FB_DIV * 4u");
    out << QStringLiteral("                              / (2u << (2u - MCU_PLL_OUT_DIV));");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        case 2:  SystemCoreClock = 32000u; break;            /* XTAL_32K */");
    out << QStringLiteral("        case 3:  SystemCoreClock = MCU_HSE_HZ; break;        /* XTAL */");
    out << QStringLiteral("        case 4:                                              /* HRC */");
    out << QStringLiteral("            SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 48000000u : 24000000u;");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        default: SystemCoreClock = 24000000u; break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        if (SYS->CLKSEL & SYS_CLKSEL_CLK_DIVx_Msk)");
    out << QStringLiteral("            SystemCoreClock /= 8u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CyclesPerUs = SystemCoreClock / 1000000u;");
    out << QStringLiteral("}");
    out << QString();
    // ---- RC24/48M 双档（官方 switchTo24MHz / switchTo48MHz 逐句照抄）----
    out << QStringLiteral("void switchTo24MHz(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_ON_Pos) | (0u << SYS_HRCCR_DBL_Pos);   /* HRC = 24 MHz */");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos);   /* SYSCLK <= HRC */");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void switchTo48MHz(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_ON_Pos) | (1u << SYS_HRCCR_DBL_Pos);   /* HRC = 48 MHz */");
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
    // ---- SystemClock_Config：main 调用的入口，目标 48M ----
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    volatile uint32_t i;");
    out << QStringLiteral("    switchTo48MHz();   /* 48 MHz = HRC 24M ×2（SYS_HRCCR_DBL@1） */");
    out << QStringLiteral("    for (i = 0; i < 10000u; ++i) {   /* 官方稳定等待（HRC 无 LOCK 位） */");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClockUpdate();");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
