// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 能力增强规划 2026-12-20 阶段二延伸（D1 调试深度）：FreeRTOS 线程列表解码纯函数。
//
// 与 RTOS 感知的关系：把目标 RAM 里的 TCB / 就绪链表字节镜像解成可读的线程
// 列表（名字/优先级/栈顶/栈底/状态），用录制字节流单测。真机读 RAM（探针
// 内存访问）属 R 类验收，可像 RTT 的 IRttMemoryAccess 一样注入，不在此处虚报。
//
// 协议依据（已联网核实 FreeRTOS-Kernel 官方源码 tasks.c / list.h）：
//   32 位、单核、无 MPU、默认 configMAX_TASK_NAME_LEN=16、
//   configUSE_LIST_DATA_INTEGRITY_CHECK_BYTES=0（list.h 宏为空）时：
//   tskTaskControlBlock 前段（TCB）：
//     +0x00 pxTopOfStack      4B（必须首成员）
//     +0x04 xStateListItem   20B（ListItem_t，见下）
//     +0x18 xEventListItem   20B
//     +0x2C uxPriority        4B
//     +0x30 pxStack           4B（栈起始/栈底）
//     +0x34 pcTaskName       16B（NUL 结尾）
//   ListItem_t（20B = 5 words）：
//     +0x00 xItemValue  4B
//     +0x04 pxNext      4B
//     +0x08 pxPrevious  4B
//     +0x0C pvOwner     4B  ← 指向拥有该 list item 的 TCB 起始（双向锚点）
//     +0x10 pxContainer 4B
//   遍历：List_t 布局 +0 uxNumberOfItems / +4 pxIndex / +8 xListEnd（环形 marker）。
//   起点 = xListEnd.pxNext（第一个真实 item）；沿 pxNext 走，每个 item 的 pvOwner
//   即 TCB 基址；走到 xListEnd 地址（最后 item 的 pxNext 回指它）即停止。
//
// 布局参数化：不同 FreeRTOS 版本/配置（MPU、SMP、名称长度、完整性检查）偏移
// 会变，故偏移由调用方以 RtosLayout 传入（默认 = 上面官方布局），不写死进逻辑。
// 纯函数：只吃内存镜像字节 + 偏移，不碰 IO/IDE（§5.4 规则 7）。

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

namespace McuPack::Domain {

// 结构体字节偏移（相对地址），调用方按目标 FreeRTOS 配置填入。
struct RtosLayout
{
    int tcbTopOfStack = 0x00;   // TCB + pxTopOfStack
    int tcbStateItem = 0x04;    // TCB + xStateListItem（ListItem_t 起点）
    int tcbPriority = 0x2C;     // TCB + uxPriority
    int tcbStackBase = 0x30;    // TCB + pxStack
    int tcbName = 0x34;         // TCB + pcTaskName
    int nameLen = 16;           // configMAX_TASK_NAME_LEN
    int itemNext = 0x04;        // ListItem_t + pxNext
    int itemOwner = 0x0C;       // ListItem_t + pvOwner（指 TCB）
    int itemContainer = 0x10;   // ListItem_t + pxContainer（非空=链上 item）
    int listEndOffset = 0x08;   // List_t + xListEnd（ListItem_t/MiniListItem_t）
};

// 解码出的单个线程。
struct RtosThread
{
    quint32 tcbAddr = 0;
    QString name;
    quint32 priority = 0;
    quint32 stackTop = 0;
    quint32 stackBase = 0;
    bool current = false;       // 是否 == pxCurrentTCB
};

// 从镜像 memory 的 tcbAddr 处解析一个 TCB。返回 false 表示字段越界。
// currentTcb 非零时用于标记 current 位（只读比较，不改内存）；
// 传 0 表示"未知当前线程"（符号未解析/调度器未启动），不标记任何线程为 current。
bool parseRtosTask(const QByteArray &memory, quint32 tcbAddr,
                   const RtosLayout &layout, quint32 currentTcb,
                   RtosThread *out);

// 从就绪/阻塞 List_t 地址 listAddr 起遍历所有 item（起点 xListEnd.pxNext），
// 用 item.pvOwner 取 TCB 再解码；走到 xListEnd 地址停止。
// maxTasks 钳制 + 访问过的 item 地址去重，防畸形环形链表死循环/爆内存。
QVector<RtosThread> walkRtosList(const QByteArray &memory, quint32 listAddr,
                                 const RtosLayout &layout, quint32 currentTcb,
                                 int maxTasks);

} // namespace McuPack::Domain
