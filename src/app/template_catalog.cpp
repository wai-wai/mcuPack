// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
#include "template_catalog.h"
#include "template_catalog_f103_clones.h"
#include "template_catalog_gd_legacy.h"
#include "template_catalog_at32.h"
#include "template_catalog_mm32.h"
#include "template_catalog_hk32.h"   // v2.191：HK32F103A（航顺，ST 同构 SPL）
#include "template_catalog_ch32.h"   // v2.192：CH32F103（沁恒，SPL St 同形 API）
#include "template_catalog_py32.h"   // v2.194：PY32F030（普冉，REG-only M0+）
#include "core_profile.h"
#include "mcupacktr.h"
#include "project_renderer.h"   // v2.189：splClockStem（makeSpl/collectSplAssets 同源）

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QVector>
namespace McuPack::App {
// M66 家族特征表：加家族 = 加一行（纯数据；碰硬件的代码归内核档案）。
FamilyTraits familyTraitsFor(const QString &deviceName)
{
    FamilyTraits f;
    // Air001（M0+）：pdsc 头 include 了 pack 里不存在的 air001xx_hal.h，REG
    // 重定向到 air001_dev.h。v2.186 e2e 定盘：pack 里的 air32f10x_* 其实是
    // AIR32F103（M3）库，与 M0 头同 TU 必重定义；厂商源不补丁，SPL 拒绝。
    // LL/HAL 由 cubeDeviceDefine 推不出自动拒绝。
    if (deviceName.startsWith(QLatin1String("AIR001"), Qt::CaseInsensitive)) {
        f.key = QStringLiteral("air001");
        f.regDeviceHeader = QStringLiteral("air001_dev.h");
        f.supportsSpl = false;
        f.splPrefix = QStringLiteral("air32f10x_");
        f.splConfHeader = QStringLiteral("air32f10x_conf.h");
        return f;
    }
    if (deviceName.startsWith(QLatin1String("APM32E1"), Qt::CaseInsensitive)) {
        // v2.185：APM32E103 全系归自己（M3，120M）。pack（Geehy DFP 1.0.x，8 器件
        // APM32E103xx）设备头 apm32e10x.h + define APM32E10X_HD；寄存器层是 F103
        // 克隆改名（RCC→RCM、CRL/CRH→CFGLOW/CFGHIG、ODR→ODATA、CR1/SR/DR/BRR→
        // CTRL1/STS/DATA/BR 位段式），硬碰硬代码全在 cm3-apm32e1 档案四件套里。
        // v2.186：pack 自带 StdPeriph_Driver（Geehy 自有 API：RCM_EnableAPB2Periph
        // Clock/GPIO_Config/USART_Config），SPL 模板按 Geehy 风格渲染——用户要官方
        // 库而不是"只能寄存器"。LL/HAL 由 cubeDeviceDefine 推不出（APM32E103 不
        // 匹配 ^STM32F1 正则）自动拒绝。
        f.key = QStringLiteral("apm32e1");
        f.deviceHeader = QStringLiteral("apm32e10x.h");
        f.systemHeader = QStringLiteral("system_apm32e10x.h");
        f.supportsSpl = true;
        f.splFlavor = FamilyTraits::SplFlavor::Geehy;
        f.splPrefix = QStringLiteral("apm32e10x_");
        f.splConfHeader = QStringLiteral("apm32e10x_conf.h");
        return f;
    }
    if (tryF103CloneTraits(deviceName, f)) return f;   // v2.187：APM32F1 / AIR32F103
    // v2.188：GD32F10x/F30x（DFP 自带旧 GD API 固件库）见独立 TU（同 F103 克隆拆法）。
    if (tryGdLegacyTraits(deviceName, f)) return f;   // v2.188：GD32F10x/F30x（旧 GD API）
    // v2.189：AT32F403（自有 API 库）独立 TU；403A 不归本家族（TU 内排除）。
    if (tryAt32Traits(deviceName, f)) return f;
    if (tryMm32Traits(deviceName, f)) return f;   // v2.190：MM32F103x8xB（REG-only）独立 TU
    if (tryHk32Traits(deviceName, f)) return f;   // v2.191：HK32F103xxxxA（航顺，SPL St 风格）
    if (tryCh32Traits(deviceName, f)) return f;   // v2.192：CH32F103（沁恒，SPL St 同形 API）
    if (tryCh32f20xTraits(deviceName, f)) return f;   // v2.193：CH32F203（沁恒，144MHz，SPL St 同形 API）
    if (tryPy32f030Traits(deviceName, f) || tryV2195Traits(deviceName, f)) return f;   // v2.194/2.195：PY32F0xx + CW32F030/N32G430（REG-only）
    if (deviceName.startsWith(QLatin1String("GD32F1"), Qt::CaseInsensitive)) {
        // v2.170：GD32F1x0 归自己（REG-only，M3，首个 CM3+GD 宏式组合）。pack
        //（DFP 3.7.0，25 器件全 GD32F130x/F150x）设备头是"壳 + 全家桶"：
        // gd32f1x0.h include 同目录 gd32f1x0_libopt.h → libopt include
        // Firmware/Peripherals/inc 的 21 个外设头 → extraHeaderDirs 补拷
        // Device/Include + Peripherals/inc 两目录（E23/F4 同款处理）。双主频
        //（F130=48M/F150=72M）在时钟档案按器件名前缀分档。寄存器 API 是 GD 宏式
        //（非 ST 结构体），硬碰硬件的代码全在档案四件套里；F1x0 无 GPIO_TG 翻转
        // 寄存器，LED 翻转走 GPIO_OCTL 读改写（渲染器按 id 细分）。LL/HAL 由
        // deviceSupportError 自动拒绝（GD 固件库自有 API 体系）。
        f.key = QStringLiteral("gd32f1x0");
        f.deviceHeader = QStringLiteral("gd32f1x0.h");
        f.systemHeader = QStringLiteral("system_gd32f1x0.h");
        // v2.186：pack 自带 GD 固件库（Device/Firmware/Peripherals/src 的
        // gd32f1x0_*.c），SPL 按 GD 风格渲染（与 gd32e23 同分支）。LL/HAL 由
        // deviceSupportError 自动拒绝（GD 固件库自有 API 体系）。
        f.supportsSpl = true;
        f.splFlavor = FamilyTraits::SplFlavor::Gd;
        f.splPrefix = QStringLiteral("gd32f1x0_");
        f.splConfHeader = QStringLiteral("gd32f1x0_conf.h");
        f.splRoot = QStringLiteral("Device/Firmware/Peripherals");
        f.extraHeaderDirs = {QStringLiteral("Device/Include/"),
                             QStringLiteral("Device/Firmware/Peripherals/inc/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("SWM181"), Qt::CaseInsensitive)) {
        // v2.172：SWM181 归自己（REG-only，CM0，48M 内部 HRC）。pack（Synwit DFP
        // 2.0.0）设备头 SWM181.h 在 CSL/SWM181/CMSIS/DeviceSupport/，末尾 include
        // 17 个 SWM181_*.h（在 CSL/SWM181/SWM181_StdPeriph_Driver/）——两个目录
        // 都要补拷进 include/（GD 的 libopt 链同款处理）。pdsc 无 define 属性，
        // 系列门槛靠头名/器件名前缀；寄存器是 SWM 自有结构体式（SYS->CLKEN /
        // GPIOA->DATA / UART0->DATA），碰硬件代码全在档案四件套里；LED 电平/翻转
        // 走 GPIOx->DATA（渲染器按 id 细分 swm 分支）。CSL 固件库自有 API 体系，
        // SPL/LL/HAL 由 deviceSupportError 自动拒绝。
        f.key = QStringLiteral("swm181");
        f.deviceHeader = QStringLiteral("SWM181.h");
        f.systemHeader = QStringLiteral("system_SWM181.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("CSL/SWM181/CMSIS/DeviceSupport/"),
                             QStringLiteral("CSL/SWM181/SWM181_StdPeriph_Driver/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("SWM190"), Qt::CaseInsensitive)) {
        // v2.174：SWM190 归自己（REG-only，CM0，48M 内部 HRC / 64M 上限）。与
        // SWM181 同为 Synwit DFP 2.0.0，但寄存器是另一代：SYS->CLKEN0/1 双门控、
        // GPIOx->ODR 电平（非 DATA）、UART0 PA0=RX/PA1=TX、BAUD+FRAC 双段。
        // 设备头 CSL/SWM190/CMSIS/DeviceSupport/SWM190.h 末尾 include 17 个
        // SWM190_*.h（在 CSL/SWM190/SWM190_StdPeriph_Driver/）——两目录都补拷。
        // pdsc 无 define，门槛靠头名/器件名前缀。SPL/LL/HAL 自动拒绝。
        f.key = QStringLiteral("swm190");
        f.deviceHeader = QStringLiteral("SWM190.h");
        f.systemHeader = QStringLiteral("system_SWM190.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("CSL/SWM190/CMSIS/DeviceSupport/"),
                             QStringLiteral("CSL/SWM190/SWM190_StdPeriph_Driver/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("SWM201"), Qt::CaseInsensitive)) {
        // v2.175：SWM201（REG-only，CM0，60M 内部 HRC / 60M 上限）。与 181/190
        // 不同——**SWM201 与 SWM211 共用 CSL/SWM2X1/**：compile@header 是
        // SWM2X1.h，它按 CHIP_SWM201 宏 include SWM201.h；外设头 SWM2X1_*.h
        // 与 SWM201_port.h 同在 SWM2X1_StdPeriph_Driver/。门槛靠头名 SWM201.h
        // 与器件名前缀双路判定（不认 SWM2X1.h——那会把 211 也吞进来）。
        // 寄存器与 190 同代（CLKEN0 / ODR / BAUD+FRAC / 4bit FUNC），时钟不同
        // （30M→60M DBL、无 BAUDEN、func=2）。SPL/LL/HAL 自动拒绝。
        f.key = QStringLiteral("swm201");
        f.deviceHeader = QStringLiteral("SWM201.h");
        f.systemHeader = QStringLiteral("system_SWM201.h");
        // v2.175 实锤：pdsc compile@header=SWM2X1.h 是**宏分派壳**
        // （#if CHIP_SWM201 → SWM201.h，#else #error），而 pdsc 无 define，
        // 生成的工程不带 CHIP_SWM201 → 所有寄存器/位宏缺失（真编译报
        // UART_BAUD_BAUD_Pos undeclared）。照 Air001 先例用 regDeviceHeader
        // 重定向到自足的 SWM201.h，一行解决，不动 define 注入机制。
        f.regDeviceHeader = QStringLiteral("SWM201.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("CSL/SWM2X1/CMSIS/DeviceSupport/"),
                             QStringLiteral("CSL/SWM2X1/SWM2X1_StdPeriph_Driver/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("SWM211"), Qt::CaseInsensitive)) {
        // v2.176：SWM211（REG-only，CM0，官方默认 60M PLL / 硬件上限 90M）。
        // 与 SWM201 **共用 CSL/SWM2X1/**——compile@header 同样是 SWM2X1.h 宏
        // 分派壳（pdsc 无 define），照 201 的 Air001 先例用 regDeviceHeader
        // 重定向到自足的 SWM211.h。门槛靠头名 SWM211.h 与器件名前缀双路判定
        // （不认 SWM2X1.h——那会把 201 也吞进来）。与 201 的关键差异：时钟是
        // 本家族首个 PLL 档（HRC 12M → PLL 60M，等 PLLLOCK）、Flash 适应走
        // ROM IAP（0x110004C1，非直写 0x4004A010）、UART0 func=3（201 是 2）。
        // SPL/LL/HAL 自动拒绝。
        f.key = QStringLiteral("swm211");
        f.deviceHeader = QStringLiteral("SWM211.h");
        f.systemHeader = QStringLiteral("system_SWM211.h");
        f.regDeviceHeader = QStringLiteral("SWM211.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("CSL/SWM2X1/CMSIS/DeviceSupport/"),
                             QStringLiteral("CSL/SWM2X1/SWM2X1_StdPeriph_Driver/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("SWM260"), Qt::CaseInsensitive)) {
        // v2.177：SWM260（REG-only，CM0，官方默认 48M HRC DBL / pdsc Dclock=64M）
        // ——M0 家族收官站。CSL 独立（CSL/SWM260/），设备头 SWM260.h **自足**
        // （非 SWM2X1.h 宏分派壳，无需 regDeviceHeader 重定向，显式声明无害）。
        // 与 201/211 的关键差异：时钟 48M HRC 档（无 PLL 发射）、UART0 引脚
        // **不在 PA0/PA1**（官方仅 PORTD PIN4=TX/PIN5=RX func=1、PORTC
        // PIN13/14 func=2，本档案选 PORTD func=1）、BAUD 无 FRAC 纯整数分频
        // + 波特率使能位 @13 必须写 1（同 190，异于 201/211 无此位）、
        // GPIOA..D 四口、启动向量槽 4..10/12..13 全 0（同 201/211 槽形）。
        // SPL/LL/HAL 自动拒绝。
        f.key = QStringLiteral("swm260");
        f.deviceHeader = QStringLiteral("SWM260.h");
        f.systemHeader = QStringLiteral("system_SWM260.h");
        f.regDeviceHeader = QStringLiteral("SWM260.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("CSL/SWM260/CMSIS/DeviceSupport/"),
                             QStringLiteral("CSL/SWM260/SWM260_StdPeriph_Driver/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("SWM320"), Qt::CaseInsensitive)) {
        // v2.178：SWM320（REG-only，**CM4 无 FPU soft-float**——首个 soft M4，
        // pdsc Dfpu=0；官方默认 120M PLL）。CSL 独立（CSL/SWM320/），设备头
        // SWM320.h 自足。与 M0 家族的关键差异：GPIO 是 **DATA 读写合一**（同
        // 181 风格，无 ODR）、PORT 复用是 FUNMUX 通用映射（PORT 单例 + SEL
        // 2bit/pin + MUX0/1 5bit/pin，UART0 无固定引脚约定 PA0=RX/PA1=TX）、
        // BAUDEN@13 必须写 1 + BAUD 无 FRAC 整数分频、Flash 适应走 ROM IAP
        // 四档（0x11000681，每档独立参数对）。启动向量系统段标准 CM4 布局，
        // 无需专档系统槽。SPL/LL/HAL 自动拒绝。
        f.key = QStringLiteral("swm320");
        f.deviceHeader = QStringLiteral("SWM320.h");
        f.systemHeader = QStringLiteral("system_SWM320.h");
        f.regDeviceHeader = QStringLiteral("SWM320.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("CSL/SWM320/CMSIS/DeviceSupport/"),
                             QStringLiteral("CSL/SWM320/SWM320_StdPeriph_Driver/")};
        return f;
    }
    if (deviceName.startsWith(QLatin1String("SWM341"), Qt::CaseInsensitive)) {
        // v2.179：SWM341（REG-only，**CM33+DSP+SP_FPU**——SWM32 家族首个带
        // FPU 站，pdsc Ddsp=DSP/Dfpu=SP_FPU；官方 up to 140M / Dclock=120M）。
        // CSL 独立（CSL/SWM341/），设备头 SWM341.h 自足（自身 include
        // core_cm33.h + system_SWM341.h + 尾部一堆 StdPeriph 头，均在两目录内）。
        // 寄存器混合代际：GPIO 有 ODR（同 190/201/211/260）、PORT FUNC0/1
        // 4bit 固定复用（UART0 PA12=RX/PA13=TX func=1）、UART BAUD+FRAC 双段
        // 无波特率使能位（同 201/211）、Flash ROM IAP 三参数五档（0x11000431）；
        // 时钟官方默认 XTAL 12M PLL，本档走 HRC 20M 同分频比得 120M（hseHz 留痕）。
        // 启动向量标准 CM33（无魔数专档）。SPL/LL/HAL 自动拒绝。
        f.key = QStringLiteral("swm341");
        f.deviceHeader = QStringLiteral("SWM341.h");
        f.systemHeader = QStringLiteral("system_SWM341.h");
        f.regDeviceHeader = QStringLiteral("SWM341.h");
        f.supportsSpl = false;
        f.extraHeaderDirs = {QStringLiteral("CSL/SWM341/CMSIS/DeviceSupport/"),
                             QStringLiteral("CSL/SWM341/SWM341_StdPeriph_Driver/")};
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
        // v2.186：pack 自带 GD 固件库（Device/Firmware/Peripherals/src 的
        // gd32e23x_*.c，rcu_periph_clock_enable/gpio_mode_set 宏式 API），SPL
        // 模板按 GD 风格渲染。LL/HAL 由 deviceSupportError 自动拒绝。
        f.supportsSpl = true;
        f.splFlavor = FamilyTraits::SplFlavor::Gd;
        f.splPrefix = QStringLiteral("gd32e23x_");
        f.splConfHeader = QStringLiteral("gd32e23x_conf.h");
        f.splRoot = QStringLiteral("Device/Firmware/Peripherals");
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
    if (deviceName.startsWith(QLatin1String("HC32F460"), Qt::CaseInsensitive)) {
        // v2.169：HC32F460 归自己（REG-only，M4F）。pack（HDSC 1.0.7）设备头自包含
        // —— HC32F460JETA.h 只 include <core_cm4.h>+<stdint.h>，无 GD 式"壳 + 全家桶"
        // → 无需 extraHeaderDirs。寄存器 API 是 HDSC 自有体系（M4_XXX 实例宏 +
        // stc_*_field_t 位段族），硬碰硬件的代码全在档案四件套里；GPIO 挂 HCLK 无
        // 时钟门控、外设时钟 FCG 位=0 供时钟。deviceHeader 按器件名逐字推（九个封装
        // 各自一个头，pdsc compile@header 逐器件指名）；LL/HAL 由 deviceSupportError
        // 拒绝（HDSC 固件库自有 API 体系，模板不兼容——GD 同款裁定）。
        f.key = QStringLiteral("hc32f460");
        const QString up = deviceName.toUpper();
        f.deviceHeader = up.endsWith(QLatin1String(".H")) ? up : up + QStringLiteral(".h");
        f.systemHeader = QStringLiteral("system_hc32f460.h");
        f.supportsSpl = false;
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
    s.displayName = Tr::tr("寄存器（REG）");
    s.sourceFiles = {QStringLiteral("main.c"), QStringLiteral("startup.c"),
                     QStringLiteral("system_clock.c"), QStringLiteral("syscalls.c")};
    s.extraHeaders = {QStringLiteral("stm32f10x.h"), QStringLiteral("core_cm3.h")};
    s.requiredAssets = {Tr::tr("设备头（pdsc 的 header 字段）"),
                        Tr::tr("CMSIS Core 头（core_cm3.h）")};
    s.implemented = true;
    return s;
}

TemplateSpec makeSpl(const FamilyTraits &f)
{
    TemplateSpec s = makeReg();
    s.kind = TemplateKind::Spl;
    s.id = QStringLiteral("spl");
    s.displayName = Tr::tr("标准外设库（SPL）");
    s.extraHeaders = {f.splConfHeader, QStringLiteral("StdPeriph_Driver/inc/*.h")};
    // 裁剪规则（§6.4.2 最小可编译集）：模板示例只用时钟/GPIO/USART 三对源 +
    // 生成的 conf 头。v2.186：路径与文件名按家族风格；v2.189 抽 splClockStem
    // 同源（collectSplAssets / renderer conf 共用）。
    const QString src = f.splRoot + QStringLiteral("/src/") + f.splPrefix;
    const QString inc = f.splRoot + QStringLiteral("/inc/") + f.splPrefix;
    const QString clkStem = ProjectRenderer::splClockStem(f);
    s.requiredAssets = {src + clkStem + QStringLiteral(".c"),
                        src + QStringLiteral("gpio.c"),
                        src + ProjectRenderer::splUartStem(f) + QStringLiteral(".c"),
                        inc + clkStem + QStringLiteral(".h"),
                        inc + QStringLiteral("gpio.h"),
                        inc + ProjectRenderer::splUartStem(f) + QStringLiteral(".h")};
    s.implemented = f.supportsSpl;
    if (!f.supportsSpl)
        // v2.186：拒绝文案收口为"pack 不带固件库源码"（HC32F460/SWM 系等）。
        s.implementedNote = Tr::tr("%1 系列暂不支持标准外设库（SPL）模板："
            "该 pack 不随库源码（.c），插件无法凭空渲染厂商库调用。"
            "请用寄存器（REG）模板；ST 线可选 LL 或 HAL 模板")
                .arg(f.key.toUpper());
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

// 家族 key → 代表性器件名（familyTraitsFor 认设备名不认 key）。唯一映射表：
// v2.109 起三处（peripheralCatalog/all/resolveCubeDirs）共用——此前逐字复制
// 三份 26 行 if/else，注释还停在「只有 f1/f4/f7/air001 四种」，加家族漏一处就是隐患。
FamilyTraits traitsForFamilyKey(const QString &familyKey)
{
    static const QHash<QString, QString> kProbe = {
        {QStringLiteral("f4"),      QStringLiteral("STM32F407VG")},
        {QStringLiteral("f7"),      QStringLiteral("STM32F746ZG")},
        {QStringLiteral("h7"),      QStringLiteral("STM32H743ZGTx")},
        {QStringLiteral("f0"),      QStringLiteral("STM32F030R8Tx")},
        {QStringLiteral("g0"),      QStringLiteral("STM32G071RBTx")},
        {QStringLiteral("c0"),      QStringLiteral("STM32C031C6Tx")},
        {QStringLiteral("l0"),      QStringLiteral("STM32L072CZTx")},
        {QStringLiteral("gd32e23"), QStringLiteral("GD32E230C8T6")},
        {QStringLiteral("gd32f1x0"), QStringLiteral("GD32F130C8")},
        {QStringLiteral("gd32f10x"), QStringLiteral("GD32F103C8")},
        {QStringLiteral("gd32f30x"), QStringLiteral("GD32F303CC")},
        {QStringLiteral("at32f403"), QStringLiteral("AT32F403RCT6")},
        {QStringLiteral("apm32e1"),  QStringLiteral("APM32E103VE")},
        {QStringLiteral("apm32f1"),  QStringLiteral("APM32F103C8")},
        {QStringLiteral("mm32f103"), QStringLiteral("MM32F103C8T")}, {QStringLiteral("air32f103"), QStringLiteral("AIR32F103CB")}, {QStringLiteral("hk32f103a"), QStringLiteral("HK32F103CBT6A")}, {QStringLiteral("ch32f103"), QStringLiteral("CH32F103C8")}, {QStringLiteral("ch32f203"), QStringLiteral("CH32F203C8")}, {QStringLiteral("py32f030"), QStringLiteral("PY32F030x8")}, {QStringLiteral("cw32f030"), QStringLiteral("CW32F030C8")}, {QStringLiteral("n32g430"), QStringLiteral("N32G430C8L7")}, {QStringLiteral("py32f003"), QStringLiteral("PY32F003x8")}, {QStringLiteral("py32f040"), QStringLiteral("PY32F040Cx8")},
        {QStringLiteral("swm181"),  QStringLiteral("SWM181xC")},
        {QStringLiteral("swm190"),  QStringLiteral("SWM190xB")},
        {QStringLiteral("swm201"),  QStringLiteral("SWM201x6")},
        {QStringLiteral("swm211"),  QStringLiteral("SWM211x8")},
        {QStringLiteral("swm260"),  QStringLiteral("SWM260xB")},
        {QStringLiteral("swm320"),  QStringLiteral("SWM320xC")},
        {QStringLiteral("swm341"),  QStringLiteral("SWM341xE")},
        {QStringLiteral("gd32f4"),  QStringLiteral("GD32F407ZG")},
        {QStringLiteral("hc32f460"), QStringLiteral("HC32F460JETA")},
        {QStringLiteral("l5"),      QStringLiteral("STM32L552ZETxQ")},
        {QStringLiteral("u5"),      QStringLiteral("STM32U575ZITxQ")},
        {QStringLiteral("h5"),      QStringLiteral("STM32H563ZITxQ")},
    };
    return familyTraitsFor(kProbe.value(familyKey, familyKey));
}

std::optional<PeripheralModule> TemplateCatalog::peripheralFor(const QString &key,
                                                               const QString &familyKey)
{
    // D17 旧约束「若生成挪进 worker 必须先加锁」在 v2.134 已触发（render 进
    // RegeneratePlanTask worker）。v2.135（F5-1）：QMutex 覆盖首次插入 + 查询全程，
    // 返回值拷贝而非缓存内部指针（别处 insert/rehash 不会让返回值失效）。
    // QString 隐式共享，按值返回只是浅拷贝，开销可忽略。
    static QMutex mutex;
    static QHash<QString, QVector<PeripheralModule>> cache;
    QMutexLocker locker(&mutex);
    auto it = cache.find(familyKey);
    if (it == cache.end())
        it = cache.insert(familyKey, peripheralCatalog(familyKey));
    for (const PeripheralModule &m : it.value()) {
        if (m.key == key)
            return m;
    }
    return std::nullopt;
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
    // 家族 key → traits（映射表在 traitsForFamilyKey，v2.109 起三处共用）
    const FamilyTraits f = traitsForFamilyKey(familyKey);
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
    // 家族 key → traits（映射表在 traitsForFamilyKey，v2.109 起三处共用）
    const FamilyTraits f = traitsForFamilyKey(familyKey);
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
    // v2.172：pack 的 compile@header 会写成 Windows 反斜杠（Synwit DFP 就是
    // CSL\SWM181\...\SWM181.h），而 zip 条目统一用正斜杠——直接比原串会把
    // 真实存在的头误判成缺失（MCU-E004）。归一化后比对，正斜杠 pack 不受影响。
    const QString headerPath = QString(dev.compileHeader).replace(QLatin1Char('\\'), QLatin1Char('/'));
    bool headerInPack = false;
    for (const QString &entry : packEntries) {
        if (entry.compare(dev.compileHeader, Qt::CaseInsensitive) == 0
            || entry.compare(headerPath, Qt::CaseInsensitive) == 0
            || (entry.startsWith(QLatin1String("Device/Include/"), Qt::CaseInsensitive)
                && QFileInfo(entry).fileName().compare(headerName, Qt::CaseInsensitive) == 0)) {
            headerInPack = true;
            break;
        }
    }
    if (!headerInPack)
        missing << (dev.compileHeader.isEmpty()
                        ? Tr::tr("pdsc 未给出设备头（header 字段为空）。所选 pack %1 %2 "
                                         "可能是纯 Flash 算法包（不带头文件），请改用带设备头的版本")
                              .arg(dev.packName, dev.packVersion)
                        : Tr::tr("pack 内找不到设备头：%1").arg(dev.compileHeader));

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
                missing << Tr::tr("pack 内找不到 %1（所选 pack %2 %3 可能不含标准外设库）")
                               .arg(asset, dev.packName, dev.packVersion);
        }
    }

    if (spec.kind == TemplateKind::Ll || spec.kind == TemplateKind::Hal) {
        // LL/HAL 资产来自 Cube 目录（不在 pack 里），按真实文件校验
        const CubeDirs cube = resolveCubeDirs(cubeDir, f.key);
        if (cube.halRoot.isEmpty())
            missing << Tr::tr("找不到 Cube HAL 驱动目录：需要 <Cube 目录>/%1"
                                      "（拆分仓库）或 <Cube 目录>/Drivers/STM32F%2xx_HAL_Driver（整包），"
                                      "当前 Cube 目录：%3")
                           .arg(f.halDriverRepo,
                                f.key.mid(1),
                                cubeDir.isEmpty() ? Tr::tr("（未配置）") : cubeDir);
        if (cube.deviceRoot.isEmpty())
            missing << Tr::tr("找不到 Cube %1 器件头目录：需要 <Cube 目录>/%2"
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
                missing << Tr::tr("Cube 资产缺失：%1（%2）").arg(rel, root);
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
        return Tr::tr("%1 模板需要匹配的内核档案；器件 %2 没有可用档案"
                              "（已注册：%3），生成也不会可运行。")
            .arg(spec.displayName, dev.name, Domain::CoreProfileCatalog::ids().join(QStringLiteral(", ")));
    }
    if (spec.kind == TemplateKind::Ll || spec.kind == TemplateKind::Hal) {
        // Cube 器件头按 define 分派（F1 密度位 / F4 整线），器件名推不出 define 就没法编
        if (cubeDeviceDefine(dev).isEmpty())
            return Tr::tr("器件 %1 推不出 Cube 器件 define（STM32F103xE / STM32F407xx 形态），"
                                  "LL/HAL 模板无法为它选器件头。").arg(dev.name);
    }
    return profile->evaluate(dev).error;
}

} // namespace McuPack::App
