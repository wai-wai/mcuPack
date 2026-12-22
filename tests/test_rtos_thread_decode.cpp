// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RTOS 感知（D1 调试深度）离线用例：
//   - 按 FreeRTOS-Kernel 官方 TCB/ListItem_t 布局造 RAM 镜像，断言线程解码。
//   - 环形链表遍历、current 标记、畸形钳制（自环/越界/截断）不崩。
// 全部纯 domain 函数，不依赖探针/IO；真机读 RAM 属 R 类验收，不在此处虚报。

#include "rtos_thread_decode.h"

#include <QtTest>

using namespace McuPack::Domain;

namespace {

void appendLe32(QByteArray &out, quint32 v)
{
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
    out.append(static_cast<char>((v >> 16) & 0xFFu));
    out.append(static_cast<char>((v >> 24) & 0xFFu));
}

// 在镜像的 at 处写入 4 字节（越界忽略），用于构造/修补镜像字段。
void patchLe32(QByteArray &m, int at, quint32 v)
{
    if (at < 0 || at + 4 > m.size())
        return;
    unsigned char *p = reinterpret_cast<unsigned char *>(m.data()) + at;
    p[0] = static_cast<unsigned char>(v & 0xFFu);
    p[1] = static_cast<unsigned char>((v >> 8) & 0xFFu);
    p[2] = static_cast<unsigned char>((v >> 16) & 0xFFu);
    p[3] = static_cast<unsigned char>((v >> 24) & 0xFFu);
}

// 造一个 TCB：pxTopOfStack@0 / xStateListItem@4(20B) / xEventListItem@0x18(20B)
// / uxPriority@0x2C / pxStack@0x30 / pcTaskName@0x34(16B)。总 0x44=68B。
QByteArray makeTcb(quint32 top, quint32 prio, quint32 stackBase, const char *name)
{
    QByteArray tcb(0x44, '\0');
    patchLe32(tcb, 0x00, top);
    patchLe32(tcb, 0x2C, prio);
    patchLe32(tcb, 0x30, stackBase);
    if (name) {
        for (int i = 0; i < 16 && name[i]; ++i)
            tcb[0x34 + i] = name[i];
    }
    return tcb;
}

// 造一个 ListItem_t（20B）：xItemValue@0 / pxNext@4 / pxPrevious@8 / pvOwner@0xC / pxContainer@0x10。
QByteArray makeItem(quint32 next, quint32 owner)
{
    QByteArray item(20, '\0');
    patchLe32(item, 0x04, next);
    patchLe32(item, 0x0C, owner);
    patchLe32(item, 0x10, 0x20000000u);   // 非空容器 = 链上 item
    return item;
}

// 把一段字节写到镜像的 offset 处（越界扩容）。
void place(QByteArray &m, int offset, const QByteArray &chunk)
{
    if (offset < 0)
        return;
    if (m.size() < offset + chunk.size())
        m.resize(offset + chunk.size());
    for (int i = 0; i < chunk.size(); ++i)
        m[offset + i] = chunk.at(i);
}

} // namespace

class TestRtosThreadDecode : public QObject
{
    Q_OBJECT

private slots:
    void parsesSingleTcbFields();
    void namesWithoutNulAndNonPrintableFiltered();
    void rejectsTruncatedTcb();
    void walksReadyListWithCurrentMarker();
    void emptyListReturnsNoThreads();
    void malformedSelfLoopDoesNotHang();
    void maxTasksClampsOutput();
    void customLayoutOffsets();
};

void TestRtosThreadDecode::parsesSingleTcbFields()
{
    QByteArray mem = makeTcb(0x20001000u, 3u, 0x20000800u, "blink");
    RtosThread t;
    QVERIFY(parseRtosTask(mem, 0, RtosLayout(), 0, &t));
    QCOMPARE(t.name, QStringLiteral("blink"));
    QCOMPARE(t.priority, 3u);
    QCOMPARE(t.stackTop, 0x20001000u);
    QCOMPARE(t.stackBase, 0x20000800u);
    QCOMPARE(t.tcbAddr, 0u);
    QVERIFY(!t.current);
}

void TestRtosThreadDecode::namesWithoutNulAndNonPrintableFiltered()
{
    // 名字填满 16 字节无 NUL，且夹一个控制字节 0x01 → 应取满可打印部分、过滤控制字节。
    QByteArray mem = makeTcb(0x20001000u, 1u, 0x20000800u, nullptr);
    for (int i = 0; i < 16; ++i)
        mem[0x34 + i] = 'A';
    mem[0x34 + 5] = 0x01;
    RtosThread t;
    QVERIFY(parseRtosTask(mem, 0, RtosLayout(), 0, &t));
    QCOMPARE(t.name.size(), 15);   // 16 字节里 1 个控制字节被过滤
    QCOMPARE(t.name, QString(15, QLatin1Char('A')));
}

