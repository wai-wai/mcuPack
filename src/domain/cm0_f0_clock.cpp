// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.77 §6.4.4：CM0F0 档案的时钟树半边 —— F0 的 REG 固定档：
// HSI 8 MHz ÷2（PLLSRC=0）×12（PLLMUL12）= 48 MHz（F0 全系上限）。
// 结构对齐 cm3_f2_clock.cpp 的 M56 纪律：双限时等待 + g_mcupack_clock_failed
// 降级标志 + SW 写回；离线真编译实验（tools/f0_exp）实锤的 F0 真实形态：
//   * FLASH ACR 只有 1 位 LATENCY（24 MHz 以上=1WS）+ PRFTBE 预取（无
//     ICEN/DCEN/ARTEN/WRHIGHFREQ——那些是 F4/H7 的位名）；
//   * PLL 老结构：PLLSRC/PLLMUL 都在 CFGR（不是 F4 的 PLLCFGR、H7 的
//     PLLCKSELR/PLL1DIVR），CR 是 PLLON/PLLRDY，切源是 CFGR SW/SWS；
//   * 总线分频单组：HPRE@3 / PPRE@8（Air001 的 PPRE@12、F2 的 PPRE1@10+PPRE2@13）；
//   * Cortex-M0 没有 VTOR（core_cm0.h 无该字段）——不写 VTOR（Air001 是 M0+
//     且设备头 __VTOR_PRESENT=1 才写的；M65 的分区场景在 M0 上靠 boot 拷贝
//     向量到 RAM，REG 单镜像模板不生成该逻辑）；
//   * M48 调试冻结位：DBGMCU->APB1FZ（成员无下划线）+ 位宏 DBGMCU_APB1_FZ_*
//     （带下划线），CR 有 DBG_STOP | DBG_STANDBY。

#include "cm0_f0_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0F0Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 48000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * STM32F0 REG 固定档：HSI 8 MHz ÷2（PLLSRC=0）×12（PLLMUL12）");
    out << QStringLiteral(" * = 48 MHz。48 MHz 下 Flash 1 等待周期（F0 的 ACR 只有 1 位");
    out << QStringLiteral(" * LATENCY）+ PRFTBE 预取；PLL 没锁上自动退回 HSI 8 MHz。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——HSE/PREDIV PLL 档待真机验证后开放。").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;   /* 复位默认 HSI 8 MHz */");
    out << QString();
    // 注意：Cortex-M0 没有 VTOR（core_cm0.h 无该字段）——与 Air001（M0+ 且设备头
    // __VTOR_PRESENT=1）不同，这里不能也不需要写 SCB->VTOR；单镜像下向量表本来
    // 就在 FLASH 基址天然正确。M65 的分区场景在 M0 上靠 boot 拷贝向量到 RAM。
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗与低功耗时钟（仅调试器在位时生效）。");
    out << QStringLiteral("       Cortex-M0 无 VTOR——单镜像向量表天然在 FLASH 基址，分区场景");
    out << QStringLiteral("       由 boot 把向量拷到 RAM（REG 模板不生成该逻辑）。 */");
    out << QStringLiteral("    DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_WWDG_STOP | DBGMCU_APB1_FZ_DBG_IWDG_STOP;");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STOP | DBGMCU_CR_DBG_STANDBY;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = PLL 没锁上或没切过去，SystemCoreClock 停在 HSI（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 8000000u;   /* 降级：时钟停在复位默认 HSI */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 48 MHz = 1 个 FLASH 等待周期（F0 的 ACR 只有 1 位 LATENCY：24MHz 以上=1）");
    out << QStringLiteral("       + 预取使能 PRFTBE（F0 无 ICEN/DCEN/ARTEN/WRHIGHFREQ 位名） */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY;");
    out << QString();
    out << QStringLiteral("    /* HSI 复位默认已开（HSION=1），只等稳定 */");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x2000u;");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* HSI ÷2 = 4 MHz（PLLSRC=0）×12 = 48 MHz（PLLMUL12 = 0110b 编码）。");
    out << QStringLiteral("       F0 的 PLL 是\"CFGR 一把梭\"老结构（PLLSRC/PLLMUL 在 CFGR），");
    out << QStringLiteral("       不是 F4 的 PLLCFGR 也不是 H7 的 PLLCKSELR/PLL1DIVR。 */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PLLSRC | RCC_CFGR_PLLMUL)) | RCC_CFGR_PLLMUL12;");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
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
    out << QStringLiteral("                /* 关键：SW 已经写成 PLL，超时后必须写回 HSI */");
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
    out << QStringLiteral("    /* 总线分频：HPRE_DIV1（AHB=48）+ PPRE_DIV1（APB=48，F0 全速）");
    out << QStringLiteral("       F0 的 HPRE/PPRE 都在 CFGR，且只有一组 PPRE（位 8..10）。 */");
    out << QStringLiteral("    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE))");
    out << QStringLiteral("              | RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE_DIV1;");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
