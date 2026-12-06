// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.76 §6.4.4：CM7H7 档案的时钟树半边 —— H7 的 480 MHz PLL1（PLLCKSELR 的
// DIVM1 写 M-1 + PLL1DIVR 的 N-1/P-1/Q-1/R-1，ST HAL 读回全部 +1U 实锤）、
// PWR 供电配置（CR3 SCUEN 解锁 + D3CR VOS0，480 MHz 必须；H7 的 PWR 没有
// 时钟使能位——APB4ENR 无 PWREN，与 F7 的 APB1ENR.PWREN 不同）、Flash 4 等
// 待周期 + WRHIGHFREQ_1（ACLK 240 MHz @VOS0，RM0433 表 17 原文；H7 无
// PRFTEN/ARTEN 位名），以及与 F1/F2/F4/F7 同款的 M56 两处限时等待与 HSI 回退
// （含 SW 写回；回退基准 HSI 是 64 MHz，F7 是 16）。结构逐字对齐 cm7_f7_clock.cpp：
// tests 按 0x20000u 出现次数断言。与 F7 的差异清单（离线真编译实验实锤）：
//   * PLL1 家族寄存器：PLLCKSELR/PLL1DIVR/PLLCFGR（F7 是 PLLCFGR 一管到底）；
//   * 总线分频在 D1CFGR（D1CPRE+HPRE+D1PPRE）/D2CFGR（D2PPRE1/2）/D3CFGR；
//   * VCO 960 MHz（P=2 → 480）、宽 VCO 档 PLL1VCOSEL=0、输入 8MHz=RGE_2 档；
//   * DBGMCU：WWDG1 在 APB3FZ1、IWDG1 在 APB4FZ1（F4/F7 在 APB1FZ）。

#include "cm7_h7_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

// 480 MHz 目标：VCO 固定 960 MHz（P=2，DIVP1 编码 P-1=1；H7 的 P/Q/R 偶数约束
// 满足）。VCO 输入（宽档 PLL1VCOSEL=0）合法 2~16 MHz；DIVN1 编码 N-1，
// N 合法范围 8~420（RM0433 + docs.rs stm32ral 实锤）。in = HSE/M，只接受
// 整数 MHz 整除解；N = 960/in。取 M 最小（in 最大 → 抖动最优）的第一个解。
void solvePll(quint32 hseHz, quint32 &m, quint32 &n, quint32 &rge)
{
    m = 0u;
    n = 0u;
    rge = 0u;
    const quint32 hseMhz = hseHz / 1000000u;
    if (hseHz == 0u || hseHz % 1000000u != 0u || hseMhz == 0u)
        return;
    for (quint32 mTry = 1u; mTry <= 63u; ++mTry) {
        if (hseMhz % mTry != 0u)
            continue;
        const quint32 in = hseMhz / mTry;
        if (in < 2u || in > 16u)
            continue;
        if (960u % in != 0u)
            continue;
        const quint32 nTry = 960u / in;
        if (nTry < 8u || nTry > 420u)
            continue;
        m = mTry;
        n = nTry;
        rge = in <= 2u ? 0u : (in <= 4u ? 1u : (in <= 8u ? 2u : 3u));
        return;
    }
}
} // namespace

QString CM7H7Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 480000000u;
    quint32 m = 0u;
    quint32 n = 0u;
    quint32 rge = 0u;
    solvePll(hseHz, m, n, rge);
    const bool reachable = m != 0u;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    if (reachable) {
        out << QStringLiteral(" * HSE = %1 Hz，PLL1 M=%2 ×N=%3 ÷P=2 → 480 MHz（H7 上限）；")
                   .arg(hseHz).arg(m).arg(n)
           << QStringLiteral(" * HSE 起振失败自动退回 HSI 64 MHz。AHB=240（HPRE ÷2）、APB1/2/3/4=120。");
        out << QStringLiteral(" * 注意：480 MHz 仅 rev V 硅支持（rev Y/X 上限 400，核对芯片丝印/批次）。");
    } else {
        out << QStringLiteral(" * HSE = %1 Hz 无法用 M/N/P 整数拉到 480 MHz，本模板停在 HSI 64 MHz。")
                   .arg(hseHz);
    }
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 64000000u;   /* 复位默认 HSI 64 MHz */");
    out << QString();
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。单镜像 = FLASH_BASE；
    // 分区工程的 APP 链接在非零地址，向量表必须指到自己的基址。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 向量表重定位到本镜像基址（分区 APP 也正确，M65 修复） */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    // M48：调试期外设冻结——DBGMCU 位只在调试器挂上时生效，正常运行零影响；
    // H7 的 WWDG1 冻结位在 APB3FZ1、IWDG1 在 APB4FZ1（F4/F7 同在 APB1FZ，
    // 离线真编译实验实锤），位名取自 CMSIS 器件头。
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗与低功耗时钟（仅调试器在位时生效） */");
    out << QStringLiteral("    DBGMCU->APB3FZ1 |= DBGMCU_APB3FZ1_DBG_WWDG1;");
    out << QStringLiteral("    DBGMCU->APB4FZ1 |= DBGMCU_APB4FZ1_DBG_IWDG1;");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STOPD1 | DBGMCU_CR_DBG_STANDBYD1;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 HSI（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是 HSI，报目标频率
    // 会让上层按错的主频算波特率/延时。晶振拉不到目标时时钟永远是复位默认源，直接报常量。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    if (reachable) {
        out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
        out << QStringLiteral("        SystemCoreClock = 64000000u;   /* 降级：时钟停在复位默认 HSI */");
        out << QStringLiteral("    } else {");
        out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
        out << QStringLiteral("    }");
    } else {
        out << QStringLiteral("    SystemCoreClock = 64000000u;");
    }
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    if (!reachable) {
        out << QStringLiteral("    /* 该晶振拉不到 480 MHz：用复位默认的 HSI 64 MHz，不碰 PLL */");
        out << QStringLiteral("    SystemCoreClock = 64000000u;");
        out << QStringLiteral("}");
        return out.join(kCrLf) + kCrLf;
    }
    out << QStringLiteral("    /* 480 MHz 必须 VOS0（VCORE 1.26V 档）：先 SCUEN 解锁供电配置，");
    out << QStringLiteral("       再写 D3CR.VOS=00b 并等 VOSRDY；H7 的 PWR 挂 APB4 但没有时钟");
    out << QStringLiteral("       使能位（APB4ENR 无 PWREN，PWR 始终可访问） */");
    out << QStringLiteral("    PWR->CR3 |= PWR_CR3_SCUEN;");
    out << QStringLiteral("    PWR->D3CR = (PWR->D3CR & ~PWR_D3CR_VOS);   /* VOS0 = 00b */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((PWR->D3CR & PWR_D3CR_VOSRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSEON;");
    out << QStringLiteral("    for (uint32_t i = 0; i < 0x2000u; ++i) {");
    out << QStringLiteral("        if (RCC->CR & RCC_CR_HSERDY) {");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCC->CR & RCC_CR_HSERDY) == 0u) {");
    out << QStringLiteral("        /* 晶振没起振：退回 HSI，保证程序还能跑（串口打印会提示） */");
    out << QStringLiteral("        RCC->CFGR &= ~RCC_CFGR_SW;");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;   /* F8-1：晶振没起振也是降级，标志必须置——否则 SystemCoreClockUpdate() 报回 480 MHz */");
    out << QStringLiteral("        SystemCoreClock = 64000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* ACLK 240 MHz @VOS0：4 等待周期 + 写信号延迟 10b（RM0433 表 17，");
    out << QStringLiteral("       H7 无 PRFTEN/ARTEN 位名） */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_4WS | FLASH_ACR_WRHIGHFREQ_1;");
    out << QStringLiteral("    /* HSE ÷M=%1 ×N=%2 ÷P=2 → 480 MHz；宽 VCO 档（VCOSEL=0）输入 %3 MHz=RGE_%4 档。H7 的 M/N/P 全是\"值-1\"编码（HAL 读回全部 +1U） */")
             .arg(m).arg(n).arg(960u / n).arg(rge);
    out << QStringLiteral("    RCC->PLLCKSELR = (%1u << 4) | RCC_PLLCKSELR_PLLSRC_HSE;")
             .arg(m - 1u);
    out << QStringLiteral("    RCC->PLL1DIVR = (%1u) | (1u << 9) | (3u << 16) | (3u << 24);")
             .arg(n - 1u);
    out << QStringLiteral("    RCC->PLLCFGR = (%1u << 2);   /* PLL1RGE 输入档；VCOSEL=0 宽档、FRACEN=0 */")
             .arg(rge);
    out << QStringLiteral("    /* AHB=240（HPRE ÷2，AXI 上限）、APB1/2/3/4=120（各 PPRE ÷2） */");
    out << QStringLiteral("    RCC->D1CFGR = RCC_D1CFGR_D1CPRE_DIV1 | RCC_D1CFGR_HPRE_DIV2");
    out << QStringLiteral("                | RCC_D1CFGR_D1PPRE_DIV2;");
    out << QStringLiteral("    RCC->D2CFGR = RCC_D2CFGR_D2PPRE1_DIV2 | RCC_D2CFGR_D2PPRE2_DIV2;");
    out << QStringLiteral("    RCC->D3CFGR = RCC_D3CFGR_D3PPRE_DIV2;");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLL1ON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLL1RDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 64000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL1;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 切换 SWS 同样限时（M56） */");
    out << QStringLiteral("        while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL1) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                /* 关键：SW 已经写成 PLL，超时后必须写回 HSI。");
    out << QStringLiteral("                   否则硬件稍后真正锁定时实际跑 480 MHz，而软件按 64 MHz 算波特率/延时，全差 7.5 倍。 */");
    out << QStringLiteral("                RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;");
    out << QStringLiteral("                timeout = 0x2000u;");
    out << QStringLiteral("                while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {");
    out << QStringLiteral("                    if ((--timeout) == 0u)");
    out << QStringLiteral("                        break;   /* HSI 是复位默认源；切不回去就只留标志给上层 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 64000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = 480000000u;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
