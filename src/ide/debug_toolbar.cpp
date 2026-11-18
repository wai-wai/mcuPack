// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "debug_toolbar.h"

#include "debug_views.h"

#include "peripherals_panel.h"

#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/actionmanager/command.h>
#include <coreplugin/icore.h>
#include <coreplugin/messagemanager.h>
#include <debugger/debuggerengine.h>
#include <debugger/debuggerinternalconstants.h>
#include <debugger/enginemanager.h>
#include <projectexplorer/runcontrol.h>
#include <utils/fancymainwindow.h>

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <utils/qtcsettings.h>

#include <vector>

namespace McuPack::Ide {

namespace {

// 调试动作命令（Debugger 插件注册）：defaultAction 挂上后启用/禁用、图标自动跟随
// QtC 本体，提示语换中文
struct CommandEntry
{
    const char *id;
    const char *tip;
};

const CommandEntry kCommands[] = {
    {Debugger::Constants::CONTINUE,  "继续运行"},
    {Debugger::Constants::INTERRUPT, "暂停"},
    {Debugger::Constants::STOP,      "停止调试"},
    {Debugger::Constants::RESET,     "重启调试"},
    {nullptr, nullptr},
    {Debugger::Constants::NEXT,      "单步跳过"},
    {Debugger::Constants::STEP,      "单步进入"},
    {Debugger::Constants::STEPOUT,   "单步跳出"},
};

// 视图开关按钮：自制调试视图窗口（debug_views），不再挂 QtC 原生 dock
enum class Glyph
{
    Stack,        // 堆栈：三层菱形叠放
    Locals,       // 局部变量：{x}
    Watch,        // 观察：眼睛
    Registers,    // 寄存器：方框 + R
    Hex,          // 十六进制：0x
    Peripheral,   // 外设面板：带引脚芯片 + P
};

struct ViewEntry
{
    const char *name;   // debugViewAction 名
    const char *label;
    Glyph glyph = Glyph::Stack;
};

const ViewEntry kViews[] = {
    {"stack",     "堆栈",     Glyph::Stack},
    {"locals",    "局部变量", Glyph::Locals},
    {"watch",     "观察",     Glyph::Watch},
    {"registers", "寄存器",   Glyph::Registers},
};

// 单色线条图标（逻辑 24x24，2x 抗锯齿）：颜色跟当前主题文字色走，
// 悬停 tooltip 已有中文，按钮本身只出图标
QIcon makeGlyphIcon(Glyph glyph)
{
    QPixmap pm(48, 48);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor ink = QGuiApplication::palette().color(QPalette::WindowText);
    QPen pen(ink, 1.8);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.scale(2, 2);   // 之后按 24x24 逻辑坐标画

    const auto chipFrame = [&] {
        p.drawRect(QRectF(7, 7, 10, 10));
        p.drawLine(QPointF(9.5, 7), QPointF(9.5, 3.8));
        p.drawLine(QPointF(14.5, 7), QPointF(14.5, 3.8));
        p.drawLine(QPointF(9.5, 17), QPointF(9.5, 20.2));
        p.drawLine(QPointF(14.5, 17), QPointF(14.5, 20.2));
        p.drawLine(QPointF(7, 9.5), QPointF(3.8, 9.5));
        p.drawLine(QPointF(7, 14.5), QPointF(3.8, 14.5));
        p.drawLine(QPointF(17, 9.5), QPointF(20.2, 9.5));
        p.drawLine(QPointF(17, 14.5), QPointF(20.2, 14.5));
    };
    const auto glyphText = [&](const QString &text, qreal px, const QRectF &box) {
        QFont f = p.font();
        f.setPixelSize(px);
        f.setBold(true);
        p.setFont(f);
        p.drawText(box, Qt::AlignCenter, text);
    };

    switch (glyph) {
    case Glyph::Stack:
        for (int i = 0; i < 3; ++i) {
            const qreal y = 7.5 + i * 4.5;
            p.drawPolygon(QPolygonF{{12, y - 2.4}, {20.5, y}, {12, y + 2.4}, {3.5, y}});
        }
        break;
    case Glyph::Locals:
        glyphText(QStringLiteral("{x}"), 10, QRectF(2, 2, 20, 20));
        break;
    case Glyph::Watch: {
        QPainterPath eye;
        eye.moveTo(3, 12);
        eye.quadTo(12, 3.5, 21, 12);
        eye.quadTo(12, 20.5, 3, 12);
        p.drawPath(eye);
        p.setBrush(ink);
        p.drawEllipse(QPointF(12, 12), 2.6, 2.6);
        break;
    }
    case Glyph::Registers:
        p.drawRoundedRect(QRectF(5, 5, 14, 14), 3, 3);
        glyphText(QStringLiteral("R"), 9, QRectF(5, 5, 14, 14));
        break;
    case Glyph::Hex:
        glyphText(QStringLiteral("0x"), 11, QRectF(2, 2, 20, 20));
        break;
    case Glyph::Peripheral:
        chipFrame();
        glyphText(QStringLiteral("P"), 8, QRectF(7, 6.6, 10, 10.4));
        break;
    }
    p.end();
    return QIcon(pm);
}

// 自制调试视图窗口的开关动作即按钮：勾选态由 debugViewAction 自身维护
// （关窗口自动弹起），工具条不用轮询同步

class DebugFloatingToolbar final : public QWidget
{
    Q_OBJECT   // tr() 的 context 落到本类（i18n：无 Q_OBJECT 时 context 是 QObject）

public:
    DebugFloatingToolbar()
        : QWidget(nullptr, Qt::Tool | Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint)
    {
        setWindowTitle(tr("MCU 调试工具条"));
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_ShowWithoutActivating);
        // 无边框：没有标题条（也就没有 qtcreator 字样），空白处按住即可拖动
        setCursor(Qt::SizeAllCursor);

        // 两行排布：动作一行、视图一行，宽度减半少遮挡编辑器；
        // 四周留 4px 边距 + 行间空隙当拖拽区
        auto *rows = new QVBoxLayout(this);
        rows->setContentsMargins(4, 4, 4, 4);
        rows->setSpacing(4);
        auto *actionRow = new QHBoxLayout;
        actionRow->setSpacing(2);
        auto *viewRow = new QHBoxLayout;
        viewRow->setSpacing(2);
        rows->addLayout(actionRow);
        rows->addLayout(viewRow);

        for (const CommandEntry &entry : kCommands) {
            if (!entry.id) {
                actionRow->addWidget(makeSeparator());
                continue;
            }
            if (const Core::Command *cmd = Core::ActionManager::command(
                        Utils::Id::fromString(QString::fromLatin1(entry.id)))) {
                auto *button = new QToolButton(this);
                button->setDefaultAction(cmd->action());
                button->setFocusPolicy(Qt::NoFocus);
                button->setCursor(Qt::ArrowCursor);
                button->setIconSize(QSize(20, 20));
                button->setToolTip(QString::fromUtf8(entry.tip));
                if (cmd->action()->icon().isNull()) {
                    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
                    button->setText(QString::fromUtf8(entry.tip));
                }
                actionRow->addWidget(button);
            }
        }

        for (const ViewEntry &view : kViews) {
            auto *button = new QToolButton(this);
            QAction *action = Ide::debugViewAction(QLatin1String(view.name));
            if (!action)
                continue;
            button->setDefaultAction(action);
            action->setToolTip(Tr::tr("%1（显示/隐藏，关掉后点这里找回）")
                                   .arg(QString::fromUtf8(view.label)));
            action->setIcon(makeGlyphIcon(view.glyph));
            button->setIconSize(QSize(20, 20));
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
            button->setFocusPolicy(Qt::NoFocus);
            button->setCursor(Qt::ArrowCursor);
            viewRow->addWidget(button);
        }

