// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.85 §6.4.4：CM4Gd32f4 档案的时钟树半边 —— GD32F4xx 的 REG 固定档：
// 200 MHz = HXTAL 25 MHz / PSC25 × N400 / P2（独立 RCU_PLL 寄存器，官方
// system_gd32f4xx.c 的 system_clock_168m_25m_hxtal 同款解）。
// 结构对齐 cm23_gd32e23_clock.cpp 的 M56 纪律：双限时等待 + g_mcupack_clock_failed
// 降级标志；离线真编译实验（tools/gd32f4_exp）实锤的 GD32F4xx 真实形态：
//   * 寄存器 API 是 GD 宏式（REG32(base+offset) 函数宏 + 位宏），只有 SCB 走
//     core_cm4.h 结构体；
//   * PLL 在独立 RCU_PLL 寄存器（F4 家族式）：低 6 位 PSC（直写 25）、N<<6（400）、
//     P 写 (P>>1)-1 <<16（P=2 → 0）、PLLSEL(HXTAL)@22、Q<<24；SYSCLK 走 PLLP
//     （RCU_CKSYSSRC_PLLP = CFG0_SCS(2)），等 RCU_SCSS_PLLP——与 E23x 的
//     CFG0 PLLMF 查表 + 3 值 SCS 不同；
//   * 升压三步（>200 MHz）：PMU_CTL_LDOVS（开 PMU 时钟 RCU_APB1EN_PMUEN）→
//     置 PLL 后 HDEN 等 HDRF → HDS 等 HDSRF，官方序列不能省；
//   * 总线分频在 CFG0：AHBPSC@4..7、APB1PSC@10..12、APB2PSC@13..15（E23x 的
//     APB1@8..10/APB2@11..13 位置不同）；168M 档 AHB=DIV1/APB1=DIV4/APB2=DIV2；
//   * FLASH：GD32F4 官方 system 文件不配等待（FMC_WS 复位值覆盖全频段、无 PFEN
//     预取位），严格跟随官方不碰 FMC——与 E23x 的 FMC_WS+PFEN 不同；
//   * M4 有 VTOR（core_cm4.h SCB_Type 有该字段）——SystemInit 写 SCB->VTOR =
//     &__MCUPACK_ACTIVE_BASE（ld 锚点）；
//   * 调试外设宏叫 DBG_CTL0/DBG_CTL1（无结构体），位宏带下划线：待机冻结在
//     DBG_CTL0_STB_HOLD@2、看门狗冻结在 DBG_CTL1_WWDGT_HOLD@11/DBG_CTL1_FWDGT_HOLD@12
//     （与 E23x 的 DBG_CTL0_WWDGT_HOLD 不同）；
//   * 软复位工况：上个镜像跑在 PLL 时先切回 IRC16M、关 PLL/HXTAL/PMU 升压，
//     从确定态重配时钟。

