// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.169 §6.4.4：CM4Hc32F460 档案的时钟树半边 —— HC32F460 的 REG 固定档：
// 200 MHz = XTAL 8 MHz ÷1(M=0) ×50(N=49) ÷2(P=1)，VCO = 400 MHz（240~480 区间内，
// PFD 输入 8 MHz ∈ 1~25；M/N/P 寄存值 = 系数−1，RM §4.3/§4.7）。
// 结构对齐 cm4_gd32f4_clock.cpp 的 M56/M65 纪律：双限时等待 + g_mcupack_clock_failed
// 降级标志；寄存器 API 全部是 HDSC 自有体系（M4_SYSREG 实例宏 + _f 位段族）：
//   * 复位默认系统时钟 = MRC 8 MHz（CMU_CKSWR 复位 0x01；CKSW=101 才是 MPLL）；
//   * 200 MHz 属"超高速运行模式"：复位默认是高速模式（DVS=11，≤168 MHz）——
//     PWC_PWRC2.DDAS=1111 + DVS=00 → 写 PWC_MDSWCR=0x10 → 等 30 us（RM §5.4.1
//     流程 3"高速向超高速切换"），必须还在 MRC 低速上做，切到 PLL 之前；
//   * FLASH 等待 FRMC.FLWT[3:0] = 5（≤200 MHz 档，RM 表 7-1），同样在提速前先配；
//   * 总线分频 CMU_SCFGR（编码 = 二进制连续 0=÷1 1=÷2 2=÷4 …）：200M 档
//     HCLKS=÷1 / PCLK1S=÷2（100M，USART 挂此）/ PCLK3S=÷4（50M）/ PCLK4S=÷2 /
//     PCLK0S=÷2 / PCLK2S=÷4 / EXCKS=÷4——满足 RM 表 4-1 的 HCLK≥PCLK1/3/4 与
//     PCLK0≥PCLK1/3 约束；
//   * 时钟门控 FCG 位 =1 停 / =0 供（时钟切换流程图 FCG 全 1 = 全停）；
//   * PLL 使能位是"关闭极性"：CMU_PLLCR.MPLLOFF=0 才是动作开始（复位值 0x01 =
//     停止）；稳定标志在 CMU_OSCSTBSR：XTALSTBF@3、MPLLSTBF@5；
//   * M4 有 VTOR（core_cm4.h SCB_Type 有该字段）——SystemInit 写 SCB->VTOR =
//     &__MCUPACK_ACTIVE_BASE（ld 锚点）；M4F hard-float 按官方 system 开 CPACR；
//   * 调试外设：M4_DBGC.MCUSTPCTL（SWDTSTP@0/WDTSTP@1），核心 halted 冻结看门狗
//     ——HDSC 无 ST 的 DBGMCU_APB1FZR 位名族；
//   * 软复位工况：上个镜像跑在 PLL 时先切回 MRC、关 PLL/XTAL、DVS 回高速模式
//     （DVS=11+MDSWCR），从确定态重配时钟。

#include "cm4_hc32f460_profile.h"

