// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// M68-①：P3 分区页的可视化编辑条（磁盘分区工具的隐喻）。Flash 代码区画成一条，
// 分区块三色区分 boot / app / param，未划到的空隙显示灰色。
// 只做可视化编辑：拖边界回传信号，地址表（表格）仍是单一数据来源——本控件
// 不持有事实，每次重绘都由 PartitionPage 喂快照；合法性也仍由
// PartitionLayoutValidator 在页面侧把关，这里只做拖动过程中的几何钳制。

#pragma once

#include "partitions.h"

#include <QWidget>

class QMouseEvent;
class QPaintEvent;

namespace McuPack::Ui {

class PartitionBar : public QWidget
{
    Q_OBJECT

public:
    // row = 对应表格行号（信号回传按它定位）；blocks 必须已按 start 升序
    struct Block
    {
        int row = -1;
        QString name;
        Domain::PartitionKind kind = Domain::PartitionKind::App;
        quint32 start = 0;
        quint32 size = 0;
    };

    explicit PartitionBar(QWidget *parent = nullptr);

    // 未选器件时给 (0, 0)：整条显示占位提示，交互关闭
    void setCodeRange(quint32 base, quint32 size);
    void setBlocks(const QVector<Block> &blocks);

    // v2.57：拖动中的活尺寸视图——按当前拖动边界实时推算被拖块与邻接块的
    // start/size（邻接粘连联动，与 clampAddr / PartitionPage::applyEdgeMove
    // 同一几何共识）；非拖动状态原样返回快照。paint 用它让容量跟手显示，
    // 测试用它断言「拖动中就能看到新容量，不用等松手回写表格」。
    QVector<Block> liveBlocks() const;

    // 拖动条的对齐/最小粒度：1 KB——表格大小列是 KB 整数旋钮，这是回写链路上
    // 更粗的那一档（PartitionLayoutValidator 本身允许 512B，但 512 边界经 KB 取整
    // 会漂移半个分格）；对齐共识以两者更粗者为准。
    static constexpr quint32 kAlign = 1024;
    static constexpr quint32 kMinSize = 1024;

signals:
    // 拖动松手后的边界地址（已 1KB 对齐、已钳制在几何允许范围内）。
    // startEdge=true 表示拖的是该分区的起始边界；邻接块的联动由 PartitionPage
    // 处理（它有全表事实，本控件只认快照）。
    void edgeMoved(int row, bool startEdge, quint32 addr);
    void blockClicked(int row);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int blockAt(int x) const;
    // 命中边界返回 true：row 是该边界所属分区的行号（startEdge 决定哪条边）
    bool edgeAt(int x, int *row, bool *startEdge) const;
    quint32 addrForX(int x) const;
    int xForAddr(quint32 addr) const;
    // 拖动期间的几何钳制：邻接块粘住一起缩、有缝隙则边界在缝隙内自由移动
    quint32 clampAddr(quint32 addr) const;

    quint32 m_base = 0;
    quint32 m_total = 0;
    QVector<Block> m_blocks;
    bool m_dragging = false;
    int m_dragRow = -1;
    bool m_dragStartEdge = false;
    quint32 m_dragAddr = 0;
    bool m_moved = false;   // 按下后是否真的拖过：区分点击与拖动
};

} // namespace McuPack::Ui