#include "cm4_gd32f4_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM4Gd32f4Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 200000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * GD32F4xx REG 固定档：HXTAL 25 MHz ÷25 ×400 ÷2 = 200 MHz");
    out << QStringLiteral(" * （独立 RCU_PLL 寄存器，官方 system_gd32f4xx.c 的");
    out << QStringLiteral(" * system_clock_168m_25m_hxtal 达标序列同款）。>168M 需 PMU 升压");
    out << QStringLiteral(" * 三步（LDOVS → HDEN/HDRF → HDS/HDSRF）；AHB=DIV1、APB1=DIV4、");
    out << QStringLiteral(" * APB2=DIV2；FLASH 等待周期官方 system 不配（复位值覆盖全频段）。");
    out << QStringLiteral(" * HXTAL/PLL 没锁上自动退回 IRC16M 16 MHz（M56 双限时降级）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——HXTAL 频率改动需同步重算 PSC/N。").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 16000000u;   /* 复位默认 IRC16M */");
    out << QString();
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。单镜像 = FLASH_BASE；
    // 分区工程的 APP 链接在非零地址，向量表必须指到自己的基址。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M4 有 VTOR（core_cm4.h 该字段存在）：分区 APP 也正确 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("    /* 软复位工况：上个镜像跑在 PLL 上时，先降速再切回 IRC16M，");
    out << QStringLiteral("       关 PLL/HXTAL 与 PMU 升压，从确定态重配时钟。 */");
    out << QStringLiteral("    if ((RCU_CFG0 & RCU_CFG0_SCSS) == RCU_SCSS_PLLP) {");
    out << QStringLiteral("        RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_AHBPSC) | RCU_AHB_CKSYS_DIV4;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCU_CFG0 &= ~RCU_CFG0_SCS;   /* SCS=0 切回 IRC16M（复位默认源） */");
    out << QStringLiteral("    RCU_CTL &= ~(RCU_CTL_HXTALEN | RCU_CTL_PLLEN);");
    out << QStringLiteral("    PMU_CTL &= ~(PMU_CTL_LDOVS | PMU_CTL_HDEN | PMU_CTL_HDS);");
    out << QString();
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗（仅调试器在位时生效）。GD 宏式");
    out << QStringLiteral("       DBG_CTL0/DBG_CTL1，位宏带下划线 _HOLD（非 ST 的 DBGMCU 结构体）：");
    out << QStringLiteral("       待机冻结在 CTL0，看门狗冻结在 CTL1（E23x 都在 CTL0）。 */");
    out << QStringLiteral("    DBG_CTL0 |= DBG_CTL0_STB_HOLD;");
    out << QStringLiteral("    DBG_CTL1 |= DBG_CTL1_WWDGT_HOLD | DBG_CTL1_FWDGT_HOLD;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = HXTAL 没稳或 PLL 没锁上，SystemCoreClock 停在 IRC16M（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 16000000u;   /* 降级：时钟停在复位默认 IRC16M */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t timeout;");
    out << QString();
    out << QStringLiteral("    /* HXTAL 25 MHz 使能并等稳定（限时） */");
    out << QStringLiteral("    RCU_CTL |= RCU_CTL_HXTALEN;");
    out << QStringLiteral("    timeout = 0x20000u;");
    out << QStringLiteral("    while ((RCU_CTL & RCU_CTL_HXTALSTB) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;   /* HXTAL 没稳：保持 IRC16M */");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* PMU 升压准备：开 PMU 时钟 + LDO 电压选择 */");
    out << QStringLiteral("    RCU_APB1EN |= RCU_APB1EN_PMUEN;");
    out << QStringLiteral("    PMU_CTL |= PMU_CTL_LDOVS;");
    out << QString();
    out << QStringLiteral("    /* 总线先压低速：AHB=DIV1、APB1=DIV4、APB2=DIV2 */");
    out << QStringLiteral("    RCU_CFG0 |= RCU_AHB_CKSYS_DIV1 | RCU_APB1_CKAHB_DIV4 | RCU_APB2_CKAHB_DIV2;");
    out << QString();
    out << QStringLiteral("    /* 主 PLL：PSC=25 / N=400 / P=2 / Q=9，源 HXTAL。");
    out << QStringLiteral("       P 编码 = (P>>1)-1 = 0；PLLSEL=HXTAL。独立 RCU_PLL 寄存器 */");
    out << QStringLiteral("    RCU_PLL = (25u | (400u << 6u) | (((2u >> 1u) - 1u) << 16u)");
    out << QStringLiteral("              | RCU_PLLSRC_HXTAL | (9u << 24u));");
    out << QStringLiteral("    RCU_CTL |= RCU_CTL_PLLEN;");
    out << QStringLiteral("    timeout = 0x20000u;");
    out << QStringLiteral("    while ((RCU_CTL & RCU_CTL_PLLSTB) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 高驱动三步：HDEN → HDRF → HDS → HDSRF（168M 必需，官方序列） */");
    out << QStringLiteral("    PMU_CTL |= PMU_CTL_HDEN;");
    out << QStringLiteral("    timeout = 0x20000u;");
    out << QStringLiteral("    while ((0u == (PMU_CS & PMU_CS_HDRF)) && (--timeout != 0u)) {");
    out << QStringLiteral("    }");
    out << QStringLiteral("    PMU_CTL |= PMU_CTL_HDS;");
    out << QStringLiteral("    timeout = 0x20000u;");
    out << QStringLiteral("    while ((0u == (PMU_CS & PMU_CS_HDSRF)) && (--timeout != 0u)) {");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* SYSCLK ← PLLP（GD32F4 SCS 走 PLLP，等 SCSS=PLLP） */");
    out << QStringLiteral("    RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_SCS) | RCU_CKSYSSRC_PLLP;");
    out << QStringLiteral("    timeout = 0x20000u;");
    out << QStringLiteral("    while ((RCU_CFG0 & RCU_CFG0_SCSS) != RCU_SCSS_PLLP) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            RCU_CFG0 &= ~RCU_CFG0_SCS;   /* 超时写回 IRC16M */");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
