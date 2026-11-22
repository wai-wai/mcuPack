// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "peripherals_panel.h"

#include "debug_views.h"
#include "svd_parser.h"

#include <coreplugin/icore.h>
#include <coreplugin/messagemanager.h>
#include <debugger/debuggerengine.h>
#include <debugger/debuggerinternalconstants.h>
#include <debugger/debuggerprotocol.h>
#include <debugger/enginemanager.h>
#include <debugger/watchhandler.h>
#include <projectexplorer/runcontrol.h>

#include <QAbstractItemModel>
#include <QAction>
#include <QCloseEvent>
#include <QCursor>
#include <QDateTime>
#include <QDebug>
#include <QDockWidget>
#include <QFile>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMoveEvent>
#include <QPointer>
#include <QResizeEvent>
#include <QSet>
#include <QShowEvent>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <utils/qtcsettings.h>

#include <functional>

namespace McuPack::Ide {

namespace {

constexpr int kInameRole = Qt::UserRole + 1; // QTreeWidgetItem 上记 watch iname
constexpr int kAddressRole = Qt::UserRole + 2; // 寄存器绝对地址（不靠显示文本反解析）
constexpr int kBitOffsetRole = Qt::UserRole + 3; // 位域起始位
constexpr int kBitWidthRole = Qt::UserRole + 4;  // 位域位宽

// watch 模型顶层是五个容器行，不是值本身：local/inspect/watch/return/tooltip
bool isRootIName(const QString &iname)
{
    static const QSet<QString> roots{QStringLiteral("local"), QStringLiteral("inspect"),
                                     QStringLiteral("watch"), QStringLiteral("return"),
                                     QStringLiteral("tooltip")};
    return roots.contains(iname);
}

// 位域区间显示文本（对齐原生 dock：单 bit "[19]"，多 bit "[1:0]"）
QString fieldBitRangeText(int offset, int width)
{
    if (width <= 1)
        return QStringLiteral("[%1]").arg(offset);
    return QStringLiteral("[%1:%2]").arg(offset + width - 1).arg(offset);
}

// 外设人工数组的最大元素偏移（按 4 字节对齐寄存器算，K = maxOffset/4 + 1）。
// watchPeripheral / removeStaleWatchRows 共用，保证表达式口径一致
quint64 maxArrayOffset(const App::SvdPeripheral &periph)
{
    quint64 maxOffset = 0;
    for (const App::SvdRegister &reg : periph.registers) {
        if (reg.address >= periph.baseAddress && reg.address % 4 == 0)
            maxOffset = qMax(maxOffset, reg.address - periph.baseAddress);
    }
    return maxOffset;
}

// 寄存器字更新时同步算位域值：(word >> bitOffset) & mask，十六进制显示。
// 解析不了（值还没回来/带注解）就保持 "—"。面板树寄存器行没有位域子行，天然跳过。
void updateFieldChildren(QTreeWidgetItem *regItem, const QString &wordText)
{
    if (regItem->childCount() == 0)
        return;
    bool ok = false;
    const quint64 word = wordText.toULongLong(&ok, 0);
    for (int i = 0; i < regItem->childCount(); ++i) {
        QTreeWidgetItem *fieldItem = regItem->child(i);
        if (!ok) {
            fieldItem->setText(1, QStringLiteral("—"));
            continue;
        }
        const int offset = fieldItem->data(0, kBitOffsetRole).toInt();
        const int width = qMax(1, fieldItem->data(0, kBitWidthRole).toInt());
        const quint64 mask = (width >= 64) ? ~quint64(0) : ((quint64(1) << width) - 1);
        const quint64 fieldValue = (word >> offset) & mask;
        fieldItem->setText(1, QStringLiteral("0x%1").arg(fieldValue, 0, 16));
    }
}

// 人工数组子行 "[k]" → parent 下 (地址-base)/4 == k 的寄存器条目，回填值。
// 面板树和单外设独立窗口共用（外设面板 (地址-base)/4 == k 的寄存器条目）
void mirrorArrayChildItem(QTreeWidgetItem *parent, quint64 base,
                          const QModelIndex &nameIdx, const QModelIndex &valueIdx)
{
    const QString name = nameIdx.data(Qt::DisplayRole).toString();
    if (!name.startsWith(QLatin1Char('[')) || !name.endsWith(QLatin1Char(']')))
        return;
    bool ok = false;
    const int k = name.mid(1, name.size() - 2).toInt(&ok);
    if (!ok || k < 0)
        return;
    const QString value = valueIdx.data(Qt::DisplayRole).toString();
    if (value.isEmpty())
        return;
    for (int i = 0; i < parent->childCount(); ++i) {
        QTreeWidgetItem *regItem = parent->child(i);
        const quint64 addr = regItem->data(0, kAddressRole).value<qulonglong>();
        if (addr >= base && addr % 4 == 0 && (addr - base) / 4 == quint64(k)) {
            regItem->setText(1, value);
            updateFieldChildren(regItem, value);
            return;
        }
    }
}

} // namespace

// 定义在类后面（要访问 PeripheralsPanel 的完整类型）
QAction *peripheralsPanelAction();

class PeripheralsPanel;   // 正式定义在下方（非匿名命名空间，避免歧义）

QString windowLogPath()
{
    return Core::ICore::userResourcePath()
        .stringAppended(QStringLiteral("/mcupack_windows.log"))
        .toFSPathString();
}

void appendWindowLog(const QString &line)
{
    // D9：旧实现用函数级 static QFile 长期持写句柄——诊断导出因共享冲突
    // 读不到该日志（打开失败被静默跳过 → 诊断包永远缺这份日志）、双开 QtC
    // 第二实例写不进、文件无限增长没有轮转。改为每次 open-append-close：
    // 无常驻句柄，导出 / 第二实例 / 外部查看随时可读；写入前按 1 MiB 轮转
    // 一代（.1），日志体量有上限。
    const QString path = windowLogPath();
    constexpr qint64 kWindowLogMaxBytes = 1LL << 20;
    if (QFileInfo::exists(path)
        && QFileInfo(path).size() > kWindowLogMaxBytes) {
        const QString rotated = path + QStringLiteral(".1");
        QFile::remove(rotated);
        QFile::rename(path, rotated);
    }
    QFile logFile(path);
    if (!logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;   // 目录不可写等：静默放弃（日志是尽力而为，不打扰用户）
    logFile.write(QStringLiteral("[%1] %2\n")
                      .arg(QDateTime::currentDateTime().toString(
                               QStringLiteral("MM-dd hh:mm:ss")),
                           line)
                      .toUtf8());
}

namespace {

// 外设面板挂进观察的条目（watch.*）：hex/dec 全局切换只管 变量+观察窗口，
// 外设寄存器保持原样不参与
QSet<QString> panelTrackedINames();

// 全局格式切换：对 局部变量（local.*）+ 观察（watch.*，不含外设寄存器条目）套
// LocalsIndividualFormatRole（WatchModel::setData 里 setIndividualFormat +
// engine->updateLocals()），和条目右键菜单里的"改变值显示格式"同一通道
void applyGlobalValueFormat(bool hex);

QPointer<PeripheralsPanel> s_currentPanel;

} // namespace

QAction *hexDecValueAction()
{
    static QAction *action = [] {
        auto *a = new QAction(Tr::tr("十六进制"));
        a->setToolTip(Tr::tr("切换：局部变量 / 观察窗口的值按十六进制或十进制"
                             "显示（十六进制=勾选，外设寄存器不受影响）"));
        a->setCheckable(true);
        a->setChecked(true);
        QObject::connect(a, &QAction::toggled, a, [](bool hex) {
            applyGlobalValueFormat(hex);
        });
        return a;
    }();
    return action;
}

// 单外设独立寄存器窗口：勾选外设即弹一个，标题带外设名（要求：必须看得出
// 打开的是哪个外设 + 任意多窗口并存）。值经观察通道 [k] 子项镜像
class PeriphViewer final : public QWidget
{
    Q_OBJECT   // tr() 的 context 落到本类（i18n：无 Q_OBJECT 时 context 是 QObject）

public:
    PeriphViewer(const App::SvdPeripheral &periph, QWidget *parent = nullptr)
        : QWidget(parent, Qt::Tool | Qt::WindowStaysOnTopHint)
    {
        setFocusPolicy(Qt::NoFocus);
        const QString base = QStringLiteral("0x%1")
                                 .arg(periph.baseAddress, 8, 16, QLatin1Char('0'))
                                 .toUpper();
        setWindowTitle(Tr::tr("%1 — 外设寄存器（%2）").arg(periph.name, base));
        m_settingsKey = QStringLiteral("McuPack/PeriphViewer/%1/Geometry").arg(periph.name);

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(4, 4, 4, 4);
        m_tree = new QTreeWidget(this);
        m_tree->setColumnCount(3);
        m_tree->setHeaderLabels({tr("名称"), tr("值"), tr("地址")});
        m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        m_tree->setAlternatingRowColors(true);
        m_base = periph.baseAddress;
        for (const App::SvdRegister &reg : periph.registers) {
            auto *regItem = new QTreeWidgetItem(m_tree);
            regItem->setText(0, reg.name);
            regItem->setText(1, tr("—"));
            regItem->setText(2, QStringLiteral("0x%1")
                                   .arg(reg.address, 8, 16, QLatin1Char('0')).toUpper());
            regItem->setData(0, kAddressRole, QVariant::fromValue<qulonglong>(reg.address));
            if (!reg.access.isEmpty())
                regItem->setToolTip(0, tr("访问：%1").arg(reg.access));
            // 有位域的寄存器可展开（有子行才出箭头），无位域的保持叶子
            for (const App::SvdField &field : reg.fields) {
                auto *fieldItem = new QTreeWidgetItem(regItem);
                fieldItem->setText(0, field.name);
                fieldItem->setText(1, tr("—"));
                fieldItem->setText(2, fieldBitRangeText(field.bitOffset, field.bitWidth));
                fieldItem->setData(0, kBitOffsetRole, field.bitOffset);
                fieldItem->setData(0, kBitWidthRole, field.bitWidth);
                fieldItem->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
            }
            if (reg.fields.isEmpty())
                regItem->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
        }
        layout->addWidget(m_tree);
        adjustSize();
        resize(qMax(width(), 340), qMin(height(), 480));
    }

    void setIname(const QString &iname) { m_iname = iname; }
    QString iname() const { return m_iname; }

    std::function<void()> onClosed;   // 用户点窗口关闭钮 → 取消勾选 = 关闭外设

    // 把 watch 行（m_iname 对应的人工数组）的 [k] 子项值镜像进寄存器表
    void syncFromModel(Debugger::Internal::WatchHandler *handler)
    {
        if (!handler || m_iname.isEmpty())
            return;
        const QAbstractItemModel *model = handler->model();
        for (int r = 0; r < model->rowCount(); ++r) {
            const QModelIndex root = model->index(r, 0);
            if (root.data(Debugger::LocalsINameRole).toString() != QLatin1String("watch"))
                continue;
            for (int row = 0; row < model->rowCount(root); ++row) {
                const QModelIndex child = model->index(row, 0, root);
                if (child.data(Debugger::LocalsINameRole).toString() != m_iname)
                    continue;
                const QAbstractItemModel *m = child.model();
                for (int k = 0; k < m->rowCount(child); ++k) {
                    mirrorArrayChildItem(m_tree->invisibleRootItem(), m_base,
                                         m->index(k, 0, child),
                                         m->index(k, Debugger::Internal::WatchModelBase::ValueColumn,
                                                  child));
                }
            }
        }
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        if (!m_positioned) {
            m_positioned = true;
            // 位置记忆：每个外设窗口按外设名存取；没存过才用面板给的级联位置
            const QByteArray geo = Core::ICore::settings()
                                       ->value(Utils::keyFromString(m_settingsKey))
                                       .toByteArray();
            if (!geo.isEmpty()) {
                const bool ok = restoreGeometry(geo);
                appendWindowLog(Tr::tr("查看窗口还原 %1：geo=%2 结果=%3 pos=%4,%5")
                                    .arg(windowTitle(), QString::number(geo.size()),
                                         QString::number(ok), QString::number(x()),
                                         QString::number(y())));
            } else {
                appendWindowLog(Tr::tr("查看窗口 %1：无保存数据，用级联位置")
                                    .arg(windowTitle()));
            }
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

    void closeEvent(QCloseEvent *event) override
    {
        saveWindowGeometry();
        QWidget::closeEvent(event);
        if (onClosed)
            onClosed();
    }

private:
    void saveWindowGeometry()
    {
        if (!isVisible())
            return;
        Core::ICore::settings()->setValue(Utils::keyFromString(m_settingsKey),
                                          saveGeometry());
    }

    QTreeWidget *m_tree = nullptr;
    quint64 m_base = 0;
    QString m_iname;
    QString m_settingsKey;
    bool m_positioned = false;
};

class PeripheralsPanel final : public QWidget
{
    Q_OBJECT   // tr() 的 context 落到本类（i18n：无 Q_OBJECT 时 context 是 QObject）

public:
    explicit PeripheralsPanel(const QList<App::SvdPeripheral> &peripherals,
                              QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFocusPolicy(Qt::NoFocus);
        s_currentPanel = this;

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(4, 4, 4, 4);
        layout->setSpacing(2);

        auto *topRow = new QHBoxLayout;
        auto *hexButton = new QToolButton(this);
        hexButton->setDefaultAction(hexDecValueAction());
        hexButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        hexButton->setFocusPolicy(Qt::NoFocus);
        auto *hint = new QLabel(tr("勾选外设 = 挂进观察取值 + 打开独立寄存器窗口；"
                                    "右侧明细随左侧选中项显示该外设的寄存器与位域"), this);
        hint->setStyleSheet(QStringLiteral("color: gray;"));
        topRow->addWidget(hexButton);
        topRow->addWidget(hint, 1);
        layout->addLayout(topRow);

        // Keil Peripherals 同款布局：左列外设清单（勾选=打开），右侧明细表
        // 显示选中外设的全部寄存器（可展开看位域，值随停点刷新）
        auto *splitter = new QSplitter(Qt::Horizontal, this);
        splitter->setChildrenCollapsible(false);

        m_tree = new QTreeWidget(splitter);
        m_tree->setColumnCount(2);
        m_tree->setHeaderLabels({tr("外设"), tr("地址")});
        m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        m_tree->setAlternatingRowColors(true);
        m_tree->setRootIsDecorated(false);
        for (const App::SvdPeripheral &periph : peripherals) {
            m_peripherals.insert(periph.name, periph);
            auto *item = new QTreeWidgetItem(m_tree);
            item->setText(0, periph.name);
            item->setText(1, QStringLiteral("0x%1")
                                 .arg(periph.baseAddress, 8, 16, QLatin1Char('0')).toUpper());
            item->setToolTip(0, periph.description);
            // 勾选框 = 打开/关闭外设（Keil 同款交互）：整组挂进观察，可多选
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(0, Qt::Unchecked);
            item->setData(0, kAddressRole, QVariant::fromValue<qulonglong>(periph.baseAddress));
        }
        connect(m_tree, &QTreeWidget::itemChanged, this,
                [this](QTreeWidgetItem *item, int col) {
                    if (col != 0 || item->parent() != nullptr)
                        return;
                    const bool wantOpen = item->checkState(0) == Qt::Checked;
                    const bool isOpen = !item->data(0, kInameRole).toString().isEmpty();
                    if (!wantOpen)
                        m_pendingWatch.remove(item); // 排队期间取消勾选：撤销排队
                    if (wantOpen == isOpen)
                        return;
                    if (wantOpen)
                        watchPeripheral(item);
                    else
                        unwatchPeripheral(item);
                });
        connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] { rebuildDetail(); });
        splitter->addWidget(m_tree);

        auto *rightPane = new QWidget(splitter);
        auto *rightLayout = new QVBoxLayout(rightPane);
        rightLayout->setContentsMargins(0, 0, 0, 0);
        rightLayout->setSpacing(2);
        m_detailHeader = new QLabel(rightPane);
        m_detailHeader->setStyleSheet(QStringLiteral("color: gray;"));
        m_detail = new QTreeWidget(rightPane);
        m_detail->setColumnCount(4);
        m_detail->setHeaderLabels({tr("名称"), tr("值"), tr("位域"), tr("地址")});
        for (int col = 0; col < 4; ++col)
            m_detail->header()->setSectionResizeMode(col, QHeaderView::ResizeToContents);
        m_detail->setAlternatingRowColors(true);
        rightLayout->addWidget(m_detailHeader);
        rightLayout->addWidget(m_detail, 1);
        splitter->addWidget(rightPane);
        splitter->setStretchFactor(0, 0);
        splitter->setStretchFactor(1, 1);
        splitter->setSizes({190, 440});
        layout->addWidget(splitter, 1);

        m_status = new QLabel(this);
        m_status->setStyleSheet(QStringLiteral("color: gray;"));
        layout->addWidget(m_status);
        updateOpenStatus();
        // 默认选中第一个外设，明细区不空着
        if (m_tree->topLevelItemCount() > 0)
            m_tree->setCurrentItem(m_tree->topLevelItem(0));

        m_viewerSyncTimer.setInterval(50);
        m_viewerSyncTimer.setSingleShot(true);
        connect(&m_viewerSyncTimer, &QTimer::timeout, this, [this] {
            for (auto it = m_viewers.keyBegin(); it != m_viewers.keyEnd(); ++it)
                syncViewer(*it);
        });

        // 面板比引擎先就绪：用户先勾选时拿不到 watch 通道，轮询自愈
        // （引擎可用后补挂观察 + 连值镜像信号 + 清理会话遗留的外设行）。
        // 治愈后停表：整场调试每 500ms 全量扫 watch 模型是持续 CPU 开销，
        // 用户实测表现为仿真时 IDE 卡顿。引擎变化（重开调试/新 RC）时重臂
        auto *selfHeal = new QTimer(this);
        m_selfHeal = selfHeal;
        connect(selfHeal, &QTimer::timeout, this, [this] {
            connectModelOnce();
            if (!watchHandler())
                return;
            // 每拍清遗留行：Session 恢复（loadSessionDataForEngine / start 里的
            // resetWatchers）晚于引擎出现，只清一次会输给竞态。清理器会跳过
            // 当前打开的行，不会重蹈「刚挂上就被删」的覆辙
            removeStaleWatchRows();
            for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
                QTreeWidgetItem *periphItem = m_tree->topLevelItem(i);
                if (periphItem->checkState(0) == Qt::Checked
                    && periphItem->data(0, kInameRole).toString().isEmpty())
                    watchPeripheral(periphItem);
            }
            syncValues();
            if (healed())
                m_selfHeal->stop();
        });
        selfHeal->start(500);
        connect(Debugger::Internal::EngineManager::instance(),
                &Debugger::Internal::EngineManager::currentEngineChanged, this, [this] {
                    connectModelOnce();
                    if (!m_selfHeal->isActive() && !healed())
                        m_selfHeal->start(500);
                });
    }

    // 自愈完成 = watch 通道就绪且没有「勾着但还没挂进观察」的外设
    // （排进 m_pendingWatch 的运行中勾选项算已处理，不算未治愈）
    bool healed()
    {
        if (!m_modelConnected || !watchHandler())
            return false;
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *periphItem = m_tree->topLevelItem(i);
            if (periphItem->checkState(0) == Qt::Checked
                && periphItem->data(0, kInameRole).toString().isEmpty()
                && !m_pendingWatch.contains(periphItem))
                return false;
        }
        return true;
    }

