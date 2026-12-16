// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：CM0Py32f040 档案的时钟树半边 —— PY32F040 REG 固定档：
// HSI 24 MHz（HSI_FS=4，TRIM = 0x1fff3208 低 16 位 | 0x1fff3348<<16，官方
// system_py32f040.c 同款）→ PLL：PLLSRC_HSI(2) + PLLMUL=0(×2) = 48 MHz
// （pllMulValue[4]={2,3,2,2}，复位 PLLMUL=00 即 ×2）；FLASH 1 等待周期；
// AHB/APB 均 ÷1。结构对齐 M56：每处等待限时 + g_mcupack_clock_failed +
// 失败时退回 HSI 8 MHz（SystemCoreClockUpdate 尊重降级标志）。

#include "cm0_py32f040_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Py32f040Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    const quint32 kTargetHz = 48000000u;
    const quint32 kFallbackHz = 8000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * PY32F040 REG 固定档：HSI 24 MHz × PLL ×2 = 48 MHz");
    out << QStringLiteral(" * （HSI_FS=4；PLLCFGR.PLLSRC=HSI(2)，PLLMUL=00(×2)）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留但不使用——本档不依赖外部晶振；").arg(hseHz);
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = %1u;   /* 复位默认 HSI 8 MHz */").arg(kFallbackHz);
    out << QString();
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 向量表重定位到本镜像基址（分区 APP 也正确，M65 修复） */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗与低功耗时钟（仅调试器在位时生效） */");
    out << QStringLiteral("    DBGMCU->APBFZ1 |= DBGMCU_APB_FZ1_DBG_IWDG_STOP | DBGMCU_APB_FZ1_DBG_WWDG_STOP;");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STOP;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = HSI/PLL 没就绪或切换超时，SystemCoreClock 停在复位默认（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = %1u;   /* 降级：时钟停在复位默认 HSI */").arg(kFallbackHz);
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    const QStringList rollback = {
        QStringLiteral("                g_mcupack_clock_failed = 1u;"),
        QStringLiteral("                RCC->CFGR &= ~RCC_CFGR_SW;   /* SW=HSI */"),
        QStringLiteral("                RCC->ICSCR = (RCC->ICSCR & 0xFE000000u) | (0x1u << RCC_ICSCR_HSI_FS_Pos)")
        + QStringLiteral(" | (*(uint32_t *)0x1fff3208u & 0xFFFFu) | (*(uint32_t *)0x1fff3348u << 16);"),
        QStringLiteral("                SystemCoreClock = %1u;").arg(kFallbackHz),
        QStringLiteral("                return;"),
    };
    out << QStringLiteral("    /* 1) HSI 选 24 MHz（HSI_FS=4），TRIM 用官方 F040 两段厂校字 */");
    out << QStringLiteral("    RCC->ICSCR = (RCC->ICSCR & 0xFE000000u) | (0x4u << RCC_ICSCR_HSI_FS_Pos)");
    out << QStringLiteral("                 | (*(uint32_t *)0x1fff3208u & 0xFFFFu) | (*(uint32_t *)0x1fff3348u << 16);");
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSION;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    for (const QString &line : rollback)
        out << line;
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 2) >24 MHz 需要 1 个 FLASH 等待周期（24 < HCLK <= 48 => 1WS） */");
    out << QStringLiteral("    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | (0x1u << FLASH_ACR_LATENCY_Pos);");
    out << QStringLiteral("    /* 3) PLL 源选 HSI（PLLSRC=2），PLLMUL=00 固定 ×2 */");
    out << QStringLiteral("    RCC->PLLCFGR = (RCC->PLLCFGR & ~(RCC_PLLCFGR_PLLSRC | RCC_PLLCFGR_PLLMUL))");
    out << QStringLiteral("                 | RCC_PLLCFGR_PLLSRC_HSI;");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                RCC->CR &= ~RCC_CR_PLLON;");
    for (const QString &line : rollback)
        out << line;
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 4) AHB/APB 均 ÷1，再 SW 切到 PLL(2) 等 SWS 确认 */");
    out << QStringLiteral("    RCC->CFGR &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE);");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_1;   /* SW=PLL(2) */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                RCC->CR &= ~RCC_CR_PLLON;");
    for (const QString &line : rollback)
        out << line;
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
