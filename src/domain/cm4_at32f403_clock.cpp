// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.189：CM4At32f403 时钟树半边。200 MHz = HEXT(8 MHz)/2 ×50（pllmult 枚举
// CRM_PLL_MULT_50 = 49，寄存器 pllmult_l/h 按 crm_pll_config 的 l=mult&0xF、
// h=(mult&0x30)>>4 拆位），pllrange = GT72MHZ（>72M 必须，官方 clock 模板实锤）。
// APB1/APB2 = ÷2（100 MHz 官方上限）；AHB 按官方模板三步切（div8 → 切 PLL →
// div2 → div1），防止 PLL 切换瞬间的过冲。所有等待都限时并置
// g_mcupack_clock_failed 降级标志（M56 纪律）。寄存器一律位域直写
//（CRM->cfg_bit.*，REG/SPL 共用同一份 system_clock.c，不依赖 SPL 库源）。
//
// noGiant 护栏：按 SystemInit / Update / Config 三段拆 helper，本体只组装。

#include "cm4_at32f403_profile.h"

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
    out << QStringLiteral("    /* 官方复位序列：HICK → AHB DIV512 等待 → 清 ctrl/cfg/misc1/clkint */");
    out << QStringLiteral("    CRM->ctrl_bit.hicken = 1u;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while (CRM->ctrl_bit.hickstbl == 0u && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CRM->cfg_bit.ahbdiv = 0x0Fu;   /* CRM_AHB_DIV_512：先低速 */");
    out << QStringLiteral("    CRM->cfg_bit.sclksel = 0u;     /* CRM_SCLK_HICK */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while (CRM->cfg_bit.sclksts != 0u && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CRM->ctrl &= ~(0x010D0000u);   /* hexten/hextbyps/cfden/pllen */");
    out << QStringLiteral("    CRM->cfg = 0u;");
    out << QStringLiteral("    CRM->misc1 = 0u;");
    out << QStringLiteral("    CRM->clkint = 0x009F0000u;   /* 关全部 CRM 中断（官方值） */");
    out << QStringLiteral("}");
    out << QString();
}

void appendClockUpdateLines(QStringList &out)
{
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 8000000u;   /* 降级：时钟停在 HICK */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = 200000000u;");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* pack 头 system_at32f403.h 声明的官方命名入口：同步两个变量 */");
    out << QStringLiteral("void system_core_clock_update(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    SystemCoreClockUpdate();");
    out << QStringLiteral("    system_core_clock = SystemCoreClock;");
    out << QStringLiteral("}");
    out << QString();
}

// 限时等待 + 失败置标志回退：HEXT / PLL / SCLK 切换，每处都写
// SystemCoreClock=8M 并 return，绝不 Infinite loop。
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
    out << QStringLiteral("    /* HEXT 起振（限时；失败保持 HICK） */");
    out << QStringLiteral("    CRM->ctrl_bit.hexten = 1u;");
    appendWaitBlock(out, QStringLiteral("CRM->ctrl_bit.hextstbl == 0u"),
                    QStringLiteral("HEXT 没稳"));
    out << QString();
    out << QStringLiteral("    /* PLL = (HEXT /2) ×50 = 200 MHz；pllmult 按 crm_pll_config 拆 l/h 位域 */");
    out << QStringLiteral("    CRM->cfg_bit.pllrcs = 1u;        /* HEXT */");
    out << QStringLiteral("    CRM->cfg_bit.pllhextdiv = 1u;    /* /2 */");
    out << QStringLiteral("    CRM->cfg_bit.pllmult_l = 0x1u;   /* CRM_PLL_MULT_50(49) & 0xF */");
    out << QStringLiteral("    CRM->cfg_bit.pllmult_h = 0x3u;   /* (49 & 0x30) >> 4 */");
    out << QStringLiteral("    CRM->cfg_bit.pllrange = 1u;      /* GT72MHZ：>72M 必须 */");
    out << QStringLiteral("    CRM->ctrl_bit.pllen = 1u;");
    appendWaitBlock(out, QStringLiteral("CRM->ctrl_bit.pllstbl == 0u"),
                    QStringLiteral("PLL 没锁上"));
    out << QString();
    out << QStringLiteral("    /* APB1/APB2 = ÷2（100 MHz 官方上限）：官方头 CRM_APB1/2_DIV_2=0x04，");
    out << QStringLiteral("     * 3 位字段合法编码只有 0x00/0x04/0x05/0x06/0x07（v2.189.2 修正，");
    out << QStringLiteral("     * 原写 0x3 是枚举外非法值） */");
    out << QStringLiteral("    CRM->cfg_bit.apb2div = 0x4u;   /* CRM_APB2_DIV_2 */");
    out << QStringLiteral("    CRM->cfg_bit.apb1div = 0x4u;   /* CRM_APB1_DIV_2 */");
    out << QString();
    out << QStringLiteral("    /* 官方三步切换：AHB 先 div8 → 切 PLL → div2 → div1，防过冲 */");
    out << QStringLiteral("    CRM->cfg_bit.ahbdiv = 0x0Au;   /* CRM_AHB_DIV_8 */");
    out << QStringLiteral("    CRM->cfg_bit.sclksel = 0x2u;   /* CRM_SCLK_PLL */");
    appendWaitBlock(out, QStringLiteral("CRM->cfg_bit.sclksts != 0x2u"),
                    QStringLiteral("SCLK 切换没完成"));
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t i;");
    out << QStringLiteral("        CRM->cfg_bit.ahbdiv = 0x08u;   /* CRM_AHB_DIV_2 */");
    out << QStringLiteral("        for (i = 0u; i < 20000u; ++i) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    CRM->cfg_bit.ahbdiv = 0x00u;   /* CRM_AHB_DIV_1 */");
    out << QStringLiteral("    SystemCoreClock = 200000000u;");
    out << QStringLiteral("}");
}

} // namespace

QString CM4At32f403Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    Q_UNUSED(deviceName);
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * AT32F403 固定档：200 MHz = HEXT 8 MHz /2 ×50（pllmult=49 拆 l/h 位域）");
    out << QStringLiteral(" * （CRM->cfg_bit.pllrcs/pllhextdiv + GT72MHZ），APB1/APB2=÷2（100M 官方");
    out << QStringLiteral(" * 上限）、AHB=÷1。官方 clock 模板三步切 AHB（div8→div2→div1）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——板子 HEXT 不是 8 MHz 时必须同步改倍频。").arg(hseHz);
    out << QStringLiteral(" * 起振/PLL/切换失败自动退回 HICK。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;   /* 复位默认 HICK 8 MHz */");
    out << QStringLiteral("uint32_t system_core_clock = 8000000u;   /* AT32 官方命名：pack 头声明，SPL 库可能引用 */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    appendSystemInitLines(out);
    appendClockUpdateLines(out);
    appendSystemClockConfigLines(out);
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