    // 引擎起好后才有 watch 模型：把值镜像信号连到「当前 engine」的模型上。
    // R-P2：标志语义 = 跟随当前 engine，不是"只连一次"——换 engine（重开调试/
    // 换工程/多会话切换）后旧连接挂在旧模型上，新模型值停更。重连时同时清掉
    // 面板侧的观察登记：旧 engine 的 watch 行随其 WatchHandler 销毁，temporary
    // 表达式不落 Session，新 engine 里没有这些行；不清则 healed() 误判已治愈、
    // 自愈表不再重臂，勾选永远挂不回新 engine
    void connectModelOnce()
    {
        auto *engine = Debugger::Internal::EngineManager::currentEngine().data();
        if (!engine || !engine->watchHandler())
            return;
        auto *model = engine->watchHandler()->model();
        if (m_connectedModel == model)
            return;   // 已跟随当前 engine：不重复连
        // 断掉旧模型的残留连接（旧模型多数已随旧 engine 销毁自动断，显式断保险）
        for (const QMetaObject::Connection &connection : m_modelConnections)
            disconnect(connection);
        m_modelConnections.clear();
        m_connectedModel = model;
        m_modelConnected = true;
        // 旧 engine 的 iname 登记全部作废：清 kInameRole 让 healed() 重新判出
        // 「勾着未挂」，currentEngineChanged 重臂自愈后下一拍按新 engine 重挂。
        // 屏蔽 itemChanged，防止清行同步触发 watchPeripheral 重入
        m_openPeripherals.clear();
        m_tree->blockSignals(true);
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *periphItem = m_tree->topLevelItem(i);
            if (!periphItem->data(0, kInameRole).toString().isEmpty())
                periphItem->setData(0, kInameRole, QString());
        }
        m_tree->blockSignals(false);
        m_modelConnections.append(
            connect(model, &QAbstractItemModel::dataChanged, this,
                    [this](const QModelIndex &tl, const QModelIndex &br) {
                        for (int row = tl.row(); row <= br.row(); ++row) {
                            const QModelIndex idx = tl.siblingAtRow(row);
                            mirrorValue(idx);
                        }
                    }));
        m_modelConnections.append(
            connect(model, &QAbstractItemModel::modelReset, this,
                    &PeripheralsPanel::syncValues));
        // WatchModelBase::updateFinished：每个停点刷新完成
        m_modelConnections.append(
            connect(model, &Debugger::Internal::WatchModelBase::updateFinished, this,
                    &PeripheralsPanel::syncValues));
    }

    QSet<QString> trackedINames() const
    {
        return QSet<QString>(m_openPeripherals.keyBegin(), m_openPeripherals.keyEnd());
    }

