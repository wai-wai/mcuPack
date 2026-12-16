// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.194：CM0Py32f030 档案的时钟树半边 —— PY32F030 REG 固定档：
// HSI 24 MHz × PLL 固定 ×2 = 48 MHz（官方 LL_PLL_ConfigSystemClock_HSI 同路径：
// 先 HSI 选 24 MHz 档并等 HSIRDY，>24 MHz 先设 FLASH 1 等待周期，PLLCFGR.PLLSRC=HSI(0)，
// 开 PLL 等 PLLRDY，CFGR.SW=PLL(2) 等 SWS=PLL，AHB/APB 均 ÷1）。
// 结构对齐 Air001 档案的 M56 纪律：每处等待限时 + g_mcupack_clock_failed 降级标志 +
// 失败时把时钟退回复位默认 HSI 8 MHz（SystemCoreClockUpdate 尊重降级标志）。
// 与 Air001 的差异：
//   * HSI 频率档写 HSI_FS=4（HSIFreqTable[4]=24 MHz），TRIM 从 0x1fff0f04 厂校区读低 13 位；
//   * PLL 固定 ×2，无 HSE 分支（不依赖外部晶振），FLASH->ACR 需 1 等待周期；
//   * M48 调试冻结位：DBGMCU 的 APBFZ1（IWDG/WWDG_STOP）+ CR.DBG_STOP。

#include "cm0_py32f030_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Py32f030Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    const quint32 kTargetHz = 48000000u;
    const quint32 kFallbackHz = 8000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * PY32F030 REG 固定档：HSI 24 MHz × PLL 固定 ×2 = 48 MHz");
    out << QStringLiteral(" * （HSI_FS=4，官方 HSIFreqTable[4]=24M；PLLCFGR.PLLSRC=HSI）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留但不使用——本档不依赖外部晶振；").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = %1u;   /* 复位默认 HSI 8 MHz */").arg(kFallbackHz);
    out << QString();
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 向量表重定位到本镜像基址（分区 APP 也正确，M65 修复） */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    // M48：调试期外设冻结（仅调试器挂上时生效，正常运行零影响）。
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
    // 回退片段统一：关 PLL、SW 回 HSI、HSI_FS 回 1(8MHz)、置降级标志、返回。
    const QStringList rollback = {
        QStringLiteral("                g_mcupack_clock_failed = 1u;"),
        QStringLiteral("                RCC->CFGR &= ~RCC_CFGR_SW;   /* SW=HSI */"),
        QStringLiteral("                RCC->ICSCR = (RCC->ICSCR & ~RCC_ICSCR_HSI_FS) | (0x1u << RCC_ICSCR_HSI_FS_Pos);"),
        QStringLiteral("                SystemCoreClock = %1u;").arg(kFallbackHz),
        QStringLiteral("                return;"),
    };
    out << QStringLiteral("    /* 1) HSI 选 24 MHz 档（HSI_FS=4），TRIM 取厂校区 0x1fff0f04 低 13 位 */");
    out << QStringLiteral("    RCC->ICSCR = (RCC->ICSCR & 0xFFFF0000u) | (0x4u << RCC_ICSCR_HSI_FS_Pos)");
    out << QStringLiteral("                 | (*(uint32_t *)0x1fff0f04u & 0x1fffu);");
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
    out << QStringLiteral("    /* 2) >24 MHz 需要 1 个 FLASH 等待周期（官方 LL_SetFlashLatency：24 < HCLK <= 48 => 1WS） */");
    out << QStringLiteral("    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY;");
    out << QStringLiteral("    /* 3) PLL 源选 HSI（PLLCFGR.PLLSRC=0），倍频固定 ×2 */");
    out << QStringLiteral("    RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLSRC;");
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
    out << QStringLiteral("    /* 4) AHB/APB 均 ÷1（复位默认 0，显式清一次），再 SW 切到 PLL(2) 等 SWS 确认 */");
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