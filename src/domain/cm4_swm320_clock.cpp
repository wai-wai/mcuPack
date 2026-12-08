// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.178 §6.6.42：CM4Swm320 档案的时钟树半边 —— SWM320 的 REG 固定档，
// **官方默认 SYS_CLK_PLL = 120M**。结构照抄官方 system_SWM320.c：
//   * HRC 20M（HRCCR OFF@?/DBL——官方 switchCLK_20MHz 写 (0<<OFF)|(0<<DBL)）
//     → PLLInit：INSEL=HRC（PLLCR |= INSEL）/ IN_DIV=5 / FB_DIV=60 /
//     OUT_DIV=÷8 → 清 OFF → while(!PLLLOCK)（PLLLOCK 是 SYS 结构体成员）；
//   * switchCLK_PLL：PLLInit → PLLCR |= OUTEN → CLKSEL LFCK=1（PLL）→
//     SYS=0（LFCK 路径）——CLKSEL 位序全新：LFCK@0/HFCK@1/SYS@2；
//   * SystemCoreClockUpdate：SYS@2 分支（1=HFCK：HFCK 位选 XTAL/HRC 双档；
//     0=LFCK：LFCK 位选 PLL（INSEL 选 HRC/XTAL）/LRC）+ CLKDIV_SYS ÷2；
//   * M4 **有**向量表重定位寄存器 —— SystemInit 写 SCB->VTOR 锚点
//     __MCUPACK_ACTIVE_BASE（与 M0 档案的关键差异，渲染器同款锚点约定）；
//   * SystemInit 官方全链：CLKEN |= ANAC@22 → Flash_Param(120) 保守 →
//     切钟 → CLKDIV_SYS=0 → update → 按实际频率再 Flash_Param（四档）；
//     生成器口径：SystemInit 做 ANAC + VTOR 锚点 + flash_param(120) 保守，
//     SystemClock_Config（main 调）走切钟 + update + 按实际频率四档；
//   * HSE 参数仅留痕（PLL 源固定内部 HRC，忽略外部晶振）。