protected:
    // 区位/显隐由所在 QDockWidget（QtC 主窗原生 dock）管理，这里不做任何
    // 窗口事件处理——dock 信号链里改布局会重入 QMainWindowLayout（闪退教训）

private:
    static Debugger::Internal::WatchHandler *watchHandler()
    {
        auto *engine = Debugger::Internal::EngineManager::currentEngine().data();
        return engine ? engine->watchHandler() : nullptr;
    }

    // 目标全速运行中。运行中 -var-create 能建行但值永远取不到（-var-update
    // 一直返回空 value，真机实测），观察必须等停点再挂
    static bool engineRunning()
    {
        auto *engine = Debugger::Internal::EngineManager::currentEngine().data();
        if (!engine)
            return false;
        const Debugger::DebuggerState st = engine->state();
        return st == Debugger::InferiorRunRequested || st == Debugger::InferiorRunOk;
    }

    // 右侧明细表：当前选中外设的全部寄存器（可展开位域）。值由 mirrorValue
    // 按 watch 模型回填，只在停点后变化，不存在高频刷新
    void rebuildDetail()
    {
        m_detail->clear();
        m_detailRegItems.clear();
        m_detailPeripheral.clear();
        QTreeWidgetItem *sel = m_tree->currentItem();
        if (!sel) {
            m_detailHeader->setText(tr("选择左侧外设查看寄存器明细"));
            return;
        }
        const QString name = sel->text(0);
        const App::SvdPeripheral periph = m_peripherals.value(name);
        const bool open = !sel->data(0, kInameRole).toString().isEmpty();
        const QString base = QStringLiteral("0x%1")
                                 .arg(periph.baseAddress, 8, 16, QLatin1Char('0')).toUpper();
        m_detailPeripheral = name;
        m_detailHeader->setText(open
                ? tr("%1 @ %2 — 已打开（停点自动刷新）").arg(name, base)
                : tr("%1 @ %2 — 未打开（勾选左侧外设后取值）").arg(name, base));
        for (const App::SvdRegister &reg : periph.registers) {
            auto *regItem = new QTreeWidgetItem(m_detail);
            regItem->setText(0, reg.name);
            regItem->setText(1, QStringLiteral("—"));
            regItem->setText(3, QStringLiteral("0x%1")
                                   .arg(reg.address, 8, 16, QLatin1Char('0')).toUpper());
            if (!reg.access.isEmpty())
                regItem->setToolTip(0, tr("访问：%1").arg(reg.access));
            for (const App::SvdField &field : reg.fields) {
                auto *fieldItem = new QTreeWidgetItem(regItem);
                fieldItem->setText(0, field.name);
                fieldItem->setText(1, QStringLiteral("—"));
                fieldItem->setText(2, fieldBitRangeText(field.bitOffset, field.bitWidth));
                fieldItem->setData(0, kBitOffsetRole, field.bitOffset);
                fieldItem->setData(0, kBitWidthRole, field.bitWidth);
                fieldItem->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
            }
            if (reg.fields.isEmpty())
                regItem->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
            m_detailRegItems.insert(reg.address, regItem);
        }
        if (open)
            syncValues();
    }

    // 人工数组子行 "[k]" → 寄存器地址 base+4k：回填右侧明细表（若是当前明细
    // 外设）并同步计算位域子行值。独立窗口的镜像走各自的 syncFromModel
    void mirrorArrayChild(const QString &periphName, quint64 base,
                          const QModelIndex &nameIdx, const QModelIndex &valueIdx)
    {
        const QString name = nameIdx.data(Qt::DisplayRole).toString();
        if (!name.startsWith(QLatin1Char('[')) || !name.endsWith(QLatin1Char(']')))
            return;
        bool ok = false;
        const int k = name.mid(1, name.size() - 2).toInt(&ok);
        if (!ok || k < 0)
            return;
        const QString value = valueIdx.data(Qt::DisplayRole).toString();
        if (value.isEmpty())
            return;
        if (periphName == m_detailPeripheral) {
            if (QTreeWidgetItem *regItem = m_detailRegItems.value(base + quint64(k) * 4)) {
                regItem->setText(1, value);
                updateFieldChildren(regItem, value);
            }
        }
    }

    void watchPeripheral(QTreeWidgetItem *periphItem)
    {
        auto *handler = watchHandler();
        if (!handler)
            return;
        connectModelOnce();
        // 运行中勾选：先排队，等下一个停点（updateFinished -> syncValues）
        // 再真正挂观察。立即挂只会得到永远为 "—" 的死行
        if (engineRunning()) {
            if (!m_pendingWatch.contains(periphItem)) {
                m_pendingWatch.insert(periphItem);
                Core::MessageManager::writeFlashing(
                    tr("McuPack：%1 已排队——目标运行中建观察取不到值，"
                       "下一个停点自动打开")
                        .arg(periphItem->text(0)));
            }
            return;
        }
        // 每个外设只占一条观察：人工数组强转（gdb 表达式不支持匿名结构体强转，
        // 已实测）。数组下标 k = (寄存器地址 - 基地址)/4；不满 4 字节对齐的
        // 寄存器（罕见）不进数组，面板值保持 "—"。观察窗口显示 "GPIOA（外设）"
        // 一行，可同时打开多个外设，收起整行移除
        const quint64 base = periphItem->data(0, kAddressRole).value<qulonglong>();
        const quint64 maxOffset = maxArrayOffset(m_peripherals.value(periphItem->text(0)));
        const QString exp = QStringLiteral("*(volatile unsigned int (*)[%1])0x%2")
                                .arg(maxOffset / 4 + 1)
                                .arg(base, 8, 16, QLatin1Char('0'));
        // 先挂表达式再取 iname：watcherName 内部是 theWatcherNames[exp]
        // （operator[] 会把 exp 预插进登记表），先调它会让 watchExpression
        // 命中 contains(exp) 直接早退——观察行根本不创建，面板值永远 "—"。
        // 挂完后 exp 已登记，再取 iname 是纯查询，两者必然一致
        handler->watchExpression(exp, periphItem->text(0) + Tr::tr("（外设）"), true);
        const QString iname = handler->watcherName(exp);
        // 登记为"已展开"（fetchMore → WatchModel::expand → m_expandedINames）：
        // dumper 的 fetchVariables 只对 expanded 集合里登记过的行 dump 子项
        // （dumper.py isExpanded ← appendFormatRequests 发的 expanded 参数），
        // 不登记则人工数组的 [k] 子行永远不生成，明细表全 "—"。集合整场会话
        // 有效（只在 WatchHandler::cleanup 清空），排队自愈路径挂观察时都会
        // 重新走到这里
        handler->fetchMore(iname);
        periphItem->setData(0, kInameRole, iname);
        m_openPeripherals.insert(iname, periphItem);
        // watchExpression 挂行时同步广播的 dataChanged 里本行还没认领（上面
        // 才登记），mirrorValue 会跳过——无害；真正的值镜像靠后续停点刷新。
        // temporary=true：整场调试可用，但 WatchHandler::cleanup 结束会话时把
        // 它从 theWatcherNames 摘掉再 saveWatchers —— 不写进 Session。否则
        // loadSessionDataForEngine 下次启动会按裸表达式恢复（不带名字），且
        // exp 已注册让 watchExpression 早退，面板从此挂不出正常行
        QFont bold = periphItem->font(0);
        bold.setBold(true);
        periphItem->setFont(0, bold);
        Core::MessageManager::writeFlashing(
            tr("McuPack：已打开外设 %1（观察窗口出现同名行；可同时勾选多个外设）")
                .arg(periphItem->text(0)));
        // 每个打开的外设弹一个带外设名标题的独立窗口（多窗口要求）
        PeriphViewer *viewer = m_viewers.value(iname);
        if (!viewer) {
            viewer = new PeriphViewer(m_peripherals.value(periphItem->text(0)), this);
            viewer->setIname(iname);
            viewer->onClosed = [this, iname] {
                if (QTreeWidgetItem *item = m_openPeripherals.value(iname))
                    unwatchPeripheral(item);
            };
            const int n = m_viewers.size();
            const QPoint anchor = QCursor::pos();
            viewer->move(anchor.x() + 40 + n * 30, anchor.y() + 20 + n * 30);
            m_viewers.insert(iname, viewer);
        }
        viewer->show();
        viewer->raise();
        viewer->syncFromModel(handler);
        updateOpenStatus();
        if (m_tree->currentItem() == periphItem)
            rebuildDetail();
    }

    void unwatchPeripheral(QTreeWidgetItem *periphItem)
    {
        const QString iname = periphItem->data(0, kInameRole).toString();
        if (iname.isEmpty())
            return;
        if (auto *handler = watchHandler())
            handler->removeItemByIName(iname);
        m_openPeripherals.remove(iname);
        if (PeriphViewer *viewer = m_viewers.take(iname))
            viewer->deleteLater();
        periphItem->setData(0, kInameRole, QString());
        if (periphItem->checkState(0) != Qt::Unchecked)
            periphItem->setCheckState(0, Qt::Unchecked);
        QFont normal = periphItem->font(0);
        normal.setBold(false);
        periphItem->setFont(0, normal);
        updateOpenStatus();
        rebuildDetail();
    }

    void updateOpenStatus()
    {
        QStringList names;
        for (auto it = m_openPeripherals.cbegin(); it != m_openPeripherals.cend(); ++it)
            names << it.value()->text(0);
        if (names.isEmpty()) {
            m_status->setText(tr("未打开外设：勾选任意外设即打开（可多选）"));
        } else {
            m_status->setText(tr("已打开：%1（取消勾选即移除）").arg(names.join(QStringLiteral("、"))));
        }
    }

    // 清理观察窗口里的外设遗留行。三类都要洗：
    //  * 本插件命名的「X（外设）」（同会话异常残留）
    //  * Session 恢复出来的裸表达式行——持久化只存表达式，恢复走
    //    watchExpression(exp) 不带名字，显示的是表达式本身。两种形态都要认：
    //    人工数组强转（v2.40.1+）和逐寄存器普通强转（v2.40.0，地址按区间判）
    // removeItemByIName 会同步清 theWatcherNames 并 saveWatchers，洗完即把
    // Session 里已持久化的遗留数据永久清掉
    void removeStaleWatchRows()
    {
        auto *handler = watchHandler();
        if (!handler)
            return;
        QSet<QString> ours;
        struct Range { quint64 lo; quint64 hi; };
        QList<Range> ranges;
        for (auto it = m_peripherals.cbegin(); it != m_peripherals.cend(); ++it) {
            const App::SvdPeripheral &periph = it.value();
            ours.insert(periph.name + Tr::tr("（外设）"));
            const quint64 maxOffset = maxArrayOffset(periph);
            ours.insert(QStringLiteral("*(volatile unsigned int (*)[%1])0x%2")
                            .arg(maxOffset / 4 + 1)
                            .arg(periph.baseAddress, 8, 16, QLatin1Char('0')));
            ranges.append({periph.baseAddress, periph.baseAddress + maxOffset + 4});
        }
        const QString legacyCastPrefix = QStringLiteral("*(volatile unsigned int*)0x");
        const QAbstractItemModel *model = handler->model();
        for (int r = 0; r < model->rowCount(); ++r) {
            const QModelIndex root = model->index(r, 0);
            if (root.data(Debugger::LocalsINameRole).toString() != QLatin1String("watch"))
                continue;
            for (int row = model->rowCount(root) - 1; row >= 0; --row) {
                const QModelIndex child = model->index(row, 0, root);
                const QString iname = child.data(Debugger::LocalsINameRole).toString();
                // 正在打开的外设行虽然也命中模式，但它是活动行，跳过
                if (iname.isEmpty() || m_openPeripherals.contains(iname))
                    continue;
                const QString display = child.data(Qt::DisplayRole).toString();
                bool stale = ours.contains(display);
                if (!stale && display.startsWith(legacyCastPrefix)) {
                    bool ok = false;
                    const quint64 addr =
                        QStringView(display).mid(legacyCastPrefix.size()).toULongLong(&ok, 16);
                    if (ok) {
                        for (const Range &rg : ranges) {
                            if (addr >= rg.lo && addr < rg.hi) {
                                stale = true;
                                break;
                            }
                        }
                    }
                }
                if (stale)
                    handler->removeItemByIName(iname);
            }
        }
    }

    // 人工数组子行 → 明细表（mirrorArrayChild 在上面：nameIdx/valueIdx → 地址回填）
    void mirrorValue(const QModelIndex &idx)
    {
        const QString iname = idx.data(Debugger::LocalsINameRole).toString();
        if (m_openPeripherals.contains(iname)) {
            // 外设行本身更新：把整组 [k] 子行镜像一遍
            QTreeWidgetItem *periphItem = m_openPeripherals.value(iname);
            const QString periphName = periphItem->text(0);
            const quint64 base = periphItem->data(0, kAddressRole).value<qulonglong>();
            const QAbstractItemModel *m = idx.model();
            for (int row = 0; row < m->rowCount(idx); ++row) {
                mirrorArrayChild(periphName, base, m->index(row, 0, idx),
                                 m->index(row, Debugger::Internal::WatchModelBase::ValueColumn,
                                          idx));
            }
            scheduleViewerSync();
            return;
        }
        const QString parentIname = idx.parent().data(Debugger::LocalsINameRole).toString();
        if (!m_openPeripherals.contains(parentIname))
            return;
        QTreeWidgetItem *periphItem = m_openPeripherals.value(parentIname);
        mirrorArrayChild(periphItem->text(0),
                         periphItem->data(0, kAddressRole).value<qulonglong>(),
                         idx,
                         idx.siblingAtColumn(Debugger::Internal::WatchModelBase::ValueColumn));
        scheduleViewerSync();
    }

    void syncViewer(const QString &iname)
    {
        PeriphViewer *viewer = m_viewers.value(iname);
        if (!viewer)
            return;
        if (auto *handler = watchHandler())
            viewer->syncFromModel(handler);
    }

    // dataChanged 逐行触发 mirrorValue，若每行都直接 syncViewer（每窗口全量
    // 扫一遍 [k] 子行），一次停点刷新就是 O(N²) 次模型读 + UI 重绘。合并成
    // 50ms 单次全窗扫描：批量更新只付一次代价，肉眼无延迟
    void scheduleViewerSync()
    {
        if (!m_viewerSyncTimer.isActive())
            m_viewerSyncTimer.start();
    }

    // 全表扫一遍 watch 模型，把已缓存值回填面板（停点刷新 / 刚展开时都会调）。
    // 顶部先冲待挂清单：updateFinished 在每个停点刷新完成时触发，把运行中
    // 排队的外设在这里补挂（此刻已停，varobj 能取到值）
    void syncValues()
    {
        if (!m_pendingWatch.isEmpty() && !engineRunning()) {
            const auto pending = m_pendingWatch;
            m_pendingWatch.clear();
            for (QTreeWidgetItem *item : pending) {
                if (item->checkState(0) == Qt::Checked)
                    watchPeripheral(item);
            }
        }
        auto *handler = watchHandler();
        if (!handler || m_openPeripherals.isEmpty())
            return;
        const QAbstractItemModel *model = handler->model();
        std::function<void(const QModelIndex &, int)> scan =
            [&](const QModelIndex &parent, int depth) {
                for (int row = 0; row < model->rowCount(parent); ++row) {
                    const QModelIndex idx = model->index(row, 0, parent);
                    mirrorValue(idx);
                    if (depth > 0)
                        scan(idx, depth - 1);
                }
            };
        scan(QModelIndex(), 2);   // 根行 → 外设行 → [k] 寄存器子行
        scheduleViewerSync();
    }

