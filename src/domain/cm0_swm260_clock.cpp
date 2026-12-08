// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.177 §6.6.40：CM0Swm260 档案的时钟树半边 —— SWM260 的 REG 固定档，
// **内部 HRC 48 MHz**（SYS->HRCCR ON|DBL → SYSCLK=HRC 直连），官方默认档
// SYS_CLK_48MHz（非 PLL——PLL 存在但是 switchToPLL 分支的事，首版不碰）。
// 结构照抄官方 system_SWM260.c：
//   * SYS->HRCCR ON@0 / DBL@1（0=24M、1=48M；__HSI=24M，
//     官方 switchTo24MHz / switchTo48MHz 只写 HRCCR + SYS@0）；
//   * SYS->CLKSEL SYS@0（0=CLK_DIVx / 1=HRC 直连）、CLK_DIVx@1（0=÷1/1=÷8，
//     用前需 SYS->CLKDIVx_ON=1——260 特有开关注册）、CLK@2 3bit 分支表
//     （0 LRC/1 PLL/2 XTAL_32K/3 XTAL/4 HRC——注意 case 1 是 PLL，与 201 的
//     "无 case 1"不同）；48M 档只写 HRCCR + SYS@0，不碰 CLKDIVx_ON；
//   * SystemCoreClockUpdate 在 >48M 时直写 *(volatile uint32_t*)0x4004A010
//     |= 2<<16 的 Flash 适应位（同 201 直写风格、非 211 ROM IAP；官方注释
//     "Flash适应72MHz"，默认 48M 不触发但逐句照抄）；
//   * M0 无向量表重定位寄存器 —— SystemInit 不写该锚点；
//   * SystemInit 官方极简：只做 SYS->CLKEN0 |= ANAC（模拟单元供电）+
//     switchTo48MHz + update——无 211 的 BACKUP[3]/PGACR/FMC Cache 全套；
//   * HSE 参数仅留痕（内部 RC 入口，忽略外部晶振）。

#include "cm0_swm260_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Swm260Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                             const QString &deviceName) const
{
    // 单主频档：48M。hseHz/deviceName 不参与计算（内部 HRC 入口），只进注释留痕
    // ——避免"传了 HSE 8M 却按外部晶振生成"的误读。
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * SWM260 REG 固定档：内部 HRC 48 MHz（SYS->HRCCR ON|DBL →");
    out << QStringLiteral(" * SYSCLK=HRC 直连），官方 system_SWM260.c 的 switchTo48MHz 同款；");
    out << QStringLiteral(" * pdsc Dclock=64M 是 PLL/XTAL 档上限，首版不碰 DIVx/XTAL/PLL");
    out << QStringLiteral(" * （官方默认档即 SYS_CLK_48MHz）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数仅留痕——本档案时钟源是内部 HRC，忽略外部晶振。")
               .arg(hseHz);
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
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
    out << QStringLiteral("        case 2:  SystemCoreClock = 32000u; break;            /* XTAL_32K */");
    out << QStringLiteral("        case 3:  SystemCoreClock = MCU_HSE_HZ; break;        /* XTAL */");
    out << QStringLiteral("        case 4:                                              /* HRC */");
    out << QStringLiteral("            SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 48000000u : 24000000u;");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        default: SystemCoreClock = 24000000u; break;         /* case 1=PLL 首版不走 */");
    out << QStringLiteral("        }");
    out << QStringLiteral("        if (SYS->CLKSEL & SYS_CLKSEL_CLK_DIVx_Msk)");
    out << QStringLiteral("            SystemCoreClock /= 8u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 官方逐句照抄：>48M 时写 Flash 适应位（官方注释\"Flash适应72MHz\"） */");
    out << QStringLiteral("    if (SystemCoreClock > 48000000u) {");
    out << QStringLiteral("        *((volatile uint32_t *)0x4004A010u) |= (2u << 16);");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CyclesPerUs = SystemCoreClock / 1000000u;");
    out << QStringLiteral("}");
    out << QString();
    // ---- 24/48M 双档（官方 switchTo24MHz / switchTo48MHz 逐句照抄）----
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
    // ---- SystemClock_Config：main 调用的入口，目标 48M（官方默认档）----
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    volatile uint32_t i;");
    out << QStringLiteral("    switchTo48MHz();   /* 48 MHz = HRC 24M ×2（SYS_HRCCR_DBL@1） */");
    out << QStringLiteral("    for (i = 0; i < 10000u; ++i) {   /* 官方稳定等待（HRC 无 LOCK 位） */");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClockUpdate();   /* 48M 不触发 >48M 的 Flash 适应分支，照官方顺序保留 */");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
