// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.6.2 / v2.46-B：外设目录（按家族给路径）。v2.111 从 template_catalog.cpp
// 逐字搬到独立 TU：275 行纯数据拖主文件过 800 行 files 基线。函数体零改动；
// familyTraitsFor / traitsForFamilyKey 留主文件，13 处源码断言路径不受影响。

#include "template_catalog.h"
#include "mcupacktr.h"

#include <QPair>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

// v2.46-B 外设目录，v2.47 按 M66 家族参数化。行的顺序就是向导里的展示顺序。
// 依据实盘资产（pack 2.4.0 的 StdPeriph_Driver 与 Cube 拆分仓库）：
//   SPL 全集 24 对全部收录（flash/dbgmcu/cec/sdio 为 B+ 补收）——rcc/gpio/usart
//   在模板基础集、misc 按需随行，勾选区即 SPL 库全集；F4 无 SPL，SPL 字段整族置空；
//   LL 无 can/iwdg/wwdg（ll_iwdg/ll_wwdg 只有头没有 .c），sdmmc/usb 不收；
//     F1 的 bkp（F4 无备份寄存器外设）、F4 的 fsmc 走 ll_fsmc.c；
//   HAL 的 dma/cortex/flash/uart 在基础集，fsmc/bkp/sdio/dbgmcu 无对应 hal_*.c
//     或依赖复杂（hal_sd 牵 dma/mmc 链）——要用的走 SPL（F4 上暂缺）。
// 随行规则：
//   SPL 用中断的模块（can/dma/exti/tim）带 misc.c/h（NVIC_Init）；
//   HAL 的 rtc 依赖 pwr（备份域访问，F4 还带 pwr_ex）；adc/dac/tim 带各自的 _ex
//   （hal 主文件引用 Ex 函数，实测少了就链接失败）；F4 的 i2c 带 _ex（时钟源配置）。
QVector<PeripheralModule> TemplateCatalog::peripheralCatalog(const QString &familyKey)
{
    // 家族 key → traits（映射表在 traitsForFamilyKey，v2.109 起三处共用）
    const FamilyTraits f = traitsForFamilyKey(familyKey);

    // SPL 行（supportsSpl 才有路径；F4 整族置空，UI 自然隐藏勾选框）。
    // v2.186：库根按家族（GD 固件库在 Device/Firmware/Peripherals），文件名
    // 词干按 API 风格翻译（GD 的 tim/pwr/iwdg/wwdg 叫 timer/pmu/fwdgt/wwdgt；
    // Geehy 的 exti/tim/pwr/iwdg/wwdg/fsmc 叫 eint/tmr/pmu/iwdt/wwdt/smc）。
    // v2.187 补齐第二梯队映射（用户 demo103vct6 勾 BKP 实测 apm32e10x_bkp.h
    // 不存在实锤——Geehy 备份寄存器叫 bakpr；逐 pack inc 清单核对）：
    //   Geehy：bkp→bakpr、flash→fmc（闪存编程在 Geehy 叫 FMC）；
    //   GD：flash→fmc、dbgmcu→dbg、sdio/bkp→无、cec 仅 gd32f1x0 有。
    // 家族没有的模块（GD 无 can/fsmc/sdio/bkp、APM32 无 cec）返回空路径，UI 隐藏。
    const QString spl = f.splRoot + QStringLiteral("/src/") + f.splPrefix;
    const QString splInc = f.splRoot + QStringLiteral("/inc/") + f.splPrefix;
    auto splStem = [&f](const char *st) -> QString {
        if (!f.supportsSpl)
            return QString();
        const QString s = QString::fromLatin1(st);
        // v2.187 曾隐藏 air32f103 的 flash（厂商 __GNUC__ 分支 asm("FLAGLABLE")
        // 缺冒号）——v2.189 改为生成工程侧修正（patchVendorSource），flash 恢复可选。
        if (f.splFlavor == FamilyTraits::SplFlavor::GdLegacy) {
            // v2.188：F10x/F30x 旧库（DFP 自带）有 can/sdio/bkp/exmc，唯独
            // 没有 cec；fsmc 对应器件里的 exmc。
            if (s == QLatin1String("tim")) return QStringLiteral("timer");
            if (s == QLatin1String("pwr")) return QStringLiteral("pmu");
            if (s == QLatin1String("iwdg")) return QStringLiteral("fwdgt");
            if (s == QLatin1String("wwdg")) return QStringLiteral("wwdgt");
            if (s == QLatin1String("flash")) return QStringLiteral("fmc");
            if (s == QLatin1String("dbgmcu")) return QStringLiteral("dbg");
            if (s == QLatin1String("fsmc")) return QStringLiteral("exmc");
            if (s == QLatin1String("cec")) return QString();
        } else if (f.splFlavor == FamilyTraits::SplFlavor::Gd) {
            if (s == QLatin1String("tim")) return QStringLiteral("timer");
            if (s == QLatin1String("pwr")) return QStringLiteral("pmu");
            if (s == QLatin1String("iwdg")) return QStringLiteral("fwdgt");
            if (s == QLatin1String("wwdg")) return QStringLiteral("wwdgt");
            if (s == QLatin1String("flash")) return QStringLiteral("fmc");
            if (s == QLatin1String("dbgmcu")) return QStringLiteral("dbg");
            if (s == QLatin1String("fsmc") || s == QLatin1String("can")
                || s == QLatin1String("sdio") || s == QLatin1String("bkp"))
                return QString();   // GD32E23x/F1x0 固件库没有
            if (s == QLatin1String("cec"))
                return f.key == QLatin1String("gd32f1x0") ? s : QString();
        } else if (f.splFlavor == FamilyTraits::SplFlavor::Geehy) {
            if (s == QLatin1String("tim")) return QStringLiteral("tmr");
            if (s == QLatin1String("pwr")) return QStringLiteral("pmu");
            if (s == QLatin1String("iwdg")) return QStringLiteral("iwdt");
            if (s == QLatin1String("wwdg")) return QStringLiteral("wwdt");
            if (s == QLatin1String("exti")) return QStringLiteral("eint");
            if (s == QLatin1String("fsmc")) return QStringLiteral("smc");
            if (s == QLatin1String("bkp")) return QStringLiteral("bakpr");
            if (s == QLatin1String("flash")) return QStringLiteral("fmc");
            if (s == QLatin1String("cec")) return QString();   // APM32E1 没有
        } else if (f.splFlavor == FamilyTraits::SplFlavor::Whxy) {
            // v2.196：CW32F030 官方库 src：atim/awt/btim/crc/debug/dma/flash/gpio/
            // gtim/i2c/iwdt/lvd/pwr/ram/rcc/rtc/spi/uart/wwdt；没有 can/dac/exti/
            // fsmc/bkp/sdio/cec。ST 词干映射：tim→gtim（通用定时器）、iwdg→iwdt、
            // wwdg→wwdt、dbgmcu→debug。
            if (s == QLatin1String("tim")) return QStringLiteral("gtim");
            if (s == QLatin1String("iwdg")) return QStringLiteral("iwdt");
            if (s == QLatin1String("wwdg")) return QStringLiteral("wwdt");
            if (s == QLatin1String("dbgmcu")) return QStringLiteral("debug");
            if (s == QLatin1String("can") || s == QLatin1String("dac")
                || s == QLatin1String("exti") || s == QLatin1String("fsmc")
                || s == QLatin1String("bkp") || s == QLatin1String("sdio")
                || s == QLatin1String("cec"))
                return QString();
        } else if (f.splFlavor == FamilyTraits::SplFlavor::Nsing) {
            // v2.196：N32G430 SPL 源：adc/can/comp/crc/dbg/dma/exti/flash/gpio/
            // i2c/iwdg/lptim/pwr/rcc/rtc/spi/tim/usart/wwdg；没有 dac/fsmc/bkp/
            // sdio/cec。dbgmcu→dbg。
            if (s == QLatin1String("dbgmcu")) return QStringLiteral("dbg");
            if (s == QLatin1String("dac") || s == QLatin1String("fsmc")
                || s == QLatin1String("bkp") || s == QLatin1String("sdio")
                || s == QLatin1String("cec"))
                return QString();
        } else if (f.splFlavor == FamilyTraits::SplFlavor::At) {
            // v2.189：AT32F403 自有库。src 全集 23 个：crm/tmr/rtc/bpr/gpio/
            // i2c/usart/pwc/can/adc/dac/spi/dma/debug/flash/crc/wwdt/wdt/
            // exint/sdio/xmc/misc/usb。STM 词干映射：rcc→crm、tim→tmr、
            // exti→exint、iwdg→wdt、wwdg→wwdt、bkp→bpr、pwr→pwc、fsmc→xmc、
            // dbgmcu→debug；usb 原名（at32f403_usb.c 存在）。
            if (s == QLatin1String("rcc")) return QStringLiteral("crm");
            if (s == QLatin1String("tim")) return QStringLiteral("tmr");
            if (s == QLatin1String("exti")) return QStringLiteral("exint");
            if (s == QLatin1String("iwdg")) return QStringLiteral("wdt");
            if (s == QLatin1String("wwdg")) return QStringLiteral("wwdt");
            if (s == QLatin1String("bkp")) return QStringLiteral("bpr");
            if (s == QLatin1String("pwr")) return QStringLiteral("pwc");
            if (s == QLatin1String("fsmc")) return QStringLiteral("xmc");
            if (s == QLatin1String("dbgmcu")) return QStringLiteral("debug");
            if (s == QLatin1String("cec")) return QString();   // 没有
        }
        return s;
    };
    auto splPair = [&spl, &splInc, &splStem](const char *name) {
        const QString stem = splStem(name);
        if (stem.isEmpty())
            return QPair<QString, QString>{};
        return QPair<QString, QString>{spl + stem + QStringLiteral(".c"),
                                       splInc + stem + QStringLiteral(".h")};
    };
    // misc：pack 里无前缀裸名的是 ST F1、AIR 系与 AIR32F103（misc.c/misc.h）；
    // Geehy/GD 都带前缀（apm32e10x_misc.c / apm32f10x_misc.c / gd32e23x_misc.c）
    const bool bareMisc = (f.splFlavor == FamilyTraits::SplFlavor::St
                          && (f.key == QLatin1String("f1") || f.key == QLatin1String("air001")
                              || f.key == QLatin1String("air32f103")))
                          || f.key == QLatin1String("n32g430");   // v2.196：N32 的 misc.c/h 裸名
    const QString miscStem = f.key == QLatin1String("cw32f030") ? QString()   // CW32 无 misc 库（NVIC 走 CMSIS）
                              : bareMisc ? QStringLiteral("misc")
                                         : f.splPrefix + QStringLiteral("misc");
    const QStringList miscPair = f.supportsSpl && !miscStem.isEmpty()
        ? QStringList{f.splRoot + QStringLiteral("/src/") + miscStem + QStringLiteral(".c"),
                      f.splRoot + QStringLiteral("/inc/") + miscStem + QStringLiteral(".h")}
        : QStringList{};

    // Cube 行：hal-driver 仓库内相对路径（Inc 全头随基础集拷，这里只管 .c）
    const QString src = QStringLiteral("Src/") + f.halPrefix;

    QVector<PeripheralModule> catalog;

    PeripheralModule m;
    m.key = QStringLiteral("adc");
    m.displayName = Tr::tr("ADC 模数转换");
    QPair<QString, QString> p = splPair("adc");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.llSource = src + QStringLiteral("ll_adc.c");
    m.halSource = src + QStringLiteral("hal_adc.c");
    m.halExtraSources = {src + QStringLiteral("hal_adc_ex.c")};
    m.halConfMacro = QStringLiteral("HAL_ADC_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("dac");
    m.displayName = Tr::tr("DAC 数模转换");
    p = splPair("dac");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.llSource = src + QStringLiteral("ll_dac.c");
    m.halSource = src + QStringLiteral("hal_dac.c");
    m.halExtraSources = {src + QStringLiteral("hal_dac_ex.c")};
    m.halConfMacro = QStringLiteral("HAL_DAC_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("can");
    m.displayName = Tr::tr("CAN 总线");
    p = splPair("can");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.splExtraSources = miscPair;
    m.halSource = src + QStringLiteral("hal_can.c");
    m.halConfMacro = QStringLiteral("HAL_CAN_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("spi");
    m.displayName = QStringLiteral("SPI");
    p = splPair("spi");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.llSource = src + QStringLiteral("ll_spi.c");
    m.halSource = src + QStringLiteral("hal_spi.c");
    m.halConfMacro = QStringLiteral("HAL_SPI_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("i2c");
    m.displayName = QStringLiteral("I2C");
    p = splPair("i2c");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.llSource = src + QStringLiteral("ll_i2c.c");
    m.halSource = src + QStringLiteral("hal_i2c.c");
    // F4 的 hal_i2c 牵 hal_i2c_ex（时钟源/滤波配置）；F1 无 _ex
    if (f.key == QLatin1String("f4"))
        m.halExtraSources = {src + QStringLiteral("hal_i2c_ex.c")};
    m.halConfMacro = QStringLiteral("HAL_I2C_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("tim");
    m.displayName = Tr::tr("TIM 定时器");
    p = splPair("tim");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.splExtraSources = miscPair;
    m.llSource = src + QStringLiteral("ll_tim.c");
    m.halSource = src + QStringLiteral("hal_tim.c");
    m.halExtraSources = {src + QStringLiteral("hal_tim_ex.c")};
    m.halConfMacro = QStringLiteral("HAL_TIM_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("exti");
    m.displayName = Tr::tr("EXTI 外部中断");
    p = splPair("exti");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.splExtraSources = miscPair;
    m.llSource = src + QStringLiteral("ll_exti.c");
    m.halSource = src + QStringLiteral("hal_exti.c");
    m.halConfMacro = QStringLiteral("HAL_EXTI_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("dma");
    m.displayName = QStringLiteral("DMA");
    p = splPair("dma");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.splExtraSources = miscPair;
    m.llSource = src + QStringLiteral("ll_dma.c");
    // HAL 的 hal_dma.c 在基础集（hal_uart 硬依赖），这里只补 conf 开关（已开着）
    m.halConfMacro = QStringLiteral("HAL_DMA_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("rtc");
    m.displayName = Tr::tr("RTC 实时时钟");
    p = splPair("rtc");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.llSource = src + QStringLiteral("ll_rtc.c");
    m.halSource = src + QStringLiteral("hal_rtc.c");
    m.halExtraSources = {src + QStringLiteral("hal_rtc_ex.c"), src + QStringLiteral("hal_pwr.c")};
    // F4 的 hal_rtc 还引用 pwr_ex（备份域访问）
    if (f.key == QLatin1String("f4"))
        m.halExtraSources << src + QStringLiteral("hal_pwr_ex.c");
    m.halConfMacro = QStringLiteral("HAL_RTC_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("crc");
    m.displayName = QStringLiteral("CRC");
    p = splPair("crc");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.llSource = src + QStringLiteral("ll_crc.c");
    m.halSource = src + QStringLiteral("hal_crc.c");
    m.halConfMacro = QStringLiteral("HAL_CRC_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("pwr");
    m.displayName = Tr::tr("PWR 电源管理");
    p = splPair("pwr");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.llSource = src + QStringLiteral("ll_pwr.c");
    m.halSource = src + QStringLiteral("hal_pwr.c");
    m.halConfMacro = QStringLiteral("HAL_PWR_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("iwdg");
    m.displayName = Tr::tr("IWDG 独立看门狗");
    p = splPair("iwdg");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.halSource = src + QStringLiteral("hal_iwdg.c");
    m.halConfMacro = QStringLiteral("HAL_IWDG_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("wwdg");
    m.displayName = Tr::tr("WWDG 窗口看门狗");
    p = splPair("wwdg");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.halSource = src + QStringLiteral("hal_wwdg.c");
    m.halConfMacro = QStringLiteral("HAL_WWDG_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("fsmc");
    m.displayName = Tr::tr("FSMC/FMC 外部存储");
    p = splPair("fsmc");
    m.splSource = p.first;
    m.splHeader = p.second;
    // F4 把 FSMC 升级成 FMC：ll_fsmc.c 与 ll_fmc.c 都在，收 fsmc（老名）。
    // HAL 的 hal_fmc.c 在 F4 Cube 拆分仓库没有（SPL-only/LL-only）。
    m.llSource = src + QStringLiteral("ll_fsmc.c");
    catalog.append(m);

    if (f.supportsSpl) {
        // ---- F1 专属行：bkp（F4 无此外设）----
        m = PeripheralModule{};
        m.key = QStringLiteral("bkp");
        m.displayName = Tr::tr("BKP 备份寄存器");
        p = splPair("bkp");
        m.splSource = p.first;
        m.splHeader = p.second;
        catalog.append(m);
    }

    if (f.supportsSpl) {
        // ---- SPL 全集收口（v2.46-B+）：pack 里剩下的 4 个驱动，全部收录，
        // SPL 侧自此与 pack 一一对应（rcc/gpio/usart 在基础集、misc 按需随行）。
        // F4 无 SPL，这四行不生成。----
        m = PeripheralModule{};
        m.key = QStringLiteral("flash");
        m.displayName = Tr::tr("FLASH 闪存编程");
        p = splPair("flash");
        m.splSource = p.first;
        m.splHeader = p.second;
        // HAL 的 hal_flash.c 已在模板基础集，无需勾选
        catalog.append(m);

        m = PeripheralModule{};
        m.key = QStringLiteral("dbgmcu");
        m.displayName = Tr::tr("DBGMCU 调试支持");
        p = splPair("dbgmcu");
        m.splSource = p.first;
        m.splHeader = p.second;
        // HAL 的 DBGMCU 是纯宏接口（hal_dbgmcu 无 .c），不设 halSource
        catalog.append(m);

        m = PeripheralModule{};
        m.key = QStringLiteral("sdio");
        m.displayName = Tr::tr("SDIO 存储卡");
        p = splPair("sdio");
        m.splSource = p.first;
        m.splHeader = p.second;
        // HAL 的 hal_sd.c 依赖 hal_dma（DMA 通道由用户接线管理）且 hal_sd 系还牵
        // mmc/bsd 链，F1 上 SDIO 也不在中小容量型号——SPL-only，要用 HAL 的话
        // 勾 dma + sdio 后自行在 user 代码里调 hal_sd（头与宏见 hal_conf 注释）。
        catalog.append(m);
    }

    // cec：SPL 只在 F1 pack 有；HAL 两家都有（hal_cec.c 实盘核实）
    m = PeripheralModule{};
    m.key = QStringLiteral("cec");
    m.displayName = QStringLiteral("CEC HDMI-CEC");
    p = splPair("cec");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.halSource = src + QStringLiteral("hal_cec.c");
    m.halConfMacro = QStringLiteral("HAL_CEC_MODULE_ENABLED");
    catalog.append(m);

    return catalog;
}

} // namespace McuPack::App
