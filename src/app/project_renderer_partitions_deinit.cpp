// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A36：从 project_renderer_partitions.cpp 拆出的 boot_deinit() 渲染（纯函数）。
// 800 行护栏——A36 给第二批国产/克隆家族补齐真实时钟/外设寄存器分支后，
// 按「先拆再合」纪律把最独立的 boot_deinit 挪到本 TU，主 TU 留出余量。

#include "project_renderer.h"

#include <QString>
#include <QStringList>

namespace McuPack::App::ProjectRenderer {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

bool isGdStyle(const QString &familyKey)
{
    return familyKey == QLatin1String("gd32f4")
           || familyKey == QLatin1String("gd32f10x")
           || familyKey == QLatin1String("gd32f30x")
           || familyKey == QLatin1String("gd32e23")
           || familyKey == QLatin1String("gd32f1x0");
}

bool isSwmStyle(const QString &familyKey)
{
    return familyKey == QLatin1String("swm181")
           || familyKey == QLatin1String("swm190")
           || familyKey == QLatin1String("swm201")
           || familyKey == QLatin1String("swm211")
           || familyKey == QLatin1String("swm260")
           || familyKey == QLatin1String("swm320")
           || familyKey == QLatin1String("swm341");
}

bool isF4Like(const QString &deviceHeader, const QString &familyKey)
{
    // F2 以器件头 stm32f2xx.h 识别，AHB1/2/3 与 ACR 同 F4/F7。
    return familyKey == QLatin1String("f4")
           || familyKey == QLatin1String("f7")
           || deviceHeader.startsWith(QLatin1String("stm32f2"), Qt::CaseInsensitive);
}

bool hasVendorClock(const QString &familyKey)
{
    // 与 bootDeinitVendorClockLines 的分支集严格一一对应：命中者不得再落 ST 时钟树。
    return isGdStyle(familyKey)
           || familyKey == QLatin1String("hc32f460")
           || familyKey == QLatin1String("apm32e1")
           || familyKey == QLatin1String("apm32f1")
           || familyKey == QLatin1String("at32f403")
           || familyKey == QLatin1String("ch32f103")
           || familyKey == QLatin1String("ch32f203")
           || familyKey == QLatin1String("cw32f030")
           || familyKey == QLatin1String("n32g430")
           || isSwmStyle(familyKey);
}

QStringList bootDeinitEnrLines(const QString &deviceHeader, const QString &familyKey)
{
    QStringList out;
    if (isGdStyle(familyKey)) {
        // A26：GD 宏式 RCU 是 REG32 位带宏，无 RCC 结构体——此前生成 RCC->* 直接编不过。
        out << QStringLiteral("    RCU_APB1EN = 0u;");
        out << QStringLiteral("    RCU_APB2EN = 0u;");
        if (familyKey == QLatin1String("gd32f4")) {
            out << QStringLiteral("    RCU_AHB1EN = 0u;");
            out << QStringLiteral("    RCU_AHB2EN = 0u;");
            out << QStringLiteral("    RCU_AHB3EN = 0u;");
        } else {
            // gd32f10x 与 gd32e23 都是单组 AHBEN（A32 实测 gd32e23x_rcu.h）。
            out << QStringLiteral("    RCU_AHBEN  = 0u;");
        }
    } else if (familyKey == QLatin1String("hc32f460")) {
        // A27：HC32 无 RCC 结构体，外设时钟门是 MSTP（PWC 域）的 FCG1/2/3。
        // 注意 FCG0 挂着 SRAMH/SRAM12/SRAM3/SRAMRET 的 RAM 时钟门——清零会打死
        // 正在跑的 CPU，FCG0 绝不能写（探测 A27 实证 hdsc 头 FCG0 位名）。
        out << QStringLiteral("    M4_MSTP->FCG1 = 0u;");
        out << QStringLiteral("    M4_MSTP->FCG2 = 0u;");
        out << QStringLiteral("    M4_MSTP->FCG3 = 0u;");
    } else if (familyKey == QLatin1String("apm32e1")
               || familyKey == QLatin1String("apm32f1")) {
        // A34/A36：APM32E10x 与 APM32F103（F103 克隆）时钟块都叫 RCM，
        // 位域式无 RCC_CR_* 宏、无 RCC 结构体。
        out << QStringLiteral("    RCM->AHBCLKEN = 0u;");
        out << QStringLiteral("    RCM->APB1CLKEN = 0u;");
        out << QStringLiteral("    RCM->APB2CLKEN = 0u;");
    } else if (familyKey == QLatin1String("at32f403")) {
        // A36：AT32F403 时钟块叫 CRM（位域式，主头只给 CRM_BASE，
        // at32f403_crm.h 提供 CRM 指针宏）；ahben 的 bit2/bit4 是
        // SRAMEN/FLASHEN，与 HC32 FCG0 同理绝不能清零，否则 CPU 失时钟。
        out << QStringLiteral("    CRM->ahben &= 0x00000014u;  /* 保 SRAMEN|FLASHEN */");
        out << QStringLiteral("    CRM->apb2en = 0u;");
        out << QStringLiteral("    CRM->apb1en = 0u;");
    } else if (familyKey == QLatin1String("ch32f103")
               || familyKey == QLatin1String("ch32f203")) {
        // A36：CH32F103/F203 的 RCC_TypeDef 门控是 AHBPCENR/APB2PCENR/APB1PCENR，
        // 无 ST 的 AHBENR/CR/CFGR（实盘头 ch32f10x.h/ch32f20x.h）。
        out << QStringLiteral("    RCC->AHBPCENR = 0u;");
        out << QStringLiteral("    RCC->APB2PCENR = 0u;");
        out << QStringLiteral("    RCC->APB1PCENR = 0u;");
    } else if (familyKey == QLatin1String("cw32f030")) {
        // A36：CW32F030 时钟块是 SYSCTRL（CW_SYSCTRL），AHBEN 的 FLASH 位不能清。
        out << QStringLiteral("    CW_SYSCTRL->AHBEN &= SYSCTRL_AHBEN_FLASH_Msk;");
        out << QStringLiteral("    CW_SYSCTRL->APBEN2 = 0u;");
        out << QStringLiteral("    CW_SYSCTRL->APBEN1 = 0u;");
    } else if (familyKey == QLatin1String("n32g430")) {
        // A36：N32G430 时钟块是 RCC_Module，门控叫 AHBPCLKEN/APB2PCLKEN/APB1PCLKEN。
        out << QStringLiteral("    RCC->AHBPCLKEN = 0u;");
        out << QStringLiteral("    RCC->APB2PCLKEN = 0u;");
        out << QStringLiteral("    RCC->APB1PCLKEN = 0u;");
    } else if (isSwmStyle(familyKey)) {
        // A34：SWM32 全系无 RCC，外设门控在 SYS->CLKEN（181/190）或 CLKEN0/1。
        if (familyKey == QLatin1String("swm181")
            || familyKey == QLatin1String("swm320")) {
            out << QStringLiteral("    SYS->CLKEN = 0u;");
        } else {
            out << QStringLiteral("    SYS->CLKEN0 = 0u;");
            out << QStringLiteral("    SYS->CLKEN1 = 0u;");
        }
    } else if (familyKey == QLatin1String("py32f030")
               || familyKey == QLatin1String("py32f003")
               || familyKey == QLatin1String("py32f040")) {
        // A37：PY32F0xx 是 F0 风格门控（APBENR1/2）+ 独立 IOPENR（GPIO 门）；
        // AHBENR bit8 是 FLASHEN——与 AT32/CW32 同理不能清零，否则 Flash 失时钟。
        out << QStringLiteral("    RCC->IOPENR = 0u;");
        out << QStringLiteral("    RCC->AHBENR = RCC_AHBENR_FLASHEN;  /* 保 FLASHEN */");
        out << QStringLiteral("    RCC->APBENR1 = 0u;");
        out << QStringLiteral("    RCC->APBENR2 = 0u;");
    } else {
        // A31：ST 式 ENR 按家族参数化（G0/C0/Air001 为 APBENR1/2；U5/H5/H7 拆分总线）。
        QStringList enr;
        if (familyKey == QLatin1String("g0")
            || familyKey == QLatin1String("c0")
            || familyKey == QLatin1String("air001")) {
            enr << QStringLiteral("AHBENR")
                << QStringLiteral("APBENR1") << QStringLiteral("APBENR2");
        } else if (familyKey == QLatin1String("l5")) {
            enr << QStringLiteral("AHB1ENR") << QStringLiteral("AHB2ENR")
                << QStringLiteral("AHB3ENR")
                << QStringLiteral("APB1ENR1") << QStringLiteral("APB1ENR2")
                << QStringLiteral("APB2ENR");
        } else if (familyKey == QLatin1String("u5")) {
            enr << QStringLiteral("AHB1ENR") << QStringLiteral("AHB2ENR1")
                << QStringLiteral("AHB2ENR2") << QStringLiteral("AHB3ENR")
                << QStringLiteral("APB1ENR1") << QStringLiteral("APB1ENR2")
                << QStringLiteral("APB2ENR") << QStringLiteral("APB3ENR");
        } else if (familyKey == QLatin1String("h5")
                   || familyKey == QLatin1String("h7")) {
            enr << QStringLiteral("AHB1ENR") << QStringLiteral("AHB2ENR");
            if (familyKey == QLatin1String("h7"))
                enr << QStringLiteral("AHB3ENR") << QStringLiteral("AHB4ENR");
            else
                enr << QStringLiteral("AHB4ENR");
            enr << QStringLiteral("APB1LENR") << QStringLiteral("APB1HENR")
                << QStringLiteral("APB2ENR") << QStringLiteral("APB3ENR");
            if (familyKey == QLatin1String("h7"))
                enr << QStringLiteral("APB4ENR");
        } else if (isF4Like(deviceHeader, familyKey)) {
            enr << QStringLiteral("AHB1ENR") << QStringLiteral("AHB2ENR")
                << QStringLiteral("AHB3ENR")
                << QStringLiteral("APB1ENR") << QStringLiteral("APB2ENR");
        } else {
            enr << QStringLiteral("AHBENR")
                << QStringLiteral("APB1ENR") << QStringLiteral("APB2ENR");
        }
        for (const QString &r : enr)
            out << QStringLiteral("    RCC->%1 = 0u;").arg(r);
    }
    return out;
}

QStringList bootDeinitVendorClockLines(const QString &familyKey)
{
    QStringList out;
    if (isGdStyle(familyKey)) {
        // A26/A32/A34：GD 宏式位带；gd32f4 用 RCU_CTL+IRC16M，其余用 RCU_CTL(0)+IRC8M。
        const QString ctl = (familyKey == QLatin1String("gd32e23")
                             || familyKey == QLatin1String("gd32f1x0"))
                                ? QStringLiteral("RCU_CTL0")
                                : QStringLiteral("RCU_CTL");
        const QString hsi = familyKey == QLatin1String("gd32f4")
                                ? QStringLiteral("RCU_CTL_IRC16M")
                                : QStringLiteral("%1_IRC8M").arg(ctl);
        out << QStringLiteral("    %1 |= %2EN;").arg(ctl, hsi);
        out << QStringLiteral("    while ((%1 & %2STB) == 0u)").arg(ctl, hsi);
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCU_CFG0 = 0u;");
        out << QStringLiteral("    while ((RCU_CFG0 & RCU_CFG0_SCSS) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    %1 &= (uint32_t)~(%2_HXTALEN | %2_CKMEN | %2_PLLEN);")
                   .arg(ctl, ctl);
        out << QStringLiteral("    while ((%1 & %2_HXTALSTB) != 0u)").arg(ctl, ctl);
        out << QStringLiteral("        ;");
        out << QStringLiteral("    while ((%1 & %2_PLLSTB) != 0u)").arg(ctl, ctl);
        out << QStringLiteral("        ;");
    } else if (familyKey == QLatin1String("hc32f460")) {
        // A27：HC32 SYSREG CMU_*（无 RCC/HSERDY）：HRCCR=0 保 HRC，CKSWR=0 切回并等
        // CKSW=0，再停 MPLL/XTAL；SCFGR 预分频等完整复位待真机专项。
        out << QStringLiteral("    M4_SYSREG->CMU_HRCCR = 0u;");
        out << QStringLiteral("    M4_SYSREG->CMU_CKSWR = 0u;");
        out << QStringLiteral("    while ((M4_SYSREG->CMU_CKSWR & 0x07u) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    M4_SYSREG->CMU_PLLCR |= 0x01u;");
        out << QStringLiteral("    M4_SYSREG->CMU_XTALCR |= 0x01u;");
    } else if (familyKey == QLatin1String("apm32e1")
               || familyKey == QLatin1String("apm32f1")) {
        // A34/A36：RCM 位域式：HSIEN/HSIRDYFLG 开 HSI，CFG=0 切回，停 HSE/CSS/PLL。
        // APM32E1 是 PLLEN/PLLRDYFLG，APM32F103 是 PLL1EN/PLL1RDYFLG（实盘头）。
        const QString pllEn = familyKey == QLatin1String("apm32f1")
                                  ? QStringLiteral("PLL1EN")
                                  : QStringLiteral("PLLEN");
        const QString pllRdy = familyKey == QLatin1String("apm32f1")
                                   ? QStringLiteral("PLL1RDYFLG")
                                   : QStringLiteral("PLLRDYFLG");
        out << QStringLiteral("    RCM->CTRL_B.HSIEN = 1u;");
        out << QStringLiteral("    while (RCM->CTRL_B.HSIRDYFLG == 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCM->CFG = 0u;");
        out << QStringLiteral("    while (RCM->CFG_B.SCLKSELSTS != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCM->CTRL_B.HSEEN = 0u;");
        out << QStringLiteral("    RCM->CTRL_B.CSSEN = 0u;");
        out << QStringLiteral("    RCM->CTRL_B.%1 = 0u;").arg(pllEn);
        out << QStringLiteral("    while (RCM->CTRL_B.HSERDYFLG != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    while (RCM->CTRL_B.%1 != 0u)").arg(pllRdy);
        out << QStringLiteral("        ;");
    } else if (familyKey == QLatin1String("at32f403")) {
        // A36：对齐官方 at32f403_crm.c crm_reset()——开 HICK 等稳后先把 AHB
        // 分频降到 512 再切 SCLKSEL=HICK（高到低平滑切换），再清
        // HEXTEN/HEXTBYPS/CFDEN/PLLEN、CFG/MISC1/CLKINT 挂起位。
        out << QStringLiteral("    CRM->ctrl_bit.hicken = 1u;");
        out << QStringLiteral("    while (CRM->ctrl_bit.hickstbl == 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    CRM->cfg_bit.ahbdiv = 0x0Fu;");
        out << QStringLiteral("    CRM->cfg_bit.sclksel = 0u;");
        out << QStringLiteral("    while (CRM->cfg_bit.sclksts != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    CRM->ctrl &= ~(0x010D0000u);");
        out << QStringLiteral("    CRM->cfg = 0u;");
        out << QStringLiteral("    CRM->misc1 = 0u;");
        out << QStringLiteral("    CRM->clkint = 0x009F0000u;");
    } else if (familyKey == QLatin1String("ch32f103")
               || familyKey == QLatin1String("ch32f203")) {
        // A36：CH32 位宏无 CR_ 前缀（RCC_HSION/RCC_SWS 等），寄存器是 CTLR/CFGR0。
        out << QStringLiteral("    RCC->CTLR |= RCC_HSION;");
        out << QStringLiteral("    while ((RCC->CTLR & RCC_HSIRDY) == 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCC->CFGR0 = 0u;");
        out << QStringLiteral("    while ((RCC->CFGR0 & RCC_SWS) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCC->CTLR &= (uint32_t)~(RCC_HSEON | RCC_CSSON | RCC_PLLON);");
        out << QStringLiteral("    while ((RCC->CTLR & RCC_HSERDY) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    while ((RCC->CTLR & RCC_PLLRDY) != 0u)");
        out << QStringLiteral("        ;");
    } else if (familyKey == QLatin1String("cw32f030")) {
        // A36：CW32F030 的 CR0/CR1 写入须带 KEY=0x5A5A0000（与 cm0_cw32f030_clock.cpp
        // 同口径），先开 HSI 等稳，CR0 复位 SYSCLK/分频，再停 HSE/CSS/PLL。
        out << QStringLiteral("    CW_SYSCTRL->CR1 |= 0x5A5A0000u | SYSCTRL_CR1_HSIEN_Msk;");
        out << QStringLiteral("    while ((CW_SYSCTRL->HSI & SYSCTRL_HSI_STABLE_Msk) == 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    CW_SYSCTRL->CR0 = 0x5A5A0000u;");
        out << QStringLiteral("    CW_SYSCTRL->CR1 = 0x5A5A0000u | (CW_SYSCTRL->CR1 & "
                              "~ (SYSCTRL_CR1_HSEEN_Msk | SYSCTRL_CR1_HSECCS_Msk | "
                              "SYSCTRL_CR1_PLLEN_Msk));");
        out << QStringLiteral("    while ((CW_SYSCTRL->HSE & SYSCTRL_HSE_STABLE_Msk) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    while ((CW_SYSCTRL->PLL & SYSCTRL_PLL_STABLE_Msk) != 0u)");
        out << QStringLiteral("        ;");
    } else if (familyKey == QLatin1String("n32g430")) {
        // A36：N32G430 是 RCC_Module，CTRL/CFG + RCC_CTRL_* 位宏（无 RCC_CR_*）。
        out << QStringLiteral("    RCC->CTRL |= RCC_CTRL_HSIEN;");
        out << QStringLiteral("    while ((RCC->CTRL & RCC_CTRL_HSIRDF) == 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCC->CFG = 0u;");
        out << QStringLiteral("    while ((RCC->CFG & 0x0Cu) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    RCC->CTRL &= (uint32_t)~(RCC_CTRL_HSEEN | RCC_CTRL_CLKSSEN | RCC_CTRL_PLLEN);");
        out << QStringLiteral("    while ((RCC->CTRL & RCC_CTRL_HSERDF) != 0u)");
        out << QStringLiteral("        ;");
        out << QStringLiteral("    while ((RCC->CTRL & RCC_CTRL_PLLRDF) != 0u)");
        out << QStringLiteral("        ;");
    } else if (isSwmStyle(familyKey)) {
        // A34：SWM 的 CLKSEL_SYS_Msk 把 SYSCLK 切回内部 HRC（181/190 是
        // HFCK，201/341 是 HRC）；HRC 保持运行，PLL/XTAL 完整复位待真机专项。
        out << QStringLiteral("    SYS->CLKSEL |= SYS_CLKSEL_SYS_Msk;");
    }
    return out;
}

QStringList bootDeinitStClockLines(const QString &familyKey)
{
    QStringList out;
    if (hasVendorClock(familyKey))
        return out;
    // A27/A31/A37：ST 式时钟树按家族差异参数化——U5/H5 用 CFGR1/RCC_CFGR1_SWS；
    // CSS 位 H7 是 CSSHSEON、H5 是 HSECSSON；PLL 位 H7 是 PLL1/2/3 同停，
    // U5/H5 是 PLL1ON/PLL1RDY，C0 与 py32f003 无 PLL（实盘头无 PLLON/PLLRDY 宏）。
    QString cfgr = QStringLiteral("CFGR");
    QString sws = QStringLiteral("RCC_CFGR_SWS");
    QString css = QStringLiteral("RCC_CR_CSSON");
    QString pllOn = QStringLiteral("RCC_CR_PLLON");
    QString pllRdy = QStringLiteral("RCC_CR_PLLRDY");
    if (familyKey == QLatin1String("u5")
        || familyKey == QLatin1String("h5")) {
        cfgr = QStringLiteral("CFGR1");
        sws = QStringLiteral("RCC_CFGR1_SWS");
        pllOn = QStringLiteral("RCC_CR_PLL1ON");
        pllRdy = QStringLiteral("RCC_CR_PLL1RDY");
    }
    if (familyKey == QLatin1String("h7")) {
        css = QStringLiteral("RCC_CR_CSSHSEON");
        pllOn = QStringLiteral("RCC_CR_PLL1ON | RCC_CR_PLL2ON | RCC_CR_PLL3ON");
        pllRdy = QStringLiteral("RCC_CR_PLL1RDY | RCC_CR_PLL2RDY | RCC_CR_PLL3RDY");
    } else if (familyKey == QLatin1String("h5")) {
        css = QStringLiteral("RCC_CR_HSECSSON");
    }
    const bool noPll = familyKey == QLatin1String("c0")
                       || familyKey == QLatin1String("py32f003");
    const QString clearBits = QStringLiteral("RCC_CR_HSEON | %1%2")
                                  .arg(css, noPll ? QString()
                                                  : QStringLiteral(" | ") + pllOn);
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSION;");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_HSIRDY) == 0u)");
    out << QStringLiteral("        ;");
    out << QStringLiteral("    RCC->%1 = 0u;").arg(cfgr);
    out << QStringLiteral("    while ((RCC->%1 & %2) != 0u)").arg(cfgr, sws);
    out << QStringLiteral("        ;");
    out << QStringLiteral("    RCC->CR &= (uint32_t)~(%1);").arg(clearBits);
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_HSERDY) != 0u)");
    out << QStringLiteral("        ;");
    if (!noPll) {
        out << QStringLiteral("    while ((RCC->CR & %1) != 0u)").arg(pllRdy);
        out << QStringLiteral("        ;");
    }
    return out;
}

