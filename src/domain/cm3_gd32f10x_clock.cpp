// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：CM3Gd32f10x 时钟树半边。108 MHz = HXTAL(8M)/2 ×27，PLL 源选择
// RCU_PLLSRC_HXTAL + RCU_CFG0_PREDV0（HXTAL 二分频）+ RCU_PLL_MUL27，
// AHB=DIV1 / APB2=DIV1 / APB1=DIV2，与官方 DFP 2.0.3 自带
// Device/Source/system_gd32f10x.c 的 system_clock_108m_hxtal 逐行对齐；
// 等待循环改成限时 + g_mcupack_clock_failed 降级（M56 纪律，
// SystemClock_Config 在 main 早期调用，此时 bss 已初始化）。

#include "cm3_gd32f10x_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM3Gd32f10xProfile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * GD32F10x MD/HD/XD 固定档：108 MHz = HXTAL 8 MHz /2 ×27");
    out << QStringLiteral(" * （RCU_CFG0_PREDV0 + PLLMF=RCU_PLL_MUL27）。APB1=DIV2（54 MHz），");
    out << QStringLiteral(" * AHB/APB2=DIV1。HSE=%1 Hz 参数保留——若板子 HXTAL 不是 8 MHz").arg(hseHz);
    out << QStringLiteral(" * 必须同步改倍频，否则主频与 SystemCoreClock 都会错。");
    out << QStringLiteral(" * HXTAL/PLL 起振失败自动退回 IRC8M 8 MHz（g_mcupack_clock_failed）。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;   /* 复位默认 IRC8M 8 MHz */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M3 有 VTOR：分区 APP 也指向自己的向量表 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("    /* 官方复位序列：先开 IRC8M（限时等稳），再清 RCU 配置 */");
    out << QStringLiteral("    RCU_CTL |= RCU_CTL_IRC8MEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCU_CTL & RCU_CTL_IRC8MSTB) == 0u && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_SCS | RCU_CFG0_AHBPSC | RCU_CFG0_APB1PSC");
    out << QStringLiteral("                | RCU_CFG0_APB2PSC | RCU_CFG0_ADCPSC | RCU_CFG0_ADCPSC_2");
    out << QStringLiteral("                | RCU_CFG0_CKOUT0SEL);");
    out << QStringLiteral("    RCU_CTL &= ~(RCU_CTL_HXTALEN | RCU_CTL_CKMEN | RCU_CTL_PLLEN");
    out << QStringLiteral("                | RCU_CTL_HXTALBPS);");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_PLLSEL | RCU_CFG0_PREDV0 | RCU_CFG0_PLLMF");
    out << QStringLiteral("                | RCU_CFG0_USBDPSC | RCU_CFG0_PLLMF_4);");
    out << QStringLiteral("    RCU_INT = 0x009F0000u;   /* MD/HD/XD：关全部 RCU 中断 */");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 8000000u;   /* 降级：时钟停在 IRC8M */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = 108000000u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* HXTAL 起振（限时；失败保持 IRC8M，不让程序死等） */");
    out << QStringLiteral("    RCU_CTL |= RCU_CTL_HXTALEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCU_CTL & RCU_CTL_HXTALSTB) == 0u && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCU_CTL & RCU_CTL_HXTALSTB) == 0u) {");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("        SystemCoreClock = 8000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* AHB/APB2=DIV1、APB1=DIV2（官方 108M 档） */");
    out << QStringLiteral("    RCU_CFG0 = (RCU_CFG0 & ~(RCU_CFG0_AHBPSC | RCU_CFG0_APB1PSC | RCU_CFG0_APB2PSC))");
    out << QStringLiteral("             | RCU_AHB_CKSYS_DIV1 | RCU_APB2_CKAHB_DIV1 | RCU_APB1_CKAHB_DIV2;");
    out << QString();
    out << QStringLiteral("    /* PLL = (HXTAL /2) ×27 = 108 MHz：PREDV0@17 置位、PLLMF=RCU_PLL_MUL27 */");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_PLLSEL | RCU_CFG0_PREDV0);");
    out << QStringLiteral("    RCU_CFG0 |= RCU_PLLSRC_HXTAL | RCU_CFG0_PREDV0;");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_PLLMF | RCU_CFG0_PLLMF_4);");
    out << QStringLiteral("    RCU_CFG0 |= RCU_PLL_MUL27;");
    out << QStringLiteral("    RCU_CTL |= RCU_CTL_PLLEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCU_CTL & RCU_CTL_PLLSTB) == 0u && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCU_CTL & RCU_CTL_PLLSTB) == 0u) {");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("        SystemCoreClock = 8000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 切 PLL 到 SCS，并限时等 SCSS 稳定 */");
    out << QStringLiteral("    RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_SCS) | RCU_CKSYSSRC_PLL;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCU_CFG0 & RCU_CFG0_SCSS) != RCU_SCSS_PLL && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCU_CFG0 & RCU_CFG0_SCSS) != RCU_SCSS_PLL) {");
    out << QStringLiteral("        RCU_CFG0 &= ~RCU_CFG0_SCS;   /* 回 IRC8M，防止跑飞 */");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("        SystemCoreClock = 8000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = 108000000u;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
