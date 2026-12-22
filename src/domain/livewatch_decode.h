// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 能力增强规划 2026-12-20 阶段二延伸（D1 调试深度）：Live Watch 变量值解码纯函数。
//
// 与 Live Watch 的关系：把目标 RAM 里的一段字节镜像按变量类型解成可显示文本，
// 并对两帧镜像做逐变量差分（值变化高亮的数据来源）。用录制字节流单测，不依赖
// 探针。真机周期性读目标 RAM、DWARF 符号定位（从 .axf/.elf 取变量地址）属
// R 类/符号解析范畴，可像 RTT 的 IRttMemoryAccess 一样注入地址，不在此处虚报。
//
// 数据驱动纪律：变量类型/地址/元素数/字节序全由调用方以 WatchVar 传入，
// 逻辑不写死任何目标工程的具体变量或布局（§5.4 规则 7）。
// 纯函数：只吃内存镜像字节 + 类型描述，不碰 IO/IDE。

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

namespace McuPack::Domain {

// 标量类型（Cortex-M 常见集合）。数组用 count 表示元素个数；AsciiZ 用 count
// 表示最大读取字节数。
enum class WatchKind {
    I8, U8, I16, U16, I32, U32, I64, U64,
    F32, F64,
    Bool,       // 单字节，非 0 = true
    Char,       // 单字节，可打印出字符否则显示 0xNN
    AsciiZ      // NUL 结尾的可打印字符串
};

// 一个监视变量：名字 + 目标地址 + 类型 + 元素数 + 字节序。
// 地址由调用方给（真机时来自 DWARF 符号表或手工配置），本层不解析符号。
struct WatchVar
{
    QString name;
    quint32 addr = 0;
    WatchKind kind = WatchKind::U32;
    quint16 count = 1;          // 标量=1；数组>1；AsciiZ=最大字节数
    bool littleEndian = true;   // Cortex-M 默认小端，可用大端目标覆盖
};

// 单个变量解码结果。
struct WatchValue
{
    QString name;               // 变量名（从 WatchVar 透传，便于帧自包含显示/差分）
    QString text;               // 可显示文本（十进制/浮点/字符串）；无效时为 "(无效)"
    QByteArray raw;             // 实际取到的字节片段（差分依据，避免显示精度丢变化）
    bool valid = false;         // 越界/类型非法/空变量时为 false
};

// 一帧里所有变量的值，顺序与传入 vars 一致。
struct WatchFrame
{
    QVector<WatchValue> values;
};

// 差分项：同名变量在两帧间的变化。
struct WatchDelta
{
    QString name;
    QString oldText;
    QString newText;
    bool changed = false;       // 仅两边都 valid 且 raw 不同才为 true
    bool valid = false;         // 两边都 valid 才为 true
};

// 从镜像 memory 解码单个变量。越界/非法类型返回 valid=false，text 给人话提示。
WatchValue decodeWatchVar(const QByteArray &memory, const WatchVar &var);

// 解码一帧所有变量（顺序与 vars 一致）。
WatchFrame decodeWatchFrame(const QByteArray &memory, const QVector<WatchVar> &vars);

// 两帧值差分：逐项对比 raw，标记 changed；无效项不虚报为变化（§9.5）。
QVector<WatchDelta> diffWatchFrames(const WatchFrame &before, const WatchFrame &after);

// 便捷重载：从两帧镜像 + 变量表直接差分。
QVector<WatchDelta> diffWatchImages(const QByteArray &before, const QByteArray &after,
                                    const QVector<WatchVar> &vars);

} // namespace McuPack::Domain
