// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.74 §6.4.4：CM0Air001 档案的时钟树半边 —— Air001 的 REG 固定档：
// HSI 24 MHz 直供系统时钟（HSI_FS=100b，官方 SystemCoreClockUpdate 的
// HSIFreqTable[4]=24 MHz）。结构对齐 cm3_f2_clock.cpp 的 M56 纪律：
// 双限时等待 + g_mcupack_clock_failed 降级标志 + SW 写回。
// 与 F2 的差异全部是"砍掉"而非"改参数"：
//   * 不碰 HSE/PLL/ECSCR——Air001 的 PLLCFGR 只有 PLLSRC 一个位（倍频固定 ×2），
//     HSE_FREQ 范围档的资料互相冲突，24 MHz 档不需要 FLASH 等待周期（0WS）；
//     HSE/48 MHz PLL 档待真机验证后开放，注释里如实留痕。
//   * HSI 校准：官方 SystemInit 模式（参考工程 air001_cmt2119a_ok 真机验证）——
//     ICSCR 低 16 位（TRIM[12:0]+FS[15:13）整体重写，TRIM 从 0x1fff0f04 厂校区读入。
//   * M48 调试冻结位：Air001 的 DBGMCU 是 APBFZ1（不是 F4 的 APB1FZ），CR 只有
//     DBG_STOP（无 DBG_STANDBY）。
// 复位默认 HSI 8 MHz（官方 system_air001xx.c 明示），SystemCoreClock 初值同口径。

#include "cm0_air001_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM0Air001Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 24000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * AIR001 REG 固定档：HSI 24 MHz 直供系统时钟（HSI_FS=100b，");
    out << QStringLiteral(" * 官方 HSIFreqTable[4]=24M）。24 MHz 下 Flash 0 等待周期，无需延时档；");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——HSE/48 MHz PLL 档待真机验证后开放。").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;   /* 复位默认 HSI 8 MHz */");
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
    // Air001 的冻结寄存器名是 APBFZ1（不是 F4 的 APB1FZ），CR 只有 DBG_STOP。
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗与低功耗时钟（仅调试器在位时生效） */");
    out << QStringLiteral("    DBGMCU->APBFZ1 |= DBGMCU_APB_FZ1_DBG_IWDG_STOP | DBGMCU_APB_FZ1_DBG_WWDG_STOP;");
    out << QStringLiteral("    DBGMCU->CR |= DBGMCU_CR_DBG_STOP;");
    out << QStringLiteral("}");
    out << QString();
    out << QStringLiteral("/* 时钟降级标志：1 = HSI 没就绪，SystemCoreClock 停在复位默认（M56） */");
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
    out << QStringLiteral("    /* AIR001 固定 24 MHz 档：HSI_FS=100b（HSIFreqTable[4]=24M），TRIM 按官方");
    out << QStringLiteral("       SystemInit 模式从 0x1fff0f04 厂校区读入（参考工程真机验证）；");
    out << QStringLiteral("       HSIDIV=0 与 SW=HSI(000b) 都是复位默认，不写。 */");
    out << QStringLiteral("    RCC->ICSCR = (RCC->ICSCR & 0xFFFF0000u) | (0x4u << RCC_ICSCR_HSI_FS_Pos)");
    out << QStringLiteral("                 | (*(uint32_t *)0x1fff0f04u);");
    out << QStringLiteral("    RCC->CR |= RCC_CR_HSION;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;   /* 131072 次循环：只为不把板子等死 */");
    out << QStringLiteral("        while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    out << QStringLiteral("                g_mcupack_clock_failed = 1u;   /* HSI 没就绪：保持复位默认 8 MHz，程序照跑 */");
    out << QStringLiteral("                return;");
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
