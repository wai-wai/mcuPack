// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.80 §6.4.4：CM33L5 档案的时钟树半边 —— L5 的 REG 固定档：
// MSI 4 MHz ÷1（PLLM=M-1=0）×55（PLLN 直接值）÷2（PLLR=(R/2)-1=0）= 110 MHz
// （官方 pack 自带 stm32l5xx_helper.c SystemClock_Config 达标解同款）。
// 结构对齐 cm0_g0_clock.cpp 的 M56 纪律：限时等待 + g_mcupack_clock_failed
// 降级标志 + SW 写回；离线真编译实验（tools/l5_exp）实锤的 L5 真实形态：
//   * M33 TrustZone 关闭态：device header 未定义 __ARM_FEATURE_CMSE=3 →
//     RCC/FLASH/PWR 全别名到 _NS（默认非安全区 0x08000000/0x20000000）；
//   * FPU：SystemInit 里 SCB->CPACR |= (3<<20)|(3<<22) 开 CP10/CP11；
//   * VTOR：M33 有该字段——SCB->VTOR = &__MCUPACK_ACTIVE_BASE（ld 锚点）；
//   * PLL 在 RCC_PLLCFGR 单寄存器且编码三方向（HAL 读回 pllm+1/plln/(pllr+1)*2
//     实锤）：PLLM 写 M-1@4、PLLN 写直接值@8、PLLR 写 (R/2)-1@25 + PLLREN@24
//     ——与 G0 的 R-1 不同！PLLSRC=MSI(01b)；VCO∈[64,344] MHz；
//   * >80 MHz 必需 VOS Range 0：先开 PWR 时钟（APB1ENR1@28）、PWR_CR1_VOS 清零、
//     等 PWR_SR2_VOSF 清零、关 PWR 时钟；
//   * 两段式提速：AHB 先 DIV2 + FLASH 3WS 切 PLL，再 DIV1 + 5WS（官方 helper 同款）；
//     L5 的 FLASH_ACR 只有 LATENCY 4 位（无 PRFTEN——与 F0/G0/F4 都不同）；
//   * CFGR_SW 4 值编码（MSI=0/HSI=1/HSE=2/PLL=3；具名宏在 HAL 头、device header
//     无，用字面值 3u）；HPRE 4 位@4、PPRE1@8、PPRE2@12 固定 DIV1；
//   * 调试外设 DBGMCU 存在（成员 APB1FZR1 带 R，位宏 DBGMCU_APB1FZR1_DBG_*）。

