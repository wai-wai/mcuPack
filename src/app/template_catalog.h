// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.6.2 / 附录 F.1：四套模板的“数据描述”。
// 模板本身是文件集合 + 资产来源 + 能力要求，**不含任何型号判断**：
// 加一套模板 = 往这里加一条描述，生成器代码不动。

#pragma once

#include "devicedescriptor.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace McuPack::App {

enum class TemplateKind
{
    Reg,  // 寄存器直写
    Spl,  // 标准外设库
    Ll,   // Cube LL
    Hal   // Cube HAL
};

// CubeF1 资产目录解析结果（D15/D23）：ST 有整包与拆分仓库两种落地形态，
// 解析规则见 template_catalog.cpp。halRoot 含 Inc/stm32f1xx_hal.h，
// deviceRoot 含 Include/stm32f1xx.h；任一为空 = 该形态没找到。
struct CubeDirs
{
    QString halRoot;
    QString deviceRoot;
};

// M66 家族特征：从器件名推出的系列级「名字与路径」参数，模板工厂 / 外设目录 /
// 生成器 / 渲染共用。只放纯数据；碰硬件的代码归内核档案（ICoreProfile），
// 资产存在性兜底归 missingAssets —— 加家族 = 表里加一行。
struct FamilyTraits
{
    QString key;               // f1 / f4
    QString halPrefix;         // stm32f1xx_ / stm32f4xx_
    QString deviceHeader;      // stm32f1xx.h / stm32f4xx.h
    QString systemHeader;      // system_stm32f1xx.h / system_stm32f4xx.h
    QString halDriverRepo;     // stm32f1xx-hal-driver / stm32f4xx-hal-driver
    QString deviceRepo;        // cmsis-device-f1 / cmsis-device-f4
    bool supportsSpl = false;  // pack 里带固件库源码的家族（F1/APM32E1/GD32E23/GD32F1x0/AIR001）
    // SPL 专用（supportsSpl=false 时为空）：pack 内前缀与 conf 头名
    QString splPrefix;         // stm32f10x_ / 空
    QString splConfHeader;     // stm32f10x_conf.h / 空
    // v2.186：SPL 库根目录（pack 内路径，其下有 src/ 与 inc/）与 API 风格。
    // ST 式（F1/AIR：RCC_APB2PeriphClockCmd/GPIO_Init）、Geehy 式（APM32E1：
    // RCM_EnableAPB2PeriphClock/GPIO_Config）、GD 式（GD32E23x/F1x0 固件库：
    // rcu_periph_clock_enable/gpio_mode_set）——渲染器与资产收集按风格分支。
    enum class SplFlavor
    {
        St,
        Geehy,
        Gd,       // 新 GD API：gpio_mode_set / usart_*（E23x/F1x0/F4xx）
        GdLegacy, // 旧 GD API：gpio_init / usart_*（F10x/F30x，DFP 自带固件库）
        At,       // AT32 自有 API：crm_*(confirm_state) / gpio_init 结构体 / usart_init 四参
        Whxy,     // v2.196：武汉芯源 CW32 固件库：RCC_AHBPeriphClk_Enable / GPIO_Init / USART_Init(UARTx)
        Nsing     // v2.196：国民技术 N32G430 SPL：RCC_AHB_Peripheral_Clock_Enable / GPIO_Peripheral_Initialize / USART_Initializes
    };
    SplFlavor splFlavor = SplFlavor::St;
    // v2.189：pack 自带 system 头与生成代码命名冲突时置 true（AT32 官方头
    // #define SystemCoreClock system_core_clock → extern uint32_t 展开类型冲突）
    // ——pack 原版 system 头跳过拷贝，统一走档案 systemHeaderSource 合成版。
    bool overridesPackSystemHeader = false;
    QString splRoot = QStringLiteral("Device/StdPeriph_Driver");
    // HAL GPIO_InitTypeDef 是否带 Alternate 字段（F4 起 AF 矩阵，串口引脚要给 AF 号）
    bool gpioHasAlternate = false;
    // REG 设备头重定向（v2.74）：pdsc compile@header 是分发头却 include 了 pack 里
    // 不存在的部件时（Air001：air001xx.h → air001xx_hal.h 不随 DFP 发布），REG 的
    // main include / 向量抽取 / 拷贝匹配统一改用真正的 CMSIS 设备头。
    // 空 = 不重定向，用 pdsc 原名（F1/F2/F4 pack 的头自足）。
    QString regDeviceHeader;
    // REG 额外头目录（v2.79）：pdsc compile@header 的正身 include 了 Device/Include
    // 之外的部件时（GD32E23x：gd32e23x.h → gd32e23x_libopt.h 在 Device/Template，
    // 且 libopt 又 include Device/Firmware/Peripherals/inc 的 19 个外设头），拷贝
    // 循环按这些 pack 内目录前缀把 .h 一并补拷进 include/。
    // 空 = 只走既有 Device/Include / compileHeader 匹配路径（F1/F2/F4/F0/G0/…）。
    QStringList extraHeaderDirs;
};

// 器件名 → 家族特征。认不出的名字回退 F1（真正的系列门槛在内核档案，
// 这里只为能推出路径的名字服务）。
FamilyTraits familyTraitsFor(const QString &deviceName);

