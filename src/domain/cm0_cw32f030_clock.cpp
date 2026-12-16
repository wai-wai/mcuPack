// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：CM0Cw32f030 档案的时钟树半边 —— HSI 48 MHz ÷6 = 8 MHz
// → PLL ×8 = 64 MHz（官方 rcc_hsi_pll 示例 / RCC_PLL_Enable 同路径）。
// SYSCTRL 寄存器带 0x5A5A 写密钥（0x5A5A0000u），CR0/CR1 写入都要或上；
// FLASH->CR2 写密钥同样是 0x5A5A0000，WAIT 不为 0 时必须带 FETCH|CACHE。
// 结构对齐既有档案 M56 纪律：每处等待限时 + g_mcupack_clock_failed 降级标志 +
// 失败时退回 HSI 8 MHz（SystemCoreClockUpdate 尊重降级标志）。

#include "cm0_cw32f030_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Cw32f030Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    const quint32 kTargetHz = 64000000u;
    const quint32 kFallbackHz = 8000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * CW32F030 REG 固定档：HSI 48 MHz ÷6 = 8 MHz → PLL ×8 = 64 MHz");
    out << QStringLiteral(" * （SYSCTRL->PLL = WAITCYCLE16384 | FREQOUT4 | MUL8 | FREQIN1 | HSI）。");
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
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 向量表重定位到本镜像基址（分区 APP 也正确，M65 修复） */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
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
        QStringLiteral("                CW_SYSCTRL->CR0 = 0x5A5A0000u;   /* SYSCLK=HSI, HCLK/PCLK÷1 */"),
        QStringLiteral("                SystemCoreClock = %1u;").arg(kFallbackHz),
        QStringLiteral("                return;"),
    };
    out << QStringLiteral("    /* 1) HSI 选 ÷6 = 8 MHz 档（DIV=6），TRIM 取厂校区 0x12600 低 11 位 */");
    out << QStringLiteral("    CW_SYSCTRL->HSI = (0x6u << SYSCTRL_HSI_DIV_Pos)");
    out << QStringLiteral("                    | ((*(volatile uint16_t *)0x00012600u) & SYSCTRL_HSI_TRIM_Msk);");
    out << QStringLiteral("    CW_SYSCTRL->CR1 |= 0x5A5A0000u | SYSCTRL_CR1_HSIEN_Msk;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((CW_SYSCTRL->HSI & SYSCTRL_HSI_STABLE_Msk) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    for (const QString &line : rollback)
        out << line;
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 2) >24 MHz 需要 FLASH 2 等待周期（WAIT=1）+ FETCH/CACHE，");
    out << QStringLiteral("       FLASH->CR2 写密钥 0x5A5A0000；先开 FLASH AHB 时钟 */");
    out << QStringLiteral("    CW_SYSCTRL->AHBEN |= SYSCTRL_AHBEN_FLASH_Msk;");
    out << QStringLiteral("    CW_FLASH->CR2 = 0x5A5A0000u | 0x19u;   /* WAIT=1 | FETCH | CACHE */");
    out << QStringLiteral("    /* 3) PLL 源 HSI(8 MHz) ×8 = 64 MHz：WAITCYCLE=16384，FREQIN=1，FREQOUT=4 */");
    out << QStringLiteral("    CW_SYSCTRL->PLL = (0x7u << SYSCTRL_PLL_WAITCYCLE_Pos)");
    out << QStringLiteral("                     | (0x4u << SYSCTRL_PLL_FREQOUT_Pos)");
    out << QStringLiteral("                     | (0x8u << SYSCTRL_PLL_MUL_Pos)");
    out << QStringLiteral("                     | (0x1u << SYSCTRL_PLL_FREQIN_Pos)");
    out << QStringLiteral("                     | 0x3u;   /* PLLSOURCE = HSI */");
    out << QStringLiteral("    CW_SYSCTRL->CR1 |= 0x5A5A0000u | SYSCTRL_CR1_PLLEN_Msk;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((CW_SYSCTRL->PLL & SYSCTRL_PLL_STABLE_Msk) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                CW_SYSCTRL->CR1 = (CW_SYSCTRL->CR1 & ~SYSCTRL_CR1_PLLEN_Msk) | 0x5A5A0000u;");
    for (const QString &line : rollback)
        out << line;
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 4) HCLK/1（HCLKPRS=0）、PCLK/1（PCLKPRS=0），SYSCLK 切 PLL(2) */");
    out << QStringLiteral("    CW_SYSCTRL->CR0 = 0x5A5A0000u | 0x2u;");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain