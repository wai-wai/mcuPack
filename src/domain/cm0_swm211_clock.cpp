// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.176 §6.6.38：CM0Swm211 档案的时钟树半边 —— SWM211 的 REG 固定档，
// **官方默认 SYS_CLK_PLL = 60 MHz**（HRC 12M → PLL INDIV=3/FBDIV=30/OUTDIV=÷8，
// VCO=480M），与 201 的 HRC DBL 双档完全不同——这是 SWM32 家族第一个 PLL 档。
// 结构照官方 system_SWM211.c 拆两半：
//   * SystemInit（官方前半）：SYS->CLKEN0 |= ANAC@25（模拟单元供电）→
//     BACKUP[3]>>29==5 时写 *(volatile uint32_t*)(&SYS->HRCCR + 8) =
//     BACKUP[3] & ~(7u<<29) 恢复 HRC trim（&HRCCR+8 是官方未命名保留寄存器，
//     逐句照抄不解读）；
//   * SystemClock_Config（官方后半，main 调）：flash_param_at_xMHz(90) 保守
//     2WS → switchTo12MHz → PLLInit（INSEL=HRC / PLLDIV / 清 OFF / 等
//     PLLLOCK / OUTEN）→ CLKDIVx_ON=1 → CLKSEL CLK=1/SYS=0 → update →
//     flash_param_at_xMHz(实际) → FMC Cache 清/开 → PORTB 上下拉修正 →
//     PGACR trim 取自 CHIPID[3]；
//   * Flash 适应走 **ROM IAP**（与 201 直写 0x4004A010 完全不同）：官方
//     Flash_Param_at_xMHz 调函数指针 0x110004C1（Thumb），flag=0x0B11FFAC；
//     官方三分支 <33M / <66M 同 0x89241、≥66M 0x8A241——逐句照抄；
//   * SystemCoreClockUpdate 分支表：SYS@1=HRC 恒 12M（无 DBL 分档）；
//     CLK case0=LRC 32K / **case1=PLL**（=src/INDIV×FBDIV×4/(2<<(2−OUTDIV))，
//     src=PLLCR.INSEL?12M:HSE——201 没有 case 1）/ case3=XTAL(HSE) /
//     case4=HRC 12M；CLKDIVx@1 → ÷8；
//   * M0 无向量表重定位寄存器 —— SystemInit 不写该锚点；
//   * HSE 参数仅留痕（PLL 源固定 HRC 12M，忽略外部晶振）。

#include "cm0_swm211_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

// flash_param_at_xMHz 发射（官方 Flash_Param_at_xMHz 逐句等价，ROM IAP 三分支）。
// 官方函数指针 IAP_Flash_Param = 0x110004C1（Thumb 位在末位），flag=0x0B11FFAC
// 官方识别码；官方三分支：<33M 与 <66M 同 0x89241（1WS 档）、≥66M 0x8A241
// （2WS 档）。与 201 直写 0x4004A010 完全不同——211 必须走 ROM IAP。
// 独立函数发射（v2.176：systemClockSource 超 120 行护栏，先拆再合）。
void appendFlashParamEmission(QStringList &out)
{
    out << QStringLiteral("static void flash_param_at_xMHz(uint32_t x)");
    out << QStringLiteral("{");
    out << QStringLiteral("    __disable_irq();");
    out << QStringLiteral("    if (x < 33u) {            /* 无需等待周期（官方同款三分支，前两档参数相同） */");
    out << QStringLiteral("        ((int (*)(uint32_t, uint32_t))0x110004C1u)(0x89241u, 0x0B11FFACu);");
    out << QStringLiteral("    } else if (x < 66u) {     /* 1 个等待周期 */");
    out << QStringLiteral("        ((int (*)(uint32_t, uint32_t))0x110004C1u)(0x89241u, 0x0B11FFACu);");
    out << QStringLiteral("    } else {                  /* 2 个等待周期 */");
    out << QStringLiteral("        ((int (*)(uint32_t, uint32_t))0x110004C1u)(0x8A241u, 0x0B11FFACu);");
    out << QStringLiteral("    }");
    out << QStringLiteral("    __enable_irq();");
    out << QStringLiteral("}");
    out << QString();
}

// PLLInit 发射（官方逐句照抄：INSEL=HRC → PLLDIV → 清 OFF → 等 lock → OUTEN）。
// 独立函数发射（护栏拆行，同上）。
void appendPllInitEmission(QStringList &out)
{
    out << QStringLiteral("void PLLInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_ON_Pos) | (0u << SYS_HRCCR_DBL_Pos);   /* HRC = 12 MHz */");
    out << QStringLiteral("    SYS->PLLCR |= (1u << SYS_PLLCR_INSEL_Pos);   /* PLL_SRC <= HRC */");
    out << QStringLiteral("    SYS->PLLDIV &= ~(SYS_PLLDIV_INDIV_Msk | SYS_PLLDIV_FBDIV_Msk | SYS_PLLDIV_OUTDIV_Msk);");
    out << QStringLiteral("    SYS->PLLDIV |= (PLL_IN_DIV << SYS_PLLDIV_INDIV_Pos)");
    out << QStringLiteral("                | (PLL_FB_DIV << SYS_PLLDIV_FBDIV_Pos)");
    out << QStringLiteral("                | (PLL_OUT_DIV << SYS_PLLDIV_OUTDIV_Pos);");
    out << QStringLiteral("    SYS->PLLCR &= ~(1u << SYS_PLLCR_OFF_Pos);");
    out << QStringLiteral("    while (SYS->PLLLOCK == 0u) {   /* 官方无超时死等——锁定失败行为留真机确认 */");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SYS->PLLCR |= (1u << SYS_PLLCR_OUTEN_Pos);");
    out << QStringLiteral("}");
    out << QString();
}

} // namespace

