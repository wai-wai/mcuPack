// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 能力增强规划 2026-12-20 阶段二 T2.2：SEGGER RTT 上行帧解码纯函数。
//
// D1/D5 的可离线地基：把 RTT 控制块 + 上行环形缓冲的读取语义做成 domain
// 纯函数，用固定字节流单测。真机（J-Link 读目标内存 / 探针 RTT 通道）属
// 阶段三与 R 类验收，不在此处虚报。
//
// 协议依据（已联网核实 SEGGER wiki/RTT 与开源实现）：
//   控制块 SEGGER_RTT_CB（Cortex-M 32 位小端）：
//     offset  0  16B  acID = "SEGGER RTT\0" + 5 个 0（共 16 字节）
//     offset 16   4B  MaxNumUpBuffers
//     offset 20   4B  MaxNumDownBuffers
//     offset 24 24*N  aUp[] 上行描述符，每项 24B：
//       +0 sName指针  +4 pBuffer指针  +8 SizeOfBuffer  +12 WrOff  +16 RdOff  +20 Flags
//   上行 = 目标(生产者)写 WrOff、主机(消费者)写 RdOff；各写各的指针无竞争。
//   空：WrOff==RdOff；有效区 [RdOff, WrOff) 按 SizeOfBuffer 取模回绕。
//
// 纯函数：只吃内存镜像字节 + 偏移，不碰 IO/IDE（§5.4 规则 7）。
// 推进 RdOff（消费）留给阶段三真机接线，此处只读不写。

#pragma once

#include <QByteArray>
#include <QVector>

namespace McuPack::Domain {

struct RttBufferDesc
{
    quint32 nameAddr = 0;
    quint32 bufferAddr = 0;
    quint32 size = 0;
    quint32 writeOffset = 0;
    quint32 readOffset = 0;
    quint32 flags = 0;
};

struct RttControlBlock
{
    quint32 maxUpBuffers = 0;
    quint32 maxDownBuffers = 0;
    QVector<RttBufferDesc> upBuffers;
};

// 从镜像 memory 的 cbOffset 处解析控制块。返回 false 表示 ID 不匹配或字段越界。
// 只解析、不消费；畸形（count 过大）钳制上限防内存爆。
bool parseRttControlBlock(const QByteArray &memory, int cbOffset, RttControlBlock *out);

// 从镜像 offset 处解析单个 24B 上行描述符（链路层每轮重读 WrOff/RdOff 用）。
// 与 parseRttControlBlock 同一字段布局；返回 false 表示字段越界。
bool parseRttDescriptor(const QByteArray &memory, int offset, RttBufferDesc *out);

// 上行环形可读区间（相对 pBuffer 起点，两段）。size/rd/wr 为镜像里读到的值。
// 空缓冲返回 total=0。rd/wr 越界（>=size）视为畸形，返回 total=0 不崩。
struct RttReadSpan
{
    int firstPos = 0;    // 第一段起点（相对 buffer）
    int firstLen = 0;
    int secondPos = 0;   // 回绕段起点（0 表示无回绕）
    int secondLen = 0;
    int total = 0;
};
RttReadSpan rttUpReadSpan(quint32 size, quint32 rd, quint32 wr);

// 按 span 从 buffer 镜像读出字节（纯函数，不修改任何状态）。
// span 各段越界时该段按 0 长度处理（不崩），total 以实际拼接为准。
QByteArray readRttUpPayload(const QByteArray &bufferImage, const RttReadSpan &span);

} // namespace McuPack::Domain
