// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦ 第 4 项：mcupack/mcu_project.json 里可选的 layout 段。
//
// 裁定：**不升顶层 schema**。McuProject::parse 是硬门槛，写 "mcupack/2" 会让
// 当前所有读取端（Run 页、调整分区、OTA 槽、已部署的 IDE 插件）整体失效。
// 改成新增一个可选段，带自己的子版本 layout.schema；老读取端天然忽略未知段，
// 新读取端严格校验，零回归。布局的权威事实仍是生成物 src/partitions.c
// （编译期常量表），这里的 layout 段是「便于回显/校验」的镜像，不参与编译。
//
// 本文件全是纯函数：不碰 IO、不碰器件描述，可离线断言。

#pragma once

#include "partitions.h"

#include <QJsonObject>
#include <QString>
#include <QVector>

namespace McuPack::App {

inline const QString &layoutSchemaId()
{
    static const QString id = QStringLiteral("mcupack-layout/1");
    return id;
}

struct ProjectLayoutRecord
{
    bool present = false;      // 老工程没有这一段 → false，不算错误
    QString schema;
    QString activeImage;
    bool multiTarget = false;
    QVector<Domain::MemoryPartition> partitions;
};

struct LayoutRecordResult
{
    ProjectLayoutRecord record;
    bool ok = true;
    QString error;             // 人话：段存在但形状不对时说明具体哪一项
};

// 写入端唯一来源：结构升级拼 mcu_project.json 时调它，字段名不会再抄第二份。
QJsonObject layoutSectionToJson(const Domain::PartitionLayout &layout, bool multiTarget);

// 读取端：root 是 mcu_project.json 的顶层对象。缺段 → present=false / ok=true。
// 段存在但 schema 不认识、字段缺失或数值非法 → ok=false，避免把不认识的结构
// 当成真布局继续用。
LayoutRecordResult readLayoutSection(const QJsonObject &root);

// 编排层用它做「待写入 JSON 的布局 == 实际要落盘的布局」闭环校验。
// 顺序、名字、类型、start/size、activeImage、multiTarget 逐项比对，不一致报人话。
bool layoutRecordMatches(const ProjectLayoutRecord &record,
                         const Domain::PartitionLayout &layout, bool multiTarget,
                         QString *error = nullptr);

} // namespace McuPack::App