namespace McuPack::Domain {

namespace {
const QString kCrLf = QStringLiteral("\r\n");

// noGiant 护栏：systemClockSource 拆两段——SystemInit 体（VTOR/CPACR + 软复位
// 降级 + 看门狗冻结）与 SystemClock_Config 体（XTAL→FLWT→超高速切换→分频→
// PLL→CKSW 切换），本体只做组装。
void appendSystemInitLines(QStringList &out)
{
    out << QStringLiteral("void SystemInit(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    /* M4 有 VTOR（core_cm4.h 该字段存在）：分区 APP 也正确 */");
    out << QStringLiteral("    SCB->VTOR = (uint32_t)&__MCUPACK_ACTIVE_BASE;");
    out << QStringLiteral("    /* M4F hard-float：官方 system 同款开 CP10/CP11 全访问 */");
    out << QStringLiteral("    SCB->CPACR |= (0xFu << 20);");
    out << QString();
    out << QStringLiteral("    /* 软复位工况：上个镜像跑在 MPLL 上时，先切回 MRC，关 PLL/XTAL，");
    out << QStringLiteral("       DVS 回复位默认的高速模式，从确定态重配时钟。 */");
    out << QStringLiteral("    if (M4_SYSREG->CMU_CKSWR_f.CKSW == 5u) {");
    out << QStringLiteral("        M4_SYSREG->CMU_CKSWR_f.CKSW = 1u;   /* 回 MRC（复位默认源） */");
    out << QStringLiteral("        mcupack_wait_stable(500u);");
    out << QStringLiteral("    }");
    out << QStringLiteral("    M4_SYSREG->CMU_PLLCR_f.MPLLOFF = 1u;   /* 停 MPLL（位=1 停止） */");
    out << QStringLiteral("    M4_SYSREG->CMU_XTALCR_f.XTALSTP = 1u;  /* 停 XTAL */");
    out << QStringLiteral("    M4_SYSREG->PWR_PWRC2_f.DDAS = 0xFu;");
    out << QStringLiteral("    M4_SYSREG->PWR_PWRC2_f.DVS = 3u;       /* 高速模式（复位默认） */");
    out << QStringLiteral("    M4_SYSREG->PWR_MDSWCR = 0x10u;");
    out << QStringLiteral("    mcupack_wait_stable(500u);");
    out << QString();
    out << QStringLiteral("    /* M48：核心 halted 时冻结看门狗（仅调试器在位时生效）。HDSC 无 ST 的");
    out << QStringLiteral("       DBGMCU 结构体——MCUSTPCTL 位段 SWDTSTP@0 / WDTSTP@1。 */");
    out << QStringLiteral("    M4_DBGC->MCUSTPCTL_f.SWDTSTP = 1u;");
    out << QStringLiteral("    M4_DBGC->MCUSTPCTL_f.WDTSTP = 1u;");
    out << QStringLiteral("}");
    out << QString();
}

void appendSystemClockConfigLines(QStringList &out, quint32 kTargetHz)
{
    out << QStringLiteral("void SystemClock_Config(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    uint32_t timeout;");
    out << QString();
    out << QStringLiteral("    /* XTAL 8 MHz 使能（XTALSTP=0 = 振荡）并等稳定（限时） */");
    out << QStringLiteral("    M4_SYSREG->CMU_XTALCR_f.XTALSTP = 0u;");
    out << QStringLiteral("    timeout = 0x20000u;");
    out << QStringLiteral("    while ((M4_SYSREG->CMU_OSCSTBSR_f.XTALSTBF) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;   /* XTAL 没稳：保持 MRC */");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* FLASH 等待周期先配（还在 MRC 8 MHz 上，安全）：200 MHz 档 FLWT=5 */");
    out << QStringLiteral("    M4_EFM->FRMC_f.FLWT = 5u;");
    out << QString();
    out << QStringLiteral("    /* 超高速模式切换（RM §5.4.1 流程 3）：DVS=00 + DDAS=1111 → MDSWCR=0x10");
    out << QStringLiteral("       → 等 30 us。必须在 MRC 低速上做，之后才切 PLL。 */");
    out << QStringLiteral("    M4_SYSREG->PWR_PWRC2_f.DDAS = 0xFu;");
    out << QStringLiteral("    M4_SYSREG->PWR_PWRC2_f.DVS = 0u;");
    out << QStringLiteral("    M4_SYSREG->PWR_MDSWCR = 0x10u;");
    out << QStringLiteral("    mcupack_wait_stable(500u);");
    out << QString();
    out << QStringLiteral("    /* 总线先分好（还在 MRC 上跑）：编码 = 二进制连续（0=÷1 1=÷2 2=÷4）");
    out << QStringLiteral("       HCLKS=÷1 / PCLK0=÷2 / PCLK1=÷2 / PCLK2=÷4 / PCLK3=÷4 / PCLK4=÷2 / EXCKS=÷4 */");
    out << QStringLiteral("    M4_SYSREG->CMU_SCFGR = (0u << 24)  /* HCLKS  @24..26 */");
    out << QStringLiteral("                        | (2u << 20)  /* EXCKS  @20..22 */");
    out << QStringLiteral("                        | (1u << 16)  /* PCLK4S @16..18 */");
    out << QStringLiteral("                        | (2u << 12)  /* PCLK3S @12..14 */");
    out << QStringLiteral("                        | (2u << 8)   /* PCLK2S @8..10  */");
    out << QStringLiteral("                        | (1u << 4)   /* PCLK1S @4..6   */");
    out << QStringLiteral("                        | (1u << 0);  /* PCLK0S @0..2   */");
    out << QStringLiteral("    mcupack_wait_stable(500u);   /* 分频切换后等 30 us（RM §4.8.2） */");
    out << QString();
    out << QStringLiteral("    /* 主 PLL：M=0(÷1) / N=49(×50) / P=1(÷2) / Q=7(÷8) / R=1(÷2)，源 XTAL");
    out << QStringLiteral("       （PLLSRC=0）。VCO = 8×50 = 400 MHz，MPLLP = 200 MHz。");
    out << QStringLiteral("       M/N/P 寄存值 = 系数−1（RM §4.7）；PLL 必须在停止态配置（复位即停） */");
    out << QStringLiteral("    M4_SYSREG->CMU_PLLCFGR = (0u << 28)   /* MPLLP @28..31 */");
    out << QStringLiteral("                           | (7u << 24)   /* MPLLQ @24..27 */");
    out << QStringLiteral("                           | (1u << 20)   /* MPLLR @20..23 */");
    out << QStringLiteral("                           | (49u << 8)   /* MPLLN @8..16 */");
    out << QStringLiteral("                           | (0u << 7)    /* PLLSRC=0: XTAL */");
    out << QStringLiteral("                           | (0u << 0);   /* MPLLM @0..4 */");
    out << QStringLiteral("    M4_SYSREG->CMU_PLLCR_f.MPLLOFF = 0u;  /* MPLL 动作开始 */");
    out << QStringLiteral("    timeout = 0x20000u;");
    out << QStringLiteral("    while ((M4_SYSREG->CMU_OSCSTBSR_f.MPLLSTBF) == 0u) {");
    out << QStringLiteral("        if ((--timeout) == 0u) {");
    out << QStringLiteral("            g_mcupack_clock_failed = 1u;   /* PLL 没锁：保持 MRC */");
    out << QStringLiteral("            return;");
    out << QStringLiteral("        }");
    out << QStringLiteral("    }");
    out << QString();
    out << QStringLiteral("    /* SYSCLK ← MPLL（CKSW=101），切换后等系统稳定 ≥30 us（RM §4.8） */");
    out << QStringLiteral("    M4_SYSREG->CMU_CKSWR_f.CKSW = 5u;");
    out << QStringLiteral("    mcupack_wait_stable(500u);");
    out << QStringLiteral("    SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("}");
}
} // namespace

QString CM4Hc32F460Profile::systemClockSource(const QString &deviceHeader, quint32 hseHz, const QString &deviceName) const
{
    const quint32 kTargetHz = 200000000u;
    QStringList out;
    out << QStringLiteral("/*");
    out << QStringLiteral(" * system_clock.c —— 由 McuPack 生成，请勿手改");
    out << QStringLiteral(" * HC32F460 REG 固定档：XTAL 8 MHz ÷1 ×50 ÷2 = 200 MHz");
    out << QStringLiteral(" * （VCO=400 MHz，MPLL M/N/P 寄存值 = 系数−1）。200 MHz 属超高速");
    out << QStringLiteral(" * 运行模式：DVS=00+DDAS=1111 + MDSWCR=0x10 切换（复位默认高速模式");
    out << QStringLiteral(" * 只到 168 MHz）；FLASH FLWT=5 在提速前先配；总线 HCLK=÷1、");
    out << QStringLiteral(" * PCLK1=÷2（USART 挂 PCLK1，100 MHz）、PCLK3=÷4、PCLK4=÷2。");
    out << QStringLiteral(" * XTAL/PLL 没稳没锁自动退回 MRC 8 MHz（M56 双限时降级）。");
    out << QStringLiteral(" * HSE=%1 Hz 参数保留——XTAL 频率改动需同步重算 M/N/P。").arg(hseHz);
    out << QStringLiteral(" * 改主频请改这里，或重新生成时指定 -DHSE 参数。");
    out << QStringLiteral(" */");
    out << QString();
    out << QStringLiteral("#include \"%1\"").arg(deviceHeader);
    out << QString();
    out << QStringLiteral("#define MCU_HSE_HZ %1u").arg(hseHz);
    out << QString();
    out << QStringLiteral("uint32_t SystemCoreClock = 8000000u;   /* 复位默认 MRC 8 MHz */");
    out << QString();
    // M65：VTOR 锚点由 ld 提供（__MCUPACK_ACTIVE_BASE）。单镜像 = FLASH_BASE；
    // 分区工程的 APP 链接在非零地址，向量表必须指到自己的基址。
    out << QStringLiteral("extern uint32_t __MCUPACK_ACTIVE_BASE; /* 链接脚本符号，非变量 */");
    out << QString();
    out << QStringLiteral("/* 粗忙等：MRC 8 MHz 下一圈约 5 周期，n=500 ≈ 300 us，盖住 30 us 稳定时间 */");
    out << QStringLiteral("static void mcupack_wait_stable(volatile uint32_t n)");
    out << QStringLiteral("{");
    out << QStringLiteral("    while (n--) {");
    out << QStringLiteral("        __NOP();");
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    appendSystemInitLines(out);
    out << QStringLiteral("/* 时钟降级标志：1 = XTAL 没稳或 PLL 没锁上，SystemCoreClock 停在 MRC 8 MHz（M56） */");
    out << QStringLiteral("volatile unsigned char g_mcupack_clock_failed = 0u;");
    out << QString();
    // R5：SystemCoreClockUpdate 尊重降级标志——降级时真实时钟是复位默认源，
    // 报目标频率会让上层按错的主频算波特率/延时。
    out << QStringLiteral("void SystemCoreClockUpdate(void)");
    out << QStringLiteral("{");
    out << QStringLiteral("    if (g_mcupack_clock_failed != 0u) {");
    out << QStringLiteral("        SystemCoreClock = 8000000u;   /* 降级：时钟停在复位默认 MRC */");
    out << QStringLiteral("    } else {");
    out << QStringLiteral("        SystemCoreClock = %1u;").arg(kTargetHz);
    out << QStringLiteral("    }");
    out << QStringLiteral("}");
    out << QString();
    appendSystemClockConfigLines(out, kTargetHz);
    return out.join(kCrLf) + kCrLf;
}

} // namespace McuPack::Domain