QString CM0Swm211Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                             const QString &deviceName) const
{
    // 单主频档：60M PLL。hseHz/deviceName 不参与计算（PLL 源固定 HRC 12M），
    // 只进注释留痕——避免"传了 HSE 8M 却按外部晶振生成"的误读。
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * SWM211 REG 固定档：官方默认 SYS_CLK_PLL = 60 MHz（HRC 12M →");
    out << QStringLiteral(" * PLL INDIV=3/FBDIV=30/OUTDIV=÷8，VCO=480M），官方 system_SWM211.c");
    out << QStringLiteral(" * 的 switchToPLL(0) 同款；pdsc Dclock=60M 即官方默认档（描述 up to");
    out << QStringLiteral(" * 90MHz 为 FBDIV=45 档，首版不碰）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数仅留痕——PLL 源固定内部 HRC 12M，忽略外部晶振。")
               .arg(hseHz);
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QStringLiteral("uint32_t SystemCoreClock = 12000000u;   /* 官方 __HSI 初值，由 SystemClock_Config 切到 PLL 60M */");
    out << QStringLiteral("uint32_t CyclesPerUs = 12u;");
    out << QString();
    out << QStringLiteral("/* PLL 参数：官方 system_SWM211.c 同款 #define（VCO = IN/INDIV*4*FBDIV） */");
    out << QStringLiteral("#define PLL_IN_DIV   3u");
    out << QStringLiteral("#define PLL_FB_DIV   30u");
    out << QStringLiteral("#define PLL_OUT_DIV  0u   /* 0=/8 1=/4 2=/2 */");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：PLL 锁定失败官方是死等（无超时），恒 0——保留给渲染器/其它档案同口径 */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // ---- SystemCoreClockUpdate：按 CLKSEL/PLLCR 实际位回读（官方同款分支表）----
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (SYS->CLKSEL & SYS_CLKSEL_SYS_Msk) {                 /* SYSCLK <= HRC */");
    out << QStringLiteral("        SystemCoreClock = 12000000u;                       /* SWM211 HRC 恒 12M（无 DBL 分档） */");
    out << QStringLiteral("    } else {                                               /* SYSCLK <= CLK_DIVx */");
    out << QStringLiteral("        switch ((SYS->CLKSEL & SYS_CLKSEL_CLK_Msk) >> SYS_CLKSEL_CLK_Pos) {");
    out << QStringLiteral("        case 0:  SystemCoreClock = 32000u; break;            /* LRC */");
    out << QStringLiteral("        case 1:                                              /* PLL */");
    out << QStringLiteral("            SystemCoreClock = (SYS->PLLCR & SYS_PLLCR_INSEL_Msk) ? 12000000u : MCU_HSE_HZ;");
    out << QStringLiteral("            SystemCoreClock = SystemCoreClock / PLL_IN_DIV * PLL_FB_DIV * 4u");
    out << QStringLiteral("                             / (2u << (2u - PLL_OUT_DIV));");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        case 3:  SystemCoreClock = MCU_HSE_HZ; break;        /* XTAL */");
    out << QStringLiteral("        case 4:  SystemCoreClock = 12000000u; break;         /* HRC */");
    out << QStringLiteral("        default: SystemCoreClock = 12000000u; break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("        if (SYS->CLKSEL & SYS_CLKSEL_CLK_DIVx_Msk)");
    out << QStringLiteral("            SystemCoreClock /= 8u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CyclesPerUs = SystemCoreClock / 1000000u;");
    out << QStringLiteral("}");
    out << QString();
    // ---- flash_param_at_xMHz：ROM IAP 三分支（发射拆独立函数）----
    appendFlashParamEmission(out);
    // ---- switchTo12MHz（官方逐句照抄）----
    out << QStringLiteral("void switchTo12MHz(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SYS->HRCCR = (1u << SYS_HRCCR_ON_Pos) | (0u << SYS_HRCCR_DBL_Pos);   /* HRC = 12 MHz */");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_SYS_Pos);   /* SYSCLK <= HRC */");
    out << QStringLiteral("}");
    out << QString();
    // ---- PLLInit（发射拆独立函数）----
    appendPllInitEmission(out);
    // ---- SystemInit：官方前半（ANAC + BACKUP[3] HRC trim 恢复）----
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M0 无向量表重定位寄存器——不写锚点（与 M3/M4/M7 档案的关键差异） */");
    out << QStringLiteral("    SYS->CLKEN0 |= (1u << SYS_CLKEN0_ANAC_Pos);   /* 官方 SystemInit 同款：模拟单元供电 */");
    out << QStringLiteral("    /* 官方逐句：BACKUP[3] 恢复 HRC trim——(&SYS->HRCCR)+8 是官方未命名");
    out << QStringLiteral("     * 保留寄存器，照抄不解读（真机行为留板验证） */");
    out << QStringLiteral("    if ((SYS->BACKUP[3] >> 29) == 5u) {");
    out << QStringLiteral("        *((volatile uint32_t *)((uint32_t)&SYS->HRCCR + 8u)) = SYS->BACKUP[3] & (~(7u << 29));");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    // ---- SystemClock_Config：main 调用的入口，目标 60M PLL（官方 SystemInit 后半顺序）----
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 官方顺序：切钟前先保守 2WS（90M 档参数在任何频率下都安全） */");
    out << QStringLiteral("    flash_param_at_xMHz(90u);");
    out << QString();
    out << QStringLiteral("    switchTo12MHz();   /* 先回 HRC 12M 再配 PLL（官方 switchToPLL 前置） */");
    out << QStringLiteral("    PLLInit();");
    out << QString();
    out << QStringLiteral("    SYS->CLKDIVx_ON = 1u;   /* 官方 switchToPLL 同款 */");
    out << QStringLiteral("    SYS->CLKSEL &= ~SYS_CLKSEL_CLK_Msk;");
    out << QStringLiteral("    SYS->CLKSEL |= (1u << SYS_CLKSEL_CLK_Pos);   /* CLK <= PLL */");
    out << QStringLiteral("    SYS->CLKSEL &= ~(1u << SYS_CLKSEL_CLK_DIVx_Pos);   /* div8=0（官方 switchToPLL(0)） */");
    out << QStringLiteral("    SYS->CLKSEL &= ~(1u << SYS_CLKSEL_SYS_Pos);   /* SYS <= PLL */");
    out << QString();
    out << QStringLiteral("    SystemCoreClockUpdate();   /* case 1 PLL 分支算出 60M */");
    out << QStringLiteral("    flash_param_at_xMHz(SystemCoreClock / 1000000u);   /* 实际 60M → 0x89241 */");
    out << QString();
    out << QStringLiteral("    /* 官方 SystemInit 后半：清 Cache → 开 Cache+预取 */");
    out << QStringLiteral("    FMC->CACHE = (1u << FMC_CACHE_CEN_Pos) | (1u << FMC_CACHE_CCLR_Pos);");
    out << QStringLiteral("    __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); __NOP(); __NOP();");
    out << QStringLiteral("    FMC->CACHE = (1u << FMC_CACHE_CEN_Pos) | (1u << FMC_CACHE_CPEN_Pos);");
    out << QString();
    out << QStringLiteral("    /* 官方同款：修正 PB10/11/12/14 上下拉（XTAL 引脚邻位，照抄不省） */");
    out << QStringLiteral("    PORTB->PULLD &= ~((1u << PIN10) | (1u << PIN11));");
    out << QStringLiteral("    PORTB->PULLU &= ~((1u << PIN12) | (1u << PIN14));");
    out << QString();
    out << QStringLiteral("    /* 官方同款：PGA/DAC 参考电压 trim 取自芯片 ID（低 16bit=VRTRIM、高 16bit=DATRIM） */");
    out << QStringLiteral("    SYS->PGACR &= ~SYS_PGACR_VRTRIM_Msk;");
    out << QStringLiteral("    SYS->PGACR |= ((SYS->CHIPID[3] & 0x000Fu) << SYS_PGACR_VRTRIM_Pos);");
    out << QStringLiteral("    SYS->PGACR &= ~SYS_PGACR_DATRIM_Msk;");
    out << QStringLiteral("    SYS->PGACR |= (((SYS->CHIPID[3] >> 16) & 0x000Fu) << SYS_PGACR_DATRIM_Pos);");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
