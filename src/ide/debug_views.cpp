// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "debug_views.h"

#include "mcupacktr.h"
#include "peripherals_panel.h"

#include <coreplugin/icore.h>
#include <coreplugin/modemanager.h>
#include <coreplugin/perspective.h>
#include <debugger/debuggerengine.h>
#include <debugger/debuggerinternalconstants.h>
#include <debugger/enginemanager.h>
#include <debugger/stackhandler.h>
#include <debugger/watchhandler.h>
#include <utils/fancymainwindow.h>
#include <utils/qtcsettings.h>

#include <QAction>
#include <QCoreApplication>
#include <QDockWidget>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QMainWindow>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QTreeView>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <utility>

namespace McuPack::Ide {

namespace {

struct ViewSpec
{
    const char *name;   // 动作名 + 几何记忆键
    const char *title;
    int kind;           // 0 = 局部变量，1 = 观察（watch model 容器行）；2 = 寄存器；3 = 堆栈
};

const ViewSpec kViewSpecs[] = {
    {"locals",    "局部变量", 0},
    {"watch",     "观察",     1},
    {"registers", "寄存器",   2},
    {"stack",     "堆栈",     3},
};

// watch model 顶层是五个容器行（local/inspect/watch/return/tooltip），
// 视图根指到对应容器行 = 原生 dock 的显示效果（原生 WatchTreeView 同款）
QModelIndex containerIndex(QAbstractItemModel *model, const QString &iname)
{
    if (!model)
        return {};
    for (int row = 0; row < model->rowCount(); ++row) {
        const QModelIndex idx = model->index(row, 0);
        if (idx.data(Debugger::LocalsINameRole).toString() == iname)
            return idx;
    }
    return {};
}

// 调试视图内容的公共接口：500ms 轮询按 boundEngine 变化重绑（寄到容器窗）
class DebugViewBase : public QWidget
{
public:
    using QWidget::QWidget;
    virtual void bind(Debugger::Internal::DebuggerEngine *engine) = 0;
    virtual Debugger::Internal::DebuggerEngine *boundEngine() const = 0;
};

// 单个调试视图内容（寄到容器窗的 dock 里；model 绑定/展开恢复逻辑与旧独立窗一致）
class DebugViewWidget final : public DebugViewBase
{
public:
    explicit DebugViewWidget(const ViewSpec &spec) : DebugViewBase(nullptr), m_spec(spec)
    {
        setFocusPolicy(Qt::NoFocus);
        m_tree = new QTreeView(this);
        m_tree->setRootIsDecorated(true);
        m_tree->setAllColumnsShowFocus(true);
        m_tree->header()->setStretchLastSection(true);
        if (spec.kind == 0 || spec.kind == 1) {
            m_tree->setEditTriggers(QAbstractItemView::DoubleClicked
                                    | QAbstractItemView::EditKeyPressed);
            // Time 列仅 logTimeStamps 时有意义，常态隐藏（原生视图同口径）
            m_tree->header()->setSectionHidden(
                Debugger::Internal::WatchModelBase::TimeColumn, true);
        }
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(2, 2, 2, 2);
        layout->addWidget(m_tree);
    }

    // 引擎切换时重绑 model（会话结束 engine 销毁 → 传 nullptr 清空）
    void bind(Debugger::Internal::DebuggerEngine *engine) override
    {
        m_engine = engine;
        QAbstractItemModel *model = nullptr;
        if (m_spec.kind == 3) {
            if (engine)
                model = engine->stackHandler()->model();
        } else if (engine) {
            model = engine->watchHandler()->model();
        }
        m_tree->setModel(model);
        // D31：先显式断开旧 model 的挂钩——旧引擎未销毁就切会话时，stale
        // 连接触发 expandSaved 会作用到新 model 上（串扰）。对已销毁 sender
        // 的连接句柄，disconnect 是安全 no-op。之后仍保留 model != m_connectedModel
        // 守卫防同 model 重复挂。
        for (const QMetaObject::Connection &c : std::as_const(m_expandConns))
            QObject::disconnect(c);
        m_expandConns.clear();
        // 展开/更新钩子必须在 setModel 之后挂：QAbstractItemView 经 setModel 先
        // 连了自己的 modelReset/layoutChanged 内部槽，挂在其后保证 reset 时视图
        // 先清掉旧内部状态，expandSaved 的 setRootIndex/expand 不会踩 stale
        // viewItems（旧模型 WatchItem 已销毁 → Qt6Widgets 里 0xc0000005）
        if (model && m_spec.kind <= 1 && model != m_connectedModel) {
            m_connectedModel = model;
            m_expandConns.append(connect(model, &QAbstractItemModel::layoutChanged,
                    this, &DebugViewWidget::expandSaved));
            m_expandConns.append(connect(model, &QAbstractItemModel::modelReset,
                    this, &DebugViewWidget::expandSaved));
            if (auto *watchModel = qobject_cast<Debugger::Internal::WatchModelBase *>(model)) {
                m_expandConns.append(connect(watchModel,
                        &Debugger::Internal::WatchModelBase::updateFinished,
                        this, &DebugViewWidget::expandSaved));
            }
        }
        refreshRoot();
        if (model)
            expandSaved();
    }

