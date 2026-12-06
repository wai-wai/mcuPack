// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.75 §6.4.4：CM7F7 档案的时钟树半边 —— F7 的 216 MHz PLL（PLLCFGR 的 M/N/P，
// 位域与 F4 同代）、PWR CR1 电压量程（VOS Scale 1，216 MHz 必须，F4 是 CR 名字
// 不同）、Flash 6 等待周期（216 MHz @3.3V 档）+ PRFTEN/ARTEN（F7 无 ICEN/DCEN
// 位名——离线真编译实验的差异清单），以及与 F1/F2/F4 同款的 M56 两处限时等待
// 与 HSI 回退（含 SW 写回）。结构逐字对齐 cm3_f2_clock.cpp：tests 按 0x20000u
// 出现次数断言。与 F2 的差异只有参数与三处改写：
//   * PWR->CR1 |= VOS Scale 1（F7 216 MHz 必需，写 APB1ENR.PWREN 先开 PWR 时钟）；
//   * PLL 目标 VCO 432 MHz（P=2 → 216）、FLASH 6WS、APB1÷4（54）/APB2÷2（108）；
//   * FLASH_ACR 用 PRFTEN | ARTEN | LATENCY_6WS（无 ICEN/DCEN）。

#include "cm7_f7_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM7F7Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 216000000u;
    // F7：VCO 输出固定 432 MHz、P=2（PLLCFGR 复位默认位 16..17=00 即 ÷2）→
    // 216 MHz。VCO 输入优先 2 MHz（N=216），不整除再试 1 MHz（N=432）。
    // M 是 6 位（2~63），N 合法范围 50~432，VCO 输出 432 MHz 落在硬件约束内。
    const quint32 vcoOutMhz = 432u;
    quint32 m = 0u;
    quint32 n = 0u;
    if (hseHz != 0u && hseHz % 1000000u == 0u) {
        const quint32 hseMhz = hseHz / 1000000u;
        if (hseMhz % 2u == 0u) {
            const quint32 mTry = hseMhz / 2u;
            if (mTry >= 2u && mTry <= 63u) {
                m = mTry;
                n = vcoOutMhz / 2u;   // VCO in 2 MHz → N = 216
            }
        }
        if (m == 0u && hseMhz >= 2u && hseMhz <= 63u) {
            m = hseMhz;
            n = vcoOutMhz;            // VCO in 1 MHz → N = 432
        }
    }
    const bool reachable = m != 0u && n >= 50u && n <= 432u;

    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    if (reachable) {
        out << QStringLiteral(" * HSE = %1 Hz，PLL M=%2 ×N=%3 ÷P=2 → 216 MHz（F7 上限）；")
                   .arg(hseHz).arg(m).arg(n)
           << QStringLiteral(" * HSE 起振失败自动退回 HSI 16 MHz。APB1=÷4（54 MHz）、APB2=÷2（108 MHz）。");
    } else {
        out << QStringLiteral(" * HSE = %1 Hz 无法用 M/N/P 整数拉到 216 MHz，本模板停在 HSI 16 MHz。")
                   .arg(hseHz);
    }
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 16000000u;   /* 复位默认 HSI 16 MHz */");
    out << QString();
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。单镜像 = FLASH_BASE；
    // 分区工程的 APP 链接在非零地址，向量表必须指到自己的基址。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* 向量表重定位到本镜像基址（分区 APP 也正确，M65 修复） */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    // M48：调试期外设冻结——DBGMCU 位只在调试器挂上时生效，正常运行零影响；
    // F7 的看门狗冻结位与 F4 同款在 APB1FZ，位名取自 CMSIS 器件头（真编译已验证）。
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗与低功耗时钟（仅调试器在位时生效） */");
    out << QStringLiteral("    DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP | DBGMCU_APB1_FZ_DBG_WWDG_STOP;");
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
        out << QStringLiteral("        SystemCoreClock = 16000000u;   /* 降级：时钟停在复位默认 HSI */");
        out << QStringLiteral("    } else {");
        out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
        out << QStringLiteral("    }");
    } else {
        out << QStringLiteral("    SystemCoreClock = 16000000u;");
    }
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    if (!reachable) {
        out << QStringLiteral("    /* 该晶振拉不到 216 MHz：用复位默认的 HSI 16 MHz，不碰 PLL */");
        out << QStringLiteral("    SystemCoreClock = 16000000u;");
        out << QStringLiteral("}");
        return out.join(kCrLf) + kCrLf;
    }
    out << QStringLiteral("    /* F7 216 MHz 必须先升压：PWR Scale 1（VOS=10b，F7 的 PWR 是 CR1），");
    out << QStringLiteral("       否则 PLL 锁了也带不动；写 CR1 前先开 APB1 上的 PWR 时钟 */");
    out << QStringLiteral("    RCC->APB1ENR |= RCC_APB1ENR_PWREN;");
    out << QStringLiteral("    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_VOS) | PWR_CR1_VOS_1;");
    out << QString();
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSEON;");
    out << QStringLiteral("    for (uint32_t i = 0; i < 0x2000u; ++i) {");
    out << QStringLiteral("        if (RCC->CR & RCC_CR_HSERDY) {");
    out << QStringLiteral("            break;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    if ((RCC->CR & RCC_CR_HSERDY) == 0u) {");
    out << QStringLiteral("        /* 晶振没起振：退回 HSI，保证程序还能跑（串口打印会提示） */");
    out << QStringLiteral("        RCC->CFGR &= ~RCC_CFGR_SW;");
    out << QStringLiteral("        g_mcupack_clock_failed = 1u;   /* F8-1：晶振没起振也是降级，标志必须置——否则 SystemCoreClockUpdate() 报回 216 MHz */");
    out << QStringLiteral("        SystemCoreClock = 16000000u;");
    out << QStringLiteral("        return;");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* 216 MHz @3.3V 档：6 等待周期 + 预取 + ART 加速（F7 无 ICEN/DCEN 位名） */");
    out << QStringLiteral("    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ARTEN");
    out << QStringLiteral("               | FLASH_ACR_LATENCY_6WS;");
    out << QStringLiteral("    /* HSE ÷M=%1 ×N=%2 ÷P=2 → 216 MHz；APB1 ÷4（54）、APB2 ÷2（108）（M/N/P 在 PLLCFGR） */")
             .arg(m).arg(n);
    out << QStringLiteral("    RCC->PLLCFGR = %1u | (%2u << 6) | RCC_PLLCFGR_PLLSRC_HSE | (9u << 24);")
             .arg(m).arg(n);
    out << QStringLiteral("    RCC->CFGR = RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE2_DIV2 | RCC_CFGR_PPRE1_DIV4;");
    out << QStringLiteral("    RCC->CR |= RCC_CR_PLLON;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* PLL 没锁上：保持 HSI，程序照跑 */");
    out << QStringLiteral("                SystemCoreClock = 16000000u;");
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
    out << QStringLiteral("                   否则硬件稍后真正锁定时实际跑 216 MHz，而软件按 16 MHz 算波特率/延时，全差 13.5 倍。 */");
    out << QStringLiteral("                RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;");
    out << QStringLiteral("                timeout = 0x2000u;");
    out << QStringLiteral("                while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) {");
    out << QStringLiteral("                    if ((--timeout) == 0u)");
    out << QStringLiteral("                        break;   /* HSI 是复位默认源；切不回去就只留标志给上层 */");
    out << QStringLiteral("                }");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;");
    out << QStringLiteral("                SystemCoreClock = 16000000u;");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = 216000000u;");
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
