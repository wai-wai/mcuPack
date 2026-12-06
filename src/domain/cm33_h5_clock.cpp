// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.82 §6.4.4：CM33H5 档案的时钟树半边 —— H5 的 REG 固定档：
// HSE 25 MHz ÷M(5) ×N(100) ÷P(2) = 250 MHz（VCO=500 MHz WIDE 192-836）。
// 编码由官方 system_stm32h5xx_s.c 的 SystemCoreClockUpdate 实锤（M 直接写值、
// N 写 N-1、SYSCLK 走 P 输出=P-1），250MHz 达标参数（SCALE0 + LATENCY_5）由
// ST 官方社区 CubeMX 生成代码实锤。结构对齐 cm33_u5_clock.cpp 的 M56 纪律：
// 限时等待 + g_mcupack_clock_failed 降级标志 + SW 写回；离线真编译实验
// （tools/h5_exp）实锤的 H5 真实形态（与 U5 六大差异）：
//   * M 直接写值 5@8（U5 写 M-1）；N 写 N-1=99@0；SYSCLK 走 P 输出=P-1=1@9
//     （U5 走 R 输出=R-1）；PLL1SRC=HSE(11b)（U5 是 HSI(10b)）；
//   * 新增 VCOSEL 位@5：WIDE=0（500MHz 落 192-836 档）（U5 无此位）；
//   * 电压档 PWR->VOSCR.VOS = SCALE0(0b11)@4（U5 是 VOSR.VOS）；
//     等 PWR->VOSSR.ACTVOSRDY@13（U5 是 SVMSR.ACTVOSRDY）；
//     H5 无 PWR 时钟使能位（U5 是 AHB3ENR.PWREN）—— 直接写 VOSCR；
//   * FLASH LATENCY_5WS + PRFTEN 单段式（U5 是 LATENCY_4WS）；
//   * CFGR1/CFGR2 分离：SW/SWS 在 CFGR1（2 位 PLL=3），HPRE/PPRE1/PPRE2/PPRE3
//     在 CFGR2（**H5 有 PPRE3@12**，U5 无 PPRE3 位宏）；
// M33 TrustZone 关闭态、FPU CPACR、VTOR、向量布局同 U5/L5。

