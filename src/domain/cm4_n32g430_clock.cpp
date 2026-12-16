// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.195：CM4N32g430 档案的时钟树半边 —— HSI 8 MHz ÷2 ×32 = 128 MHz
// （官方 system_n32g430.c 的 SYSCLK_FREQ_128M 路径：HSI 使能等 HSIRDF，
// 选 HSI 进 PLL 并 ÷2，PLLMULFCT=32，开 PLL 等 PLLRDF；FLASH 3 等待周期
// + ICache，关预取；AHB÷1 / APB2÷2 / APB1÷4；SCLKSW=PLL 等 SCLKSTS）。
// 结构对齐 M56：每处等待限时 + g_mcupack_clock_failed 降级 + 失败退回 HSI。

#include "cm4_n32g430_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");
} // namespace

QString CM4N32g430Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz,
                                             const QString &deviceName) const
{
    const quint32 kTargetHz = 128000000u;
    const quint32 kFallbackHz = 8000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * N32G430 REG 固定档：HSI 8 MHz ÷2 ×32（PLLMULFCT32）= 128 MHz");
    out << QStringLiteral(" * （不依赖外部晶振；官方 128M 档 FLASH 3 周期 + ICache，关预取）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留但不使用；改主频请改这里。").arg(hseHz);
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
        QStringLiteral("                RCC->CTRL &= ~RCC_CTRL_PLLEN;"),
        QStringLiteral("                RCC->CFG &= ~RCC_CFG_SCLKSW;   /* SCLKSW=HSI(0) */"),
        QStringLiteral("                SystemCoreClock = %1u;").arg(kFallbackHz),
        QStringLiteral("                return;"),
    };
    out << QStringLiteral("    /* 1) 开 HSI（复位默认 8 MHz）等 HSIRDF */");
    out << QStringLiteral("    RCC->CTRL |= RCC_CTRL_HSIEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCC->CTRL & RCC_CTRL_HSIRDF) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    for (const QString &line : rollback)
        out << line;
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 2) 128 MHz 需要 FLASH 3 等待周期 + ICache，官方同款关预取 */");
    out << QStringLiteral("    FLASH->AC = (FLASH->AC & (uint8_t)~FLASH_AC_LATENCY) | FLASH_AC_LATENCY_3 | FLASH_AC_ICAHEN;");
    out << QStringLiteral("    FLASH->AC &= (uint8_t)~FLASH_AC_PRFTBFEN;");
    out << QStringLiteral("    /* 3) PLL：源 HSI，HSI ÷2 = 4 MHz，×32 = 128 MHz */");
    out << QStringLiteral("    RCC->PLLHSIPRE |= RCC_PLLHSIPRE_PLLHSIPRE;   /* HSI_DIV2 */");
    out << QStringLiteral("    RCC->CFG = (RCC->CFG & ~(RCC_CFG_PLLSRC | RCC_CFG_PLLHSEPRES | RCC_CFG_PLLMULFCT))");
    out << QStringLiteral("              | RCC_CFG_PLLMULFCT32;");
    out << QStringLiteral("    RCC->CTRL |= RCC_CTRL_PLLEN;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCC->CTRL & RCC_CTRL_PLLRDF) == 0u) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
    for (const QString &line : rollback)
        out << line;
    out << QStringLiteral("            }");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QStringLiteral("    /* 4) 总线分频：AHB÷1(128 MHz)，APB2÷2(64 MHz)，APB1÷4(32 MHz) */");
    out << QStringLiteral("    RCC->CFG = (RCC->CFG & ~(RCC_CFG_AHBPRES | RCC_CFG_APB2PRES | RCC_CFG_APB1PRES))");
    out << QStringLiteral("              | RCC_CFG_APB2PRES_DIV2 | RCC_CFG_APB1PRES_DIV4;");
    out << QStringLiteral("    /* 5) SCLKSW=PLL(2)，等 SCLKSTS=PLL 确认 */");
    out << QStringLiteral("    RCC->CFG = (RCC->CFG & ~RCC_CFG_SCLKSW) | RCC_CFG_SCLKSW_PLL;");
    out << QStringLiteral("    {");
    out << QStringLiteral("        uint32_t timeout = 0x20000u;");
    out << QStringLiteral("        while ((RCC->CFG & RCC_CFG_SCLKSTS) != RCC_CFG_SCLKSTS_PLL) {");
    out << QStringLiteral("            if ((--timeout) == 0u) {");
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