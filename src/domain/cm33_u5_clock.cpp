// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.81 §6.4.4：CM33U5 档案的时钟树半边 —— U5 的 REG 固定档：
// HSI 16 MHz ÷M(1) ×N(10) ÷R(1) = 160 MHz（ST 社区 CubeMX 生成代码实锤：
// PLLM=1/N=10/R=1/MBOOST=DIV4/RGE=1/SCALE1/FLASH_LATENCY_4）。
// 结构对齐 cm0_g0_clock.cpp / cm33_l5_clock.cpp 的 M56 纪律：限时等待 +
// g_mcupack_clock_failed 降级标志 + SW 写回；离线真编译实验（tools/u5_exp）实锤的
// U5 真实形态（与 L5 五大差异）：
//   * PLL 是 H7 家族式三输出：PLL1CFGR（M-1@8 / MBOOST@12 / PLL1REN@18 / RGE@2 /
//     PLL1SRC@0）+ PLL1DIVR（N-1@0 / R-1@24），非 L5 的单 PLLCFGR + N 直接 + (R/2)-1；
//     PLL1SRC=HSI(10b)=PLL1CFGR_PLL1SRC_1；MBOOST=DIV4=PLL1MBOOST_1；RGE=3(8-16MHz)；
//   * 电压档 PWR->VOSR.VOS = SCALE1(VOS0|VOS1=0b11)（L5 是 PWR_CR1.VOS 清零）；
//     PWR 时钟 AHB3ENR.PWREN（L5 是 APB1ENR1）；等 VOSRDY=PWR_SVMSR.ACTVOSRDY
//     （L5 是 SR2_VOSF）；
//   * FLASH 有 PRFTEN（L5 无）：LATENCY_4WS + PRFTEN 单段式（L5 是 3WS→5WS 两段）；
//   * CFGR1/CFGR2 分离：SW/SWS 在 CFGR1（2 位 PLL=3，L5 单 CFGR 4 值编码），
//     HPRE/PPRE1/PPRE2 在 CFGR2（U5 无 PPRE3 位宏，APB3 分频在 RCC_CFGR3）；
//   * GPIO 端口时钟 AHB2ENR1（L5 是 AHB2ENR）；
// M33 TrustZone 关闭态、FPU CPACR、VTOR、向量布局同 L5。

