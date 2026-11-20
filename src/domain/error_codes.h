// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M28（2026-11-20）：统一错误码与诊断 ID。
//   首期 v2.86/87：5 条核心高频码挂进报错现场；
//   二期 v2.88：按段扩 9 条（环境自检/调试服务器/串口）；
//   三期 v2.90：扩 4 条（下载与资产获取段），tool_center/pack_store 现场挂码；
//   四期 v2.91：扩 4 条（烧写与 Flash 段），mcupack_debug CLI 现场挂码。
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
//   E030-E039 调试服务器  E040-E049 串口  E050-E059 下载与资产获取
//   E060-E069 烧写与 Flash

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

// 码表：22 条（v2.91 四期）。顺序即文档展示顺序；查表线性扫（表小无所谓）。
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
    // ---- v2.88 二期扩段：E010-E019 工具链/环境自检细节 ----
    t.append({QStringLiteral("MCU-E010"),
              QStringLiteral("工具根目录不存在"),
              QStringLiteral("在设置里指定 McuPack/paths/toolsRoot 或设置 MCUPACK_TOOLS_ROOT 环境变量，指向含 pack/gcc/cmsis 的根目录"),
              QStringLiteral("工具链")});
    t.append({QStringLiteral("MCU-E011"),
              QStringLiteral("pack 根目录不可用（未配置任何根目录，或目录不存在）"),
              QStringLiteral("在设置里把 pack 存放目录加入 pack 根目录列表（可多个），确认目录真实存在后重新自检"),
              QStringLiteral("设备支持包")});
    // ---- v2.88 二期扩段：E030-E039 调试服务器 ----
    t.append({QStringLiteral("MCU-E030"),
              QStringLiteral("调试服务器可执行文件未找到（openocd / pyocd-gdbserver / JLinkGDBServerCL）"),
              QStringLiteral("安装对应调试服务器并加入 PATH，或在调试设置里指定其完整路径"),
              QStringLiteral("调试服务器")});
    t.append({QStringLiteral("MCU-E031"),
              QStringLiteral("探针类型或器件家族没有对应的调试服务器配置映射"),
              QStringLiteral("确认探针类型选择（cmsis-dap / stlink / jlink）；OpenOCD 需器件家族在 target cfg 映射内，缺失时可自定义配置文件"),
              QStringLiteral("调试服务器")});
    t.append({QStringLiteral("MCU-E032"),
              QStringLiteral("GDB 端口被占用且自定义命令行里无法自动顺延"),
              QStringLiteral("换一个空闲端口（调试设置里的 GDB 端口）后重试，或清掉占用端口的进程"),
              QStringLiteral("调试服务器")});
    t.append({QStringLiteral("MCU-E033"),
              QStringLiteral("调试服务器未能就绪（启动失败、异常退出或超时未报 listening）"),
              QStringLiteral("看调试日志面板的最后几行定位原因：可执行文件路径错误、DLL 缺失或探针被占用都会导致此错"),
              QStringLiteral("调试服务器")});
    // ---- v2.88 二期扩段：E040-E049 串口 ----
    t.append({QStringLiteral("MCU-E040"),
              QStringLiteral("串口打开失败（权限被拒、被其他程序占用或已被本插件打开）"),
              QStringLiteral("关闭占用该串口的串口监视器/上位机，确认本插件串口面板没有残留连接后重试"),
              QStringLiteral("串口")});
    t.append({QStringLiteral("MCU-E041"),
              QStringLiteral("串口设备不存在或已拔出"),
              QStringLiteral("确认 USB 转串口线仍插着、设备管理器里 COM 口还在，重新插拔后再连接"),
              QStringLiteral("串口")});
    t.append({QStringLiteral("MCU-E042"),
              QStringLiteral("串口操作超时"),
              QStringLiteral("检查波特率与流控设置是否与设备一致；线缆/驱动异常也会导致超时，必要时降低波特率重试"),
              QStringLiteral("串口")});
    // ---- v2.90 三期扩段：E050-E059 下载与资产获取 ----
    t.append({QStringLiteral("MCU-E050"),
              QStringLiteral("网络不可达（无法访问下载源，或处于离线模式）"),
              QStringLiteral("检查网络/代理/防火墙；离线时用「从本地文件安装…」或「手动 URL…」，工具中心会自动切换手动安装模式"),
              QStringLiteral("下载与资产获取")});
    t.append({QStringLiteral("MCU-E051"),
              QStringLiteral("下载失败（aria2/下载引擎报错）"),
              QStringLiteral("看报错里的 aria2/网络错误详情；可打开官网手动下载后「从本地文件安装…」，pack 商店还会继续显示缓存索引"),
              QStringLiteral("下载与资产获取")});
    t.append({QStringLiteral("MCU-E052"),
              QStringLiteral("解压失败（压缩包损坏或路径不可写）"),
              QStringLiteral("重新下载压缩包（校验大小是否一致）；确认 sdk 目录所在磁盘可写、路径无特殊字符后重试"),
              QStringLiteral("下载与资产获取")});
    t.append({QStringLiteral("MCU-E053"),
              QStringLiteral("pack 索引解析失败（缓存文件损坏或格式不认识）"),
              QStringLiteral("删除 pack 商店缓存索引后点「刷新」重新下载；或用「手动 URL…」直接装指定版本的 pack"),
              QStringLiteral("下载与资产获取")});
    // ---- v2.91 四期扩段：E060-E069 烧写与 Flash（mcupack_debug CLI 现场挂码）----
    t.append({QStringLiteral("MCU-E060"),
              QStringLiteral("烧写失败（写入/擦除/校验失败：探针进程退出码非 0，或 gdb 输出含失败标记）"),
              QStringLiteral("看输出里的失败标记（MIS-MATCH / cannot access memory 等）定位环节；确认器件与 pack 选对、地址没有越过 Flash 边界后重试"),
              QStringLiteral("烧写与 Flash")});
    t.append({QStringLiteral("MCU-E061"),
              QStringLiteral("探针进程无法启动或超时（探针没连上/器件选错）"),
              QStringLiteral("确认探针已接、器件已上电、目标名与 pack 一致；超时上限可在命令行 --timeout 调大后重试"),
              QStringLiteral("烧写与 Flash")});
    t.append({QStringLiteral("MCU-E062"),
              QStringLiteral("烧录后未停在预期断点（continue 超时或没看到断点命中）"),
              QStringLiteral("确认 elf 带调试信息（-g）且没把 main 优化掉；「下载后=复位运行」与 F5 调试冲突时改回「停在 main 断点」"),
              QStringLiteral("烧写与 Flash")});
    t.append({QStringLiteral("MCU-E063"),
              QStringLiteral("烧写结果无法确认（gdb 输出证据不足）"),
              QStringLiteral("重试一次并保留完整输出；若稳定复现，把 [gdb] 段日志随诊断包一起报障"),
              QStringLiteral("烧写与 Flash")});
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
