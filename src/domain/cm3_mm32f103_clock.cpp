// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.190：CM3Mm32f103 时钟树半边。96 MHz = HSE 8 MHz × 12（PLLDN=11，PLLDM=0），
// 与官方 DFP 1.4.8 自带 system_MM32F103x8xB.c 的 SetSysClockTo96 逐值对齐：
//   FLASH->ACR = PRFTBE | 3 等待周期（0x03）
//   RCC->CFGR  = HPRE_DIV1 | PPRE2_DIV1 | PPRE1_DIV2 | PLLSRC(HSE)
//   RCC->CR    |= 0x2C000000（PLLDN=11 → N=12；PLLDM=0 → M=1）
//   SW=PLL 等 SWS==0x08。
// 等待循环改成限时 + g_mcupack_clock_failed 降级（M56 纪律：失败写回 HSI，
// 不让程序死等，也不让 SystemCoreClock 报错频率）。

#include "cm3_mm32f103_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
const quint32 kTargetHz = 96000000u;
const quint32 kHsiHz = 8000000u;   // MM32F103 HSI_RC 48 MHz / 6 = 8 MHz（复位默认）
} // namespace

QString CM3Mm32f103Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    Q_UNUSED(deviceName);
    // PLL：F_CLKO = F_REFIN × N / M，N = PLLDN+1（CR[31:26]），M = PLLDM+1（CR[22:20]）。
    // PLLSRC=1 → F_REFIN = HSE（PLLXTPRE=0 不分频）。生成期按晶振算好倍数，不硬编码。
    const quint32 mul = hseHz ? kTargetHz / hseHz : 0u;
    const bool reachable = hseHz && (kTargetHz % hseHz == 0u) && mul >= 2u && mul <= 64u;
    const quint32 plldn = mul ? mul - 1u : 0u;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    if (reachable) {
        out << QStringLiteral(" * HSE = %1 Hz，PLL ×%2（N=PLLDN+1=%2、M=PLLDM+1=1）→ 96 MHz；")
                   .arg(hseHz).arg(mul);
    } else {
        out << QStringLiteral(" * HSE = %1 Hz 无法用 PLLDN(2~64) 整倍数拉到 96 MHz，本模板停在 HSI 8 MHz。")
                   .arg(hseHz);
    }
    out << QStringLiteral(" * AHB/APB2=DIV1、APB1=DIV2（48 MHz）。HSE/PLL 起振失败退回 HSI 8 MHz");
    out << QStringLiteral(" * （g_mcupack_clock_failed）。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = %1u;   /* 复位默认 HSI 8 MHz */").arg(kHsiHz);
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M3 有 VTOR：分区 APP 也指向自己的向量表 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    if (reachable) {
        out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
        out << QStringLiteral("        SystemCoreClock = %1u;   /* 降级：时钟停在 HSI */").arg(kHsiHz);
        out << QStringLiteral("    } else {");
        out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
        out << QStringLiteral("    }");
    } else {
        out << QStringLiteral("    SystemCoreClock = %1u;").arg(kHsiHz);
    }
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    if (!reachable) {
        out << QStringLiteral("    /* 该晶振拉不到 96 MHz：用复位默认 HSI 8 MHz，不碰 PLL */");
        out << QStringLiteral("    SystemCoreClock = %1u;").arg(kHsiHz);
        out << QStringLiteral("}");
        return out.join(kCrLf) + kCrLf;
    }
    out << QStringLiteral("    /* HSE 起振（限时；失败保持 HSI 8 MHz，不让程序死等） */");
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSEON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_HSERDY) == 0u && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCC->CR & RCC_CR_HSERDY) == 0u) {");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kHsiHz);
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 96 MHz 需 3 个 Flash 等待周期（官方 SetSysClockTo96：LATENCY=0x03）*/");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY_0 | FLASH_ACR_LATENCY_1;");
    out << QStringLiteral("    /* AHB/APB2=DIV1、APB1=DIV2、PLL 源=HSE 不分频 */");
    out << QStringLiteral("    RCC->CFGR = RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE2_DIV1 | RCC_CFGR_PPRE1_DIV2");
    out << QStringLiteral("              | RCC_CFGR_PLLSRC;");
    out << QStringLiteral("    /* PLL = HSE × %1 / 1：PLLDN=%2（N=%1）、PLLDM=0（M=1） */")
               .arg(mul).arg(plldn);
    out << QStringLiteral("    RCC->CR = (RCC->CR & ~RCC_CR_PLLDN) | ((uint32_t)%1u << 26);").arg(plldn);
    out << QStringLiteral("    RCC->CR &= ~RCC_CR_PLLDM;");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLLRDY) == 0u && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kHsiHz);
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 切 PLL 到 SW，并限时等 SWS 稳定 */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        volatile uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL && --timeout != 0u) {");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {");
    out << QStringLiteral("        /* SW 已写成 PLL：超时必须写回 HSI，否则硬件稍后切过去而软件按 8 MHz 算 */");
    out << QStringLiteral("        RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kHsiHz);
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain