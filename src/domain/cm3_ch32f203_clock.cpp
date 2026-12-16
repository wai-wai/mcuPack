// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.193：CM3Ch32f203 档案的时钟树半边 —— 沁恒 CH32F203 144 MHz PLL 配置。
// 依官方 Device/Source/system_ch32f20x.c 的 SetSysClockTo144_HSE（默认 D6 编码：
// CH32F203C6/K8/C8/CB/RB/RC/VC）：
//   * 头文件未给 FLASH_ACTLR 位宏，官方 SystemInit 也不碰 FLASH->ACTLR → 不写；
//   * RCC->CFGR0：HPRE=÷1、PPRE2=÷1、PPRE1=÷2、PLLSRC=HSE、PLLXTPRE=0、
//     PLLMULL=(raw<<18)。D6/D8 编码：×18 → raw=15（RCC_PLLMULL18=0x3C0000），
//     ×N(2..16) → raw=N-2；×18 在 SystemCoreClockUpdate 里按 raw+2==17→18 还原；
//   * PLLON → 等 PLLRDY；SW=PLL → 等 SWS==0x08；失败写回 HSI。
// 8 MHz HSE ×18 = 144 MHz；12 MHz ×12（raw=10）；7 MHz 等不能整除停 HSI 8 MHz。

#include "cm3_ch32f203_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM3Ch32f203Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                              const QString &deviceName) const
{
    Q_UNUSED(deviceName);
    const quint32 kTargetHz = 144000000u;
    const quint32 mul = hseHz ? kTargetHz / hseHz : 0u;
    const bool reachable = hseHz && (kTargetHz % hseHz == 0u) && mul >= 2u && mul <= 18u;
    // D6/D8 编码：×18 是 raw=15（0x3C0000，不是 16），其余 ×N → N-2。
    const quint32 raw = (mul == 18u) ? 15u : (mul >= 2u ? mul - 2u : 0u);

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    if (reachable) {
        out << QStringLiteral(" * CH32F203：HSE = %1 Hz，PLL ×%2 → 144 MHz；HSE 起振失败自动退回 HSI 8 MHz。")
                   .arg(hseHz).arg(mul);
    } else {
        out << QStringLiteral(" * CH32F203：HSE = %1 Hz 无法用 2~18 整倍数拉到 144 MHz，本模板停在 HSI 8 MHz。")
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
        out << QStringLiteral("    /* 该晶振拉不到 144 MHz：用复位默认的 HSI 8 MHz，不碰 PLL */");
        out << QStringLiteral("    SystemCoreClock = 8000000u;");
        out << QStringLiteral("}");
        return out.join(kCrLf) + kCrLf;
    }
    out << QStringLiteral("    RCC->CTLR |= RCC_HSEON;");
    out << QStringLiteral("    for (uint32_t i = 0; i < 0x2000u; ++i) {");
    out << QStringLiteral("        if (RCC->CTLR & RCC_HSERDY) {");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCC->CTLR & RCC_HSERDY) == 0u) {");
    out << QStringLiteral("        /* 晶振没起振：退回 HSI，保证程序还能跑（串口打印会提示） */");
    out << QStringLiteral("        RCC->CFGR0 &= ~RCC_SW;");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("        SystemCoreClock = 8000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* HSE ×%1 → 144 MHz：HPRE=÷1 PPRE2=÷1 PPRE1=÷2 PLLSRC=HSE PLLXTPRE=0 */").arg(mul);
    out << QStringLiteral("    RCC->CFGR0 = (RCC->CFGR0 & ~0x003FFFF0u)");
    out << QStringLiteral("                | RCC_PPRE1_DIV2   /* PPRE1 = HCLK / 2（APB1 上限 72 MHz） */");
    out << QStringLiteral("                | RCC_PLLSRC_HSE  /* PLLSRC = HSE */");
    out << QStringLiteral("                | (%1u << 18);    /* PLLMULL = ×%2（D6/D8 编码：×18→15，其余→N-2） */").arg(raw).arg(mul);
    out << QStringLiteral("    RCC->CTLR |= RCC_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x40000u;   /* @ HSI 8 MHz 约 200~300 ms，只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CTLR & RCC_PLLRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->CFGR0 = (RCC->CFGR0 & ~RCC_SW) | RCC_SW_PLL;   /* SW = PLL */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x40000u;   /* 切换 SWS 同样限时 */");
    out << QStringLiteral("        while ((RCC->CFGR0 & RCC_SWS) != 0x08u) {   /* SWS == PLL(10) */");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                /* 关键：SW 已经写成 PLL，超时后必须写回 HSI。");
    out << QStringLiteral("                   否则硬件稍后真正锁定时实际跑 144 MHz，而软件按 8 MHz 算波特率/延时。 */");
    out << QStringLiteral("                RCC->CFGR0 &= ~RCC_SW;   /* SW = HSI(00) */");
    out << QStringLiteral("                timeout = 0x2000u;");
    out << QStringLiteral("                while ((RCC->CFGR0 & RCC_SWS) != 0u) {");
    out << QStringLiteral("                    if ((--timeout) == 0u)");
    out << QStringLiteral("                        break;   /* HSI 是复位默认源；切不回去就只留标志给上层 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = 144000000u;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain