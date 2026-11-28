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

#include <QCoreApplication>
#include <QGuiApplication>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>
#include <QToolTip>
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
    {Debugger::Constants::CONTINUE,  "继续运行（F5）"},
    {Debugger::Constants::INTERRUPT, "暂停（中断全速运行）"},
    {Debugger::Constants::STOP,      "停止调试（结束会话）"},
    {Debugger::Constants::RESET,     "重启调试（复位重跑）"},
    {nullptr, nullptr},
    {Debugger::Constants::NEXT,      "单步跳过（F10，不进入函数内部）"},
    {Debugger::Constants::STEP,      "单步进入（F11，跟进函数内部）"},
    {Debugger::Constants::STEPOUT,   "单步跳出（Shift+F11，跑完当前函数）"},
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

// 单色线条图标（逻辑 24x24 矢量重绘，px 为位图边长）：颜色跟当前主题文字色走，
// 悬停 tooltip 已有中文，按钮本身只出图标
QIcon makeGlyphIcon(Glyph glyph, int px = 64)
{
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor ink = QGuiApplication::palette().color(QPalette::WindowText);
    QPen pen(ink, 1.8);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.scale(px / 24.0, px / 24.0);   // 之后按 24x24 逻辑坐标画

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
//
// v2.99 用户反馈「悬停看不出按钮是干什么的」：QToolButton 挂 defaultAction 后
// tooltip 跟着 action 走（QtC 的 action 一变就重同步覆盖我们的中文提示，
// 十六进制/外设两个动作压根没设 tip）。这里拦截 ToolTip 事件强制显示自己的
// 文案，禁用态也能看提示。

class TipToolButton final : public QToolButton
{
public:
    explicit TipToolButton(const QString &tip, QWidget *parent = nullptr)
        : QToolButton(parent)
        , m_tip(tip)
    {
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip && !m_tip.isEmpty()) {
            const auto *help = static_cast<QHelpEvent *>(event);
            QToolTip::showText(help->globalPos(), m_tip, this);
            return true;
        }
        return QToolButton::event(event);
    }

private:
    QString m_tip;
};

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
        // ToolTip 事件只发给"激活窗口"或顶层带 WA_AlwaysShowToolTips 的窗口；
        // 工具条永远不激活（ShowWithoutActivating），不开这个属性悬停事件
        // 根本到不了 TipToolButton（v2.99 实测：提示全不显示）
        setAttribute(Qt::WA_AlwaysShowToolTips, true);
        // v2.100 美化：半透明圆角面板（paintEvent 自绘），按钮加大、悬停/勾选高亮
        setAttribute(Qt::WA_TranslucentBackground, true);
        // 无边框：没有标题条（也就没有 qtcreator 字样），空白处按住即可拖动
        setCursor(Qt::SizeAllCursor);

        const QColor ink = QGuiApplication::palette().color(QPalette::WindowText);
        const auto rgba = [](const QColor &c, int alpha) {
            return QStringLiteral("rgba(%1,%2,%3,%4)")
                .arg(c.red()).arg(c.green()).arg(c.blue()).arg(alpha);
        };
        setStyleSheet(QStringLiteral(
                          "QToolButton { background: transparent; border: none;"
                          "             border-radius: 8px; padding: 0px; }"
                          "QToolButton:hover { background: %1; }"
                          "QToolButton:pressed, QToolButton:checked { background: %2; }")
                          .arg(rgba(ink, 28), rgba(ink, 55)));

        // 两行排布：动作一行、视图一行，宽度减半少遮挡编辑器；
        // 四周留边距 + 行间空隙当拖拽区
        auto *rows = new QVBoxLayout(this);
        rows->setContentsMargins(10, 10, 10, 10);
        rows->setSpacing(6);
        auto *actionRow = new QHBoxLayout;
        actionRow->setSpacing(4);
        auto *viewRow = new QHBoxLayout;
        viewRow->setSpacing(4);
        rows->addLayout(actionRow);
        rows->addLayout(viewRow);

        for (const CommandEntry &entry : kCommands) {
            if (!entry.id) {
                actionRow->addWidget(makeSeparator());
                continue;
            }
            if (const Core::Command *cmd = Core::ActionManager::command(
                        Utils::Id::fromString(QString::fromLatin1(entry.id)))) {
                auto *button = new TipToolButton(Tr::tr(entry.tip), this);
                button->setDefaultAction(cmd->action());
                button->setCursor(Qt::ArrowCursor);
                button->setIconSize(QSize(32, 32));
                button->setFixedSize(QSize(48, 48));
                if (cmd->action()->icon().isNull()) {
                    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
                    button->setText(Tr::tr(entry.tip));
                    button->setFixedHeight(48);
                    button->setMinimumWidth(48);
                }
                actionRow->addWidget(button);
            }
        }

        for (const ViewEntry &view : kViews) {
            auto *button = new TipToolButton(
                Tr::tr("%1窗口（显示/隐藏；关掉后点这里找回）")
                    .arg(Tr::tr(view.label)), this);
            QAction *action = Ide::debugViewAction(QLatin1String(view.name));
            if (!action)
                continue;
            button->setDefaultAction(action);
            action->setIcon(makeGlyphIcon(view.glyph));
            button->setIconSize(QSize(32, 32));
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
            button->setCursor(Qt::ArrowCursor);
            viewRow->addWidget(button);
        }

        // 十六进制/十进制：与外设面板同一个全局动作（局部变量+观察一起切）
        viewRow->addWidget(makeSeparator());
        auto *hexButton = new TipToolButton(
            Tr::tr("十六进制/十进制显示切换（作用于局部变量与观察窗口的值）"), this);
        hexButton->setDefaultAction(Ide::hexDecValueAction());
        Ide::hexDecValueAction()->setIcon(makeGlyphIcon(Glyph::Hex));
        hexButton->setIconSize(QSize(32, 32));
        hexButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
        hexButton->setCursor(Qt::ArrowCursor);
        viewRow->addWidget(hexButton);

        // 外设面板开关：面板不再随会话自动弹出，这里按需显隐
        auto *panelButton = new TipToolButton(
            Tr::tr("外设寄存器面板（显示/隐藏；勾选外设即挂进观察）"), this);
        QAction *periphAction = Ide::peripheralsPanelAction();
        if (periphAction) {
            panelButton->setDefaultAction(periphAction);
            periphAction->setIcon(makeGlyphIcon(Glyph::Peripheral));
            panelButton->setIconSize(QSize(32, 32));
            panelButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
            panelButton->setCursor(Qt::ArrowCursor);
            viewRow->addWidget(panelButton);
        }
        adjustSize();
    }

protected:
    // v2.100 美化：半透明圆角面板（配 WA_TranslucentBackground），底色随主题
    void paintEvent(QPaintEvent *event) override
    {
        QWidget::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor bg = palette().color(QPalette::Window);
        bg.setAlpha(242);
        QColor border = palette().color(QPalette::WindowText);
        border.setAlpha(70);
        p.setPen(QPen(border, 1));
        p.setBrush(bg);
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 12, 12);
    }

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
        // v2.100：扁平细分隔线（原来 Sunken 立体线在小面板里显脏）
        auto *line = new QFrame;
        line->setFrameShape(QFrame::NoFrame);
        line->setFixedSize(1, 40);
        line->setStyleSheet(QStringLiteral(
            "background: rgba(128,128,128,110); border: none;"));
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
    // v2.130（审核 #5）：应用退出兜底。IDE 在析构阶段回收 RunControl 时上面两条
    // 的 deleteLater 可能没机会执行——无 parent 的顶层悬浮条会活到进程退出。
    // aboutToQuit 时主事件循环还有一小段在转，这里补的 deleteLater 能被处理。
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
                     toolbar, &QObject::deleteLater);
}

} // namespace McuPack::Ide

// AUTOMOC：类在 .cpp 内定义（Q_OBJECT），moc 输出按约定回引
#include "debug_toolbar.moc"
