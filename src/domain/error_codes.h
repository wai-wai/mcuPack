// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M28（2026-11-20）：统一错误码与诊断 ID（首期 5 条核心高频码）。
//
// 背景：错误提示字符串散落在 ide/app/infra 多处（Tr::tr 字面量），用户截图
// 报障时没有可引用的 ID，诊断包/文档/UI 三处口径各说各话。本模块把「ID →
// 原因 → 修复动作」做成 domain 层唯一数据源：UI 提示、诊断包导出、文档
// 码表全部从这里取，后续新增错误提示按本表登记 ID。
//
// 放 domain 层的理由（与 numeric_decode/vendor_text_codec 同先例）：纯数据 +
// 纯函数，无 QObject、不碰 QSettings/网络/zip，test_domain 可离线直测真值
// 表；infra（诊断包）与 ide（UI）都只依赖 domain，不反向。
//
// 命名口径：MCU-E0xx，E 段按场景分组（首期只铺高频 5 条，后续按段扩展）：
//   E001-E009 调试探针  E010-E019 工具链  E020-E029 生成器
//   E030-E039 调试服务器  E040-E049 串口

#pragma once

#include <QString>
#include <QVector>

namespace McuPack::Domain {

struct ErrorEntry
{
    QString id;         // "MCU-E001"
    QString cause;      // 一句话原因（与 UI 提示同源）
    QString fix;        // 修复动作
    QString scene;      // 场景段（探针/工具链/生成器/…），文档分组用
};

// 码表：首期 5 条核心高频码。顺序即文档展示顺序；查表线性扫（表小无所谓）。
inline QVector<ErrorEntry> allErrorEntries()
{
    QVector<ErrorEntry> t;
    t.append({QStringLiteral("MCU-E001"),
              QStringLiteral("调试探针不可用（未连接、被占用或类型不被支持）"),
              QStringLiteral("检查 ST-Link/J-Link USB 连接与指示灯，关闭 OpenOCD/pyOCD 等占用进程，确认探针类型选择正确后重试"),
              QStringLiteral("调试探针")});
    t.append({QStringLiteral("MCU-E002"),
              QStringLiteral("arm-none-eabi-gcc 工具链未找到"),
              QStringLiteral("在「MCU 工具中心」安装或指定 GCC 12.3 路径，确认 bin 目录下有 arm-none-eabi-gcc"),
              QStringLiteral("工具链")});
    t.append({QStringLiteral("MCU-E003"),
              QStringLiteral("设备支持包（pack）损坏或缺少 pdsc 描述文件"),
              QStringLiteral("重新下载 pack（见资产下载清单），或在 pack 商店点「重新拉取」"),
              QStringLiteral("设备支持包")});
    t.append({QStringLiteral("MCU-E004"),
              QStringLiteral("生成工程所需资产不齐（pack/模板/工具链缺一项）"),
              QStringLiteral("按生成器报错列出的缺失项补齐后再生成；离线环境先跑「自检」确认三项都在"),
              QStringLiteral("生成器")});
    t.append({QStringLiteral("MCU-E005"),
              QStringLiteral("请求的主频超过该内核档案的可生成上限"),
              QStringLiteral("把 HSE/主频降到档案支持的档位（各档案上限见能力矩阵），或换更高性能家族"),
              QStringLiteral("生成器")});
    return t;
}

// 按 ID 查表；未登记的 ID 返回 nullptr（调用方自行回落到原提示）。
inline const ErrorEntry *errorById(const QString &id)
{
    static const QVector<ErrorEntry> table = allErrorEntries();
    for (const ErrorEntry &e : table) {
        if (e.id == id)
            return &e;
    }
    return nullptr;
}

// 统一拼装口径：「[MCU-E001] 原因 —— 修复动作」。detail 可选，追加在原因后
// （如探针序列号、缺失的资产名）；不传则只出「[ID] 原因 → 修复」一行。
// 未知 ID 返回空串——调用方必须先 errorById 命中再拼，避免编造码表外的 ID。
inline QString formatError(const QString &id, const QString &detail = QString())
{
    const ErrorEntry *e = errorById(id);
    if (!e)
        return QString();
    QString text = QStringLiteral("[%1] %2").arg(e->id, e->cause);
    if (!detail.trimmed().isEmpty())
        text += QStringLiteral("（%1）").arg(detail.trimmed());
    text += QStringLiteral(" → ") + e->fix;
    return text;
}

// 报错现场前缀化用：给已有的人话报错文本挂码（v2.87 第二步）。rich 文本
// （多行、带动态上下文）不适合被 formatError 整体替换，只需在头部挂上
// 「[MCU-E00x] 」即可让报障可引用；未登记 ID 返空串（不编造前缀）。
// 口径：formatError 适合一行式新提示，errorTag 适合给既有富文本挂码。
inline QString errorTag(const QString &id)
{
    return errorById(id) ? QStringLiteral("[%1] ").arg(id) : QString();
}

// 码表全文（诊断包 diagnostics/error_codes.txt 与规划文档码表共用同一来源，
// 保证三处口径一致；顺序 = allErrorEntries 顺序，逐行可断言）。
inline QString errorCodesDocument()
{
    QString doc = QStringLiteral(
        "mcuPlugin 统一错误码表（M28，MCU-E0xx）\n"
        "ID | 场景 | 原因 | 修复动作\n");
    const QVector<ErrorEntry> table = allErrorEntries();
    for (const ErrorEntry &e : table)
        doc += QStringLiteral("%1 | %2 | %3 | %4\n").arg(e.id, e.scene, e.cause, e.fix);
    return doc;
}

} // namespace McuPack::Domain
