// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.84 §6.4.4：CM0L0 档案的时钟树半边 —— L0 的 REG 固定档：
// HSI16 ÷PLLDIV2 ×PLLMUL4 = 32 MHz（复位默认 MSI 2.097 MHz，显式切 PLL）。
// 结构对齐 cm0_c0_clock.cpp / cm0_g0_clock.cpp 的 M56 纪律：双限时等待 +
// g_mcupack_clock_failed 降级标志；离线真编译实验（tools/l0_exp）实锤的 L0 真实形态：
//   * 复位默认 MSI 2.097 MHz（SystemCoreClock 初值 2097152，不像 G0/C0 复位即 HSI）；
//   * HSI 16 MHz，清 HSIDIVEN@3 保持全速；PLLSRC@16 单 bit HSI=0；
//   * PLLMUL@18 写 1(×4，查表 index)、PLLDIV@22 写 1(÷2，写值+1=除数) → 32 MHz；
//   * SYSCLK 源 4 值 MSI=0/HSI=1/HSE=2/PLL=3，SWS@2 同序；
//   * 单 CFGR：SW@0/HPRE@4/PPRE1@8/PPRE2@11（双 APB，同 F1 风格，非 G0/C0 单 PPRE@12）；
//   * FLASH ACR LATENCY 单 bit（1=1WS）+ PRFTEN；
//   * 调试外设叫 DBGMCU（非 G0/C0 的 DBG）：成员 APB1FZ/APB2FZ，位宏 DBGMCU_APB1_FZ_*。

#include "cm0_l0_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0L0Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 32000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * STM32L0 REG 固定档：HSI16 ÷PLLDIV2 ×PLLMUL4 = 32 MHz（复位默认 MSI 2 MHz，显式切 PLL）。");
    out << QStringLiteral(" * PLLMUL 写 1=×4（查表 index）、PLLDIV 写 1=÷2（写值+1），官方 SystemCoreClockUpdate 同口径。");
    out << QStringLiteral(" * 32 MHz Flash 1 等待周期（LATENCY 单 bit=1）+ PRFTEN 预取；");
    out << QStringLiteral(" * HSI/PLL 没就绪自动保留复位默认 MSI 2 MHz（g_mcupack_clock_failed，M56）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——L0 固定档走内部 HSI，不依赖外部晶振。").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 2097152u;   /* 复位默认 MSI 2.097 MHz */");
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
    out << QStringLiteral("       L0 的调试外设叫 DBGMCU（非 G0/C0 的 DBG），成员 APB1FZ/APB2FZ，");
    out << QStringLiteral("       位宏 DBGMCU_CR_DBG_* / DBGMCU_APB1_FZ_*。 */");
    out << QStringLiteral("    DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_WWDG_STOP | DBGMCU_APB1_FZ_DBG_IWDG_STOP;");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STOP;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = HSI/PLL 没就绪，SystemCoreClock 保留复位默认 MSI 2 MHz（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 2097152u;   /* 降级：时钟停在复位默认 MSI */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 32 MHz = 1 个 FLASH 等待周期（LATENCY 单 bit：0=0WS/1=1WS）+ 预取 PRFTEN */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY;");
    out << QString();
    out << QStringLiteral("    /* HSI 16 MHz 使能 + 等就绪（M56 双限时第一处）；清 HSIDIVEN@3 保持全速 */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSION;");
    out << QStringLiteral("    RCC->CR &= ~RCC_CR_HSIDIVEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x2000u;");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* HSI 没就绪：保留复位默认，程序照跑 */");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* PLL = HSI16 ÷2 ×4 = 32 MHz：PLLSRC=HSI(0)、PLLMUL 写 1(×4)、PLLDIV 写 1(÷2)。");
    out << QStringLiteral("       L0 编码与前几站不同：PLLMUL 查表 index、PLLDIV 写值+1=除数。 */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PLLSRC | RCC_CFGR_PLLMUL | RCC_CFGR_PLLDIV))");
    out << QStringLiteral("              | (0u << RCC_CFGR_PLLSRC_Pos)     /* HSI 源 */");
    out << QStringLiteral("              | (1u << RCC_CFGR_PLLMUL_Pos)     /* ×4 (PLLMUL4, 查表 index=1) */");
    out << QStringLiteral("              | (1u << RCC_CFGR_PLLDIV_Pos);    /* ÷2 (PLLDIV2, 写值+1=2) */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x2000u;");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 总线分频 DIV1（L0 双 APB：HPRE@4/PPRE1@8/PPRE2@11，非 G0/C0 单 PPRE@12） */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2))");
    out << QStringLiteral("              | (0u << RCC_CFGR_HPRE_Pos)");
    out << QStringLiteral("              | (0u << RCC_CFGR_PPRE1_Pos)");
    out << QStringLiteral("              | (0u << RCC_CFGR_PPRE2_Pos);");
    out << QStringLiteral("    /* 切 SYSCLK = PLL(3)（L0 4 值编码 MSI=0/HSI=1/HSE=2/PLL=3） */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW_Msk) | (3u << RCC_CFGR_SW_Pos);");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x2000u;   /* 等 SWS=PLL(3)，M56 双限时第二处 */");
    out << QStringLiteral("        while (((RCC->CFGR & RCC_CFGR_SWS) >> RCC_CFGR_SWS_Pos) != 3u) {");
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
