// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wizard/partition_bar.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace McuPack::Ui {

namespace {

// 三色与 m_state 的红绿黄文案色系一致：boot 蓝 / app 绿 / param 橙
QColor kindColor(Domain::PartitionKind kind)
{
    switch (kind) {
    case Domain::PartitionKind::Boot:
        return QColor(0x2f, 0x6f, 0xdb);
    case Domain::PartitionKind::App:
        return QColor(0x1e, 0x84, 0x49);
    case Domain::PartitionKind::Param:
        return QColor(0xc9, 0x7b, 0x12);
    }
    return QColor(0x80, 0x80, 0x80);
}

constexpr int kBarMargin = 8;      // 条两端留白，方便抓最外侧边界
constexpr int kEdgeGrabPx = 5;     // 边界命中半径
constexpr int kBarHeight = 56;

} // namespace

PartitionBar::PartitionBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("partitionBar"));
    setMinimumHeight(kBarHeight + 4);
    setMouseTracking(false);
}

void PartitionBar::setCodeRange(quint32 base, quint32 size)
{
    m_base = base;
    m_total = size;
    update();
}

void PartitionBar::setBlocks(const QVector<Block> &blocks)
{
    m_blocks = blocks;
    std::sort(m_blocks.begin(), m_blocks.end(),
              [](const Block &a, const Block &b) { return a.start < b.start; });
    update();
}

quint32 PartitionBar::addrForX(int x) const
{
    const int w = width() - 2 * kBarMargin;
    if (w <= 0 || m_total == 0)
        return m_base;
    int rel = x - kBarMargin;
    rel = std::clamp(rel, 0, w);
    return m_base + quint32(quint64(rel) * m_total / quint64(w));
}

int PartitionBar::xForAddr(quint32 addr) const
{
    const int w = width() - 2 * kBarMargin;
    if (m_total == 0 || addr < m_base)
        return kBarMargin;
    const quint64 off = std::min<quint64>(addr - m_base, m_total);
    return kBarMargin + int(off * quint64(w) / m_total);
}

int PartitionBar::blockAt(int x) const
{
    const quint32 addr = addrForX(x);
    for (int i = 0; i < m_blocks.size(); ++i) {
        const Block &b = m_blocks.at(i);
        if (addr >= b.start && addr < b.start + b.size)
            return i;
    }
    return -1;
}

bool PartitionBar::edgeAt(int x, int *row, bool *startEdge) const
{
    if (m_total == 0)
        return false;
    int bestDist = kEdgeGrabPx + 1;
    int bestIdx = -1;
    bool bestIsStart = false;
    for (int i = 0; i < m_blocks.size(); ++i) {
        const Block &b = m_blocks.at(i);
        // 一条边界可能同时是左块终点与右块起点（邻接）；两种归属都试着命中，
        // 取距离最近者。钳制规则由 clampAddr 按快照统一处理。
        const struct { int x; bool isStart; } candidates[2] = {
            { xForAddr(b.start), true },
            { xForAddr(b.start + b.size), false },
        };
        for (const auto &c : candidates) {
            const int dist = std::abs(c.x - x);
            if (dist < bestDist) {
                bestDist = dist;
                bestIdx = i;
                bestIsStart = c.isStart;
            }
        }
    }
    if (bestIdx < 0)
        return false;
    if (row)
        *row = m_blocks.at(bestIdx).row;
    if (startEdge)
        *startEdge = bestIsStart;
    return true;
}

quint32 PartitionBar::clampAddr(quint32 addr) const
{
    const int idx = m_dragRow < 0
                        ? -1
                        : [&] {
                              for (int i = 0; i < m_blocks.size(); ++i)
                                  if (m_blocks.at(i).row == m_dragRow)
                                      return i;
                              return -1;
                          }();
    if (idx < 0)
        return addr;

    const Block &b = m_blocks.at(idx);
    // A11：左右极限一律取邻居边界（不论是否邻接）——旧版只在"粘住"时才用
    // 邻居边界，有缝隙时退回全域，能把起点拖过前一个分区（重叠松手后才被
    // 生成期校验拦下，UI 全程看起来合法）。拖动中直接钳住，不产生非法中间态。
    quint32 lo = m_base;
    quint32 hi = m_base + m_total;
    if (m_dragStartEdge) {
        if (idx > 0) {
            const Block &prev = m_blocks.at(idx - 1);
            lo = prev.start + kMinSize;
        }
        hi = b.start + b.size - kMinSize;
    } else {
        lo = b.start + kMinSize;
        if (idx + 1 < m_blocks.size()) {
            const Block &next = m_blocks.at(idx + 1);
            hi = next.start + next.size - kMinSize;
        }
    }
    addr &= ~(kAlign - 1);   // 1KB 向下对齐（表格大小列的 KB 粒度）
    return std::clamp(addr, lo & ~(kAlign - 1), hi & ~(kAlign - 1));
}

