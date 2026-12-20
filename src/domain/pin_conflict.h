// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.5 / D2：引脚冲突检测纯函数（图形配置的地基数据规则）。
//
// 现状：引脚事实分散在三处且写法不统一——
//   * GenerationRequest.ledPort("A") + ledPin(5)、printfUart 方案名
//   * UartPlan.port("GPIOA") + txPin/rxPin + af
//   * BoardPreset.ledPort/printfUart
// 本文件定义统一的"引脚分配"描述结构与冲突判定规则，domain 层纯函数，
// 不碰 IO/IDE；生成器/图形 UI 的接线属 T4.7（B 类，另立专项）。
//
// 纪律：
//   * 端口写法归一（GPIOA / A / a → A）——现有数据的真实不一致点，独立成函数；
//   * 冲突判定确定性：按 (port,pin) 分组，组内两两比较，顺序稳定；
//   * 幂等（同功能同 AF 重复列出）不报冲突；无效引脚直接忽略。

#pragma once

#include <QString>
#include <QVector>

namespace McuPack::Domain {

// 一根引脚的分配声明。af=0 表示普通 GPIO（无复用功能）。
struct PinAssignment
{
    QString port;       // "A".."G" 或 "GPIOA"/"gpioa"（detect 内部归一化）
    int pin = -1;       // 0..15
    QString function;   // 功能标识："LED" / "USART1_TX" / "SPI1_SCK"…
    unsigned af = 0;    // 复用编号；0 = 普通 GPIO
};

enum class PinConflictKind
{
    DuplicatePin,  // 同一 (port,pin) 多个功能占用，AF 相同（含都为 0）
    AfCollision,   // 同一 (port,pin) AF 值不同（复用功能打架 / GPIO 与 AF 抢占）
};

// 一条冲突：location 由 pinLabel 生成（如 "PA9"）。
struct PinConflict
{
    PinConflictKind kind = PinConflictKind::DuplicatePin;
    QString port;            // 归一化后的端口字母
    int pin = -1;
    QString location;        // "PA9"
    QString firstFunction;
    unsigned firstAf = 0;
    QString secondFunction;
    unsigned secondAf = 0;
};

// 端口归一化："GPIOA" / "gpioa" / "A" / " a " → "A"；非单字母返回空串。
QString normalizePort(const QString &port);

// 引脚标签：("A",5) → "PA5"；无效输入返回空串。
QString pinLabel(const QString &port, int pin);

// 检测冲突（纯函数，稳定顺序；无效引脚忽略，幂等重复不报）。
QVector<PinConflict> detectPinConflicts(const QVector<PinAssignment> &assignments);

// 人话描述（供 UI/日志/CLI 显示）：含位置、两端功能与 AF、冲突类型。
QString describeConflict(const PinConflict &c);

} // namespace McuPack::Domain
