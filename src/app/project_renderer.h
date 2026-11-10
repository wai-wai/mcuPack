// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 生成器拆分的"渲染"半边（v2.31）。
//
// `ProjectGenerator` 原来 1001 行里，约 680 行是"给定事实 → 产出某个文件的文本"，
// 真正的编排只有 280 行。两者混在一个文件里的直接后果是：
//   * 想知道"生成一份工程到底按什么顺序做"，得先翻过 100 行的 startup 汇编字符串；
//   * 想给某个文件的内容加断言（比如 preset 里 MCU_USE_NANO 的取值），只能端到端生成一次再看。
// 这里把纯渲染函数拿出来：**不写盘、不抛异常、输入输出全是值**，所以可以直接对着
// 它们写断言，而不用起一次完整生成。

#pragma once

#include "project_generator.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App::ProjectRenderer {

// 生成文本一律 CRLF（工程会进 Windows 上的版本控制）
QString crlf();

QString toSlash(QString p);

// 内核名 → CMSIS Core 头文件名（cortex-m3 → core_cm3.h）
QString coreHeaderFor(const QString &cpu);

// 启动文件：向量表来自 SVD，系统异常 16 项固定
QString startupSources(const QVector<QString> &vectors, const QString &device);

// 合成 system_stm32f10x.h（M63）：器件头会无条件 include 它，部分 pack 里没有
QString systemHeaderSource(const QString &deviceHeader);

QString systemClockSource(const QString &deviceHeader, quint32 hseHz);

QString syscallsSource(const QString &deviceHeader, const QString &uartName, QStringList *warnings);

QString mainSource(const QString &deviceHeader, const QString &device, const GenerationRequest &req);

QString cmakeListsSource(const QString &projectName, const QStringList &defines);

QString presetsSource(const QString &projectName, const GenerationRequest &req,
                      const QString &cpu, bool useNano, bool useNosys);

QString readmeSource(const QString &projectName, const QString &device, const QString &pack,
                     int interruptCount);

} // namespace McuPack::App::ProjectRenderer
