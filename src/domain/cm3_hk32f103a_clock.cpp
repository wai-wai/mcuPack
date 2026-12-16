// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.191：CM3Hk32f103a 档案的时钟树半边 —— 航顺 HK32F103A 的 96 MHz PLL 配置。
// 位值取自官方 CMSIS/HK32F103xxxxA/Source/system_hk32f103xxxxa.c 的
// SetSysClockTo96_HSE8M_PLL（HSE 8 MHz ×12 = 96 MHz）：
//   * FLASH->ACR：Latency=4（官方 FLASH_Latency_4）+ PRFTBE；
//   * RCC->CFGR：HPRE=÷1(0)、PPRE2=÷1(0)、PPRE1=÷2(2<<8)、PLLSRC=HSE(1<<16)、
//     PLLXTPRE=0、PLLMULL=(mul-2)<<18（×12 → 10<<18 = 0x280000）；
//   * PLLON → 等 PLLRDY；SW=PLL(0x2) → 等 SWS==PLL(0x8)；失败写回 SW=HSI。
// 器件头是 bit-mask 宏风格（无 ST 的 RCC_CFGR_PLLMULL12 常量），这里用位值字面量。

#include "cm3_hk32f103a_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM3Hk32f103aProfile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                               const QString &deviceName) const
{
    const quint32 kTargetHz = 96000000u;
    // HSE 直接进 PLL（PLLSRC=1、PLLXTPRE=0），倍数 2~16。倍数在生成期按晶振算好。
    const quint32 mul = hseHz ? kTargetHz / hseHz : 0u;
    const bool reachable = hseHz && (kTargetHz % hseHz == 0u) && mul >= 2u && mul <= 16u;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    if (reachable) {
        out << QStringLiteral(" * HK32F103A：HSE = %1 Hz，PLL ×%2 → 96 MHz；HSE 起振失败自动退回 HSI 8 MHz。")
                   .arg(hseHz).arg(mul);
    } else {
        out << QStringLiteral(" * HK32F103A：HSE = %1 Hz 无法用 2~16 整倍数拉到 96 MHz，本模板停在 HSI 8 MHz。")
                   .arg(hseHz);
    }
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;");
    out << QString();
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 向量表重定位到本镜像基址（分区 APP 也正确） */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QStringLiteral("    /* 调试暂停时冻结看门狗（仅调试器在位时生效） */");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_IWDG_STOP | DBGMCU_CR_DBG_WWDG_STOP;");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 HSI */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    if (reachable) {
        out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
        out << QStringLiteral("        SystemCoreClock = 8000000u;   /* 降级：时钟停在复位默认 HSI */");
        out << QStringLiteral("    } else {");
        out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
        out << QStringLiteral("    }");
    } else {
        out << QStringLiteral("    SystemCoreClock = 8000000u;");
    }
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    if (!reachable) {
        out << QStringLiteral("    /* 该晶振拉不到 96 MHz：用复位默认的 HSI 8 MHz，不碰 PLL */");
        out << QStringLiteral("    SystemCoreClock = 8000000u;");
        out << QStringLiteral("}");
        return out.join(kCrLf) + kCrLf;
    }
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSEON;");
    out << QStringLiteral("    for (uint32_t i = 0; i < 0x2000u; ++i) {");
    out << QStringLiteral("        if (RCC->CR & RCC_CR_HSERDY) {");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCC->CR & RCC_CR_HSERDY) == 0u) {");
    out << QStringLiteral("        /* 晶振没起振：退回 HSI，保证程序还能跑（串口打印会提示） */");
    out << QStringLiteral("        RCC->CFGR &= ~RCC_CFGR_SW;");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("        SystemCoreClock = 8000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* Flash 4 等待周期（官方 system_hk32f103xxxxa.c: FLASH_Latency_4）+ 预取 */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTBE | 4u;   /* LATENCY = 4（官方 FLASH_Latency_4） */");
    out << QStringLiteral("    /* HSE ×%1 → 96 MHz：HPRE=÷1 PPRE2=÷1 PPRE1=÷2 PLLSRC=HSE PLLXTPRE=0 */").arg(mul);
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~0x003FFFF0u)");
    out << QStringLiteral("               | (2u << 8)     /* PPRE1 = HCLK / 2（APB1 上限 48 MHz） */");
    out << QStringLiteral("               | (1u << 16)    /* PLLSRC = HSE */");
    out << QStringLiteral("               | (%1u << 18);  /* PLLMULL = ×%2（编码 = 倍数 - 2） */").arg(mul - 2u).arg(mul);
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* @ HSI 8 MHz 约 100~160 ms，只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | (2u << 0);   /* SW = PLL */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 切换 SWS 同样限时 */");
    out << QStringLiteral("        while ((RCC->CFGR & RCC_CFGR_SWS) != (2u << 2)) {   /* SWS == PLL(10) */");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                /* 关键：SW 已经写成 PLL，超时后必须写回 HSI。");
    out << QStringLiteral("                   否则硬件稍后真正锁定时实际跑 96 MHz，而软件按 8 MHz 算波特率/延时。 */");
    out << QStringLiteral("                RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW);   /* SW = HSI(00) */");
    out << QStringLiteral("                timeout = 0x2000u;");
    out << QStringLiteral("                while ((RCC->CFGR & RCC_CFGR_SWS) != 0u) {");
    out << QStringLiteral("                    if ((--timeout) == 0u)");
    out << QStringLiteral("                        break;   /* HSI 是复位默认源；切不回去就只留标志给上层 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = 96000000u;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain