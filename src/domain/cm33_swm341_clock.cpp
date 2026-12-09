// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.179 §6.6.45：CM33Swm341 档案的时钟树半边 —— SWM341 的 REG 固定档，
// 目标 **SYS_CLK_PLL = 120 MHz**。官方 system_SWM341.c 默认 PLL 源是外部
// XTAL 12M（SYS_PLL_SRC=SYS_CLK_XTAL，__HSE=12MHz，IN3/FB60/OUT÷8=120M），
// 但生成器 hseHz 来自向导（默认 8M）、且无板验证——照抄 XTAL 档会晶振不匹配
// 导致 PLL 死等。故本档改用**内部 HRC 20M → IN_DIV=5 / FB_DIV=60 / OUT=÷8
// = 120M**（PLL 公式与 320 完全相同，VCO=960MHz 落 [600,1400] 合法区），
// hseHz 仅留痕；官方 switchToPLL/PLLInit 逐句等价，切钟路径一致。
//   * SystemCoreClockUpdate：按官方 SYS@0 / CLK_DIVx@1 / CLK[2:4] 分支回读，
//     PLL 档按 HRC 20M/5*60*4/8 得 120M；
//   * Flash 适应 **ROM IAP 三参数五档**（341 专属 0x11000431：
//     cfg0/cfg1/flag=0x0B11FFAC）——30/40/80/120/150 各一对参数；官方
//     SystemInit 先 150 保守 → 切钟 → update → 按实际频率五档；
//   * CM33 **有** VTOR 与 FPU：SystemInit 写 SCB->VTOR 锚点
//     __MCUPACK_ACTIVE_BASE + SCB->CPACR 开 CP10/CP11（官方 FPU_Enable 同款），
//     并开 SYS->CLKEN0 的 ANAC 模拟供电；
//   * PORTM 上下拉修正 + USBPHYCR OPMODE（官方 SystemInit 尾部同款保留）。

#include "cm33_swm341_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

// ROM IAP Flash 参数五档（341 专属函数指针 0x11000431，三参数调用）
void emitFlashParamHelper(QStringList &out)
{
    out << QStringLiteral("/* ROM IAP：Flash 参数五档（341 专属函数指针 0x11000431，cfg0/cfg1/flag 三参数） */");
    out << QStringLiteral("#define MCU_IAP_FLASH_PARAM   ((int (*)(uint32_t, uint32_t, uint32_t))0x11000431u)");
    out << QStringLiteral("#define MCU_IAP_FLASH_FLAG    0x0B11FFACu");
    out << QStringLiteral("static void flash_param_at_xMHz(uint32_t x)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __disable_irq();");
    out << QStringLiteral("    switch (x) {");
    out << QStringLiteral("    case 30u:  MCU_IAP_FLASH_PARAM(0x8949u,  0x0FA1u, MCU_IAP_FLASH_FLAG); break;");
    out << QStringLiteral("    case 40u:  MCU_IAP_FLASH_PARAM(0x8A49u,  0x14A9u, MCU_IAP_FLASH_FLAG); break;");
    out << QStringLiteral("    case 80u:  MCU_IAP_FLASH_PARAM(0xD349u,  0x294Au, MCU_IAP_FLASH_FLAG); break;");
    out << QStringLiteral("    case 120u: MCU_IAP_FLASH_PARAM(0x11C89u, 0x3D6Bu, MCU_IAP_FLASH_FLAG); break;");
    out << QStringLiteral("    case 150u: /* fallthrough */");
    out << QStringLiteral("    default:   MCU_IAP_FLASH_PARAM(0x16589u, 0x4C74u, MCU_IAP_FLASH_FLAG); break;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    __enable_irq();");
    out << QStringLiteral("}");
    out << QString();
}

