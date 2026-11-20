// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "template_catalog.h"

#include "core_profile.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QVector>

namespace McuPack::App {

// M66 家族特征表：加家族 = 加一行（纯数据；碰硬件的代码归内核档案）。
FamilyTraits familyTraitsFor(const QString &deviceName)
{
    FamilyTraits f;
    // Air001（合宙，M0+）：pdsc 头 air001xx.h include 了 pack 里不存在的
    // air001xx_hal.h——REG 设备头重定向到真正的 CMSIS 器件头 air001_dev.h。
    // pack 无 SPL 源（air32f10x_* 是 AIR32F103 的库），LL/HAL 由
    // cubeDeviceDefine 推不出自动拒绝；hal 系字段保持 F1 默认（列出时给
    // ST 名，选中即被 deviceSupportError 挡下，与 F2 同口径）。
    if (deviceName.startsWith(QLatin1String("AIR001"), Qt::CaseInsensitive)) {
        f.key = QStringLiteral("air001");
        f.regDeviceHeader = QStringLiteral("air001_dev.h");
        f.supportsSpl = false;
        return f;
    }
    if (deviceName.startsWith(QLatin1String("GD32E23"), Qt::CaseInsensitive)) {
        // v2.79：GD32E23x 归自己（REG-only，M23）。pack（DFP 2.6.0，官网 AddOn）
        // 设备头是"壳 + 全家桶"：gd32e23x.h include gd32e23x_libopt.h（在 pack
        // Device/Template，不在 Include）→ extraHeaderDirs 补拷 Template +
        // Peripherals/inc 两目录（拷贝机制首用）；寄存器 API 是 GD 宏式（非 ST
        // 结构体），硬碰硬件的代码全在档案三件套里。LL/HAL 由 deviceSupportError
        // 自动拒绝（GD 固件库是自有 API 体系，模板不兼容）。
        f.key = QStringLiteral("gd32e23");
        f.deviceHeader = QStringLiteral("gd32e23x.h");
        f.systemHeader = QStringLiteral("system_gd32e23x.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("Device/Template/"),
                             QStringLiteral("Device/Firmware/Peripherals/inc/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("GD32F4"), Qt::CaseInsensitive)) {
        // v2.85：GD32F4xx 归自己（REG-only，M4F）。pack（DFP 3.5.0）设备头是
        // "壳 + 全家桶"：gd32f4xx.h include gd32f4xx_libopt.h → libopt include
        // Firmware/Peripherals/inc 的 20+ 外设头。生成器默认只拷 compile@header 指向的
        // gd32f4xx.h 一个头，不会拷同目录的 libopt.h/外设头 → extraHeaderDirs 补拷
        // Device/F4XX/Include（libopt）+ Device/F4XX/Firmware/Peripherals/inc（外设），
        // 与 E23x 头不齐处理同款（真编译门首跑 fatal error: gd32f4xx_libopt.h 实锤）。
        // 寄存器 API 是 GD 宏式（非 ST 结构体），硬碰硬件的代码全在档案三件套里。器件
        // 选择宏 GD32F407 由 pdsc compile@define 提供。LL/HAL 由 deviceSupportError 拒绝。
        f.key = QStringLiteral("gd32f4");
        f.deviceHeader = QStringLiteral("gd32f4xx.h");
        f.systemHeader = QStringLiteral("system_gd32f4xx.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("Device/F4XX/Include/"),
                             QStringLiteral("Device/F4XX/Firmware/Peripherals/inc/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("STM32L5"), Qt::CaseInsensitive)) {
        // v2.80：L5 归自己（REG-only，M33 + FPU + TrustZone 关闭态）。pack（DFP 1.4.0）
        // 设备头是"壳 + 分发"（stm32l5xx.h 按 define include stm32l552xx.h），双拷/
        // 向量抽取走 v2.76 泛化路径；LL/HAL 模板未扩（CubeL5 资产虽在 pack 内），
        // 由 cubeDeviceDefine/资产缺失挡下，与 F7/H7/G0 同口径。
        f.key = QStringLiteral("l5");
        f.deviceHeader = QStringLiteral("stm32l5xx.h");
        f.systemHeader = QStringLiteral("system_stm32l5xx.h");
        f.halDriverRepo = QStringLiteral("stm32l5xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-l5");
        f.supportsSpl = false;      // L5 无 StdPeriph（v7/M33 家族都没有 SPL）
        f.gpioHasAlternate = true;  // L5 与 F4 同代 AF 矩阵
        return f;
    }
    if (deviceName.startsWith(QLatin1String("STM32U5"), Qt::CaseInsensitive)) {
        // v2.81：U5 归自己（REG-only，M33 + FPU + TrustZone 关闭态，160 MHz）。
        // pack（DFP 2.2.1；3.0.0+ 移除 compile device header，同 F7/H7 取旧版）设备头
        // 是"壳 + 分发"（stm32u5xx.h 按 define include stm32u575xx.h），双拷/向量抽取
        // 走 v2.76 泛化路径；LL/HAL 模板未扩（CubeU5 资产在 pack 内但模板不兼容），
        // 由 cubeDeviceDefine/资产缺失挡下，与 L5/F7/H7/G0 同口径。
        f.key = QStringLiteral("u5");
        f.deviceHeader = QStringLiteral("stm32u5xx.h");
        f.systemHeader = QStringLiteral("system_stm32u5xx.h");
        f.halDriverRepo = QStringLiteral("stm32u5xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-u5");
        f.supportsSpl = false;      // U5 无 StdPeriph（v7/M33 家族都没有 SPL）
        f.gpioHasAlternate = true;  // U5 与 F4 同代 AF 矩阵
        return f;
    }
    if (deviceName.startsWith(QLatin1String("STM32H5"), Qt::CaseInsensitive)) {
        // v2.82：H5 归自己（REG-only，M33 + FPU + TrustZone 关闭态，250 MHz）。
        // pack（DFP 1.3.0；2.0.0 changelog 明确移除 compile device header，同 U5/F7/H7
        // 取旧版）设备头是"壳 + 分发"（stm32h5xx.h 按 define include stm32h563xx.h），
        // 双拷/向量抽取走 v2.76 泛化路径；LL/HAL 模板未扩（CubeH5 资产在 pack 内但
        // 模板不兼容），由 cubeDeviceDefine/资产缺失挡下，与 L5/U5/F7/H7/G0 同口径。
        f.key = QStringLiteral("h5");
        f.deviceHeader = QStringLiteral("stm32h5xx.h");
        f.systemHeader = QStringLiteral("system_stm32h5xx.h");
        f.halDriverRepo = QStringLiteral("stm32h5xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-h5");
        f.supportsSpl = false;      // H5 无 StdPeriph（v7/M33 家族都没有 SPL）
        f.gpioHasAlternate = true;  // H5 与 F4 同代 AF 矩阵
        return f;
    }
    if (deviceName.startsWith(QLatin1String("STM32G0"), Qt::CaseInsensitive)) {
        // v2.78：G0 归自己（REG-only，M0+）。pack（DFP 1.4.0）的设备头是"壳 + 分发"
        // （stm32g0xx.h 按 define include stm32g071xx.h），双拷/向量抽取走 v2.76
        // 泛化路径；LL/HAL 模板的 cubeDeviceDefine 不在此给——选中即被档案门槛/
        // 资产缺失挡下，与 F7/H7/F0/Air001 同口径。
        f.key = QStringLiteral("g0");
        f.deviceHeader = QStringLiteral("stm32g0xx.h");
        f.systemHeader = QStringLiteral("system_stm32g0xx.h");
        f.halDriverRepo = QStringLiteral("stm32g0xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-g0");
        f.supportsSpl = false;      // G0 无 StdPeriph 随 pack 发布
        f.gpioHasAlternate = true;  // G0 与 F4 同代 AF 矩阵
        return f;
    }
    if (deviceName.startsWith(QLatin1String("STM32C0"), Qt::CaseInsensitive)) {
        // v2.83：C0 归自己（REG-only，M0+ 无 PLL，48MHz HSI 直达）。pack（DFP 1.0.0）
        // 的设备头是"壳 + 分发"（stm32c0xx.h 按 define include stm32c031xx.h），
        // 双拷/向量抽取走 v2.76 泛化路径；LL/HAL 模板的 cubeDeviceDefine 不在此给
        // ——选中即被档案门槛/资产缺失挡下，与 G0/F7/H7/F0/Air001 同口径。
        f.key = QStringLiteral("c0");
        f.deviceHeader = QStringLiteral("stm32c0xx.h");
        f.systemHeader = QStringLiteral("system_stm32c0xx.h");
        f.halDriverRepo = QStringLiteral("stm32c0xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-c0");
        f.supportsSpl = false;      // C0 无 StdPeriph 随 pack 发布
        f.gpioHasAlternate = true;  // C0 与 F4 同代 AF 矩阵
        return f;
    }
    if (deviceName.startsWith(QLatin1String("STM32L0"), Qt::CaseInsensitive)) {
        // v2.84：L0 归自己（REG-only，M0+，32MHz HSI÷2×4 PLL；时钟/串口寄存器形态
        // 与 G0/C0 都不同）。pack（DFP 2.3.0）的设备头是"壳 + 分发"
        // （stm32l0xx.h 按 define include stm32l072xx.h），双拷/向量抽取走 v2.76
        // 泛化路径；LL/HAL 模板的 cubeDeviceDefine 不在此给——选中即被档案门槛/
        // 资产缺失挡下，与 G0/C0/F7/H7/F0/Air001 同口径。
        f.key = QStringLiteral("l0");
        f.deviceHeader = QStringLiteral("stm32l0xx.h");
        f.systemHeader = QStringLiteral("system_stm32l0xx.h");
        f.halDriverRepo = QStringLiteral("stm32l0xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-l0");
        f.supportsSpl = false;      // L0 无 StdPeriph 随 pack 发布
        f.gpioHasAlternate = true;  // L0 有 AFR[2]，与 F4 同代 AF 矩阵
        return f;
    }
    if (deviceName.startsWith(QLatin1String("STM32F0"), Qt::CaseInsensitive)) {
        // v2.77：F0 归自己（REG-only，M0 无 FPU 无 MPU）。pack（DFP 2.1.1）的
        // 设备头是"壳 + 分发"（stm32f0xx.h 按 define include stm32f030x8.h），
        // 双拷/向量抽取走 v2.76 泛化路径；LL/HAL 模板的 cubeDeviceDefine 不在此
        // 给——选中即被档案门槛/资产缺失挡下，与 F7/H7/Air001 同口径。
        f.key = QStringLiteral("f0");
        f.deviceHeader = QStringLiteral("stm32f0xx.h");
        f.systemHeader = QStringLiteral("system_stm32f0xx.h");
        f.halDriverRepo = QStringLiteral("stm32f0xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-f0");
        f.supportsSpl = false;      // F0 无 StdPeriph 随 pack 发布（ST 是独立 zip）
        f.gpioHasAlternate = true;  // F0 与 F4 同代 AF 矩阵
        return f;
    }
    if (deviceName.startsWith(QLatin1String("STM32H7"), Qt::CaseInsensitive)) {
        // v2.76：H7 归自己（REG-only）。pack（DFP 2.4.0）带完整 CubeH7 资产，
        // 但 LL/HAL 模板的 cubeDeviceDefine 不在此给——选中即被档案门槛/资产
        // 缺失挡下，与 F7/Air001 同口径；下一步可扩 HAL/LL。
        f.key = QStringLiteral("h7");
        f.deviceHeader = QStringLiteral("stm32h7xx.h");
        f.systemHeader = QStringLiteral("system_stm32h7xx.h");
        f.halDriverRepo = QStringLiteral("stm32h7xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-h7");
        f.supportsSpl = false;      // H7 无 StdPeriph（v7 家族都没有 SPL）
        f.gpioHasAlternate = true;  // H7 与 F4 同代 AF 矩阵
        return f;
    }
    static const QRegularExpression name(QStringLiteral("^STM32F(\\d)"));
    const auto m = name.match(deviceName);
    if (m.hasMatch() && m.captured(1) == QLatin1String("7")) {
        // v2.75：F7 归自己（REG-only）。pack（DFP 2.13.0）带完整 CubeF7 资产，
        // 但 LL/HAL 模板的 cubeDeviceDefine 不在此给——选中即被档案门槛/资产
        // 缺失挡下，与 F2/Air001 同口径；下一步可扩 HAL/LL。
        f.key = QStringLiteral("f7");
        f.deviceHeader = QStringLiteral("stm32f7xx.h");
        f.systemHeader = QStringLiteral("system_stm32f7xx.h");
        f.halDriverRepo = QStringLiteral("stm32f7xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-f7");
        f.supportsSpl = false;      // F7 无 StdPeriph（v7 家族都没有 SPL）
        f.gpioHasAlternate = true;  // F7 与 F4 同代 AF 矩阵
        return f;
    }
    if (m.hasMatch() && m.captured(1) == QLatin1String("4")) {
        f.key = QStringLiteral("f4");
        f.halPrefix = QStringLiteral("stm32f4xx_");
        f.deviceHeader = QStringLiteral("stm32f4xx.h");
        f.systemHeader = QStringLiteral("system_stm32f4xx.h");
        f.halDriverRepo = QStringLiteral("stm32f4xx-hal-driver");
        f.deviceRepo = QStringLiteral("cmsis-device-f4");
        f.supportsSpl = false; // 实盘：F4 pack（DFP 2.13+）不含 StdPeriph_Driver
        f.gpioHasAlternate = true; // F4 起 AF 矩阵
        return f;
    }
    // 默认 F1（认不出的名字走 F1 路径；真正的系列门槛在内核档案）
    f.key = QStringLiteral("f1");
    f.halPrefix = QStringLiteral("stm32f1xx_");
    f.deviceHeader = QStringLiteral("stm32f1xx.h");
    f.systemHeader = QStringLiteral("system_stm32f1xx.h");
    f.halDriverRepo = QStringLiteral("stm32f1xx-hal-driver");
    f.deviceRepo = QStringLiteral("cmsis-device-f1");
    f.supportsSpl = true;
    f.splPrefix = QStringLiteral("stm32f10x_");
    f.splConfHeader = QStringLiteral("stm32f10x_conf.h");
    return f;
}

namespace {

TemplateSpec makeReg()
{
    TemplateSpec s;
    s.kind = TemplateKind::Reg;
    s.id = QStringLiteral("reg");
    s.displayName = QStringLiteral("寄存器（REG）");
    s.sourceFiles = {QStringLiteral("main.c"), QStringLiteral("startup.c"),
                     QStringLiteral("system_clock.c"), QStringLiteral("syscalls.c")};
    s.extraHeaders = {QStringLiteral("stm32f10x.h"), QStringLiteral("core_cm3.h")};
    s.requiredAssets = {QStringLiteral("设备头（pdsc 的 header 字段）"),
                        QStringLiteral("CMSIS Core 头（core_cm3.h）")};
    s.implemented = true;
    return s;
}

TemplateSpec makeSpl(const FamilyTraits &f)
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Spl;
    s.id = QStringLiteral("spl");
    s.displayName = QStringLiteral("标准外设库（SPL）");
    s.extraHeaders = {f.splConfHeader,
                      QStringLiteral("StdPeriph_Driver/inc/*.h")};
    // 裁剪规则（§6.4.2 最小可编译集）：模板示例只用 RCC/GPIO/USART，
    // 生成器只拷这三对外设的 .c/.h + 生成的 conf 头。
    const QString src = QStringLiteral("Device/StdPeriph_Driver/src/") + f.splPrefix;
    const QString inc = QStringLiteral("Device/StdPeriph_Driver/inc/") + f.splPrefix;
    s.requiredAssets = {src + QStringLiteral("rcc.c"),
                        src + QStringLiteral("gpio.c"),
                        src + QStringLiteral("usart.c"),
                        inc + QStringLiteral("rcc.h"),
                        inc + QStringLiteral("gpio.h"),
                        inc + QStringLiteral("usart.h")};
    s.implemented = f.supportsSpl;
    if (!f.supportsSpl)
        s.implementedNote = QStringLiteral("%1 系列没有标准外设库"
            "（ST 只给 F1 发布了 StdPeriph_Driver，%2 的 pack 不带），请用 LL 或 HAL 模板")
                .arg(f.key.toUpper(), f.key.toUpper());
    return s;
}

TemplateSpec makeLl(const FamilyTraits &f)
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Ll;
    s.id = QStringLiteral("ll");
    s.displayName = QStringLiteral("Cube LL");
    s.extraHeaders = {f.halPrefix + QStringLiteral("ll_*.h")};
    // LL 与 HAL 同源 Cube（D15）：HAL 驱动仓库同时含 ll_*.c，只是取用集合不同。
    // 资产不在 pack 里，生成时按 cubeDir（拆分仓库或整包布局都可）校验。
    s.requiredAssets = {QStringLiteral("%1/Src/%2ll_rcc.c").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Src/%2ll_gpio.c").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Src/%2ll_usart.c").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Src/%2ll_utils.c").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Include/%2").arg(f.deviceRepo, f.deviceHeader)};
    s.implemented = true;
    return s;
}

TemplateSpec makeHal(const FamilyTraits &f)
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Hal;
    s.id = QStringLiteral("hal");
    s.displayName = QStringLiteral("Cube HAL");
    s.extraHeaders = {f.halPrefix + QStringLiteral("hal_conf.h"),
                      f.halPrefix + QStringLiteral("hal_msp.c")};
    s.requiredAssets = {QStringLiteral("%1/Src/%2hal.c").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Src/%2hal_rcc.c").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Src/%2hal_gpio.c").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Src/%2hal_uart.c").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Inc/%2hal.h").arg(f.halDriverRepo, f.halPrefix),
                        QStringLiteral("%1/Include/%2").arg(f.deviceRepo, f.deviceHeader)};
    s.implemented = true;
    return s;
}

} // namespace（模板规格的私有工厂到此为止；外设目录是公开数据，放 App 作用域）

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
    // 家族 key 反推代表性器件名（f7 = v2.75）：familyTraitsFor 认设备名，
    // key 只有 f1/f4/f7/air001 四种，逐个映射回代表器件。
    QString probe = familyKey;
    if (familyKey == QLatin1String("f4"))
        probe = QStringLiteral("STM32F407VG");
    else if (familyKey == QLatin1String("f7"))
        probe = QStringLiteral("STM32F746ZG");
    else if (familyKey == QLatin1String("h7"))
        probe = QStringLiteral("STM32H743ZGTx");
    else if (familyKey == QLatin1String("f0"))
        probe = QStringLiteral("STM32F030R8Tx");
    else if (familyKey == QLatin1String("g0"))
        probe = QStringLiteral("STM32G071RBTx");
    else if (familyKey == QLatin1String("c0"))
        probe = QStringLiteral("STM32C031C6Tx");
    else if (familyKey == QLatin1String("l0"))
        probe = QStringLiteral("STM32L072CZTx");
    else if (familyKey == QLatin1String("gd32e23"))
        probe = QStringLiteral("GD32E230C8T6");
    else if (familyKey == QLatin1String("gd32f4"))
        probe = QStringLiteral("GD32F407ZG");
    else if (familyKey == QLatin1String("l5"))
        probe = QStringLiteral("STM32L552ZETxQ");
    else if (familyKey == QLatin1String("u5"))
        probe = QStringLiteral("STM32U575ZITxQ");
    else if (familyKey == QLatin1String("h5"))
        probe = QStringLiteral("STM32H563ZITxQ");
    const FamilyTraits f = familyTraitsFor(probe);

    // SPL 行（supportsSpl 才有路径；F4 整族置空，UI 自然隐藏勾选框）
    const QString spl = QStringLiteral("Device/StdPeriph_Driver/src/") + f.splPrefix;
    const QString splInc = QStringLiteral("Device/StdPeriph_Driver/inc/") + f.splPrefix;
    auto splPair = [&f, &spl, &splInc](const char *name) {
        if (!f.supportsSpl)
            return QPair<QString, QString>{};
        return QPair<QString, QString>{spl + name + QStringLiteral(".c"),
                                       splInc + name + QStringLiteral(".h")};
    };
    // misc 不是 stm32f10x_ 前缀（pack 里就叫 misc.c/misc.h）；
    // F4 无 SPL：misc 随行字段保持空表（不是空串表——断言与 UI 都看 isEmpty）
    const QStringList miscPair = f.supportsSpl
        ? QStringList{QStringLiteral("Device/StdPeriph_Driver/src/misc.c"),
                      QStringLiteral("Device/StdPeriph_Driver/inc/misc.h")}
        : QStringList{};

    // Cube 行：hal-driver 仓库内相对路径（Inc 全头随基础集拷，这里只管 .c）
    const QString src = QStringLiteral("Src/") + f.halPrefix;

    QVector<PeripheralModule> catalog;

    PeripheralModule m;
    m.key = QStringLiteral("adc");
    m.displayName = QStringLiteral("ADC 模数转换");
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
    m.displayName = QStringLiteral("DAC 数模转换");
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
    m.displayName = QStringLiteral("CAN 总线");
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
    m.displayName = QStringLiteral("TIM 定时器");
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
    m.displayName = QStringLiteral("EXTI 外部中断");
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
    m.displayName = QStringLiteral("RTC 实时时钟");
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
    m.displayName = QStringLiteral("PWR 电源管理");
    p = splPair("pwr");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.llSource = src + QStringLiteral("ll_pwr.c");
    m.halSource = src + QStringLiteral("hal_pwr.c");
    m.halConfMacro = QStringLiteral("HAL_PWR_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("iwdg");
    m.displayName = QStringLiteral("IWDG 独立看门狗");
    p = splPair("iwdg");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.halSource = src + QStringLiteral("hal_iwdg.c");
    m.halConfMacro = QStringLiteral("HAL_IWDG_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("wwdg");
    m.displayName = QStringLiteral("WWDG 窗口看门狗");
    p = splPair("wwdg");
    m.splSource = p.first;
    m.splHeader = p.second;
    m.halSource = src + QStringLiteral("hal_wwdg.c");
    m.halConfMacro = QStringLiteral("HAL_WWDG_MODULE_ENABLED");
    catalog.append(m);

    m = PeripheralModule{};
    m.key = QStringLiteral("fsmc");
    m.displayName = QStringLiteral("FSMC/FMC 外部存储");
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
        m.displayName = QStringLiteral("BKP 备份寄存器");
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
        m.displayName = QStringLiteral("FLASH 闪存编程");
        p = splPair("flash");
        m.splSource = p.first;
        m.splHeader = p.second;
        // HAL 的 hal_flash.c 已在模板基础集，无需勾选
        catalog.append(m);

        m = PeripheralModule{};
        m.key = QStringLiteral("dbgmcu");
        m.displayName = QStringLiteral("DBGMCU 调试支持");
        p = splPair("dbgmcu");
        m.splSource = p.first;
        m.splHeader = p.second;
        // HAL 的 DBGMCU 是纯宏接口（hal_dbgmcu 无 .c），不设 halSource
        catalog.append(m);

        m = PeripheralModule{};
        m.key = QStringLiteral("sdio");
        m.displayName = QStringLiteral("SDIO 存储卡");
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

const PeripheralModule *TemplateCatalog::peripheralFor(const QString &key,
                                                       const QString &familyKey)
{
    // D17（2026-11-18 验证降级 P4）：函数级 static 缓存无锁。当前全仓单线程——
    // 生成只从向导 UI（主线程）与 CLI 工具（单线程 main）进入，src 里没有
    // QtConcurrent/QThreadPool/moveToThread，唯一 QThread（PackStoreTask）只做
    // 下载不碰目录。**约束：若未来生成动作挪进 worker 线程，这里必须先加锁**
    //（或改为 QThreadStorage / 调用方传入缓存），否则并发首次插入会写坏 QHash。
    static QHash<QString, QVector<PeripheralModule>> cache;
    auto it = cache.find(familyKey);
    if (it == cache.end())
        it = cache.insert(familyKey, peripheralCatalog(familyKey));
    for (const PeripheralModule &m : it.value()) {
        if (m.key == key)
            return &m;
    }
    return nullptr;
}

namespace {

// CubeF1 资产目录解析（D15/D23）。ST 有两种落地形态：
//   整包  <cubeDir>/Drivers/STM32F1xx_HAL_Driver + <cubeDir>/Drivers/CMSIS/Device/ST/STM32F1xx
//   拆分  <cubeDir>/stm32f1xx-hal-driver + <cubeDir>/cmsis-device-f1（GitHub master zip 即此形态，
//         HAL_Driver 与器件头是子模块，整包 zip 里是空的——实测踩过）
// cubeDir 本身就是仓库根的用法也容忍（用户直接指向 hal 仓库）。返回空串 = 该形态没找到。
QString dirWithFile(const QStringList &candidates, const QString &marker)
{
    for (const QString &dir : candidates) {
        if (QFileInfo(QDir(dir).filePath(marker)).isFile())
            return QDir::cleanPath(dir);
    }
    return {};
}

// Cube 器件头按密度分派（stm32f103xe.h 覆盖 C/D/E 三档）。密度位取自器件名：
// STM32F103Z[E]T6 → 'E'。表按 STM32F1 系列行（00/01/02/03/05/07）给出 suffix。
QString cubeDefineForDensity(const QString &line, QChar density)
{
    static const QHash<QString, QHash<QChar, const char *>> kTable = {
        {QStringLiteral("00"), {{'8', "xB"}, {'B', "xB"}, {'C', "xE"}, {'D', "xE"}, {'E', "xE"}, {'F', "xE"}, {'G', "xE"}}},
        {QStringLiteral("01"), {{'4', "x6"}, {'6', "x6"}, {'8', "xB"}, {'B', "xB"}, {'C', "xE"}, {'D', "xE"}, {'E', "xE"}, {'F', "xG"}, {'G', "xG"}}},
        {QStringLiteral("02"), {{'6', "x6"}, {'8', "xB"}, {'B', "xB"}}},
        {QStringLiteral("03"), {{'4', "x6"}, {'6', "x6"}, {'8', "xB"}, {'B', "xB"}, {'C', "xE"}, {'D', "xE"}, {'E', "xE"}, {'F', "xG"}, {'G', "xG"}}},
        {QStringLiteral("05"), {{'C', "xC"}, {'D', "xC"}, {'E', "xC"}}},
        {QStringLiteral("07"), {{'C', "xC"}, {'D', "xC"}, {'E', "xC"}}},
    };
    const auto rowIt = kTable.constFind(line);
    if (rowIt == kTable.constEnd())
        return {};
    const auto suffixIt = rowIt->constFind(density);
    if (suffixIt == rowIt->constEnd())
        return {};
    return QStringLiteral("STM32F1%1%2").arg(line, *suffixIt);
}

} // namespace

QString TemplateCatalog::cubeDeviceDefine(const Domain::DeviceDescriptor &dev)
{
    // F4：头按整线覆盖（stm32f407xx.h 罩住 VG/VE/…），密度位不参与分派——
    // STM32F407VE → STM32F407xx。
    static const QRegularExpression f4Name(QStringLiteral("^STM32F4(\\d{2})"));
    const auto m4 = f4Name.match(dev.name);
    if (m4.hasMatch())
        return QStringLiteral("STM32F4%1xx").arg(m4.captured(1));

    // F1：按密度分派（stm32f103xe.h 覆盖 C/D/E 三档）。
    // STM32F103ZET6 → family "1" + line "03" + pin 'Z' + density 'E'
    static const QRegularExpression name(
        QStringLiteral("^STM32F1(\\d{2})([A-Z])([0-9A-Z])"));
    const auto m = name.match(dev.name);
    if (!m.hasMatch())
        return {};
    return cubeDefineForDensity(m.captured(1), m.captured(3).at(0));
}

QVector<TemplateSpec> TemplateCatalog::all(const QString &familyKey)
{
    // 家族 key 反推代表性器件名（f7 = v2.75）：familyTraitsFor 认设备名，
    // key 只有 f1/f4/f7/air001 四种，逐个映射回代表器件。
    QString probe = familyKey;
    if (familyKey == QLatin1String("f4"))
        probe = QStringLiteral("STM32F407VG");
    else if (familyKey == QLatin1String("f7"))
        probe = QStringLiteral("STM32F746ZG");
    else if (familyKey == QLatin1String("h7"))
        probe = QStringLiteral("STM32H743ZGTx");
    else if (familyKey == QLatin1String("f0"))
        probe = QStringLiteral("STM32F030R8Tx");
    else if (familyKey == QLatin1String("g0"))
        probe = QStringLiteral("STM32G071RBTx");
    else if (familyKey == QLatin1String("c0"))
        probe = QStringLiteral("STM32C031C6Tx");
    else if (familyKey == QLatin1String("l0"))
        probe = QStringLiteral("STM32L072CZTx");
    else if (familyKey == QLatin1String("gd32e23"))
        probe = QStringLiteral("GD32E230C8T6");
    else if (familyKey == QLatin1String("gd32f4"))
        probe = QStringLiteral("GD32F407ZG");
    else if (familyKey == QLatin1String("l5"))
        probe = QStringLiteral("STM32L552ZETxQ");
    else if (familyKey == QLatin1String("u5"))
        probe = QStringLiteral("STM32U575ZITxQ");
    else if (familyKey == QLatin1String("h5"))
        probe = QStringLiteral("STM32H563ZITxQ");
    const FamilyTraits f = familyTraitsFor(probe);
    return {makeReg(), makeSpl(f), makeLl(f), makeHal(f)};
}

bool TemplateCatalog::find(TemplateKind kind, TemplateSpec *out, const QString &familyKey)
{
    for (const auto &s : all(familyKey)) {
        if (s.kind == kind) {
            if (out)
                *out = s;
            return true;
        }
    }
    return false;
}

bool TemplateCatalog::findById(const QString &id, TemplateSpec *out, const QString &familyKey)
{
    for (const auto &s : all(familyKey)) {
        if (s.id.compare(id, Qt::CaseInsensitive) == 0) {
            if (out)
                *out = s;
            return true;
        }
    }
    return false;
}

QString TemplateCatalog::id(TemplateKind kind)
{
    TemplateSpec s;
    return find(kind, &s) ? s.id : QString();
}

CubeDirs TemplateCatalog::resolveCubeDirs(const QString &cubeDir, const QString &familyKey)
{
    // 家族 key 反推代表性器件名（f7 = v2.75）：familyTraitsFor 认设备名，
    // key 只有 f1/f4/f7/air001 四种，逐个映射回代表器件。
    QString probe = familyKey;
    if (familyKey == QLatin1String("f4"))
        probe = QStringLiteral("STM32F407VG");
    else if (familyKey == QLatin1String("f7"))
        probe = QStringLiteral("STM32F746ZG");
    else if (familyKey == QLatin1String("h7"))
        probe = QStringLiteral("STM32H743ZGTx");
    else if (familyKey == QLatin1String("f0"))
        probe = QStringLiteral("STM32F030R8Tx");
    else if (familyKey == QLatin1String("g0"))
        probe = QStringLiteral("STM32G071RBTx");
    else if (familyKey == QLatin1String("c0"))
        probe = QStringLiteral("STM32C031C6Tx");
    else if (familyKey == QLatin1String("l0"))
        probe = QStringLiteral("STM32L072CZTx");
    else if (familyKey == QLatin1String("gd32e23"))
        probe = QStringLiteral("GD32E230C8T6");
    else if (familyKey == QLatin1String("gd32f4"))
        probe = QStringLiteral("GD32F407ZG");
    else if (familyKey == QLatin1String("l5"))
        probe = QStringLiteral("STM32L552ZETxQ");
    else if (familyKey == QLatin1String("u5"))
        probe = QStringLiteral("STM32U575ZITxQ");
    else if (familyKey == QLatin1String("h5"))
        probe = QStringLiteral("STM32H563ZITxQ");
    const FamilyTraits f = familyTraitsFor(probe);
    CubeDirs d;
    if (cubeDir.isEmpty() || !QFileInfo::exists(cubeDir))
        return d;
    const QString halMarker = QStringLiteral("Inc/%1hal.h").arg(f.halPrefix);
    // 整包布局的目录名按系列位（f1→1 / f4→4）拼出
    const QString series = f.key.mid(1);
    d.halRoot = dirWithFile({QDir(cubeDir).filePath(f.halDriverRepo),
                             QDir(cubeDir).filePath(
                                 QStringLiteral("Drivers/STM32F%1xx_HAL_Driver").arg(series)),
                             cubeDir},
                            halMarker);
    d.deviceRoot = dirWithFile({QDir(cubeDir).filePath(f.deviceRepo),
                                QDir(cubeDir).filePath(
                                    QStringLiteral("Drivers/CMSIS/Device/ST/STM32F%1xx").arg(series)),
                                cubeDir},
                               QStringLiteral("Include/") + f.deviceHeader);
    return d;
}

QStringList TemplateCatalog::missingAssets(const TemplateSpec &spec,
                                           const Domain::DeviceDescriptor &dev,
                                           const QStringList &packEntries,
                                           const QString &cubeDir)
{
    const FamilyTraits f = familyTraitsFor(dev.name);
    QStringList missing;
    if (!spec.implemented)
        missing << spec.implementedNote;

    // 设备头按 pdsc 的 compile@header 找：写全路径就按全路径比，只写文件名
    // 就在 Device/Include 下按 basename 比（与生成器的定位同口径）。
    // LL/HAL 的设备头来自 Cube，但 startup 向量仍从 pack 设备头抽（§6.4.1），
    // 所以四套模板都过这道检查。
    const QString headerName = QFileInfo(dev.compileHeader).fileName();
    bool headerInPack = false;
    for (const QString &entry : packEntries) {
        if (entry.compare(dev.compileHeader, Qt::CaseInsensitive) == 0
            || (entry.startsWith(QLatin1String("Device/Include/"), Qt::CaseInsensitive)
                && QFileInfo(entry).fileName().compare(headerName, Qt::CaseInsensitive) == 0)) {
            headerInPack = true;
            break;
        }
    }
    if (!headerInPack)
        missing << (dev.compileHeader.isEmpty()
                        ? QStringLiteral("pdsc 未给出设备头（header 字段为空）。所选 pack %1 %2 "
                                         "可能是纯 Flash 算法包（不带头文件），请改用带设备头的版本")
                              .arg(dev.packName, dev.packVersion)
                        : QStringLiteral("pack 内找不到设备头：%1").arg(dev.compileHeader));

    if (spec.kind == TemplateKind::Spl) {
        // SPL 资产就在 pack 里：requiredAssets 写的是 pack 内精确路径，逐条比对
        for (const QString &asset : spec.requiredAssets) {
            bool found = false;
            for (const QString &entry : packEntries) {
                if (entry.compare(asset, Qt::CaseInsensitive) == 0) {
                    found = true;
                    break;
                }
            }
            if (!found)
                missing << QStringLiteral("pack 内找不到 %1（所选 pack %2 %3 可能不含标准外设库）")
                               .arg(asset, dev.packName, dev.packVersion);
        }
    }

    if (spec.kind == TemplateKind::Ll || spec.kind == TemplateKind::Hal) {
        // LL/HAL 资产来自 Cube 目录（不在 pack 里），按真实文件校验
        const CubeDirs cube = resolveCubeDirs(cubeDir, f.key);
        if (cube.halRoot.isEmpty())
            missing << QStringLiteral("找不到 Cube HAL 驱动目录：需要 <Cube 目录>/%1"
                                      "（拆分仓库）或 <Cube 目录>/Drivers/STM32F%2xx_HAL_Driver（整包），"
                                      "当前 Cube 目录：%3")
                           .arg(f.halDriverRepo,
                                f.key.mid(1),
                                cubeDir.isEmpty() ? QStringLiteral("（未配置）") : cubeDir);
        if (cube.deviceRoot.isEmpty())
            missing << QStringLiteral("找不到 Cube %1 器件头目录：需要 <Cube 目录>/%2"
                                      "（拆分仓库）或 <Cube 目录>/Drivers/CMSIS/Device/ST/STM32F%3xx（整包）")
                           .arg(f.key.toUpper(), f.deviceRepo, f.key.mid(1));
        if (cube.halRoot.isEmpty() || cube.deviceRoot.isEmpty())
            return missing;

        for (const QString &asset : spec.requiredAssets) {
            // 资产路径带 "<hal-driver 仓库>/" / "<器件头仓库>/" 前缀，映射到解析出的根
            QString rel = asset;
            QString root = cube.halRoot;
            if (rel.startsWith(f.deviceRepo + QLatin1Char('/'))) {
                root = cube.deviceRoot;
                rel.remove(0, f.deviceRepo.size() + 1);
            } else if (rel.startsWith(f.halDriverRepo + QLatin1Char('/'))) {
                rel.remove(0, f.halDriverRepo.size() + 1);
            } else if (rel.startsWith(QLatin1String("Drivers/"))) {
                rel.remove(0, int(QStringLiteral("Drivers/").size()));
                if (rel.startsWith(QLatin1String("CMSIS/"))) {
                    root = cube.deviceRoot;
                    rel.remove(0, int(QStringLiteral("CMSIS/Device/ST/STM32F1xx/").size()));
                }
            }
            if (!QFileInfo(QDir(root).filePath(rel)).isFile())
                missing << QStringLiteral("Cube 资产缺失：%1（%2）").arg(rel, root);
        }
    }
    return missing;
}

QString TemplateCatalog::deviceSupportError(const TemplateSpec &spec,
                                            const Domain::DeviceDescriptor &dev)
{
    // M58：系列门槛交给内核档案判定，这里不做任何型号分支。
    // 无匹配档案 → 不属于任何已实现系列；有档案但 error 非空 → 系列相符却不可生成（如超频）。
    // 四套模板共用档案（system_clock/syscalls 都是档案出的），门槛对全体生效。
    const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(dev);
    if (!profile) {
        return QStringLiteral("%1 模板需要匹配的内核档案；器件 %2 没有可用档案"
                              "（已注册：%3），生成也不会可运行。")
            .arg(spec.displayName, dev.name, Domain::CoreProfileCatalog::ids().join(QStringLiteral(", ")));
    }
    if (spec.kind == TemplateKind::Ll || spec.kind == TemplateKind::Hal) {
        // Cube 器件头按 define 分派（F1 密度位 / F4 整线），器件名推不出 define 就没法编
        if (cubeDeviceDefine(dev).isEmpty())
            return QStringLiteral("器件 %1 推不出 Cube 器件 define（STM32F103xE / STM32F407xx 形态），"
                                  "LL/HAL 模板无法为它选器件头。").arg(dev.name);
    }
    return profile->evaluate(dev).error;
}

} // namespace McuPack::App