QStringList bootDeinitFlashLines(const QString &familyKey, const QString &deviceHeader)
{
    QStringList out;
    out << QStringLiteral("    /* 5. Flash 等待周期回 0（HSI 8M 对应零等待），预取保持 */");
    if (isF4Like(deviceHeader, familyKey)
        || familyKey == QLatin1String("u5")
        || familyKey == QLatin1String("h5")) {
        // D16 补遗 + A31：F4/F7/U5/H5 位名是 LATENCY_0WS / PRFTEN。
        out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0WS | FLASH_ACR_PRFTEN;");
    } else if (familyKey == QLatin1String("g0")
               || familyKey == QLatin1String("c0")) {
        out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0 | FLASH_ACR_PRFTEN;");
    } else if (familyKey == QLatin1String("f1")) {
        out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0 | FLASH_ACR_PRFTBE;");
    } else if (familyKey == QLatin1String("air001")) {
        // A34：air001_dev.h 的 FLASH_ACR 只有 LATENCY 一位，无 PRFT* 宏。
        out << QStringLiteral("    FLASH->ACR = 0u;");
    } else if (familyKey == QLatin1String("apm32e1")
               || familyKey == QLatin1String("apm32f1")) {
        // A34/A36：APM32E10x 与 APM32F103 是 FMC->CTRL1_B.WS（位域式，无 FLASH->ACR）。
        out << QStringLiteral("    FMC->CTRL1_B.WS = 0u;");
    } else if (familyKey == QLatin1String("h7")
               || familyKey == QLatin1String("l5")) {
        // A27/A31：H7/L5 的 DFP 头只有 LATENCY_0WS，没有 PRFTEN 宏。
        out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_0WS;");
    } else {
        // 其他家族 FLASH 等待周期位名各异（GD32 是 FMC_*、HDSC 是自有体系……），
        // 复位默认即 HSI 8M 零等待，不显式写 ACR，留给 app 的 SystemInit 配置。
        out << QStringLiteral("    /* 非 F1/F4 家族：FLASH 等待周期位名各异，复位默认即零等待，不显式写 */");
    }
    return out;
}
} // namespace