// SystemCoreClockUpdate：按官方 SYS/CLK_DIVx/CLK[2:4] 分支回读
void emitClockUpdateHelper(QStringList &out)
{
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (SYS->CLKSEL & SYS_CLKSEL_SYS_Msk) {                   /* SYS <= HRC */");
    out << QStringLiteral("        SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 40000000u : 20000000u;");
    out << QStringLiteral("    } else {                                                  /* SYS <= CLK_DIVx */");
    out << QStringLiteral("        switch ((SYS->CLKSEL & SYS_CLKSEL_CLK_Msk) >> SYS_CLKSEL_CLK_Pos) {");
    out << QStringLiteral("        case 0:  SystemCoreClock = 32000u; break;                 /* LRC */");
    out << QStringLiteral("        case 1:                                                  /* PLL */");
    out << QStringLiteral("            SystemCoreClock = (SYS->PLLCR & SYS_PLLCR_INSEL_Msk) ? 20000000u : MCU_HSE_HZ;");
    out << QStringLiteral("            SystemCoreClock = SystemCoreClock / 5u * 60u * 4u / 8u;   /* IN=5/FB=60/OUT=÷8 → 120M */");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        case 2:  SystemCoreClock = 32768u; break;                 /* XTAL_32K */");
    out << QStringLiteral("        case 3:  SystemCoreClock = MCU_HSE_HZ; break;              /* XTAL */");
    out << QStringLiteral("        case 4:  SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 40000000u : 20000000u; break;   /* HRC */");
    out << QStringLiteral("        default: SystemCoreClock = 32000u; break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        if (SYS->CLKSEL & SYS_CLKSEL_CLK_DIVx_Msk)  SystemCoreClock /= 8u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CyclesPerUs = SystemCoreClock / 1000000u;");
    out << QStringLiteral("}");
    out << QString();
}

// 官方 switchTo20MHz / PLLInit / switchToPLL 逐句等价（HRC 源档）
void emitPllHelpers(QStringList &out)
{
    out << QStringLiteral("void switchTo20MHz(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_ON_Pos) | (0u << SYS_HRCCR_DBL_Pos);   /* HRC = 20 MHz */");
    out << QStringLiteral("    for (volatile uint32_t i = 0; i < 20000u; ++i) { }   /* 官方 delay_3ms 同款等待 */");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos);   /* SYS <= HRC */");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void PLLInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_ON_Pos) | (0u << SYS_HRCCR_DBL_Pos);   /* HRC = 20 MHz */");
    out << QStringLiteral("    for (volatile uint32_t i = 0; i < 20000u; ++i) { }");
    out << QStringLiteral("    SYS->PLLCR |= (1u << SYS_PLLCR_INSEL_Pos);   /* PLL_SRC <= HRC（INSEL@1） */");
    out << QStringLiteral("    SYS->PLLDIV &= ~(SYS_PLLDIV_INDIV_Msk | SYS_PLLDIV_FBDIV_Msk | SYS_PLLDIV_OUTDIV_Msk);");
    out << QStringLiteral("    SYS->PLLDIV |= (5u << SYS_PLLDIV_INDIV_Pos)      /* INDIV@16 */");
    out << QStringLiteral("                | (60u << SYS_PLLDIV_FBDIV_Pos)      /* FBDIV@0 */");
    out << QStringLiteral("                | (0u << SYS_PLLDIV_OUTDIV_Pos);     /* OUTDIV@24：0=÷8 */");
    out << QStringLiteral("    SYS->PLLCR &= ~(1u << SYS_PLLCR_OFF_Pos);");
    out << QStringLiteral("    while (SYS->PLLLOCK == 0u) {   /* 官方无超时死等——锁定失败行为留真机确认 */");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SYS->PLLCR |= (1u << SYS_PLLCR_OUTEN_Pos);   /* PLL 输出使能（官方 PLLInit 尾部） */");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void switchToPLL(uint32_t div8)");
    out << QStringLiteral("{");
    out << QStringLiteral("    switchTo20MHz();");
    out << QStringLiteral("    PLLInit();");
    out << QStringLiteral("    SYS->CLKDIVx_ON = 1;");
    out << QStringLiteral("    SYS->CLKSEL &= ~SYS_CLKSEL_CLK_Msk;");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_CLK_Pos);   /* CLK <= PLL */");
    out << QStringLiteral("    if (div8)  SYS->CLKSEL |= (1u << SYS_CLKSEL_CLK_DIVx_Pos);");
    out << QStringLiteral("    else       SYS->CLKSEL &= ~(1u << SYS_CLKSEL_CLK_DIVx_Pos);");
    out << QStringLiteral("    SYS->CLKSEL &= ~(1u << SYS_CLKSEL_SYS_Pos);   /* SYS <= PLL */");
    out << QStringLiteral("}");
    out << QString();
}

} // namespace