    Debugger::Internal::DebuggerEngine *boundEngine() const override { return m_engine.data(); }

protected:
    // 停点更新后按 model 记住的展开状态还原（原生视图同行为）
    void expandSaved()
    {
        refreshRoot();
        const QAbstractItemModel *model = m_tree->model();
        if (!model)
            return;
        std::function<void(const QModelIndex &)> scan = [&](const QModelIndex &parent) {
            for (int row = 0; row < model->rowCount(parent); ++row) {
                const QModelIndex idx = model->index(row, 0, parent);
                if (idx.data(Debugger::LocalsExpandedRole).toBool())
                    m_tree->expand(idx);
                scan(idx);
            }
        };
        scan(m_tree->rootIndex());
    }

private:
    // model reset 会把 rootIndex 打成无效索引 → 五个容器全冒出来；每次刷新重对齐
    void refreshRoot()
    {
        if (m_spec.kind > 1)
            return;
        QAbstractItemModel *model = m_tree->model();
        if (!model)
            return;
        const QModelIndex root = containerIndex(model, m_spec.kind == 0
                                                     ? QStringLiteral("local")
                                                     : QStringLiteral("watch"));
        if (root != m_tree->rootIndex())
            m_tree->setRootIndex(root);
    }

    QTreeView *m_tree = nullptr;
    // QPointer：引擎销毁后旧 model 地址可能被新 model 复用，裸指针会漏挂钩子
    QPointer<QAbstractItemModel> m_connectedModel;
    // D31：expandSaved 挂钩的连接句柄——bind 换 model 时显式断开防串扰
    QVector<QMetaObject::Connection> m_expandConns;
    ViewSpec m_spec;
    QPointer<Debugger::Internal::DebuggerEngine> m_engine;
};

// ============ 寄存器视图（watch 通道镜像）============
// 引擎喂 CPU 寄存器的唯一路径 GdbEngine::reloadRegisters 开头就被
// isRegistersWindowVisible() 一票否决：原生 Registers dock 在 Debugger 视角里
// 收起不显示（debuggerengine.cpp addWindow(..., false, ...)），每个停点引擎都
// 不取寄存器值，registerHandler 的模型永远是空的；而 runCommand 不公开，
// reloadRegisters 的门控又在函数体内，插件没有任何公开通道能触发取值。
// 改走与外设面板相同的 watch 通道：挂一条 ';' 分组的临时 watch 行——
// dumper.py handleWatch 的分组分支无条件 dump 全部子项（不查 expanded 集合），
// 子项名字 = 子表达式（"$r0" 等，watchdata.cpp 的 wname→name 路径），于是每个
// 停点全部寄存器值都会到达 watch 模型。本视图只做镜像表：按名字对号入座，
// 整数统一转 8 位十六进制，浮点/带注解文本原样透传。
QStringList coreRegisterNames(const QString &cpu)
{
    QStringList regs;
    for (int i = 0; i <= 12; ++i)
        regs << QStringLiteral("r%1").arg(i);
    regs << QStringLiteral("sp") << QStringLiteral("lr") << QStringLiteral("pc")
         << QStringLiteral("xpsr") << QStringLiteral("msp") << QStringLiteral("psp")
         << QStringLiteral("primask") << QStringLiteral("basepri")
         << QStringLiteral("faultmask") << QStringLiteral("control");
    // FPU 清单按 -mcpu 给：本插件范围内 cortex-m4（F407 等）都带 fpv4-sp-d16
    if (cpu.startsWith(QLatin1String("cortex-m4"), Qt::CaseInsensitive)) {
        for (int i = 0; i < 32; ++i)
            regs << QStringLiteral("s%1").arg(i);
        regs << QStringLiteral("fpscr");
    }
    return regs;
}

// 标志寄存器是 gdb 的复合 flag 值（"[ Z C T ]"），dumper 的 putItem 序列化不了
// （F407 实测整行 "<no such value>"），强转成 uint 才能进 watch 通道；子项名字
// = 子表达式本身，refresh 按同一函数生成的表达式回查
QString registerExp(const QString &reg)
{
    if (reg == QLatin1String("xpsr") || reg == QLatin1String("control")
        || reg == QLatin1String("fpscr"))
        return QStringLiteral("(unsigned int)$%1").arg(reg);
    return QLatin1Char('$') + reg;
}

class RegistersViewWidget final : public DebugViewBase
{
    Q_OBJECT   // tr() 的 context 落到本类（i18n：无 Q_OBJECT 时 context 是 QObject）

public:
    explicit RegistersViewWidget(const QString &cpu) : m_regNames(coreRegisterNames(cpu))
    {
        setFocusPolicy(Qt::NoFocus);
        m_tree = new QTreeWidget(this);
        m_tree->setColumnCount(2);
        m_tree->setHeaderLabels({tr("寄存器"), tr("值")});
        m_tree->setRootIsDecorated(false);
        m_tree->header()->setStretchLastSection(true);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(2, 2, 2, 2);
        layout->addWidget(m_tree);
        buildRows();
    }

