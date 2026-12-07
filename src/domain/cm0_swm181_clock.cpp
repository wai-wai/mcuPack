// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.172 §6.6.30：CM0Swm181 档案的时钟树半边 —— SWM181 的 REG 固定档，
// **内部 HRC 48 MHz**（pdsc Dclock=48M），HSE 参数仅注释留痕。结构照抄
// 官方 system_SWM181.c 的 RC24/48M 双档切换纪律（v2.170 的 M56 双限时 +
// g_mcupack_clock_failed 降级标志保留，但内部 RC 无起振等待，标志恒 0）：
//   * SYS->HRCCR EN@0 / DBL@1（0=24M、1=48M）；
//   * SYS->CLKSEL LFCK@0（0 LRC/1 XTAL）、HFCK@1（0 HRC/1 HRC÷4）、
//     SYS@2（0 LFCK/1 HFCK）——改 HRC 频率前若当前 SYSCLK 是 HFCK，
//     官方要求先切到稳定的 LRC 32K，改完再切回 HFCK；
//   * 官方稳定等待是 for(i=0;i<10000;i++)，照抄（HRC 无 PLL LOCK 位）；
//   * M0 无向量表重定位寄存器 —— SystemInit 不写该锚点（与 M3/M4/M7 档案的关键差异）；
//   * SystemCoreClockUpdate 按 CLKSEL/HRCCR 实际位回读，和官方同款分支表
//     （__HSI=24M / __LSI=32K / __HSE=24M）。

#include "cm0_swm181_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Swm181Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                             const QString &deviceName) const
{
    // 单主频档：48M。hseHz/deviceName 不参与计算（内部 HRC 入口），只进注释留痕
    // ——避免"传了 HSE 8M 却按外部晶振生成"的误读。
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * SWM181 REG 固定档：内部 HRC 48 MHz（SYS->HRCCR EN|DBL →");
    out << QStringLiteral(" * HFCK=HRC → SYSCLK），官方 system_SWM181.c 同款；HRC 无 PLL");
    out << QStringLiteral(" * LOCK 位，切换后按官方 for(10000) 等稳定。");
    out << QStringLiteral(" * HSE=%1 Hz 参数仅留痕——本档案时钟源是内部 HRC，忽略外部晶振。")
               .arg(hseHz);
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 24000000u;   /* 官方 __HSI 初值，复位实际 LRC 32K，由 SystemClock_Config 切到 48M */");
    out << QStringLiteral("uint32_t CyclesPerUs = 24u;");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：内部 RC 无起振失败路径，恒 0——保留给渲染器/其它档案同口径 */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // ---- SystemCoreClockUpdate：按 CLKSEL/HRCCR 实际位回读（官方 system_SWM181.c 同款 4 路）----
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (SYS->CLKSEL & SYS_CLKSEL_SYS_Msk) {                 /* SYSCLK <= HFCK */");
    out << QStringLiteral("        if (SYS->CLKSEL & SYS_CLKSEL_HFCK_Msk)              /* HFCK <= HRC/4 */");
    out << QStringLiteral("            SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 12000000u : 6000000u;");
    out << QStringLiteral("        else                                               /* HFCK <= HRC */");
    out << QStringLiteral("            SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 48000000u : 24000000u;");
    out << QStringLiteral("    } else {                                               /* SYSCLK <= LFCK */");
    out << QStringLiteral("        SystemCoreClock = (SYS->CLKSEL & SYS_CLKSEL_LFCK_Msk) ? MCU_HSE_HZ : 32000u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CyclesPerUs = SystemCoreClock / 1000000u;");
    out << QStringLiteral("}");
    out << QString();
    // ---- RC24/48M 双档（官方 switchToRC24MHz / switchToRC48MHz 逐句照抄）----
    out << QStringLiteral("void switchToRC24MHz(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_EN_Pos) | (0u << SYS_HRCCR_DBL_Pos);   /* HRC = 24 MHz */");
    out << QStringLiteral("    SYS->CLKSEL &= ~SYS_CLKSEL_HFCK_Msk;   /* HFCK <= HRC */");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos); /* SYSCLK <= HFCK */");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void switchToRC48MHz(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_EN_Pos) | (1u << SYS_HRCCR_DBL_Pos);   /* HRC = 48 MHz */");
    out << QStringLiteral("    SYS->CLKSEL &= ~SYS_CLKSEL_HFCK_Msk;   /* HFCK <= HRC */");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos); /* SYSCLK <= HFCK */");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemInit：M0 无 VTOR，只做官方的 OSC 时钟使能 ----
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M0 无向量表重定位寄存器——不写锚点（与 M3/M4/M7 档案的关键差异） */");
    out << QStringLiteral("    SYS->CLKEN |= (1u << SYS_CLKEN_OSC_Pos);   /* 官方 SystemInit 同款 */");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemClock_Config：main 调用的入口，目标 48M ----
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    volatile uint32_t i;");
    out << QStringLiteral("    /* 官方纪律：当前 SYSCLK 是 HFCK 时，改 HRC 频率前先切到稳定 LRC 32K */");
    out << QStringLiteral("    if (SYS->CLKSEL & SYS_CLKSEL_SYS_Msk) {");
    out << QStringLiteral("        SYS->LRCCR = (1u << SYS_LRCCR_EN_Pos);");
    out << QStringLiteral("        SYS->CLKSEL &= ~(1u << SYS_CLKSEL_LFCK_Pos);");
    out << QStringLiteral("        SYS->CLKSEL &= ~(1u << SYS_CLKSEL_SYS_Pos);");
    out << QStringLiteral("        for (i = 0; i < 10000u; ++i) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    switchToRC48MHz();   /* 48 MHz = HRC 24M ×2（SYS_HRCCR_DBL@1） */");
    out << QStringLiteral("    for (i = 0; i < 10000u; ++i) {   /* 官方稳定等待（HRC 无 LOCK 位） */");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClockUpdate();");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