#include "cm33_l5_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM33L5Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 110000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * STM32L5 REG 固定档：MSI 4 MHz ÷1（PLLM=M-1=0）×55（PLLN=55");
    out << QStringLiteral(" * 直接值）÷2（PLLR=(R/2)-1=0）= 110 MHz（L5 上限，官方 pack");
    out << QStringLiteral(" * stm32l5xx_helper.c 达标解同款）。");
    out << QStringLiteral(" * 110 MHz @ VOS Range 0 两段式：AHB 先 DIV2 + 3WS 切 PLL，再 DIV1 + 5WS。");
    out << QStringLiteral(" * TrustZone 关闭态：device header 未定义 __ARM_FEATURE_CMSE=3 →");
    out << QStringLiteral(" * RCC/FLASH/PWR 全别名到 _NS（默认非安全区 0x08000000/0x20000000）。");
    out << QStringLiteral(" * PLL 没锁上自动退回 MSI 4 MHz（M56）。HSE=%1 Hz 参数保留").arg(hseHz);
    out << QStringLiteral(" * ——HSE 档待真机验证后开放；改主频请改这里或重新生成时指定 -DHSE。");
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
    out << QStringLiteral("    /* M33 FPU（FPv5-SP）全访问：CP10/CP11=11（官方 system_stm32l5xx.c");
    out << QStringLiteral("       同款）；TrustZone 关闭态写的是非安全 SCB 的 CPACR。 */");
    out << QStringLiteral("    SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));");
    out << QString();
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗。L5 的调试外设叫 DBGMCU（同 F0");
    out << QStringLiteral("       非 G0），成员 APB1FZR1 带 R，位宏 DBGMCU_APB1FZR1_DBG_*。 */");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;");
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
    out << QStringLiteral("    /* >80 MHz 必需 VOS Range 0：先开 PWR 时钟（APB1ENR1@28），VOS 清零");
    out << QStringLiteral("       （官方 PWR_REGULATOR_VOLTAGE_SCALE0=0U → PWR_CR1_VOS 写 0），等 VOSF 清零。 */");
    out << QStringLiteral("    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;");
    out << QStringLiteral("    PWR->CR1 &= ~PWR_CR1_VOS;");
    out << QStringLiteral("    timeout = 0x2000u;");
    out << QStringLiteral("    while ((PWR->SR2 & PWR_SR2_VOSF) != 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->APB1ENR1 &= ~RCC_APB1ENR1_PWREN;");
    out << QString();
    out << QStringLiteral("    /* 110 MHz @ Range 0 两段式：AHB DIV2 + LATENCY_3 先看，切 PLL 后");
    out << QStringLiteral("       DIV1 + LATENCY_5（官方 helper 同款，避免超频下冲）。L5 的 FLASH_ACR");
    out << QStringLiteral("       只有 LATENCY 4 位——无 PRFTEN（与 F0/G0/F4 都不同）。 */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_3WS;");
    out << QString();
    out << QStringLiteral("    /* MSI 复位默认开（4 MHz），只等稳定。PLL 编码三方向（HAL 读回");
    out << QStringLiteral("       pllm+1/plln/(pllr+1)*2 实锤）：PLLM 写 M-1=0、PLLN 写直接值 55、");
    out << QStringLiteral("       PLLR 写 (R/2)-1=0（R=2）——非 G0 的 R-1！PLLSRC=MSI(01b)。");
    out << QStringLiteral("       VCO=4M×55=220 MHz ∈[64,344]，N=55 ∈[8,86]。 */");
    out << QStringLiteral("    timeout = 0x2000u;");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_MSIRDY) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_0   /* MSI=01b */");
    out << QStringLiteral("                | (0u << RCC_PLLCFGR_PLLM_Pos)   /* M=1 → 写 M-1=0 */");
    out << QStringLiteral("                | (55u << RCC_PLLCFGR_PLLN_Pos)  /* N=55 → 写直接值 */");
    out << QStringLiteral("                | RCC_PLLCFGR_PLLREN");
    out << QStringLiteral("                | (0u << RCC_PLLCFGR_PLLR_Pos);  /* R=2 → 写 (R/2)-1=0 */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("    while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 MSI，程序照跑 */");
    out << QStringLiteral("            SystemCoreClock = 4000000u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* CFGR：AHB DIV2 + SW=PLL（L5 的 CFGR_SW 4 值编码 MSI=0/HSI=1/HSE=2/PLL=3，");
    out << QStringLiteral("       具名宏在 HAL 头、device header 无，用字面值 3u）。HPRE 4 位@4、");
    out << QStringLiteral("       PPRE1@8、PPRE2@12 固定 DIV1。 */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE_Msk | RCC_CFGR_PPRE1_Msk");
    out << QStringLiteral("                              | RCC_CFGR_PPRE2_Msk | RCC_CFGR_SW_Msk))");
    out << QStringLiteral("              | (0x8u << RCC_CFGR_HPRE_Pos)   /* AHB DIV2 */");
    out << QStringLiteral("              | (0u << RCC_CFGR_PPRE1_Pos)    /* APB1 DIV1 */");
    out << QStringLiteral("              | (0u << RCC_CFGR_PPRE2_Pos)    /* APB2 DIV1 */");
    out << QStringLiteral("              | 0x3u;                         /* SW=PLL */");
    out << QStringLiteral("    timeout = 0x20000u;   /* 切换 SWS 同样限时（M56） */");
    out << QStringLiteral("    while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != (0x3u << RCC_CFGR_SWS_Pos)) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            /* 关键：SW 已经写成 PLL，超时后必须写回 MSI（编码 0） */");
    out << QStringLiteral("            RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW_Msk);");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("            SystemCoreClock = 4000000u;");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 提速第二段：LATENCY_5 + AHB DIV1，110 MHz 全速（官方 helper 同款）。 */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_LATENCY_5WS;");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_HPRE_Msk) | (0u << RCC_CFGR_HPRE_Pos);");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