    // 引擎切换：清掉旧会话的 iname（watchHandler 随引擎销毁，行已不在），重挂
    void bind(Debugger::Internal::DebuggerEngine *engine) override
    {
        if (m_engine.data() == engine)
            return;
        m_engine = engine;
        m_iname.clear();
        m_exp.clear();
        disconnect(m_modelUpdateConn);
        disconnect(m_modelResetConn);
        m_connectedModel.clear();
        buildRows();
        attach();
    }

    // D32：dock 跨会话常驻复用，寄存器清单必须跟当前工程的 -mcpu 自治——
    // 首次 F5 是 cortex-m3、下次调 m4 工程时要出现 s0~s31/fpscr，反向要撤掉。
    // cpu 没变就不动（避免无谓的行重建 + watch 重挂）。
    void updateCpu(const QString &cpu)
    {
        const QStringList names = coreRegisterNames(cpu);
        if (names == m_regNames)
            return;
        m_regNames = names;
        m_iname.clear();
        m_exp.clear();
        disconnect(m_modelUpdateConn);
        disconnect(m_modelResetConn);
        m_connectedModel.clear();
        buildRows();
        attach();
    }

    Debugger::Internal::DebuggerEngine *boundEngine() const override { return m_engine.data(); }

private:
    void buildRows()
    {
        m_tree->clear();
        for (const QString &name : m_regNames) {
            auto *item = new QTreeWidgetItem(m_tree);
            item->setText(0, name);
            item->setText(1, QStringLiteral("—"));
        }
    }

    void attach()
    {
        auto *engine = m_engine.data();
        if (!engine || !engine->watchHandler() || m_regNames.isEmpty())
            return;
        auto *handler = engine->watchHandler();
        QStringList exprs;
        exprs.reserve(m_regNames.size());
        for (const QString &reg : m_regNames)
            exprs << registerExp(reg);
        m_exp = exprs.join(QLatin1Char(';'));
        // watchExpression 幂等（theWatcherNames 按 exp 查重）；temporary=true
        // 不写 Session，会话结束由 WatchHandler::cleanup 自动摘除
        handler->watchExpression(m_exp, tr("CPU（寄存器）"), true);
        m_iname = handler->watcherName(m_exp);
        auto *model = handler->model();
        m_connectedModel = model;
        m_modelUpdateConn = connect(model, &Debugger::Internal::WatchModelBase::updateFinished,
                                    this, &RegistersViewWidget::refresh);
        m_modelResetConn = connect(model, &QAbstractItemModel::modelReset,
                                   this, &RegistersViewWidget::refresh);
        refresh();
    }

    void refresh()
    {
        auto *engine = m_engine.data();
        if (!engine || !engine->watchHandler() || m_iname.isEmpty())
            return;
        QAbstractItemModel *model = engine->watchHandler()->model();
        // watch 容器行 → 本分组行 → 子行按名字对号入座（名字 = "$r0" 等）
        QHash<QString, QModelIndex> byName;
        for (int r = 0; r < model->rowCount(); ++r) {
            const QModelIndex container = model->index(r, 0);
            if (container.data(Debugger::LocalsINameRole).toString() != QLatin1String("watch"))
                continue;
            for (int c = 0; c < model->rowCount(container); ++c) {
                const QModelIndex row = model->index(c, 0, container);
                if (row.data(Debugger::LocalsINameRole).toString() != m_iname)
                    continue;
                for (int k = 0; k < model->rowCount(row); ++k) {
                    const QModelIndex child = model->index(k, 0, row);
                    byName.insert(child.data(Debugger::LocalsNameRole).toString(), child);
                }
                break;
            }
            break;
        }
        if (byName.isEmpty())
            return; // 首次 dump 还没回来，保持 "—"
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = m_tree->topLevelItem(i);
            const auto it = byName.constFind(registerExp(item->text(0)));
            if (it == byName.cend())
                continue;
            item->setText(1, formatValue(it->siblingAtColumn(
                                 Debugger::Internal::WatchModelBase::ValueColumn)));
        }
    }

    static QString formatValue(const QModelIndex &valueIdx)
    {
        const QString raw = valueIdx.data(Qt::DisplayRole).toString();
        if (raw.isEmpty())
            return QStringLiteral("—");
        bool ok = false;
        const quint64 v = raw.toULongLong(&ok, 0);
        if (!ok)
            return raw;
        return QStringLiteral("0x%1").arg(v, 8, 16, QLatin1Char('0'));
    }

    QStringList m_regNames;
    QString m_exp;
    QString m_iname;
    QTreeWidget *m_tree = nullptr;
    QPointer<QAbstractItemModel> m_connectedModel;
    QMetaObject::Connection m_modelUpdateConn;
    QMetaObject::Connection m_modelResetConn;
    QPointer<Debugger::Internal::DebuggerEngine> m_engine;
};

QHash<QString, DebugViewBase *> s_views;

// 本插件 dock 登记表：name → dock（跨会话常驻，挂 QtC 主窗）
QHash<QString, QDockWidget *> s_docks;
// 已按记忆摆放过位置的 dock 名（首次创建时判定，决定要不要用默认组合）
QSet<QString> s_fromMemory;

// Qt Creator 20 → 21：`PerspectivesView::mainWindow()` 由静态成员函数改为实例方法。
// 用 `instance()->mainWindow()` 单一写法兼容两版（20 的静态函数允许经实例调用），
// 并在此统一判空——21 的 `instance()` 在早期初始化阶段可能返回 nullptr。
static Utils::FancyMainWindow *mcuMainWindow()
{
    auto *view = Core::PerspectivesView::instance();
    return view ? view->mainWindow() : nullptr;
}

} // namespace

QDockWidget *ensureMcuDock(const QString &name, const QString &title)
{
    if (QDockWidget *existing = s_docks.value(name))
        return existing;
    auto *main = mcuMainWindow();
    if (!main)
        return nullptr;
    auto *dock = new QDockWidget(title, main);
    dock->setObjectName(QStringLiteral("McuPack.Dock.") + name);
    s_docks.insert(name, dock);

    // 区位/显隐/浮动几何按名字记忆。全部是被动记录（回调里只写设置、不改
    // 布局），不会重入 QMainWindowLayout —— 外设窗口闪退的教训
    const QString keyBase = QStringLiteral("McuPack/Dock/%1/").arg(name);
    auto *settings = Core::ICore::settings();
    const bool hasMemory = settings->contains(Utils::keyFromString(keyBase + "Area"));
    if (hasMemory)
        s_fromMemory.insert(name);
    const int area = settings->value(Utils::keyFromString(keyBase + "Area"),
                                     int(Qt::RightDockWidgetArea)).toInt();
    const bool checked = settings->value(Utils::keyFromString(keyBase + "Checked"), true).toBool();
    const bool floating = settings->value(Utils::keyFromString(keyBase + "Floating"), false).toBool();
    const QByteArray geo = settings->value(Utils::keyFromString(keyBase + "Geometry")).toByteArray();
    main->addDockWidget(Qt::DockWidgetArea(area), dock);
    if (floating && !geo.isEmpty()) {
        dock->setFloating(true);
        dock->restoreGeometry(geo);
    }
    dock->setVisible(checked);

    const auto save = [dock, keyBase] {
        auto *mainWin = mcuMainWindow();
        if (!mainWin)
            return;
        auto *s = Core::ICore::settings();
        // 浮动时 dockWidgetArea 返回 0（非法区位），只在停靠状态刷新区位记忆
        if (!dock->isFloating())
            s->setValue(Utils::keyFromString(keyBase + "Area"),
                        int(mainWin->dockWidgetArea(dock)));
        s->setValue(Utils::keyFromString(keyBase + "Checked"),
                    dock->toggleViewAction()->isChecked());
        s->setValue(Utils::keyFromString(keyBase + "Floating"), dock->isFloating());
        s->setValue(Utils::keyFromString(keyBase + "Geometry"), dock->saveGeometry());
    };
    QObject::connect(dock, &QDockWidget::dockLocationChanged, dock, save);
    QObject::connect(dock, &QDockWidget::topLevelChanged, dock, save);
    QObject::connect(dock->toggleViewAction(), &QAction::toggled, dock, save);
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, dock, save);
    return dock;
}

