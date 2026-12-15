// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.188：CM4Gd32f30x 时钟树半边。120 MHz = HXTAL(8M)/2 ×30，且 120M 必须
// 按官方 DFP 2.2.1 自带 system_gd32f30x.c 开 PMU 时钟 + LDOVS、PLL 锁定后
// 进高驱动（PMU_CTL_HDEN → HDRF、HDS → HDSRF）才切 PLL。CL 子族（25M HXTAL
// + PLL1）由档案门槛拒绝，这里只生成 HD/XD 路径。所有等待都限时并置
// g_mcupack_clock_failed 降级标志（M56 纪律）。
//
// noGiant 护栏：按 SystemInit / Update / Config 三段拆 helper，本体只组装。

#include "cm4_gd32f30x_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

void appendSystemInitLines(QStringList &out)
{
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M4F：开 CP10/CP11 全访问（官方 SystemInit 的 FPU 设置） */");
    out << QStringLiteral("#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)");
    out << QStringLiteral("    SCB->CPACR |= ((3UL << 20) | (3UL << 22));");
    out << QStringLiteral("#endif");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("    /* 官方复位序列：IRC8M → AHB DIV2 等待 → 清 SCS/CFG0/CFG1 */");
    out << QStringLiteral("    RCU_CTL |= RCU_CTL_IRC8MEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCU_CTL & RCU_CTL_IRC8MSTB) == 0u && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t i;");
    out << QStringLiteral("        RCU_CFG0 |= RCU_AHB_CKSYS_DIV2;");
    out << QStringLiteral("        for (i = 0u; i < 20000u; ++i) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCU_CFG0 &= ~RCU_CFG0_SCS;");
    out << QStringLiteral("    RCU_CTL &= ~(RCU_CTL_PLLEN | RCU_CTL_CKMEN | RCU_CTL_HXTALEN");
    out << QStringLiteral("                | RCU_CTL_HXTALBPS);");
    out << QStringLiteral("    RCU_CFG0 = 0x00000000u;");
    out << QStringLiteral("    RCU_CFG1 = 0x00000000u;");
    out << QStringLiteral("    RCU_INT = 0x009F0000u;   /* HD/XD：关全部 RCU 中断 */");
    out << QStringLiteral("}");
    out << QString();
}

void appendClockUpdateLines(QStringList &out)
{
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 8000000u;   /* 降级：时钟停在 IRC8M */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = 120000000u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
}

// 限时等待 + 失败置标志回退：HXTAL / PLL / PMU HDRF / PMU HDSRF / SCSS，
// 每处都写 SystemCoreClock=8M 并 return，绝不 Infinite loop。
void appendWaitBlock(QStringList &out, const QString &condition, const QString &failComment)
{
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while (%1 && --timeout != 0u) {").arg(condition);
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if (%1) {").arg(condition);
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;   /* %1 */").arg(failComment);
    out << QStringLiteral("        SystemCoreClock = 8000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
}

void appendSystemClockConfigLines(QStringList &out)
{
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* HXTAL 起振（限时；失败保持 IRC8M） */");
    out << QStringLiteral("    RCU_CTL |= RCU_CTL_HXTALEN;");
    appendWaitBlock(out, QStringLiteral("(RCU_CTL & RCU_CTL_HXTALSTB) == 0u"),
                    QStringLiteral("HXTAL 没稳"));
    out << QString();
    out << QStringLiteral("    /* 120M 前先开 PMU 时钟并抬 LDO 电压（官方 system_clock_120m_hxtal） */");
    out << QStringLiteral("    RCU_APB1EN |= RCU_APB1EN_PMUEN;");
    out << QStringLiteral("    PMU_CTL |= PMU_CTL_LDOVS;");
    out << QStringLiteral("    RCU_CFG0 = (RCU_CFG0 & ~(RCU_CFG0_AHBPSC | RCU_CFG0_APB1PSC | RCU_CFG0_APB2PSC))");
    out << QStringLiteral("             | RCU_AHB_CKSYS_DIV1 | RCU_APB2_CKAHB_DIV1 | RCU_APB1_CKAHB_DIV2;");
    out << QString();
    out << QStringLiteral("    /* PLL = (HXTAL /2) ×30 = 120 MHz；PLLSRC 宏名带 _IRC48M 是 GD 官方写法 */");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_PLLSEL | RCU_CFG0_PREDV0);");
    out << QStringLiteral("    RCU_CFG0 |= RCU_PLLSRC_HXTAL_IRC48M | RCU_CFG0_PREDV0;");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_PLLMF | RCU_CFG0_PLLMF_4 | RCU_CFG0_PLLMF_5);");
    out << QStringLiteral("    RCU_CFG0 |= RCU_PLL_MUL30;");
    out << QStringLiteral("    RCU_CTL |= RCU_CTL_PLLEN;");
    appendWaitBlock(out, QStringLiteral("(RCU_CTL & RCU_CTL_PLLSTB) == 0u"),
                    QStringLiteral("PLL 没锁上"));
    out << QString();
    out << QStringLiteral("    /* 高驱动握手：HDEN→HDRF、HDS→HDSRF，缺一不可（否则 120M 不稳） */");
    out << QStringLiteral("    PMU_CTL |= PMU_CTL_HDEN;");
    appendWaitBlock(out, QStringLiteral("(PMU_CS & PMU_CS_HDRF) == 0u"),
                    QStringLiteral("PMU 高驱动没就绪"));
    out << QStringLiteral("    PMU_CTL |= PMU_CTL_HDS;");
    appendWaitBlock(out, QStringLiteral("(PMU_CS & PMU_CS_HDSRF) == 0u"),
                    QStringLiteral("PMU 高驱动切换没完成"));
    out << QString();
    out << QStringLiteral("    /* 切 PLL（SCS@0..1 / SCSS@2..3，GD 三值编码 PLL=2） */");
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
    out << QStringLiteral("    SystemCoreClock = 120000000u;");
    out << QStringLiteral("}");
}

} // namespace

QString CM4Gd32f30xProfile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * GD32F30x HD/XD 固定档：120 MHz = HXTAL 8 MHz /2 ×30");
    out << QStringLiteral(" * （RCU_CFG0_PREDV0 + RCU_PLL_MUL30），PMU LDO 高压 + 高驱动模式，");
    out << QStringLiteral(" * AHB/APB2=DIV1、APB1=DIV2。HSE=%1 Hz 参数保留——板子 HXTAL").arg(hseHz);
    out << QStringLiteral(" * 不是 8 MHz 时必须同步改倍频。起振/PLL/高驱动失败自动退回 IRC8M。");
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
    appendSystemInitLines(out);
    appendClockUpdateLines(out);
    appendSystemClockConfigLines(out);
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
