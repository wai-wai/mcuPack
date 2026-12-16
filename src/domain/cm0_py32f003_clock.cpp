// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：CM0Py32f003 档案的时钟树半边 —— PY32F003 RFC 固定档：
// HSI 24 MHz（HSI_FS=4，HSIFreqTable[4]=24 MHz；TRIM 取 0x1fff0f04 低 13 位），
// F003 器件头没有 PLL 控制位（RCC_CR 只有 HSI/HSE，PLLCFGR 只有 PLLSRC），
// 因此不开 PLL、不使用 HSE，FLASH 0 等待（<=24 MHz），AHB/APB 均 ÷1。
// 结构对齐 M56：HSIRDY 等待限时 + g_mcupack_clock_failed 降级标志 +
// 失败时把 HSI_FS 回退到 1（8 MHz）。

#include "cm0_py32f003_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Py32f003Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    const quint32 kTargetHz = 24000000u;
    const quint32 kFallbackHz = 8000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * PY32F003 REG 固定档：HSI 24 MHz（HSI_FS=4），无 PLL / 无 HSE。");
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
    out << QStringLiteral("/* 时钟降级标志：1 = HSI 没就绪，SystemCoreClock 停在复位默认（M56） */");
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
    out << QStringLiteral("    /* 2) 24 MHz 无需等待周期：清 FLASH LATENCY 为 0WS */");
    out << QStringLiteral("    FLASH->ACR &= ~FLASH_ACR_LATENCY;");
    out << QStringLiteral("    /* 3) AHB/APB 均 ÷1，SYSCLK 保持 HSI（复位默认 HSI；F003 无 PLL） */");
    out << QStringLiteral("    RCC->CFGR &= ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE | RCC_CFGR_SW);");
    out << QStringLiteral("    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