QVector<PartitionBar::Block> PartitionBar::liveBlocks() const
{
    QVector<Block> blocks = m_blocks;
    if (!m_dragging || m_dragRow < 0)
        return blocks;
    int idx = -1;
    for (int i = 0; i < blocks.size(); ++i) {
        if (blocks.at(i).row == m_dragRow) {
            idx = i;
            break;
        }
    }
    if (idx < 0)
        return blocks;

    Block &b = blocks[idx];
    if (m_dragStartEdge) {
        const quint32 end = b.start + b.size;
        if (m_dragAddr >= end)
            return blocks;
        if (idx > 0) {
            Block &prev = blocks[idx - 1];
            const quint32 prevEnd = prev.start + prev.size;
            // A11：邻接粘连双向跟进；跨缝隙吃进邻居时邻居缩到边界（缝隙内
            // 自由拖动不动邻居）——与 applyEdgeMove 同一条几何共识
            if (prevEnd == b.start || m_dragAddr < prevEnd)
                prev.size = m_dragAddr - prev.start;
        }
        b.size = end - m_dragAddr;
        b.start = m_dragAddr;
    } else {
        const quint32 end = b.start + b.size;
        if (m_dragAddr <= b.start)
            return blocks;
        b.size = m_dragAddr - b.start;
        if (idx + 1 < blocks.size()) {
            Block &next = blocks[idx + 1];
            if (next.start == end || m_dragAddr > next.start) {
                next.size = next.start + next.size - m_dragAddr;
                next.start = m_dragAddr;
            }
        }
    }
    return blocks;
}

void PartitionBar::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);

    const QRect barRect(kBarMargin, (height() - kBarHeight) / 2, width() - 2 * kBarMargin,
                        kBarHeight);

    if (m_total == 0) {
        p.setPen(QColor(0x95, 0xa5, 0xa6));
        p.drawRect(barRect);
        p.drawText(barRect, Qt::AlignCenter,
                   tr("选好器件后在这里拖动划分区（当前无代码区信息）"));
        return;
    }

    // 底：未划分的空隙
    p.fillRect(barRect, QColor(0xd5, 0xd8, 0xdc));

    // v2.57：拖动中用活尺寸视图——容量跟手显示，不用等松手回写表格
    const QVector<Block> view = liveBlocks();

    for (int i = 0; i < view.size(); ++i) {
        const Block &b = view.at(i);
        const int x0 = xForAddr(b.start);
        const int x1 = xForAddr(b.start + b.size);
        QRect r(x0, barRect.y(), std::max(1, x1 - x0), barRect.height());
        const QColor base = kindColor(b.kind);
        p.fillRect(r, base);

        // 拖动中的边界：白手柄竖线；否则画块间 1px 分隔
        const bool dragEdge = m_dragging && m_dragRow == b.row;
        if (dragEdge) {
            const int ex = m_dragStartEdge ? r.left() : r.right();
            p.fillRect(QRect(ex - 1, barRect.y(), 3, barRect.height()), Qt::white);
        }

        // 文字：块够宽才画（名称 + KB），窄块只画名称
        if (r.width() > 36) {
            p.setPen(Qt::white);
            const QString label = r.width() > 76 ? tr("%1\n%2 KB").arg(b.name).arg(b.size / 1024)
                                                 : b.name;
            p.drawText(r.adjusted(2, 0, -2, 0), Qt::AlignCenter, label);
        }
    }

    // 外框
    p.setPen(QColor(0x5d, 0x6d, 0x7e));
    p.setBrush(Qt::NoBrush);
    p.drawRect(barRect);

    // v2.57：拖动中的跟手容量牌——被拖块 + 粘连邻居的实时大小。块上的标签在
    // 窄块时会被省略，这块牌子保证拖动全程都读得到数字。
    if (m_dragging && m_dragRow >= 0) {
        int idx = -1;
        for (int i = 0; i < view.size(); ++i) {
            if (view.at(i).row == m_dragRow) {
                idx = i;
                break;
            }
        }
        if (idx >= 0) {
            const Block &b = view.at(idx);
            QString text = tr("%1 %2 KB").arg(b.name).arg(b.size / 1024);
            // 拖动侧的粘连邻居一起报（和它正在互相挤占容量）
            const int nb = m_dragStartEdge ? idx - 1 : idx + 1;
            if (nb >= 0 && nb < view.size()) {
                const Block &n = view.at(nb);
                const bool glued = m_dragStartEdge
                                       ? n.start + n.size == b.start
                                       : b.start + b.size == n.start;
                if (glued && n.size > 0)
                    text += tr("｜%1 %2 KB").arg(n.name).arg(n.size / 1024);
            }

            const int handleX = xForAddr(m_dragStartEdge ? b.start : b.start + b.size);
            const QFontMetrics fm(p.font());
            QRect badge = fm.boundingRect(text).adjusted(-8, -4, 8, 4);
            badge.moveTo(std::clamp(handleX - badge.width() / 2, barRect.left() + 2,
                                    barRect.right() - badge.width() - 2),
                         barRect.top() + 4);
            p.setPen(Qt::white);
            p.setBrush(QColor(0x1f, 0x2d, 0x3d, 225));
            p.drawRect(badge);
            p.drawText(badge, Qt::AlignCenter, text);
        }
    }
}

void PartitionBar::mousePressEvent(QMouseEvent *event)
{
    if (m_total == 0 || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    int row = -1;
    bool startEdge = false;
    if (edgeAt(event->pos().x(), &row, &startEdge)) {
        m_dragging = true;
        m_moved = false;
        m_dragRow = row;
        m_dragStartEdge = startEdge;
        m_dragAddr = clampAddr(addrForX(event->pos().x()));
        update();
        return;
    }
    const int idx = blockAt(event->pos().x());
    if (idx >= 0)
        emit blockClicked(m_blocks.at(idx).row);
}

void PartitionBar::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    const quint32 addr = clampAddr(addrForX(event->pos().x()));
    if (addr != m_dragAddr) {
        m_dragAddr = addr;
        m_moved = true;
        update();
    }
}

void PartitionBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging && m_moved)
        emit edgeMoved(m_dragRow, m_dragStartEdge, m_dragAddr);
    m_dragging = false;
    m_dragRow = -1;
    m_moved = false;
    update();
    QWidget::mouseReleaseEvent(event);
}

} // namespace McuPack::Ui
