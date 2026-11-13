// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SVD 只读解析（浮动外设面板用）：把 pack SVD 解析成 外设 → 寄存器（绝对地址 + 位域），
// derivedFrom 外设整表继承父外设寄存器并换用自己的基址（与 QtC 内置解析器同口径）。
// 只解析 QtC 同款子集（name/description/baseAddress/size/access/registers/register/
// addressOffset/fields/field/bitOffset/bitWidth），其余元素跳过。

#pragma once

#include <QList>
#include <QString>

namespace McuPack::App {

struct SvdField
{
    QString name;
    int bitOffset = 0;  // 低位起
    int bitWidth = 1;   // 位宽
};

struct SvdRegister
{
    QString name;
    quint64 address = 0;    // 绝对地址（外设基址 + 偏移）
    int size = 32;          // 位
    QString access;         // "RO"/"WO"/"RW"，SVD 未给则空
    QList<SvdField> fields; // 位域（按 SVD 顺序）
};

struct SvdPeripheral
{
    QString name;
    QString description;
    quint64 baseAddress = 0;
    QList<SvdRegister> registers;
};

// 解析失败（打不开/没有寄存器）返回空列表并给 *error
QList<SvdPeripheral> parseSvdPeripherals(const QString &srcSvd, QString *error = nullptr);

} // namespace McuPack::App