#include "cm33_u5_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM33U5Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 160000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * STM32U5 REG 固定档：HSI 16 MHz ÷1（M-1=0）×10（N-1=9）÷1（R-1=0）");
    out << QStringLiteral(" * = 160 MHz（U5 上限，ST 社区 CubeMX 生成代码同款：MBOOST=DIV4、");
    out << QStringLiteral(" * RGE=8-16MHz、SCALE1、FLASH_LATENCY_4）。");
    out << QStringLiteral(" * PLL 是 H7 家族式三输出 PLL1CFGR + PLL1DIVR（非 L5 的单 PLLCFGR）。");
    out << QStringLiteral(" * TrustZone 关闭态：device header 未定义 __ARM_FEATURE_CMSE=3 →");
    out << QStringLiteral(" * RCC/FLASH/PWR 全别名到 _NS（默认非安全区 0x08000000/0x20000000）。");
    out << QStringLiteral(" * PLL 没锁上自动退回 MSI 4 MHz（M56）。HSE=%1 Hz 参数保留").arg(hseHz);
    out << QStringLiteral(" * ——本档走 HSI，HSE 待真机验证后开放；改主频请改这里或重新生成指定 -DHSE。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 4000000u;   /* 复位默认 MSI 4 MHz */");
    out << QString();
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。单镜像 = FLASH_BASE；
    // 分区工程的 APP 链接在非零地址，向量表必须指到自己的基址。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M33 有 VTOR：分区 APP 链接在非零地址时也正确 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("    /* M33 FPU（FPv5-SP）全访问：CP10/CP11=11（官方 system_stm32u5xx.c");
    out << QStringLiteral("       同款）；TrustZone 关闭态写的是非安全 SCB 的 CPACR。 */");
    out << QStringLiteral("    SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));");
    out << QString();
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗。U5 的调试外设叫 DBGMCU（同 L5/F0");
    out << QStringLiteral("       非 G0），成员 APB1FZR1 带 R，位宏 DBGMCU_APB1FZR1_DBG_*。 */");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STANDBY;");
    out << QStringLiteral("    DBGMCU->APB1FZR1 |= DBGMCU_APB1FZR1_DBG_WWDG_STOP;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 MSI 4M（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 4000000u;   /* 降级：时钟停在复位默认 MSI */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t timeout;");
    out << QString();
    out << QStringLiteral("    /* 160 MHz 必需电压 SCALE1（VOSR.VOS=0b11，U5 最高性能档）。先开 PWR");
    out << QStringLiteral("       时钟（AHB3ENR.PWREN@2，非 L5 的 APB1ENR1），写 VOS=SCALE1，等");
    out << QStringLiteral("       VOSRDY=PWR_SVMSR.ACTVOSRDY（非 L5 的 SR2_VOSF）。 */");
    out << QStringLiteral("    RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;");
    out << QStringLiteral("    PWR->VOSR = (PWR->VOSR & ~PWR_VOSR_VOS)");
    out << QStringLiteral("              | (PWR_VOSR_VOS_0 | PWR_VOSR_VOS_1);   /* SCALE1=0b11 */");
    out << QStringLiteral("    timeout = 0x2000u;");
    out << QStringLiteral("    while ((PWR->SVMSR & PWR_SVMSR_ACTVOSRDY) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* LATENCY_4WS + PRFTEN（U5 有 PRFTEN，L5 没有）；160 MHz@SCALE1");
    out << QStringLiteral("       单段式一步到位（非 L5 的 3WS→5WS 两段式）。 */");
    out << QStringLiteral("    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY)");
    out << QStringLiteral("               | FLASH_ACR_LATENCY_4WS | FLASH_ACR_PRFTEN;");
    out << QString();
    out << QStringLiteral("    /* HSI16 复位默认关，先开 HSI 并等稳定。PLL1 三输出编码（官方 HAL");
    out << QStringLiteral("       读回 pllm+1/plln+1/pllr+1 实锤）：M 写 M-1=0、N 写 N-1=9、R 写");
    out << QStringLiteral("       R-1=0；MBOOST=DIV4（PLL1MBOOST_1）、RGE=3(8-16MHz，RGE_1|RGE_0)；");
    out << QStringLiteral("       PLL1SRC=HSI(10b)=PLL1CFGR_PLL1SRC_1，PLL1REN 开 DIVR 输出。");
    out << QStringLiteral("       VCO=16M×10=160 MHz，SYSCLK=VCO÷R=160 MHz。 */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSION;");
    out << QStringLiteral("    timeout = 0x2000u;");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->PLL1CFGR = RCC_PLL1CFGR_PLL1SRC_1   /* HSI=10b */");
    out << QStringLiteral("                  | (1u << RCC_PLL1CFGR_PLL1RGE_Pos)   /* RGE=3=8-16MHz */");
    out << QStringLiteral("                  | (0u << RCC_PLL1CFGR_PLL1M_Pos)     /* M=1 → 写 0 */");
    out << QStringLiteral("                  | RCC_PLL1CFGR_PLL1MBOOST_1          /* MBOOST=DIV4 */");
    out << QStringLiteral("                  | RCC_PLL1CFGR_PLL1REN;");
    out << QStringLiteral("    RCC->PLL1DIVR = (9u << RCC_PLL1DIVR_PLL1N_Pos)   /* N=10 → 写 9 */");
    out << QStringLiteral("                  | (0u << RCC_PLL1DIVR_PLL1R_Pos);   /* R=1 → 写 0 */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLL1ON;");
    out << QStringLiteral("    timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_PLL1RDY) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 MSI，程序照跑 */");
    out << QStringLiteral("            SystemCoreClock = 4000000u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* CFGR2：HPRE/PPRE1/PPRE2 全 DIV1（U5 的 CFGR2 无 PPRE3 位宏——");
    out << QStringLiteral("       APB3 分频在 RCC_CFGR3）。CFGR1：SW=PLL（2 位值 3），SWS@2 等 3。 */");
    out << QStringLiteral("    RCC->CFGR2 = (RCC->CFGR2 & ~(RCC_CFGR2_HPRE_Msk | RCC_CFGR2_PPRE1_Msk");
    out << QStringLiteral("                              | RCC_CFGR2_PPRE2_Msk));   /* 全 DIV1 */");
    out << QStringLiteral("    RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk)");
    out << QStringLiteral("               | (RCC_CFGR1_SW_0 | RCC_CFGR1_SW_1);   /* SW=PLL(3) */");
    out << QStringLiteral("    timeout = 0x20000u;   /* 切换 SWS 同样限时（M56） */");
    out << QStringLiteral("    while ((RCC->CFGR1 & RCC_CFGR1_SWS_Msk) != (3u << RCC_CFGR1_SWS_Pos)) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            /* 关键：SW 已经写成 PLL，超时后必须写回 MSI（编码 0） */");
    out << QStringLiteral("            RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk);");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            SystemCoreClock = 4000000u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
