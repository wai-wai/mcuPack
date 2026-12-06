// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.79 §6.4.4：CM23Gd32e23 档案的时钟树半边 —— GD32E23x 的 REG 固定档：
// HXTAL 8 MHz ×9（RCU_PLL_MUL9 = CFG0_PLLMF(7)，编码 = 倍频 - 2）= 72 MHz
// （GD32E230 上限，官方 system_gd32e23x.c 的 system_clock_72m_hxtal 同款解）。
// 结构对齐 cm0_g0_clock.cpp 的 M56 纪律：双限时等待 + g_mcupack_clock_failed
// 降级标志；离线真编译实验（tools/gd32e23_exp）实锤的 GD32E23x 真实形态：
//   * 寄存器 API 是 GD 宏式（REG32(base+offset) 函数宏 + 位宏），无 RCC 箭头结构体
//     写法；只有 NVIC/SCB 走 core_cm23.h 结构体；
//   * PLL 在 RCU_CFG0：PLLMF 5 位（BITS(18,21) + PLLMF4@27），编码 = 倍频 - 2
//     （MUL2=0 … MUL32=30）；PLL 源 RCU_CFG0_PLLSEL@16（HXTAL=1）；PLLDV@31 清零
//     （CK_PLL 直通）；
//   * SYSCLK 3 值编码 SCS@0..1：IRC8M=0/HXTAL=1/PLL=2（SCSS@2..3 同序，PLL=0x8）；
//   * 总线分频全在 CFG0：AHBPSC@4..7、APB1PSC@8..10、APB2PSC@11..13（编码 =
//     ST 老式非连续：0=÷1 4=÷2 5=÷4…；AHB 的 ÷2=8/÷4=9——官方序列先 AHB DIV4
//     低速保护，切 PLL 后 RCU_MODIFY_UP_2 逐步 DIV2→DIV1 提速）；
//   * FLASH 等待：FMC_WS WSCNT 3 位@0..2（72M=2）+ PFEN@4 预取（寄存器名
//     FMC_WS，非 ST 的 FLASH_ACR）；
//   * M23 有 VTOR（core_cm23.h SCB_Type 有该字段）——SystemInit 写 SCB->VTOR =
//     &__MCUPACK_ACTIVE_BASE（ld 锚点）；
//   * 调试外设宏叫 DBG_CTL0（无结构体），位宏带下划线 DBG_CTL0_WWDGT_HOLD；
//   * 软复位工况按官方 SystemInit：SCSS=PLL 时先降速再切回 IRC8M、关 PLL/HXTAL、
//     清 CFG0——复位后从确定态重配时钟。

#include "cm23_gd32e23_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM23Gd32e23Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 72000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * GD32E23x REG 固定档：HXTAL 8 MHz ×9（PLLMF9 = 编码 7）=");
    out << QStringLiteral(" * 72 MHz（官方 system_gd32e23x.c 达标序列同款）。72 MHz 下");
    out << QStringLiteral(" * Flash 2 等待周期 + 预取（FMC_WS WSCNT=2 + PFEN）；PLL 没锁上");
    out << QStringLiteral(" * 自动退回 IRC8M 8 MHz。AHB 先 DIV4 低速保护，切 PLL 后逐步");
    out << QStringLiteral(" * DIV2→DIV1 提速（官方 RCU_MODIFY_UP_2 展开）；APB1=APB2=DIV1");
    out << QStringLiteral(" * （GD32E230 无 F1 的 APB1 36M 上限，两口 APB 都跑 72M）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——HXTAL 频率改动需同步重算倍频。").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;   /* 复位默认 IRC8M 8 MHz */");
    out << QString();
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。单镜像 = FLASH_BASE；
    // 分区工程的 APP 链接在非零地址，向量表必须指到自己的基址。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M23 有 VTOR（core_cm23.h 该字段存在；F0 的 M0 没有）：分区 APP 也正确 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("    /* 软复位工况（官方 SystemInit）：上个镜像已把系统跑在 PLL 上时，");
    out << QStringLiteral("       先降速再切回 IRC8M，从确定态重配时钟。 */");
    out << QStringLiteral("    if ((RCU_CFG0 & RCU_CFG0_SCSS) == RCU_SCSS_PLL) {");
    out << QStringLiteral("        RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_AHBPSC) | RCU_AHB_CKSYS_DIV4;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCU_CFG0 &= ~RCU_CFG0_SCS;   /* SCS=0 切回 IRC8M（复位默认源） */");
    out << QStringLiteral("    RCU_CTL0 &= ~(RCU_CTL0_HXTALEN | RCU_CTL0_CKMEN | RCU_CTL0_PLLEN | RCU_CTL0_HXTALBPS);");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_SCS | RCU_CFG0_AHBPSC | RCU_CFG0_APB1PSC | RCU_CFG0_APB2PSC");
    out << QStringLiteral("                | RCU_CFG0_CKOUTSEL | RCU_CFG0_CKOUTDIV | RCU_CFG0_PLLDV");
    out << QStringLiteral("                | RCU_CFG0_PLLSEL | RCU_CFG0_PLLMF | RCU_CFG0_PLLMF4);");
    out << QString();
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗（仅调试器在位时生效）。GD 宏式");
    out << QStringLiteral("       DBG_CTL0，位宏带下划线 _HOLD（非 ST 的 DBGMCU 结构体）。 */");
    out << QStringLiteral("    DBG_CTL0 |= DBG_CTL0_WWDGT_HOLD | DBG_CTL0_FWDGT_HOLD;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = HXTAL 没稳或 PLL 没锁上，SystemCoreClock 停在 IRC8M（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 8000000u;   /* 降级：时钟停在复位默认 IRC8M */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 72 MHz = 2 个 FLASH 等待周期（FMC_WS WSCNT 3 位，官方 WS_WSCNT_2）");
    out << QStringLiteral("       + 预取 PFEN@4——寄存器叫 FMC_WS，非 ST 的 FLASH_ACR */");
    out << QStringLiteral("    FMC_WS = (FMC_WS & (~FMC_WS_WSCNT)) | FMC_WS_PFEN | 0x2u;");
    out << QString();
    out << QStringLiteral("    /* HXTAL 使能并等稳定（官方序列第一处限时） */");
    out << QStringLiteral("    RCU_CTL0 |= RCU_CTL0_HXTALEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCU_CTL0 & RCU_CTL0_HXTALSTB) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* HXTAL 没稳：保持 IRC8M，程序照跑 */");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 官方序列：切 PLL 前先低速——AHB = SYSCLK/4（此时 SYSCLK 还是 8M）");
    out << QStringLiteral("       APB1 = APB2 = AHB（DIV1）。GD32E230 无 F1 的 APB1 36M 上限。 */");
    out << QStringLiteral("    RCU_CFG0 = (RCU_CFG0 & ~(RCU_CFG0_AHBPSC | RCU_CFG0_APB1PSC | RCU_CFG0_APB2PSC))");
    out << QStringLiteral("             | RCU_AHB_CKSYS_DIV4 | RCU_APB1_CKAHB_DIV1 | RCU_APB2_CKAHB_DIV1;");
    out << QString();
    out << QStringLiteral("    /* PLL = HXTAL ×9 = 72 MHz：PLLMF 5 位编码 = 倍频 - 2（MUL9 = 7），");
    out << QStringLiteral("       PLLSEL@16 选 HXTAL，PLLDV@31 清零（CK_PLL 直通）。 */");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_PLLSEL | RCU_CFG0_PLLMF | RCU_CFG0_PLLDV);");
    out << QStringLiteral("    RCU_CFG0 |= RCU_PLLSRC_HXTAL | RCU_PLL_MUL9;");
    out << QStringLiteral("    RCU_CTL0 |= RCU_CTL0_PLLEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("        while ((RCU_CTL0 & RCU_CTL0_PLLSTB) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 IRC8M，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 切 PLL（GD 的 SYSCLK 3 值编码 SCS@0..1：IRC8M=0/HXTAL=1/PLL=2） */");
    out << QStringLiteral("    RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_SCS) | RCU_CKSYSSRC_PLL;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 切换 SCSS 同样限时（M56） */");
    out << QStringLiteral("        while ((RCU_CFG0 & RCU_CFG0_SCSS) != RCU_SCSS_PLL) {   /* SCSS=PLL(0x8) */");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                /* 关键：SCS 已经写成 PLL，超时后必须写回 IRC8M */");
    out << QStringLiteral("                RCU_CFG0 &= ~RCU_CFG0_SCS;");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 官方 RCU_MODIFY_UP_2：AHB 逐步 DIV2 → DIV1 提速（各留一段延时） */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t i;");
    out << QStringLiteral("        for (i = 0; i < 0x80u; ++i) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("        RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_AHBPSC) | RCU_AHB_CKSYS_DIV2;");
    out << QStringLiteral("        for (i = 0; i < 0x80u; ++i) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("        RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_AHBPSC) | RCU_AHB_CKSYS_DIV1;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