#include "cm4_swm320_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM4Swm320Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                             const QString &deviceName) const
{
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * SWM320 REG 固定档：官方默认 SYS_CLK_PLL = 120 MHz（HRC 20M → PLL");
    out << QStringLiteral(" * IN_DIV=5/FB_DIV=60/OUT_DIV=÷8 → OUTEN → CLKSEL LFCK=1/SYS=0），");
    out << QStringLiteral(" * 官方 switchCLK_PLL 同款；pdsc Dclock=120M 即默认档。");
    out << QStringLiteral(" * HSE=%1 Hz 参数仅留痕——本档案 PLL 源是内部 HRC，忽略外部晶振。")
               .arg(hseHz);
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QStringLiteral("uint32_t SystemCoreClock = 20000000u;   /* 官方 __HSI 初值，由 SystemClock_Config 切到 120M */");
    out << QStringLiteral("uint32_t CyclesPerUs = 20u;");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：内部 RC 无起振失败路径，恒 0——保留给渲染器/其它档案同口径 */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("/* ROM IAP：Flash 参数四档（320 专属函数指针 0x11000681，每档独立参数对） */");
    out << QStringLiteral("#define MCU_IAP_FLASH_PARAM   ((int (*)(uint32_t, uint32_t))0x11000681u)");
    out << QStringLiteral("static void flash_param_at_xMHz(uint32_t x)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __disable_irq();");
    out << QStringLiteral("    switch (x) {");
    out << QStringLiteral("    case 30u:  MCU_IAP_FLASH_PARAM(0x489u, 0xabf41f25u); break;");
    out << QStringLiteral("    case 40u:  MCU_IAP_FLASH_PARAM(0x489u, 0xabf42929u); break;");
    out << QStringLiteral("    case 80u:  MCU_IAP_FLASH_PARAM(0x489u, 0xabf8524du); break;");
    out << QStringLiteral("    case 120u: /* fallthrough */");
    out << QStringLiteral("    default:   MCU_IAP_FLASH_PARAM(0x48au, 0xabfc7a6eu); break;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    __enable_irq();");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemCoreClockUpdate：按 CLKSEL/CLKDIV 实际位回读（官方同款分支）----
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (SYS->CLKSEL & SYS_CLKSEL_SYS_Msk) {                 /* SYS <= HFCK */");
    out << QStringLiteral("        if (SYS->CLKSEL & SYS_CLKSEL_HFCK_Msk) {            /* HFCK <= XTAL */");
    out << QStringLiteral("            SystemCoreClock = MCU_HSE_HZ;");
    out << QStringLiteral("        } else {                                            /* HFCK <= HRC */");
    out << QStringLiteral("            SystemCoreClock = (SYS->HRCCR & SYS_HRCCR_DBL_Msk) ? 40000000u : 20000000u;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    } else {                                               /* SYS <= LFCK */");
    out << QStringLiteral("        if (SYS->CLKSEL & SYS_CLKSEL_LFCK_Msk) {            /* LFCK <= PLL */");
    out << QStringLiteral("            SystemCoreClock = (SYS->PLLCR & SYS_PLLCR_INSEL_Msk) ? 20000000u : MCU_HSE_HZ;");
    out << QStringLiteral("            SystemCoreClock = SystemCoreClock / 5u * 60u * 4u / 8u;   /* IN_DIV=5/FB=60/OUT=÷8 → 120M */");
    out << QStringLiteral("        } else {                                            /* LFCK <= LRC */");
    out << QStringLiteral("            SystemCoreClock = 32000u;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (SYS->CLKDIV & SYS_CLKDIV_SYS_Msk)");
    out << QStringLiteral("        SystemCoreClock /= 2u;");
    out << QStringLiteral("    CyclesPerUs = SystemCoreClock / 1000000u;");
    out << QStringLiteral("}");
    out << QString();
    // ---- PLLInit（官方逐句照抄：INSEL=HRC → PLLDIV → 清 OFF → 等 lock）----
    // 320 的 PLLDIV 位布局与 211 完全不同：FBDIV@0(9bit)/ADDIV@9/ADVCO@14/
    // INDIV@16(5bit)/OUTDIV@24(2bit，0=÷8)；PLLCR：OUTEN@0/INSEL@1/OFF@2。
    out << QStringLiteral("void PLLInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (0u << SYS_HRCCR_OFF_Pos) | (0u << SYS_HRCCR_DBL_Pos);   /* HRC = 20 MHz（DBL@0/OFF@1） */");
    out << QStringLiteral("    for (volatile uint32_t i = 0; i < 20000u; ++i) { }   /* 官方 delay_3ms 同款等待 */");
    out << QStringLiteral("    SYS->PLLCR |= (1u << SYS_PLLCR_INSEL_Pos);   /* PLL_SRC <= HRC（INSEL@1） */");
    out << QStringLiteral("    SYS->PLLDIV &= ~(SYS_PLLDIV_INDIV_Msk | SYS_PLLDIV_FBDIV_Msk | SYS_PLLDIV_OUTDIV_Msk);");
    out << QStringLiteral("    SYS->PLLDIV |= (5u << SYS_PLLDIV_INDIV_Pos)      /* INDIV@16 */");
    out << QStringLiteral("                | (60u << SYS_PLLDIV_FBDIV_Pos)      /* FBDIV@0 */");
    out << QStringLiteral("                | (0u << SYS_PLLDIV_OUTDIV_Pos);     /* OUTDIV@24：0=÷8 */");
    out << QStringLiteral("    SYS->PLLCR &= ~(1u << SYS_PLLCR_OFF_Pos);");
    out << QStringLiteral("    while (SYS->PLLLOCK == 0u) {   /* 官方无超时死等——锁定失败行为留真机确认 */");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    // ---- switchCLK_PLL（官方逐句照抄：PLLInit → OUTEN → LFCK=1 → SYS=0）----
    out << QStringLiteral("void switchCLK_PLL(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    PLLInit();");
    out << QStringLiteral("    SYS->PLLCR |= (1u << SYS_PLLCR_OUTEN_Pos);");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_LFCK_Pos);   /* LFCK <= PLL */");
    out << QStringLiteral("    SYS->CLKSEL &= ~SYS_CLKSEL_SYS_Msk;   /* SYS <= LFCK */");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemInit：M4 写 VTOR 锚点 + ANAC + 官方保守 120M 档 ----
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;   /* M4 有重定位寄存器（与 M0 档案的关键差异） */");
    out << QStringLiteral("    SYS->CLKEN |= (1u << SYS_CLKEN_ANAC_Pos);   /* 官方 SystemInit 同款：模拟单元供电 */");
    out << QStringLiteral("    flash_param_at_xMHz(120u);   /* 官方同款：保守 120 档先行 */");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemClock_Config：main 调用的入口，目标 120M + 按实际频率四档 ----
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    switchCLK_PLL();   /* 120 MHz = PLL（IN_DIV=5/FB=60/OUT=÷8） */");
    out << QStringLiteral("    SYS->CLKDIV &= ~SYS_CLKDIV_SYS_Msk;   /* 官方同款：SYSCLK ÷1 */");
    out << QStringLiteral("    SystemCoreClockUpdate();");
    out << QStringLiteral("    /* 官方同款：按实际频率设置 Flash 等待参数（ROM IAP 四档） */");
    out << QStringLiteral("    if (SystemCoreClock > 80000000u) {");
    out << QStringLiteral("        flash_param_at_xMHz(120u);");
    out << QStringLiteral("    } else if (SystemCoreClock > 40000000u) {");
    out << QStringLiteral("        flash_param_at_xMHz(80u);");
    out << QStringLiteral("    } else if (SystemCoreClock > 30000000u) {");
    out << QStringLiteral("        flash_param_at_xMHz(40u);");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        flash_param_at_xMHz(30u);");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
