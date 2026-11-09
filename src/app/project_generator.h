// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.2 / M1 / M24：工程生成器（REG 模板已落地）。
// 输入是“器件事实 + 模板 + 工具链路径”，输出是一个能 `cmake --preset debug` 直接编的工程。
//
// 分层：本模块属于 app（编排），只依赖 domain（事实与规则）与 infra（读 pack）。
// 不做任何 UI，也不认识具体型号 —— 型号差异全部来自 DeviceDescriptor 与 SVD。

#pragma once

#include "template_catalog.h"

#include <QString>
#include <QStringList>

namespace McuPack::App {

struct GenerationRequest
{
    QString packPath;      // .pack 文件
    QString deviceName;    // 器件名或订购型号（STM32F103ZE / STM32F103ZET6）
    TemplateKind kind = TemplateKind::Reg;
    QString outputDir;

    QString projectName;   // 空则用器件名小写
    QString gccDir;        // tools/sdk/gcc-12.3（写进 preset 的 MCU_GCC_DIR）
    QString toolchainFile; // 仓库的 cmake/arm-none-eabi.cmake（会拷进工程）
    QString cmsisIncludeDir; // tools/sdk/cmsis/Include

    QString cpu = QStringLiteral("cortex-m3"); // pdsc 没写 Pname 时的兜底
    quint32 stackSize = 0x400;
    quint32 heapSize = 0xC00;
    quint32 hseHz = 8000000;   // D24 默认 8 MHz
    bool force = false;        // 目标目录已有文件时是否覆盖

    // 示例代码的 LED 引脚（生成器不再写死 PA5；不同板子 LED 落在哪根脚是事实问题）
    QString ledPort = QStringLiteral("A"); // GPIOA..GPIOG，空 = 不生成 LED 点灯代码
    int ledPin = 5;                        // 0..15
    bool ledActiveLow = false;             // 板子上 LED 阳极接 3.3V 时为 true
};

struct GenerationResult
{
    bool ok = false;
    QString message;
    QStringList files;
    QStringList warnings;
    QString device;
    QString projectName;
    QString coreHeader;
    int interruptCount = 0;
};

class ProjectGenerator
{
public:
    static GenerationResult generate(const GenerationRequest &req);
};

} // namespace McuPack::App