public:
    ~PeripheralsPanel() override
    {
        const auto viewers = m_viewers;
        m_viewers.clear();
        qDeleteAll(viewers);
    }

private:
    QTreeWidget *m_tree = nullptr;      // 左列：外设清单（勾选=打开）
    QTreeWidget *m_detail = nullptr;    // 右侧：选中外设的寄存器/位域明细
    QLabel *m_detailHeader = nullptr;
    QString m_detailPeripheral;         // 明细当前显示的外设名
    QHash<quint64, QTreeWidgetItem *> m_detailRegItems; // 寄存器地址 → 明细行
    QLabel *m_status = nullptr;
    QHash<QString, QTreeWidgetItem *> m_openPeripherals; // watch iname → 外设树条目
    QHash<QString, PeriphViewer *> m_viewers;            // watch iname → 独立外设窗口
    QHash<QString, App::SvdPeripheral> m_peripherals;    // 名称 → 外设数据（弹窗用）
    QSet<QTreeWidgetItem *> m_pendingWatch;              // 运行中勾选、等停点再挂的外设
    bool m_modelConnected = false;   // 当前 engine 的模型已连接（换 engine 重连）
    QList<QMetaObject::Connection> m_modelConnections; // 值镜像信号连接（换 engine 先断再接）
    QPointer<QAbstractItemModel> m_connectedModel;     // 已连接的模型（判重；QPointer 防悬空比较）
    QTimer m_viewerSyncTimer;           // 独立窗口值同步的合并定时器（50ms 单发）
    QTimer *m_selfHeal = nullptr;       // 自愈轮询（治愈后停，引擎变化时重臂）
};

namespace {

QSet<QString> panelTrackedINames()
{
    return s_currentPanel ? s_currentPanel->trackedINames() : QSet<QString>{};
}

void applyGlobalValueFormat(bool hex)
{
    auto *engine = Debugger::Internal::EngineManager::currentEngine().data();
    if (!engine || !engine->watchHandler())
        return;
    auto *model = engine->watchHandler()->model();
    const int format = hex ? int(Debugger::Internal::HexadecimalIntegerFormat)
                           : int(Debugger::Internal::DecimalIntegerFormat);
    const QSet<QString> skip = panelTrackedINames();
    std::function<void(const QModelIndex &, int)> scan =
        [&](const QModelIndex &parent, int depth) {
            for (int row = 0; row < model->rowCount(parent); ++row) {
                const QModelIndex idx = model->index(row, 0, parent);
                const QString iname = idx.data(Debugger::LocalsINameRole).toString();
                const QString parentIname =
                    idx.parent().data(Debugger::LocalsINameRole).toString();
                // 外设行及其 [k] 子行都不参与 hex/dec 切换（用户要求只管变量+观察）
                if (!isRootIName(iname) && !skip.contains(iname)
                    && !skip.contains(parentIname)) {
                    // D33：WatchModel 对 IndividualFormatRole 的每次 setData 都会
                    // 同步触发一次 engine->updateLocals（一轮 gdb 往返）——N 行 =
                    // N 次。格式已一致的行直接跳过，把重复切换（含来回切）的
                    // 往返风暴压到 0；首次切换仍受 QtC 单行 API 限制（无批量
                    // 通道），如实保留为已知限制。
                    const QVariant current =
                        idx.data(Debugger::LocalsIndividualFormatRole);
                    if (current.isValid() && current.toInt() == format)
                        continue;
                    model->setData(idx, QVariant(format),
                                   Debugger::LocalsIndividualFormatRole);
                }
                if (depth > 0)
                    scan(idx, depth - 1);   // 顶层容器 + 条目 + 条目子项（结构体成员）
            }
        };
    scan(QModelIndex(), 2);
}

} // namespace

// 外设面板 dock：常驻 QtC 主窗的空壳（未启动调试时显示占位提示）。
// createPeripheralsPanel 解析 SVD 成功后把正式面板内容塞进去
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

bool createPeripheralsPanel(QObject *sessionOwner, const QString &svdPath)
{
    QDockWidget *dock = ensurePeripheralsDock();
    if (!dock)
        return false;
    QString error;
    const QList<App::SvdPeripheral> peripherals = App::parseSvdPeripherals(svdPath, &error);
    if (peripherals.isEmpty()) {
        qWarning() << "McuPack:" << qPrintable(error);
        return false;
    }
    if (QWidget *old = dock->widget())
        old->deleteLater();
    auto *panel = new PeripheralsPanel(peripherals);
    dock->setWidget(panel);
    // D34：不自动弹出——头文件契约 :19、工具条注释 debug_toolbar.cpp:232 都明示
    // 「面板不随会话自动弹出，按需显隐」。旧代码这里 show/raise 每次 F5 强弹，
    // 既违契约又冲掉用户上次的显隐记忆。显隐全交给 peripheralsPanelAction 的
    // toggleViewAction（Qt 原生通道，被拼页盖住也正确发 visibilityChanged）。
    if (auto *rc = qobject_cast<ProjectExplorer::RunControl *>(sessionOwner))
        QObject::connect(rc, &ProjectExplorer::RunControl::stopped, panel,
                         &QObject::deleteLater);
    QObject::connect(sessionOwner, &QObject::destroyed, panel, &QObject::deleteLater);
    return true;
}

} // namespace McuPack::Ide

// AUTOMOC：类在 .cpp 内定义（Q_OBJECT），moc 输出按约定回引
#include "peripherals_panel.moc"