QString CM33Swm341Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * SWM341 REG 固定档：SYS_CLK_PLL = 120 MHz。官方默认 PLL 源是 XTAL");
    out << QStringLiteral(" * 12M（IN3/FB60/OUT÷8=120M），本档改用内部 HRC 20M → IN5/FB60/OUT÷8");
    out << QStringLiteral(" * 同分频比得 120M（PLL 公式同 320，VCO=960MHz 合法）——生成器 hseHz 来自");
    out << QStringLiteral(" * 向导且无板验证，避免外部晶振不匹配导致 PLL 死等。");
    out << QStringLiteral(" * HSE=%1 Hz 参数仅留痕——本档 PLL 源是内部 HRC，忽略外部晶振。")
               .arg(hseHz);
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QStringLiteral("uint32_t SystemCoreClock = 20000000u;   /* 官方 __HSI 初值，切钟后由 update 得 120M */");
    out << QStringLiteral("uint32_t CyclesPerUs = 20u;");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：内部 RC 无起振失败路径，恒 0——保留给渲染器/其它档案同口径 */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    emitFlashParamHelper(out);
    emitClockUpdateHelper(out);
    emitPllHelpers(out);
    // ---- SystemInit：CM33 写 VTOR + FPU CPACR + ANAC 供电 + 官方保守 150M 档 ----
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;   /* CM33 有重定位寄存器 */");
    out << QStringLiteral("    SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));   /* FPU_Enable 同款：CP10/CP11 全访问 */");
    out << QStringLiteral("    SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);   /* 官方 SystemInit：模拟单元供电 */");
    out << QStringLiteral("    flash_param_at_xMHz(150u);   /* 官方同款：保守 150 档先行 */");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemClock_Config：main 调用的入口，目标 120M + 按实际频率五档 ----
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    switchToPLL(0u);   /* 120 MHz = HRC 20M → IN5/FB60/OUT÷8 */");
    out << QStringLiteral("    SystemCoreClockUpdate();");
    out << QStringLiteral("    if (SystemCoreClock > 120000000u) {");
    out << QStringLiteral("        flash_param_at_xMHz(150u);");
    out << QStringLiteral("    } else if (SystemCoreClock > 80000000u) {");
    out << QStringLiteral("        flash_param_at_xMHz(120u);");
    out << QStringLiteral("    } else if (SystemCoreClock > 40000000u) {");
    out << QStringLiteral("        flash_param_at_xMHz(80u);");
    out << QStringLiteral("    } else if (SystemCoreClock > 30000000u) {");
    out << QStringLiteral("        flash_param_at_xMHz(40u);");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        flash_param_at_xMHz(30u);");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 官方 SystemInit 尾部：PORTM 上下拉修正 + USB PHY OPMODE */");
    out << QStringLiteral("    PORTM->PULLD &= ~(1u << PIN1);");
    out << QStringLiteral("    PORTM->PULLU &= ~((1u << PIN2) | (1u << PIN3));");
    out << QStringLiteral("    SYS->USBPHYCR &= ~SYS_USBPHYCR_OPMODE_Msk;");
    out << QStringLiteral("    SYS->USBPHYCR |= (1u << SYS_USBPHYCR_OPMODE_Pos);");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
