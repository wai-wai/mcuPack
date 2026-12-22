// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// FreeRTOS 线程列表解码实现（协议依据见 rtos_thread_decode.h）。
// 小端读取统一走 readLe32，越界返回 false 由调用方判畸形。

#include "rtos_thread_decode.h"

#include <QSet>

namespace McuPack::Domain {
namespace {

// 从镜像 m 的 at 处读 4 字节小端；越界返回 false。
bool readLe32(const QByteArray &m, int at, quint32 &out)
{
    if (at < 0 || at + 4 > m.size())
        return false;
    const unsigned char *p = reinterpret_cast<const unsigned char *>(m.constData()) + at;
    out = static_cast<quint32>(p[0])
        | (static_cast<quint32>(p[1]) << 8)
        | (static_cast<quint32>(p[2]) << 16)
        | (static_cast<quint32>(p[3]) << 24);
    return true;
}

// 读固定长名字：至多 nameLen 字节，遇 NUL 停止；只保留可打印 ASCII，
// 防畸形镜像把控制字节塞进 UI。
QString readName(const QByteArray &m, int at, int nameLen)
{
    QString name;
    if (at < 0 || nameLen <= 0)
        return name;
    name.reserve(nameLen);
    for (int i = 0; i < nameLen && at + i < m.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(m.at(at + i));
        if (c == 0)
            break;
        if (c >= 0x20 && c <= 0x7E)
            name.append(static_cast<char>(c));
    }
    return name;
}

} // namespace

bool parseRtosTask(const QByteArray &memory, quint32 tcbAddr,
                   const RtosLayout &layout, quint32 currentTcb,
                   RtosThread *out)
{
    if (!out)
        return false;
    const int base = static_cast<int>(tcbAddr);
    if (base < 0)
        return false;
    quint32 top = 0, prio = 0, stack = 0;
    if (!readLe32(memory, base + layout.tcbTopOfStack, top)
        || !readLe32(memory, base + layout.tcbPriority, prio)
        || !readLe32(memory, base + layout.tcbStackBase, stack))
        return false;

    out->tcbAddr = tcbAddr;
    out->name = readName(memory, base + layout.tcbName, layout.nameLen);
    out->priority = prio;
    out->stackTop = top;
    out->stackBase = stack;
    // currentTcb==0 表示"未知当前线程"（符号未解析/调度器未启动），不标记，符合 §9.5 不虚报。
    out->current = (currentTcb != 0 && tcbAddr == currentTcb);
    return true;
}

QVector<RtosThread> walkRtosList(const QByteArray &memory, quint32 listAddr,
                                 const RtosLayout &layout, quint32 currentTcb,
                                 int maxTasks)
{
    QVector<RtosThread> threads;
    if (maxTasks <= 0)
        return threads;

    const int listBase = static_cast<int>(listAddr);
    const int endAddr = listBase + layout.listEndOffset;
    if (listBase < 0)
        return threads;

    // 环形 marker：起点 = xListEnd.pxNext；走到 xListEnd 地址即停。
    quint32 item = 0;
    if (!readLe32(memory, endAddr + layout.itemNext, item))
        return threads;

    QSet<quint32> visited;
    while (item != 0 && item != listAddr + static_cast<quint32>(layout.listEndOffset)
           && threads.size() < maxTasks) {
        if (visited.contains(item))
            break;   // 畸形自环：已访问过，停止防死循环
        visited.insert(item);

        quint32 owner = 0;
        if (!readLe32(memory, static_cast<int>(item) + layout.itemOwner, owner))
            break;
        RtosThread thread;
        if (parseRtosTask(memory, owner, layout, currentTcb, &thread))
            threads.append(thread);

        if (!readLe32(memory, static_cast<int>(item) + layout.itemNext, item))
            break;
    }
    return threads;
}

} // namespace McuPack::Domain
