// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.83 §6.4.4：CM0C0 档案的时钟树半边 —— C0 的 REG 固定档：
// HSI 48 MHz 直达（无 PLL！清 SYSDIV÷1 + HSIDIV÷1）= 48 MHz（C0 上限，
// ST 官方 Nucleo-C0 SystemClock_Config = HSI + SYSCLK_DIV1 + FLASH_LATENCY_1 实锤）。
// 结构对齐 cm0_g0_clock.cpp 的 M56 纪律：双限时等待 + g_mcupack_clock_failed
// 降级标志；离线真编译实验（tools/c0_exp）实锤的 C0 真实形态：
//   * C0 无 PLL：RCC 无任何 PLLCFGR/PLLON 位；HSI 48M 直选 SW=0；
//   * RCC_CR 两级分频 SYSDIV[4:2] + HSIDIV[13:11] 清 0 = ÷1；
//   * SYSCLK 源编码 4 值：HSI=0/HSE=1/LSI=3/LSE=4（SWS@3 同序）；
//   * CFGR 单寄存器：SW@0(3位)/HPRE@8(4位)/PPRE@12(3位)；
//   * FLASH ACR：LATENCY 3 位但只两档（FLASH_LATENCY_1 = FLASH_ACR_LATENCY_0 = 1<<0），
//     48 MHz = 1 WS + PRFTEN（G0 是 2 WS）；
//   * 调试外设叫 DBG（同 G0）：成员 APBFZ1/APBFZ2，位宏 DBG_APB_FZ1_DBG_*；
//   * M0+ 有 VTOR（core_cm0plus.h 有该字段）——SystemInit 写 SCB->VTOR = &__MCUPACK_ACTIVE_BASE。

#include "cm0_c0_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0C0Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 48000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * STM32C0 REG 固定档：HSI 48 MHz 直达（无 PLL！清 SYSDIV÷1 + HSIDIV÷1）");
    out << QStringLiteral(" * = 48 MHz（ST 官方 Nucleo-C0 达标解同款：HSI + SYSCLK_DIV1）。");
    out << QStringLiteral(" * 48 MHz Flash 1 等待周期（FLASH_LATENCY_1 = FLASH_ACR_LATENCY_0）+ PRFTEN 预取；");
    out << QStringLiteral(" * HSI 没就绪自动保留复位默认（SystemCoreClock 停在 48M 复位值）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——C0 无 PLL，HSE 档待真机验证后开放。").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 48000000u;   /* 复位默认 HSI 48 MHz */");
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
    out << QStringLiteral("       C0 的调试外设叫 DBG（同 G0，不叫 DBGMCU），成员 APBFZ1、");
    out << QStringLiteral("       位宏 DBG_APB_FZ1_*，CR 有 DBG_STANDBY。 */");
    out << QStringLiteral("    DBG->APBFZ1 |= DBG_APB_FZ1_DBG_WWDG_STOP | DBG_APB_FZ1_DBG_IWDG_STOP;");
    out << QStringLiteral("    DBG->CR |= DBG_CR_DBG_STOP | DBG_CR_DBG_STANDBY;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = HSI 没就绪，SystemCoreClock 保留复位默认（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 48000000u;   /* 降级：时钟停在复位默认 HSI */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 48 MHz = 1 个 FLASH 等待周期（LATENCY 3 位但只 0/1 两档，");
    out << QStringLiteral("       FLASH_LATENCY_1 = FLASH_ACR_LATENCY_0 = 1<<0）+ 预取 PRFTEN */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_0;");
    out << QString();
    out << QStringLiteral("    /* C0 无 PLL：清 SYSDIV[4:2] 与 HSIDIV[13:11] = ÷1，HSI 48 MHz 直达 SYSCLK */");
    out << QStringLiteral("    RCC->CR &= ~(RCC_CR_SYSDIV_Msk | RCC_CR_HSIDIV_Msk);");
    out << QString();
    out << QStringLiteral("    /* HSI 使能 + 等就绪（复位默认已开，显式钉稳；M56 双限时） */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSION;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x2000u;");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* HSI 没就绪：保留复位默认，程序照跑 */");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 总线分频 DIV1 + SW=HSI(0)（C0 单 CFGR：HPRE@8/PPRE@12/SW@0，");
    out << QStringLiteral("       SYSCLK 源 4 值编码 HSI=0/HSE=1/LSI=3/LSE=4，无 G0 的 PLLRCLK=2） */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE_Msk | RCC_CFGR_PPRE_Msk | RCC_CFGR_SW_Msk))");
    out << QStringLiteral("              | (0u << RCC_CFGR_HPRE_Pos)   /* AHB = SYSCLK */");
    out << QStringLiteral("              | (0u << RCC_CFGR_PPRE_Pos)   /* APB = HCLK    */");
    out << QStringLiteral("              | 0u;                          /* SW = HSI      */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x2000u;   /* 等 SWS=HSI(0)，M56 双限时第二处 */");
    out << QStringLiteral("        while ((RCC->CFGR & RCC_CFGR_SWS_Msk) != 0x00u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