// v2.130：自 peripherals_panel.cpp 拆来（护栏 800 行纪律）。这两个函数是
// 「dock 壳装配」，与 ensureMcuDock 同族；面板本体（PeripheralsPanel）仍留在
// peripherals_panel.cpp，解析 SVD 后经 dock->setWidget() 塞进来。
QDockWidget *ensurePeripheralsDock()
{
    QDockWidget *dock = ensureMcuDock(QStringLiteral("peripherals"),
                                      Tr::tr("外设寄存器"));
    if (!dock || dock->widget())
        return dock;
    auto *hint = new QLabel(Tr::tr("F5 启动调试后自动载入外设列表"));
    hint->setStyleSheet(QStringLiteral("color: gray;"));
    hint->setAlignment(Qt::AlignCenter);
    dock->setWidget(hint);
    return dock;
}

QAction *peripheralsPanelAction()
{
    // 直接用 dock 的 toggleViewAction：显隐状态全走 Qt 原生通道，不做任何
    // 手动同步（被拼页盖住也发 visibilityChanged(false)，手动同步会重入布局）
    QDockWidget *dock = ensurePeripheralsDock();
    if (!dock)
        return nullptr;
    QAction *action = dock->toggleViewAction();
    action->setText(Tr::tr("外设"));
    action->setToolTip(Tr::tr("显示/隐藏外设寄存器面板（展开外设即把它的寄存器"
                              "挂进观察，收起自动移除）"));
    return action;
}

namespace {

// 原生 dock 里和自制窗口重复的三个（堆栈/局部变量/观察）在会话开头藏一轮，
// 之后不抢用户的控制权（想用原生的从 QtC「视图」菜单开回来即可）
void hideNativeDuplicateDocks()
{
    static const char *kPrefixes[] = {"Debugger.Dock.Stack.",
                                      "Debugger.Dock.LocalsAndInspector.",
                                      "Debugger.Dock.Watchers."};
    if (auto *main = mcuMainWindow()) {
        const QList<QDockWidget *> docks = main->dockWidgets();
        for (QDockWidget *dock : docks) {
            const QString name = dock->objectName();
            for (const char *prefix : kPrefixes) {
                if (name.startsWith(QLatin1String(prefix)) && dock->isVisible())
                    dock->hide();
            }
        }
    }
}

} // namespace

