// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 生成器拆分的"渲染"半边（v2.31），M58 后只剩**通用骨架**。
//
// `ProjectGenerator` 原来 1001 行里，约 680 行是"给定事实 → 产出某个文件的文本"，
// 真正的编排只有 280 行。两者混在一个文件里的直接后果是：
//   * 想知道"生成一份工程到底按什么顺序做"，得先翻过 100 行的 startup 汇编字符串；
//   * 想给某个文件的内容加断言（比如 preset 里 MCU_USE_NANO 的取值），只能端到端生成一次再看。
// 这里把纯渲染函数拿出来：**不写盘、不抛异常、输入输出全是值**，所以可以直接对着
// 它们写断言，而不用起一次完整生成。
//
// M58：系列特定的硬件知识（F1 时钟树、GPIO CRL/CRH、USART 方案）已搬进 domain 的
// ICoreProfile。本层只组装通用骨架（newlib 桩、main 框架、向量表、CMake/preset），
// 硬件片段问档案要 —— 加一颗 F4 不需要改这里。

#pragma once

#include "project_generator.h"

#include "core_profile.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App::ProjectRenderer {

// 生成文本一律 CRLF（工程会进 Windows 上的版本控制）
QString crlf();

QString toSlash(QString p);

// 外部字符串（器件名、工程名等）进 C 字符串字面量前的转义（审核问题 10）
QString cStringLiteral(const QString &raw);

// 同上，写进 CMakePresets.json 的值用 JSON 转义
QString jsonEscape(const QString &raw);

// 启动文件：向量表按 IRQn 序对齐设备头（SVD 只是兜底），系统异常 16 项固定
QString startupSources(const QVector<QString> &vectors, const QString &device);

// syscalls.c：newlib 通用骨架 + 档案给出的串口硬件代码块（mcupack_uart_baud / _write）
QString syscallsSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                       const QString &uartName, QStringList *warnings);

// main.c：通用框架（printf / 延时 / 循环）+ 档案给出的 GPIO 点灯片段
QString mainSource(const Domain::ICoreProfile &profile, const QString &deviceHeader,
                   const QString &device, const GenerationRequest &req);

// 分区布局头（src/partitions.h）：MCUPACK_REGION_<NAME>_BASE/SIZE 与启动镜像宏，
// 地址与 ld/<工程>.ld 的 MEMORY 区一一对应。布局为空时调用方不应生成该文件。
QString partitionsHeader(const Domain::PartitionLayout &layout);

QString cmakeListsSource(const QString &projectName, const QStringList &defines);

// preset 的内核开关（-mcpu/-mfpu/-mfloat-abi/-mthumb）来自档案的 ProcessorProfile，
// 不再写死 cortex-m3（M58 / D27）。
QString presetsSource(const QString &projectName, const GenerationRequest &req,
                      const QString &cpu, const Domain::ProcessorProfile &proc,
                      bool useNano, bool useNosys);

QString readmeSource(const QString &projectName, const QString &device, const QString &pack,
                     int interruptCount);

} // namespace McuPack::App::ProjectRenderer