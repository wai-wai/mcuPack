// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M58：CM3Air32f103 档案的时钟树半边 —— F1 的 RCC 位名、72 MHz PLL 配置、M56 的两处
// 限时等待与 HSI 回退（含 SWS 写回）。这段原来写在 app/project_renderer.cpp，
// 是"系列特定知识"，搬进档案后渲染器不再认识任何 RCC 位名。
// 文本逐字保留：tests/host_sim 的 -Clock 桩与 test_generator 都按这些字符串断言。

#include "cm3_air32f103_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM3Air32f103Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 72000000u;
    // F1：HSE 直接进 PLL（PLLSRC=1、PLLXTPRE=0），倍数 2~16。倍数在生成期按晶振算好，
    // 不在运行期猜频率——旧模板硬编码 ×9，遇 12 MHz 晶振要么退 HSI、要么超频到 108 MHz。
    const quint32 mul = hseHz ? kTargetHz / hseHz : 0u;
    const bool reachable = hseHz && (kTargetHz % hseHz == 0u) && mul >= 2u && mul <= 16u;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    if (reachable) {
        out << QStringLiteral(" * HSE = %1 Hz，PLL ×%2 → 72 MHz（F1 上限）；HSE 起振失败自动退回 HSI 8 MHz。")
                   .arg(hseHz).arg(mul);
    } else {
        out << QStringLiteral(" * HSE = %1 Hz 无法用 2~16 整倍数拉到 72 MHz，本模板停在 HSI 8 MHz。")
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
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。单镜像 = FLASH_BASE；
    // 分区工程的 APP 链接在非零地址，向量表必须指到自己的基址——否则一开
    // 中断就跳进 boot 的向量表跑飞。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 向量表重定位到本镜像基址（分区 APP 也正确，M65 修复） */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    // M48：调试期外设冻结——DBGMCU 位只在调试器挂上时生效，正常运行零影响；
    // 不置位的话断点一停 IWDG/WWDG 照跑，几毫秒后复位，现象像"调试器坏了"。
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗与低功耗时钟（仅调试器在位时生效） */");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_IWDG_STOP | DBGMCU_CR_DBG_WWDG_STOP;");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 HSI（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是 HSI，报目标频率
    // 会让上层按错的主频算波特率/延时。晶振拉不到目标时时钟永远是复位默认源，直接报常量。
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
        out << QStringLiteral("    /* 该晶振拉不到 72 MHz：用复位默认的 HSI 8 MHz，不碰 PLL */");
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
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;   /* F8-1：HSE 失败也是降级，否则 Update 报回 72 MHz */\r\n"
                          "        SystemCoreClock = 8000000u;\r\n        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY_2;");
    out << QStringLiteral("    /* HSE ×%1 → 72 MHz：Flash 2 等待、APB1 二分频（倍数按晶振算出） */").arg(mul);
    out << QStringLiteral("    RCC->CFGR = RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE2_DIV1 | RCC_CFGR_PPRE1_DIV2");
    out << QStringLiteral("               | RCC_CFGR_ADCPRE_DIV6 | RCC_CFGR_PLLSRC | RCC_CFGR_PLLMULL%1;").arg(mul);
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：@ HSI 8 MHz 实测 100~160 ms，只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 切换 SWS 同样限时（M56） */");
    out << QStringLiteral("        while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                /* 关键：SW 已经写成 PLL，超时后必须写回 HSI。");
    out << QStringLiteral("                   否则硬件稍后真正锁定时实际跑 72 MHz，而软件按 8 MHz 算波特率/延时，全差 9 倍。 */");
    out << QStringLiteral("                RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;");
    out << QStringLiteral("                timeout = 0x2000u;");
    out << QStringLiteral("                while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {");
    out << QStringLiteral("                    if ((--timeout) == 0u)");
    out << QStringLiteral("                        break;   /* HSI 是复位默认源；切不回去就只留标志给上层 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 8000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = 72000000u;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain