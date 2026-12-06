// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.170 §6.6.29：CM3Gd32f1x0 档案的时钟树半边 —— GD32F1x0 的 REG 固定档，
// 双主频按器件名前缀分档：GD32F150x = 72 MHz（HXTAL 8M ×9，PLLMF 编码 7），
// GD32F130x = 48 MHz（×6，编码 4）——编码 = 倍频 - 2。结构照抄 cm23_gd32e23_clock.cpp
// 的 M56 纪律（双限时等待 + g_mcupack_clock_failed 降级标志），F1x0 特有差异
// （pack 原生头 + 官方 system_gd32f1x0.c + GD32F130xx Datasheet Rev3.8 实锤）：
//   * RCU 与 E23 同构：PLL 在 RCU_CFG0（PLLMF = BIT(27)|BITS(18,21)，PLLSEL@16，
//     PLLDV@31 清零直通）；SCS 3 值编码 IRC8M=0/HXTAL=1/PLL=2；AHB/APB PSC 是
//     ST 老式非连续编码（÷2=4/÷4=5，AHB ÷2=8/÷4=9）；
//   * **APB1 上限 36 MHz** → APB1 一律 DIV2（48M 解下 24M、72M 解下 36M）；
//   * **FMC_WS 只有 WSCNT BITS(0,2)，无 PFEN 预取位**（E23 有 PFEN@4——照抄
//     会编译失败）；48M=1WS、72M=2WS；
//   * M3 有 VTOR（core_cm3.h SCB 字段在）——SystemInit 写 SCB->VTOR =
//     &__MCUPACK_ACTIVE_BASE（ld 锚点）；
//   * 调试外设宏叫 DBG_CTL0（无结构体），位宏带下划线 DBG_CTL0_FWDGT_HOLD/
//     DBG_CTL0_WWDGT_HOLD（@8/@9，同 E23）；
//   * 软复位工况按官方 SystemInit：SCSS=PLL 时先降速再切回 IRC8M、关 PLL/HXTAL、
//     清 CFG0（含 F130_150 特有的 ADCPSC/USBDPSC）——复位后从确定态重配时钟。

#include "cm3_gd32f1x0_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

// noGiant 护栏：systemClockSource 拆两段——SystemInit 体（VTOR + 软复位清场 +
// 看门狗冻结）与 SystemClock_Config 体（WS→HXTAL→低速分频→PLL→切源→AHB 提速），
// 本体只做组装。
void appendSystemInitLines(QStringList &out)
{
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M3 有 VTOR（core_cm3.h 该字段存在；F0 的 M0 没有）：分区 APP 也正确 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("    /* 软复位工况（官方 SystemInit）：上个镜像已把系统跑在 PLL 上时，");
    out << QStringLiteral("       先降速再切回 IRC8M，从确定态重配时钟。 */");
    out << QStringLiteral("    if ((RCU_CFG0 & RCU_CFG0_SCSS) == RCU_SCSS_PLL) {");
    out << QStringLiteral("        RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_AHBPSC) | RCU_AHB_CKSYS_DIV4;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCU_CFG0 &= ~RCU_CFG0_SCS;   /* SCS=0 切回 IRC8M（复位默认源） */");
    out << QStringLiteral("    RCU_CTL0 &= ~(RCU_CTL0_HXTALEN | RCU_CTL0_CKMEN | RCU_CTL0_PLLEN | RCU_CTL0_HXTALBPS);");
    out << QStringLiteral("    /* 清 RCU 配置（官方 GD32F130_150 分支：ADCPSC/USBDPSC 一并清） */");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_SCS | RCU_CFG0_AHBPSC | RCU_CFG0_APB1PSC | RCU_CFG0_APB2PSC");
    out << QStringLiteral("                | RCU_CFG0_ADCPSC | RCU_CFG0_CKOUTSEL | RCU_CFG0_CKOUTDIV");
    out << QStringLiteral("                | RCU_CFG0_PLLDV | RCU_CFG0_USBDPSC);");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_PLLSEL | RCU_CFG0_PLLMF | RCU_CFG0_PLLPREDV);");
    out << QString();
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗（GD 宏式 DBG_CTL0，位宏带下划线 _HOLD）。 */");
    out << QStringLiteral("    DBG_CTL0 |= DBG_CTL0_WWDGT_HOLD | DBG_CTL0_FWDGT_HOLD;");
    out << QStringLiteral("}");
    out << QString();
}

void appendSystemClockConfigLines(QStringList &out, quint32 kTargetHz, const QString &kMul,
                                  unsigned kWs, int mulTimes)
{
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* %1 MHz = %2 个 FLASH 等待周期（FMC_WS WSCNT 3 位）——F1x0 无 E23 的")
               .arg(kTargetHz / 1000000u).arg(kWs);
    out << QStringLiteral("       PFEN 预取位，照抄 E23 站的预取位宏会编译失败 */");
    out << QStringLiteral("    FMC_WS = (FMC_WS & (~FMC_WS_WSCNT)) | 0x%1u;").arg(kWs, 1, 16, QLatin1Char('0'));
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
    out << QStringLiteral("    /* AHB 先 DIV4 低速保护（此时 SYSCLK 还是 8M）；APB1=DIV2（36M 上限）、");
    out << QStringLiteral("       APB2=DIV1 跟 AHB 同频 */");
    out << QStringLiteral("    RCU_CFG0 = (RCU_CFG0 & ~(RCU_CFG0_AHBPSC | RCU_CFG0_APB1PSC | RCU_CFG0_APB2PSC))");
    out << QStringLiteral("             | RCU_AHB_CKSYS_DIV4 | RCU_APB1_CKAHB_DIV2 | RCU_APB2_CKAHB_DIV1;");
    out << QString();
    out << QStringLiteral("    /* PLL = HXTAL ×%1 = %2 MHz：PLLMF 编码 = 倍频 - 2，PLLSEL@16 选 HXTAL，")
               .arg(mulTimes).arg(kTargetHz / 1000000u);
    out << QStringLiteral("       PLLDV@31 清零（CK_PLL 直通）。 */");
    out << QStringLiteral("    RCU_CFG0 &= ~(RCU_CFG0_PLLSEL | RCU_CFG0_PLLMF | RCU_CFG0_PLLDV);");
    out << QStringLiteral("    RCU_CFG0 |= RCU_PLLSRC_HXTAL | %1;").arg(kMul);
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
}
} // namespace

QString CM3Gd32f1x0Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    // 双主频分档：GD32F15x → 72M（MUL9=编码 7，2WS）；其余（GD32F13x）→ 48M
    //（MUL6=编码 4，1WS）。pdsc 两子族 Dclock 都乐观标 72M，分档只能按器件名。
    const bool is72M = deviceName.startsWith(QLatin1String("GD32F15"), Qt::CaseInsensitive);
    const quint32 kTargetHz = is72M ? 72000000u : 48000000u;
    const QString kMul = is72M ? QStringLiteral("RCU_PLL_MUL9") : QStringLiteral("RCU_PLL_MUL6");
    const unsigned kWs = is72M ? 2u : 1u;
    const int kMulTimes = is72M ? 9 : 6;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * GD32F1x0 REG 固定档：%1 MHz = HXTAL 8 MHz ×%2")
               .arg(kTargetHz / 1000000u).arg(kMulTimes);
    out << QStringLiteral(" * （PLLMF 编码 = 倍频 - 2）。%1 MHz 下 Flash %2 个等待")
               .arg(kTargetHz / 1000000u).arg(kWs);
    out << QStringLiteral(" * 周期（FMC_WS WSCNT，F1x0 无 E23 的 PFEN 预取位）；PLL");
    out << QStringLiteral(" * 没锁上自动退回 IRC8M 8 MHz。APB1 一律 DIV2（36 MHz 上限），");
    out << QStringLiteral(" * APB2=DIV1 跟 AHB 同频。HSE=%1 Hz 参数保留——HXTAL 频率改动")
               .arg(hseHz);
    out << QStringLiteral(" * 需同步重算倍频。改主频请改这里，或重新生成时指定 -DHSE 参数。");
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
    appendSystemInitLines(out);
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
    appendSystemClockConfigLines(out, kTargetHz, kMul, kWs, kMulTimes);
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