QString bootDeinitSource(const QString &deviceHeader, const QString &familyKey)
{
    QStringList out;
    out << QStringLiteral("/* M70-④⑨：跳转前把 boot 开过的一切收干净——app 必须拿到「复位等价」状态，");
    out << QStringLiteral(" * 否则外设时钟/中断使能残留会让 app 一开中断就炸。");
    out << QStringLiteral(" * 寄存器名按家族组条件化（D16 + A26 ~ A34）：ST 式 RCC 结构体（位名参数化）、");
    out << QStringLiteral(" * GD 宏式 RCU_*、APM32E1 位域 RCM->、SWM SYS->、Air001 单组 APBENR1/2、");
    out << QStringLiteral(" * HC32F460 MSTP/CMU。非 F1 家族完整时钟树复位仍待专项真机验证。 */");
    out << QStringLiteral("static void boot_deinit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 1. 停系统滴答：不停的话 SysTick 会打进 app 的启动早期 */");
    out << QStringLiteral("    SysTick->CTRL = 0u;");
    out << QStringLiteral("    SysTick->LOAD = 0u;");
    out << QStringLiteral("    SysTick->VAL  = 0u;");
    out << QString();
    out << QStringLiteral("    /* 2. NVIC 全 8 组：先关断再清 pending（关了使能 pending 仍会挂着） */");
    out << QStringLiteral("    for (uint32_t i = 0u; i < 8u; ++i) {");
    out << QStringLiteral("        NVIC->ICER[i] = 0xFFFFFFFFu;");
    out << QStringLiteral("        NVIC->ICPR[i] = 0xFFFFFFFFu;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 3. 外设时钟使能全清：时钟一关，外设寄存器整体回复位态——里面");
    out << QStringLiteral("     * 挂着的 TXEIE/RXNEIE 等中断使能随寄存器一起消失，");
    out << QStringLiteral("     * app 重新开时钟时拿到的是干净外设 */");
    out << bootDeinitEnrLines(deviceHeader, familyKey);
    out << QString();
    out << QStringLiteral("    /* 4. 时钟树回复位态（与实跑验证的参考工程序列对齐）：");
    out << QStringLiteral("     * 先显式开 HSI 等就绪（不假设 boot 用户代码没关它），切回 HSI 等");
    out << QStringLiteral("     * SWS 落下，再关 PLL/HSE（PLL 必须在 SW != PLL 时才能关）；");
    out << QStringLiteral("     * 预分频随 CFGR=0 复位——app 的 SystemInit 按自己的节奏重新配 */");
    out << bootDeinitVendorClockLines(familyKey);
    out << bootDeinitStClockLines(familyKey);
    out << QString();
    out << bootDeinitFlashLines(familyKey, deviceHeader);
    out << QStringLiteral("}");
    out << QString();
    return out.join(kCrLf) + kCrLf;
}
} // namespace McuPack::App::ProjectRenderer