        // 十六进制/十进制：与外设面板同一个全局动作（局部变量+观察一起切）
        viewRow->addWidget(makeSeparator());
        auto *hexButton = new QToolButton(this);
        hexButton->setDefaultAction(Ide::hexDecValueAction());
        Ide::hexDecValueAction()->setIcon(makeGlyphIcon(Glyph::Hex));
        hexButton->setIconSize(QSize(20, 20));
        hexButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
        hexButton->setFocusPolicy(Qt::NoFocus);
        hexButton->setCursor(Qt::ArrowCursor);
        viewRow->addWidget(hexButton);

        // 外设面板开关：面板不再随会话自动弹出，这里按需显隐
        auto *panelButton = new QToolButton(this);
        QAction *periphAction = Ide::peripheralsPanelAction();
        if (periphAction) {
            panelButton->setDefaultAction(periphAction);
            periphAction->setIcon(makeGlyphIcon(Glyph::Peripheral));
            panelButton->setIconSize(QSize(20, 20));
            panelButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
            panelButton->setFocusPolicy(Qt::NoFocus);
            panelButton->setCursor(Qt::ArrowCursor);
            viewRow->addWidget(panelButton);
        }
        adjustSize();
    }

protected:
    // 无边框拖动：按住空白处（边距/行隙/分隔线）即可移动整条工具条
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            m_dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if ((event->buttons() & Qt::LeftButton) && !m_dragOffset.isNull())
            move(event->globalPosition().toPoint() - m_dragOffset);
        QWidget::mouseMoveEvent(event);
    }

    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        if (!m_positioned) {
            m_positioned = true;
            // 位置记忆：上次拖动过的位置优先，没有保存过才用默认顶中
            const QByteArray geo = Core::ICore::settings()
                                       ->value(Utils::keyFromString(QStringLiteral(
                                           "McuPack/DebugToolbar/Geometry")))
                                       .toByteArray();
            const bool restored = !geo.isEmpty() && restoreGeometry(geo);
            Ide::appendWindowLog(
                Tr::tr("工具条还原：geo=%1 结果=%2 pos=%3,%4")
                    .arg(geo.size())
                    .arg(restored)
                    .arg(x())
                    .arg(y()));
            if (restored) {
                Core::MessageManager::writeFlashing(
                    Tr::tr("McuPack：调试工具条已还原上次位置"));
                return;
            }
            if (!geo.isEmpty())
                Core::MessageManager::writeFlashing(
                    Tr::tr("McuPack：调试工具条上次位置还原失败，已用默认位置"));
            // 悬浮在代码编辑区上方居中：右侧留给寄存器/外设这些浮窗，别互相盖
            const QWidget *main = Core::ICore::mainWindow();
            if (main)
                move(main->x() + (main->width() - width()) / 2, main->y() + 60);
        }
    }

    void moveEvent(QMoveEvent *event) override
    {
        QWidget::moveEvent(event);
        saveWindowGeometry();
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        saveWindowGeometry();
    }

private:
    void saveWindowGeometry()
    {
        if (!isVisible())
            return;
        Core::ICore::settings()->setValue(
            Utils::keyFromString(QStringLiteral("McuPack/DebugToolbar/Geometry")),
            saveGeometry());
    }

    static QFrame *makeSeparator()
    {
        auto *line = new QFrame;
        line->setFrameShape(QFrame::VLine);
        line->setFrameShadow(QFrame::Sunken);
        return line;
    }

    bool m_positioned = false;
    QPoint m_dragOffset;
};

} // namespace

void createDebugFloatingToolbar(QObject *sessionOwner)
{
    auto *toolbar = new DebugFloatingToolbar;
    toolbar->show();
    // 会话结束（正常停止或 RunControl 销毁）即随会话消失
    if (auto *rc = qobject_cast<ProjectExplorer::RunControl *>(sessionOwner))
        QObject::connect(rc, &ProjectExplorer::RunControl::stopped, toolbar,
                         &QObject::deleteLater);
    QObject::connect(sessionOwner, &QObject::destroyed, toolbar, &QObject::deleteLater);
}

} // namespace McuPack::Ide

// AUTOMOC：类在 .cpp 内定义（Q_OBJECT），moc 输出按约定回引
#include "debug_toolbar.moc"