void createDebugViews(QObject *sessionOwner, const QString &cpu)
{
    // 四个视图 dock（跨会话常驻，挂 QtC 主窗）：拖放组合/拼页/浮动/缩放全走
    // QtC 原生 dock 行为，插件只管内容与首次默认摆放
    for (const ViewSpec &spec : kViewSpecs) {
        const QString name = QLatin1String(spec.name);
        QDockWidget *dock = ensureMcuDock(name, Tr::tr(spec.title));
        if (!dock)
            continue;
        // D32：dock 跨会话常驻——已有寄存器视图要跟当前工程 -mcpu 自治
        // （cpu 变了就地重建清单），不能沿用首次 F5 固化的行集。
        // 其它已有内容（外设 dock 的占位 QLabel 等）保持原样跳过。
        if (QWidget *existing = dock->widget()) {
            if (auto *regs = qobject_cast<RegistersViewWidget *>(existing))
                regs->updateCpu(cpu);
            continue;
        }
        // 寄存器视图走 watch 通道镜像（reloadRegisters 被原生 dock 可见性门控，
        // registerHandler 模型永远空，见 RegistersViewWidget 头注）
        DebugViewBase *widget = nullptr;
        if (spec.kind == 2)
            widget = new RegistersViewWidget(cpu);
        else
            widget = new DebugViewWidget(spec);
        s_views.insert(name, widget);
        dock->setWidget(widget);
    }

    // 首次运行（局部变量视图还没有位置记忆）：局部变量+观察(+外设) 一组、
    // 寄存器+堆栈 一组，两组左右并排。之后完全尊重用户的摆放。
    if (!s_fromMemory.contains("locals")) {
        auto *mainWin = mcuMainWindow();
        QDockWidget *locals = s_docks.value("locals");
        QDockWidget *registers = s_docks.value("registers");
        // mcuMainWindow() 在 21 早期初始化可能返回 nullptr（见 helper 注）；
        // dock 创建失败时 locals/registers 亦为空。首次布局整段跳过即可。
        if (mainWin && locals && registers) {
            mainWin->tabifyDockWidget(locals, s_docks.value("watch"));
            mainWin->splitDockWidget(locals, registers, Qt::Horizontal);
            mainWin->tabifyDockWidget(registers, s_docks.value("stack"));
            if (QDockWidget *periph = s_docks.value("peripherals");
                periph && !s_fromMemory.contains("peripherals"))
                mainWin->tabifyDockWidget(s_docks.value("watch"), periph);
            locals->raise();
            registers->raise();
        }
    }

    // 引擎随会话创建/销毁，500ms 轮询重绑 model（模型在引擎存活期间稳定）
    auto *poll = new QTimer(sessionOwner);
    QObject::connect(poll, &QTimer::timeout, sessionOwner, [] {
        auto *engine = Debugger::Internal::EngineManager::currentEngine().data();
        for (DebugViewBase *widget : std::as_const(s_views)) {
            if (widget->boundEngine() != engine)
                widget->bind(engine);
        }
    });
    poll->start(500);

    // 会话开头 + 每次切回调试模式时藏一轮原生重复 dock（QtC 视角恢复会重弹出来）
    // D67：计数用 hideTimer 的动态属性存（裸 new int(0) 两个 lambda 捕获后无人
    // 释放，每次 F5 泄 4 字节）；hideTimer 挂 sessionOwner 下，生命周期一致。
    auto *hideTimer = new QTimer(sessionOwner);
    hideTimer->setProperty("hideTicks", 0);
    QObject::connect(hideTimer, &QTimer::timeout, sessionOwner, [hideTimer] {
        hideNativeDuplicateDocks();
        const int ticks = hideTimer->property("hideTicks").toInt() + 1;
        hideTimer->setProperty("hideTicks", ticks);
        if (ticks > 100)
            hideTimer->stop();
    });
    QObject::connect(Core::ModeManager::instance(), &Core::ModeManager::currentModeChanged,
                     hideTimer, [hideTimer] {
                         hideTimer->setProperty("hideTicks", 0);
                         if (!hideTimer->isActive())
                             hideTimer->start(300);
                     });
    hideTimer->start(300);
}

QAction *debugViewAction(const QString &name)
{
    // 直接返回 dock 的 toggleViewAction：勾选/关闭/拼页盖住的全部状态同步都走
    // Qt 原生通道（QDockWidget::_q_toggleView），插件侧不做任何同步，杜绝
    // 信号回环在 QMainWindowLayout 布局过程中重入 close() 的崩溃路径
    QDockWidget *dock = s_docks.value(name);
    if (!dock)
        return nullptr;
    QAction *action = dock->toggleViewAction();
    QString title;
    for (const ViewSpec &spec : kViewSpecs) {
        if (name == QLatin1String(spec.name))
            title = Tr::tr(spec.title);
    }
    if (!title.isEmpty())
        action->setText(title);
    return action;
}

} // namespace McuPack::Ide

// AUTOMOC：类在 .cpp 内定义（Q_OBJECT），moc 输出按约定回引
#include "debug_views.moc"
