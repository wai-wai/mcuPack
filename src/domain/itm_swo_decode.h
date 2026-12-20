// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 能力增强规划 2026-12-20 阶段二 T2.1：ITM/SWO 包解码纯函数。
//
// 为什么有这个文件：调试深度短板 D1 的可离线部分——先把 SWO 字节流解码
// 做成 domain 层纯函数，用录制字节流单测，不依赖探针。真机接线（J-Link SWO /
// RTT 通道）属 R 类，留阶段三与验收手册，不在此处虚报。
//
// 协议依据（已联网核实，避免把位流模式误当字节序列）：
//   ARMv7-M ARM DDI 0403E Appendix D：
//     - 同步包 = 位流 ≥47 个 0 + 1 个 1；字节形态为 0x00*N + 0x80。
//     - 溢出包 = 单字节 0x70（无负载）。
//     - 源码包头字节：bit[7:3]=端口/判别号，bit[2]=软件源(0)/硬件源(1)，
//       bit[1:0]=负载长度 SS（01=1B、10=2B、11=4B）；负载小端先传。
//     - 本地时间戳格式2 = 单字节，低4位0且高4位1..6，TS=header>>4。
//     - 扩展包低4位 0x08/0x0C，携带端口页号。
//   sigrok arm_itm 解码器 get_packet_type 的分类顺序为交叉验证。
//
// 纯函数：只吃字节流，不碰 IO/IDE（§5.4 规则 7）。流式契约见 decodeItmStream。

#pragma once

#include <QByteArray>
#include <QVector>

namespace McuPack::Domain {

enum class ItmPacketKind
{
    Instrumentation,  // 软件源（激励端口 printf / 变量跟踪）
    Hardware,         // 硬件源（DWT 判别号）
    Overflow,         // ITM FIFO 溢出（0x70）
    Synchronization,  // 位流同步（0x00...0x80）
    Timestamp,        // 本地时间戳（格式2）
    Extension,        // 扩展包（端口页）
    Malformed,        // 无法识别的头（保留/畸形）
};

struct ItmPacket
{
    ItmPacketKind kind = ItmPacketKind::Malformed;
    quint8 port = 0;         // Instrumentation=激励端口；Hardware=判别号；Extension=页
    QByteArray payload;      // 负载字节（小端原样）
    quint32 timestamp = 0;   // Timestamp 包的值
    int consumed = 0;        // 本包消耗的字节数（流式拼接用）
};

struct ItmDecodeResult
{
    QVector<ItmPacket> packets;
    int consumedBytes = 0;   // 本次从 src 头部消耗的总字节数
    int overflowCount = 0;   // 溢出包计数（提示上层有丢数据）
};

// 纯函数：解析 src 里的完整包。
// 流式契约：遇到"声明完整但字节不足"的包时停止，consumedBytes 指向停止点；
// 调用方保留 src.mid(consumedBytes) 与下一块拼接后重喂。畸形头消耗 1 字节
// 产出 Malformed 包，保证循环前进（不死锁）。
ItmDecodeResult decodeItmStream(const QByteArray &src);

// 小端负载转整数（1/2/4 字节；其余长度按可用字节拼）。
quint32 itmPayloadToU32(const ItmPacket &packet);

} // namespace McuPack::Domain
