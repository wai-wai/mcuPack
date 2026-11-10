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

class TemplateCatalog
{
public:
    static QVector<TemplateSpec> all();
    static bool find(TemplateKind kind, TemplateSpec *out);
    static bool findById(const QString &id, TemplateSpec *out);
    static QString id(TemplateKind kind);

    // 对指定器件，检查该模板的必需资产是否齐全（此处只校验“pack 内是否可见”）
    static QStringList missingAssets(const TemplateSpec &spec, const Domain::DeviceDescriptor &dev,
                                     const QStringList &packEntries);

    // 模板的寄存器级实现面向特定系列（REG 目前是 STM32F1）：器件不匹配时
    // 返回给人看的原因，匹配返回空。“能解析这个器件”不等于“能生成可运行的
    // 工程”，这道门槛在生成前挡住（审核问题 6）。
    static QString deviceSupportError(const TemplateSpec &spec,
                                      const Domain::DeviceDescriptor &dev);
};

} // namespace McuPack::App