void TestRtosThreadDecode::rejectsTruncatedTcb()
{
    QByteArray mem(0x20, '\0');   // 只有前半段，pxStack@0x30 越界
    RtosThread t;
    QVERIFY(!parseRtosTask(mem, 0, RtosLayout(), 0, &t));
    QVERIFY(!parseRtosTask(mem, 0, RtosLayout(), 0, nullptr));  // null out 也拒绝
}

void TestRtosThreadDecode::walksReadyListWithCurrentMarker()
{
    // List_t@0x100：uxNumber@+0 / pxIndex@+4 / xListEnd@+8(20B)
    // 两 item：itemA@0x200(owner=TCB@0x1000,name=idle,prio=0)、
    //          itemB@0x240(owner=TCB@0x1100,name=task,prio=4)
    // xListEnd.pxNext=0x200；itemA.pxNext=0x240；itemB.pxNext=xListEnd=0x108。
    QByteArray mem(0x1200, '\0');
    place(mem, 0x1000, makeTcb(0x20002000u, 0u, 0x20001800u, "idle"));
    place(mem, 0x1100, makeTcb(0x20003000u, 4u, 0x20002800u, "task"));
    place(mem, 0x200, makeItem(0x240u, 0x1000u));
    place(mem, 0x240, makeItem(0x108u, 0x1100u));
    patchLe32(mem, 0x108 + 0x04, 0x200u);   // xListEnd.pxNext = itemA

    const QVector<RtosThread> threads = walkRtosList(mem, 0x100u, RtosLayout(), 0x1100u, 16);
    QCOMPARE(threads.size(), 2);
    QCOMPARE(threads[0].name, QStringLiteral("idle"));
    QCOMPARE(threads[0].priority, 0u);
    QVERIFY(!threads[0].current);
    QCOMPARE(threads[1].name, QStringLiteral("task"));
    QCOMPARE(threads[1].priority, 4u);
    QVERIFY(threads[1].current);   // == currentTcb 0x1100
}

void TestRtosThreadDecode::emptyListReturnsNoThreads()
{
    QByteArray mem(0x100, '\0');
    // xListEnd.pxNext 指回 xListEnd 自己（0x108 超出镜像也无所谓，先判地址相等停）
    patchLe32(mem, 0x08 + 0x04, 0x08u);
    const QVector<RtosThread> threads = walkRtosList(mem, 0, RtosLayout(), 0, 16);
    QVERIFY(threads.isEmpty());
}

void TestRtosThreadDecode::malformedSelfLoopDoesNotHang()
{
    // itemA.pxNext 指回自己 → visited 去重，只解一次即停，不死循环。
    QByteArray mem(0x400, '\0');
    place(mem, 0x1000, makeTcb(0x20002000u, 2u, 0x20001800u, "loop"));
    place(mem, 0x200, makeItem(0x200u, 0x1000u));
    patchLe32(mem, 0x08 + 0x04, 0x200u);   // xListEnd.pxNext = itemA

    const QVector<RtosThread> threads = walkRtosList(mem, 0, RtosLayout(), 0, 32);
    QCOMPARE(threads.size(), 1);
    QCOMPARE(threads[0].name, QStringLiteral("loop"));
}

void TestRtosThreadDecode::maxTasksClampsOutput()
{
    QByteArray mem(0x1200, '\0');
    place(mem, 0x1000, makeTcb(0x20002000u, 1u, 0x20001800u, "t1"));
    place(mem, 0x1100, makeTcb(0x20003000u, 2u, 0x20002800u, "t2"));
    place(mem, 0x200, makeItem(0x240u, 0x1000u));
    place(mem, 0x240, makeItem(0x108u, 0x1100u));
    patchLe32(mem, 0x108 + 0x04, 0x200u);

    const QVector<RtosThread> threads = walkRtosList(mem, 0x100u, RtosLayout(), 0, 1);
    QCOMPARE(threads.size(), 1);   // maxTasks=1 钳制
}

void TestRtosThreadDecode::customLayoutOffsets()
{
    // 自定义布局：名称在 +0x40、优先级在 +0x30（模拟另一配置），验证偏移参数生效。
    RtosLayout layout;
    layout.tcbPriority = 0x30;
    layout.tcbName = 0x40;
    layout.tcbStackBase = 0x34;
    QByteArray mem(0x80, '\0');
    patchLe32(mem, 0x00, 0x20001000u);
    patchLe32(mem, 0x30, 7u);
    patchLe32(mem, 0x34, 0x20000800u);
    for (int i = 0; i < 4; ++i)
        mem[0x40 + i] = "xCUy"[i];

    RtosThread t;
    QVERIFY(parseRtosTask(mem, 0, layout, 0, &t));
    QCOMPARE(t.priority, 7u);
    QCOMPARE(t.stackBase, 0x20000800u);
    QCOMPARE(t.name, QStringLiteral("xCUy"));
}

QTEST_MAIN(TestRtosThreadDecode)
#include "test_rtos_thread_decode.moc"
