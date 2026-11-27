// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.127（M4-3）：板级预设 —— 内置常见开发板的 LED / printf 串口 / HSE 参数，
// 减少自由输入错误（规划 M4 第 3 条：只做"预设"不做全功能 pinout）。
// 范式对齐 template_catalog_peripherals：纯数据 + static 访问 + familyKey 过滤，
// UI（P3 板级预设下拉）与 CLI（--board）都是它的消费者；预设只是"填表器"，
// 用户选中后仍可手改任何字段。

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::App {

struct BoardPreset
{
    QString key;             // 稳定标识（CLI --board / UI userData），不进 tr()
    QString displayName;     // 人话（UI 显示 / CLI help），构造时用英文+型号，不进 tr()
    QStringList familyKeys;  // 适用家族（template_catalog familyKey 全集的子集）
    QString ledPort;         // "A".."G"；空 = 不点灯（LED 行整体为预设的"没有"）
    int ledPin = -1;         // ledPort 为空时无意义
    bool ledActiveLow = false;
    QString printfUart;      // "USART1"/"USART2"/"USART3"/"-"（与 P3 下拉 userData 同域）
    quint32 hseHz = 0;       // 外部晶振频率（Hz）
};

// 全量预设（构造一次的静态表；顺序即 UI 展示顺序）
const QVector<BoardPreset> &allBoardPresets();

// 精确按 key 查（CLI --board）；查不到返回 nullptr
const BoardPreset *boardPresetFor(const QString &key);

// 按器件家族过滤（UI：选完器件后重建预设下拉）；无命中返回空表
QVector<const BoardPreset *> boardPresetsForFamily(const QString &familyKey);

} // namespace McuPack::App
