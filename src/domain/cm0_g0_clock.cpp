// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.78 §6.4.4：CM0G0 档案的时钟树半边 —— G0 的 REG 固定档：
// HSI 16 MHz ÷1（PLLM=M-1=0）×8（PLLN 直接值）÷2（PLLR=R-1=1）= 64 MHz（G0 上限，
// 官方 UM DM00451807 达标例程同款解）。
// 结构对齐 cm0_f0_clock.cpp 的 M56 纪律：双限时等待 + g_mcupack_clock_failed
// 降级标志 + SW 写回；离线真编译实验（tools/g0_exp）实锤的 G0 真实形态：
//   * PLL 在 RCC_PLLCFGR：M-1 编码（PLLM@4）、**N 直接值**（PLLN@8——HAL 读回
//     plln 原值不 +1，与 H7 的 N-1 相反！）、R-1 编码（PLLREN@28 + PLLR@29）；
//     VCO out 96~344 MHz、N∈[8,86]；
//   * SYSCLK 5 值编码：HSISYS=0/HSE=1/PLLRCLK=2/LSI=3/LSE=4（SWS 同序 0x00/0x08/0x10）；
//     pack 头里没有 RCC_CFGR_SW_PLLRCLK 具名宏，用位段宏组合写；
//   * CFGR：HPRE 4 位 @8、PPRE 3 位 @12（REG 固定档均 DIV1）；
//   * FLASH ACR：LATENCY 3 位（64 MHz=2WS）+ PRFTEN；
//   * 调试外设叫 DBG（不叫 DBGMCU——ST 的 G0 器件头里 DBGMCU_TypeDef 不存在）：
//     成员 APBFZ1/APBFZ2，位宏 DBG_APB_FZ1_DBG_*，CR 有 DBG_STANDBY；
//   * PWR 复位默认即 Range 1（RM0444 PWR_CR1 复位值 0x208 → VOS=01b，64 MHz 就绪）
//     ——不碰 PWR；HSI 16 MHz 无厂校 trim 软件读取（异于 Air001 的 ICSCR 读入）；
//   * M0+ 有 VTOR（core_cm0plus.h 有该字段）——SystemInit 写 SCB->VTOR = &__MCUPACK_ACTIVE_BASE
//     （ld 锚点；F0 的 M0 无该字段不能写）。

#include "cm0_g0_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0G0Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 64000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * STM32G0 REG 固定档：HSI 16 MHz ÷1（PLLM=M-1=0）×8（PLLN=8");
    out << QStringLiteral(" * 直接值）÷2（PLLR=R-1=1）= 64 MHz（官方 UM 达标解同款）。");
    out << QStringLiteral(" * 64 MHz @ Range 1 下 Flash 2 等待周期 + PRFTEN 预取；PLL 没锁上");
    out << QStringLiteral(" * 自动退回 HSI 16 MHz。PWR 复位默认即 Range 1（RM0444 PWR_CR1=0x208");
    out << QStringLiteral(" * → VOS=01b），64 MHz 就绪——固定档不碰 PWR。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——HSE 档待真机验证后开放。").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 16000000u;   /* 复位默认 HSI 16 MHz */");
    out << QString();
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。单镜像 = FLASH_BASE；
    // 分区工程的 APP 链接在非零地址，向量表必须指到自己的基址。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M0+ 有 VTOR（core_cm0plus.h 该字段存在；F0 的 M0 没有）：分区 APP 也正确 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QString();
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗与低功耗时钟（仅调试器在位时生效）。");
    out << QStringLiteral("       G0 的调试外设叫 DBG（不叫 DBGMCU——器件头里 DBGMCU_TypeDef 不存在），");
    out << QStringLiteral("       成员 APBFZ1、位宏 DBG_APB_FZ1_*，CR 有 DBG_STANDBY。 */");
    out << QStringLiteral("    DBG->APBFZ1 |= DBG_APB_FZ1_DBG_WWDG_STOP | DBG_APB_FZ1_DBG_IWDG_STOP;");
    out << QStringLiteral("    DBG->CR |= DBG_CR_DBG_STOP | DBG_CR_DBG_STANDBY;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 HSI（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 16000000u;   /* 降级：时钟停在复位默认 HSI */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 64 MHz @ Range 1 = 2 个 FLASH 等待周期（LATENCY 3 位，官方 UM");
    out << QStringLiteral("       达标例程 FLASH_LATENCY_2）+ 预取 PRFTEN */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_2;");
    out << QString();
    out << QStringLiteral("    /* HSI 复位默认已开（HSION=1），只等稳定；HSI 固定 16 MHz 无厂校 trim");
    out << QStringLiteral("       软件读取（复位默认即校准值，异于 Air001 的 ICSCR 0x1fff0f04 读入） */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x2000u;");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 64 MHz = HSI16 ÷M(1) ×N(8) ÷R(2)，VCO=128 MHz ∈[96,344]、N=8 ∈[8,86]。");
    out << QStringLiteral("       编码方向要特别小心（HAL 读回 pllm+1U / plln 原值 / pllr+1U）：");
    out << QStringLiteral("       PLLM 写 M-1、PLLN 写直接值（与 H7 的 N-1 相反！）、PLLR 写 R-1。 */");
    out << QStringLiteral("    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI");
    out << QStringLiteral("                | (0u << RCC_PLLCFGR_PLLM_Pos)   /* M=1 → 写 M-1=0 */");
    out << QStringLiteral("                | (8u << RCC_PLLCFGR_PLLN_Pos)   /* N=8 → 写直接值 */");
    out << QStringLiteral("                | RCC_PLLCFGR_PLLREN");
    out << QStringLiteral("                | (1u << RCC_PLLCFGR_PLLR_Pos);  /* R=2 → 写 R-1=1 */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 16000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 总线分频 DIV1 + 切 PLLRCLK（G0 的 SYSCLK 5 值编码：HSISYS=0");
    out << QStringLiteral("       HSE=1 PLLRCLK=2 LSI=3 LSE=4；pack 头无 SW_PLLRCLK 具名宏，");
    out << QStringLiteral("       用位段宏组合。HPRE 4 位@8、PPRE 3 位@12——位置与 F0 的位 8");
    out << QStringLiteral("       不同。 */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE_Msk | RCC_CFGR_PPRE_Msk | RCC_CFGR_SW_Msk))");
    out << QStringLiteral("              | (0u << RCC_CFGR_HPRE_Pos)   /* AHB = SYSCLK */");
    out << QStringLiteral("              | (0u << RCC_CFGR_PPRE_Pos)   /* APB = HCLK    */");
    out << QStringLiteral("              | 0x2u;                        /* SW = PLLRCLK  */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 切换 SWS 同样限时（M56） */");
    out << QStringLiteral("        while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != 0x10u) {   /* SWS=PLLRCLK */");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                /* 关键：SW 已经写成 PLL，超时后必须写回 HSISYS */");
    out << QStringLiteral("                RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW_Msk) | 0x0u;");
    out << QStringLiteral("                timeout = 0x2000u;");
    out << QStringLiteral("                while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != 0x00u) {   /* SWS=HSISYS */");
    out << QStringLiteral("                    if ((--timeout) == 0u)");
    out << QStringLiteral("                        break;   /* HSI 是复位默认源；切不回去就只留标志给上层 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 16000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