#include "cm33_h5_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM33H5Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 250000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * STM32H5 REG 固定档：HSE 25 MHz ÷5（M 直接写 5）×100（N-1=99）");
    out << QStringLiteral(" * ÷2（P-1=1）= 250 MHz（H5 上限，VCO=500MHz WIDE；ST 官方社区");
    out << QStringLiteral(" * CubeMX 达标解：SCALE0 + FLASH_LATENCY_5）。");
    out << QStringLiteral(" * PLL 编码由官方 system_stm32h5xx_s.c 实锤：M 直接写值、N/P 写值-1、");
    out << QStringLiteral(" * SYSCLK 走 P 输出（非 U5 的 R）；新增 VCOSEL 位（WIDE=0）。");
    out << QStringLiteral(" * TrustZone 关闭态：device header 未定义 __ARM_FEATURE_CMSE=3 →");
    out << QStringLiteral(" * RCC/FLASH/PWR 全别名到 _NS（默认非安全区 0x08000000/0x20000000）。");
    out << QStringLiteral(" * PLL 没锁上自动退回 HSI 64 MHz（M56）。HSE=%1 Hz 参数保留").arg(hseHz);
    out << QStringLiteral(" * ——本档走 HSE（25 MHz 典型板载晶振）；改主频请改这里或重新生成指定 -DHSE。");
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
    out << QStringLiteral("    /* M33 有 VTOR：分区 APP 链接在非零地址时也正确 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("    /* M33 FPU（FPv5-SP）全访问：CP10/CP11=11（官方 system_stm32h5xx.c");
    out << QStringLiteral("       同款）；TrustZone 关闭态写的是非安全 SCB 的 CPACR。 */");
    out << QStringLiteral("    SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));");
    out << QString();
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗。H5 的调试外设叫 DBGMCU（同 U5/L5），");
    out << QStringLiteral("       成员 APB1FZR1 带 R，位宏 DBGMCU_APB1FZR1_DBG_*。 */");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STANDBY;");
    out << QStringLiteral("    DBGMCU->APB1FZR1 |= DBGMCU_APB1FZR1_DBG_WWDG_STOP;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 HSI 64M（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 64000000u;   /* 降级：时钟停在复位默认 HSI */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t timeout;");
    out << QString();
    out << QStringLiteral("    /* 250 MHz 必需 SCALE0（VOSCR.VOS=0b11@4，H5 最高性能档）。H5 无 PWR");
    out << QStringLiteral("       时钟使能位（无 RCC_AHB3ENR_PWREN）—— 直接写 VOSCR.VOS，等");
    out << QStringLiteral("       ACTVOSRDY=PWR_VOSSR.ACTVOSRDY@13（U5 是 SVMSR.ACTVOSRDY）。 */");
    out << QStringLiteral("    PWR->VOSCR = (PWR->VOSCR & ~PWR_VOSCR_VOS)");
    out << QStringLiteral("              | (PWR_VOSCR_VOS_0 | PWR_VOSCR_VOS_1);   /* SCALE0=0b11 */");
    out << QStringLiteral("    timeout = 0x2000u;");
    out << QStringLiteral("    while ((PWR->VOSSR & PWR_VOSSR_ACTVOSRDY) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* LATENCY_5WS + PRFTEN（250 MHz@SCALE0，ST CubeMX 实锤）；单段式一步");
    out << QStringLiteral("       到位（U5 是 LATENCY_4WS）。 */");
    out << QStringLiteral("    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY)");
    out << QStringLiteral("               | FLASH_ACR_LATENCY_5WS | FLASH_ACR_PRFTEN;");
    out << QString();
    out << QStringLiteral("    /* HSE 复位默认关，先开 HSE 并等稳定。PLL1 编码（官方 SystemCoreClockUpdate");
    out << QStringLiteral("       实锤）：M 直接写 5@8（无 +1！U5 是写 M-1），N 写 N-1=99@0，P 写");
    out << QStringLiteral("       P-1=1@9（SYSCLK=VCO/P，U5 走 R）；PLL1SRC=HSE(11b)=");
    out << QStringLiteral("       SRC_0|SRC_1（U5 是 HSI=10b）；RGE=2(4-8MHz，25/5=5MHz 落此档)；");
    out << QStringLiteral("       VCOSEL=WIDE=0@5；PLL1PEN 开 DIVP 输出。VCO=25/5×100=500 MHz，");
    out << QStringLiteral("       SYSCLK=500/2=250 MHz。 */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSEON;");
    out << QStringLiteral("    timeout = 0x2000u;");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_HSERDY) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->PLL1CFGR = (RCC_PLL1CFGR_PLL1SRC_0 | RCC_PLL1CFGR_PLL1SRC_1)  /* HSE=11b */");
    out << QStringLiteral("                  | (2u << RCC_PLL1CFGR_PLL1RGE_Pos)   /* RGE=2=4-8MHz */");
    out << QStringLiteral("                  | (0u << RCC_PLL1CFGR_PLL1VCOSEL_Pos) /* VCOSEL=WIDE=0 */");
    out << QStringLiteral("                  | (5u << RCC_PLL1CFGR_PLL1M_Pos)     /* M=5 直接写 */");
    out << QStringLiteral("                  | RCC_PLL1CFGR_PLL1PEN;");
    out << QStringLiteral("    RCC->PLL1DIVR = (99u << RCC_PLL1DIVR_PLL1N_Pos)    /* N=100 → 写 99 */");
    out << QStringLiteral("                  | (1u << RCC_PLL1DIVR_PLL1P_Pos);     /* P=2 → 写 1 */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLL1ON;");
    out << QStringLiteral("    timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_PLL1RDY) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("            SystemCoreClock = 64000000u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* CFGR2：HPRE/PPRE1/PPRE2/PPRE3 全 DIV1（H5 有 PPRE3@12，U5 无位宏）。");
    out << QStringLiteral("       CFGR1：SW=PLL（2 位值 3），SWS@3 等 3。 */");
    out << QStringLiteral("    RCC->CFGR2 = (RCC->CFGR2 & ~(RCC_CFGR2_HPRE_Msk | RCC_CFGR2_PPRE1_Msk");
    out << QStringLiteral("                              | RCC_CFGR2_PPRE2_Msk | RCC_CFGR2_PPRE3_Msk));");
    out << QStringLiteral("    RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk)");
    out << QStringLiteral("               | (RCC_CFGR1_SW_0 | RCC_CFGR1_SW_1);   /* SW=PLL(3) */");
    out << QStringLiteral("    timeout = 0x20000u;   /* 切换 SWS 同样限时（M56） */");
    out << QStringLiteral("    while ((RCC->CFGR1 & RCC_CFGR1_SWS_Msk) != (3u << RCC_CFGR1_SWS_Pos)) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            /* 关键：SW 已经写成 PLL，超时后必须写回 HSI（编码 0） */");
    out << QStringLiteral("            RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW_Msk);");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            SystemCoreClock = 64000000u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