// 家族 key → 代表器件名，再走 familyTraitsFor（v2.109 起三处共用唯一映射表：
// peripheralCatalog / all / resolveCubeDirs）。v2.111 外设目录拆到独立 TU 后
// 也要用它，故从匿名 namespace 提升到这里共享——加家族只改表里一行。
FamilyTraits traitsForFamilyKey(const QString &familyKey);

struct TemplateSpec
{
    TemplateKind kind = TemplateKind::Reg;
    QString id;                 // reg / spl / ll / hal
    QString displayName;        // 寄存器 / 标准库 / LL / HAL
    QStringList sourceFiles;    // 生成器要产出的 .c
    QStringList extraHeaders;   // 从 pack / Cube 取的附加头
    QStringList requiredAssets; // 缺了就生成不了的东西（给用户看的“还缺什么”）
    bool implemented = false;   // 本期是否已实现（false 时生成器明确拒绝，而不是产出半成品）
    QString implementedNote;    // 未实现的原因/计划
};

// v2.46-B 外设目录：一个逻辑外设 = 一行。key 是稳定标识（向导勾选、
// GenerationRequest.selectedPeripherals、生成器、测试共用）。
// 字段为空 = 该模板没有这个外设的可选导入（UI 隐藏勾选框；生成器忽略）。
// 基础集（rcc/gpio/usart + ll utils + hal dma/cortex/flash/uart）不在目录里——
// 它们无条件拷贝，目录只管「多勾的」。
struct PeripheralModule
{
    QString key;
    QString displayName;
    // SPL：Keil pack 内相对路径（Device/StdPeriph_Driver/…）
    QString splSource;
    QString splHeader;
    QStringList splExtraSources; // 随行源（用中断的模块带 misc 的 NVIC_Init）
    // LL/HAL：Cube hal-driver 仓库内相对路径（Src/xxx.c）。
    // Inc 全头随基础集拷进 include/vendor，这里只管 .c。
    QString llSource;
    QString halSource;
    QStringList halExtraSources; // HAL 硬依赖随行（rtc→pwr；adc/dac/tim 的 _ex）
    QString halConfMacro;        // HAL_*_MODULE_ENABLED（写回裁剪后的 conf）
};

class TemplateCatalog
{
public:
    // familyKey 缺省 f1：UI 只列模板名（家族中立）；生成路径的调用方
    // （生成器/missingAssets）传器件推出的家族 key。
    static QVector<TemplateSpec> all(const QString &familyKey = QStringLiteral("f1"));
    static bool find(TemplateKind kind, TemplateSpec *out,
                     const QString &familyKey = QStringLiteral("f1"));
    static bool findById(const QString &id, TemplateSpec *out,
                         const QString &familyKey = QStringLiteral("f1"));
    static QString id(TemplateKind kind);

    // 外设目录（按家族给路径；LL/HAL 的可用性矩阵 F1/F4 一致，SPL 只有 F1 有）。
    // 基础集（rcc/gpio/usart + ll utils + hal dma/cortex/flash/uart）不在目录里——
    // 它们无条件拷贝，目录只管「多勾的」。
    static QVector<PeripheralModule> peripheralCatalog(
        const QString &familyKey = QStringLiteral("f1"));

    // 按 key 找目录项；找不到返回 nullopt。
    // v2.135（F5-1）：返回值拷贝（QString 隐式共享，浅拷贝廉价），不再返回静态缓存
    // 内部指针——v2.134 起 render 在 worker 线程跑，主线程向导并发调用时指针所指
    // 缓存条目可能 rehash 失效。调用方用 optional 的 operator-> / operator bool。
    static std::optional<PeripheralModule> peripheralFor(
        const QString &key, const QString &familyKey = QStringLiteral("f1"));

    // 对指定器件，检查该模板的必需资产是否齐全：
    //   REG/SPL 的资产在 pack 内（按 packEntries 校验）；
    //   LL/HAL 的资产在 STM32Cube 目录（按 cubeDir 校验，空视为缺失）。
    static QStringList missingAssets(const TemplateSpec &spec, const Domain::DeviceDescriptor &dev,
                                     const QStringList &packEntries,
                                     const QString &cubeDir = QString());

    // cubeDir → HAL 驱动 / 器件头目录（按家族解析仓库名与标记文件）。
    // missingAssets 与生成器共用同一套解析，避免"门槛放行、生成找不到"的两套口径。
    static CubeDirs resolveCubeDirs(const QString &cubeDir,
                                    const QString &familyKey = QStringLiteral("f1"));

    // LL/HAL 走 Cube 器件头（stm32f1xx.h 按 STM32F103xE 这类 define 分派），
    // 与 pdsc 的 STM32F10X_HD（老式分派）并存。define 从器件名的密度位推出：
    // STM32F103Z[ET]6 → STM32F103xE。推不出返回空（生成器据此拒绝）。
    static QString cubeDeviceDefine(const Domain::DeviceDescriptor &dev);

    // 模板的寄存器级实现面向特定系列（REG 目前是 STM32F1）：器件不匹配时
    // 返回给人看的原因，匹配返回空。“能解析这个器件”不等于“能生成可运行的
    // 工程”，这道门槛在生成前挡住（审核问题 6）。
    static QString deviceSupportError(const TemplateSpec &spec,
                                      const Domain::DeviceDescriptor &dev);
};

} // namespace McuPack::App
