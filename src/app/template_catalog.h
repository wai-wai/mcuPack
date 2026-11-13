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
    static QVector<TemplateSpec> all();
    static bool find(TemplateKind kind, TemplateSpec *out);
    static bool findById(const QString &id, TemplateSpec *out);
    static QString id(TemplateKind kind);

    // 外设目录（F1 集合；跨系列后改成按系列档案给，本表只做注册样板）
    static QVector<PeripheralModule> peripheralCatalog();

    // 按 key 找目录项；找不到返回 nullptr
    static const PeripheralModule *peripheralFor(const QString &key);

    // 对指定器件，检查该模板的必需资产是否齐全：
    //   REG/SPL 的资产在 pack 内（按 packEntries 校验）；
    //   LL/HAL 的资产在 STM32Cube 目录（按 cubeDir 校验，空视为缺失）。
    static QStringList missingAssets(const TemplateSpec &spec, const Domain::DeviceDescriptor &dev,
                                     const QStringList &packEntries,
                                     const QString &cubeDir = QString());

    // cubeDir → HAL 驱动 / F1 器件头目录。missingAssets 与生成器共用同一套解析，
    // 避免"门槛放行、生成找不到"的两套口径。
    static CubeDirs resolveCubeDirs(const QString &cubeDir);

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
