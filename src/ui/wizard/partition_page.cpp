// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "theme_palette.h"
#include "wizard/partition_bar.h"
#include "wizard/partition_page.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <QEvent>
#include <algorithm>

namespace McuPack::Ui {

namespace {

// 与 ld 脚本/生成的 C 宏一致的 8 位大写十六进制形式
QString hexAddr(quint32 v)
{
    return QStringLiteral("0x%1").arg(v, 8, 16, QLatin1Char('0')).toUpper();
}

// v2.166（M41-①）：状态行颜色走 theme_palette（亮/暗主题自适应），不再硬编码 hex

} // namespace

PartitionPage::PartitionPage(QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("分区布局（可选）"));
    setSubTitle(tr("默认单镜像，和没有这一页完全一样；要 boot + app + 参数区（含双 App OTA）时在这里划。"
                   "地址按代码区（IROM1/startup）校验，非法布局会在本页被拦下，不会带病生成。"));

    m_table = new QTableWidget(0, 4, this);
    m_table->setHorizontalHeaderLabels({tr("名称"), tr("类型"), tr("起始地址"), tr("大小 (KB)")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setMinimumHeight(160);

    // M68-①：可视化分区条（磁盘分区工具的隐喻）。三色区分 boot/app/param，
    // 拖边界改地址——只回写表格，校验仍走 PartitionLayoutValidator。
    m_bar = new PartitionBar(this);

    m_add = new QPushButton(tr("添加分区"), this);
    m_add->setObjectName(QStringLiteral("partitionAdd"));
    m_remove = new QPushButton(tr("删除选中行"), this);
    m_remove->setObjectName(QStringLiteral("partitionRemove"));
    // 行序 = 地址序（起始列是派生值）：上移/下移就是调整分区在 flash 里的位置
    m_moveUp = new QPushButton(tr("上移"), this);
    m_moveUp->setObjectName(QStringLiteral("partitionMoveUp"));
    m_moveUp->setToolTip(tr("把选中分区在地址序里前移（起始地址更靠前）。"));
    m_moveDown = new QPushButton(tr("下移"), this);
    m_moveDown->setObjectName(QStringLiteral("partitionMoveDown"));
    m_moveDown->setToolTip(tr("把选中分区在地址序里后移（起始地址更靠后）。"));
    const QVector<QPair<QString, int>> presets = {
        {tr("预设：单镜像"), PresetSingle},
        {tr("预设：Boot+App+Param"), PresetBootAppParam},
        {tr("预设：双 App OTA"), PresetOta},
    };
    for (const auto &p : presets) {
        auto *btn = new QPushButton(p.first, this);
        btn->setObjectName(QStringLiteral("partitionPreset%1").arg(p.second));
        btn->setEnabled(false);   // 没选器件之前预设没意义（地址无从谈起）
        m_presets << btn;
        connect(btn, &QPushButton::clicked, this, [this, preset = p.second] { applyPreset(preset); });
    }

    m_active = new QComboBox(this);
    m_active->setObjectName(QStringLiteral("partitionActive"));
    m_active->setToolTip(tr(
        "本工程生成的代码（.text/.rodata/拷贝表）落到启动镜像分区：\n"
        "· 选 BOOT：本工程是引导——生成跳转样板 + 运行期表查询，负责把 App 带起来；\n"
        "· 选 App（如 OTA_A）：本工程是应用——代码落到该槽，OTA「更新备用槽」烧的就是这份 bin；\n"
        "· 单镜像工程只有一项，怎么选都一样。"));

    // v2.48 M64-④：RAM 覆写（Keil Target → IRAM1 手改对标）。空 = 取 pack 默认；
    // 只允许缩小（给 boot 共享 RAM 留口），放大由生成器忽略并记 warning。
    m_ramKb = new QLineEdit(this);
    m_ramKb->setObjectName(QStringLiteral("partitionRamKb"));
    m_ramKb->setPlaceholderText(tr("默认取 pack（KB）"));

    // M64-⑤：第二 RAM 块（IRAM2，如 F4 的 CCM）。选器件后按 pack 事实开禁。
    m_ram2Enabled = new QCheckBox(tr("启用第二 RAM 块（IRAM2/CCM，落 .data2/.bss2）"), this);
    m_ram2Enabled->setObjectName(QStringLiteral("partitionRam2"));
    m_ram2Enabled->setEnabled(false);   // 没选器件前不知道有没有
    m_ram2Enabled->setToolTip(
        tr("勾选后链接脚本落 RAM2 区与 .data2/.bss2 段；变量用 __attribute__((section(\".data2\"))) 放进去。"
           "注意 CCM 不宜放栈（DMA 不可达），栈仍在主 RAM。"));

    m_state = new QLabel(this);
    m_state->setObjectName(QStringLiteral("partitionState"));
    m_state->setWordWrap(true);

    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(m_add);
    btnRow->addWidget(m_remove);
    btnRow->addWidget(m_moveUp);
    btnRow->addWidget(m_moveDown);
    btnRow->addStretch(1);
    for (QPushButton *btn : std::as_const(m_presets))
        btnRow->addWidget(btn);

    auto *activeRow = new QHBoxLayout;
    activeRow->addWidget(new QLabel(tr("启动镜像："), this));
    activeRow->addWidget(m_active, 1);

    auto *ramRow = new QHBoxLayout;
    ramRow->addWidget(new QLabel(tr("RAM 覆写 (KB)："), this));
    ramRow->addWidget(m_ramKb);
    ramRow->addWidget(m_ram2Enabled, 1);

    auto *root = new QVBoxLayout(this);
    root->addWidget(m_table);
    root->addWidget(m_bar);
    root->addLayout(btnRow);
    root->addLayout(activeRow);
    root->addLayout(ramRow);
    root->addWidget(m_state);

    connect(m_add, &QPushButton::clicked, this, [this] {
        // 无器件：没有代码区事实可依，走 addPartition 的兜底路径（基址 16K）
        if (!m_hasDevice) {
            addPartition(Domain::PartitionKind::App);
            return;
        }
        const auto *code = m_device.codeMemory();
        if (!code || code->size == 0)
            return;

        // v2.66 定盘：三类型菜单，BOOT ≤ 2 / App ≤ 2（OTA 双槽与引导双 bank
        // 的语义上限），PARAM 不限。落位与上限判定统一在 addPartition(kind)。
        int bootCount = 0;
        int appCount = 0;
        for (int r = 0; r < m_table->rowCount(); ++r) {
            const auto *kc = qobject_cast<const QComboBox *>(m_table->cellWidget(r, 1));
            if (!kc)
                continue;
            switch (Domain::PartitionKind(kc->currentData().toInt())) {
            case Domain::PartitionKind::Boot: ++bootCount; break;
            case Domain::PartitionKind::App: ++appCount; break;
            default: break;
            }
        }
        QMenu menu(m_add);
        auto *bootAct = menu.addAction(tr("boot 分区（最多 2 个）"));
        auto *appAct = menu.addAction(tr("app 分区（最多 2 个）"));
        auto *paramAct = menu.addAction(tr("param 分区（数量不限）"));
        bootAct->setEnabled(bootCount < 2);
        appAct->setEnabled(appCount < 2);
        QAction *chosen = menu.exec(m_add->mapToGlobal(QPoint(0, m_add->height())));
        if (!chosen)
            return;
        if (chosen == bootAct)
            addPartition(Domain::PartitionKind::Boot);
        else if (chosen == appAct)
            addPartition(Domain::PartitionKind::App);
        else
            addPartition(Domain::PartitionKind::Param);
    });

    connect(m_remove, &QPushButton::clicked, this, [this] { removeSelectedRows(); });

    // 行序 = 地址序：上移/下移即位置调整；移完整表重排（起始列自动重算）
    connect(m_moveUp, &QPushButton::clicked, this, [this] {
        const int r = m_table->currentRow();
        if (r < 0) {
            // 点击容量框/类型框不更新 currentRow——eventFilter 已把 FocusIn
            // 映射成选中行；走到这里说明真没有选中，给提示不再静默（L4 实测
            // 「上下移动没反应」= 无选中行静默 return）
            m_state->setText(tr("🟡 先点选要移动的分区（点该行的容量框即可选中），再上移。"));
            m_state->setStyleSheet(statusStyle(statusWarning()));
            return;
        }
        if (r > 0) {
            moveRow(r, r - 1);
        } else {
            // D62：已在首行，上移无效果——给提示，避免与「无选中」同样静默
            m_state->setText(tr("🟡 已是第一个分区，无法再上移。"));
            m_state->setStyleSheet(statusStyle(statusWarning()));
        }
    });
    connect(m_moveDown, &QPushButton::clicked, this, [this] {
        const int r = m_table->currentRow();
        if (r < 0) {
            m_state->setText(tr("🟡 先点选要移动的分区（点该行的容量框即可选中），再下移。"));
            m_state->setStyleSheet(statusStyle(statusWarning()));
            return;
        }
        if (r < m_table->rowCount() - 1) {
            moveRow(r, r + 1);
        } else {
            // D62：已在末行，下移无效果——给提示
            m_state->setText(tr("🟡 已是最后一个分区，无法再下移。"));
            m_state->setStyleSheet(statusStyle(statusWarning()));
        }
    });

    connect(m_table, &QTableWidget::cellChanged, this,
            [this](int, int) { refreshState(); });
    connect(m_ramKb, &QLineEdit::textChanged, this, [this] { refreshState(); });
    connect(m_ram2Enabled, &QCheckBox::toggled, this, [this] { refreshState(); });

    // M68-①：条上的拖动只回写表格；点击块选中对应行（双向定位）
    connect(m_bar, &PartitionBar::edgeMoved, this, &PartitionPage::applyEdgeMove);
    connect(m_bar, &PartitionBar::blockClicked, this,
            [this](int row) { m_table->selectRow(row); });

    refreshState();
}

void PartitionPage::setDevice(const Domain::DeviceDescriptor *device)
{
    m_hasDevice = device != nullptr;
    if (device)
        m_device = *device;
    for (QPushButton *btn : std::as_const(m_presets))
        btn->setEnabled(m_hasDevice);

    // M64-④⑤：占位符按 pack 事实显示 RAM 容量；IRAM2 有则开勾选框
    const auto *dataMem = m_device.dataMemory();
    if (dataMem && dataMem->size > 0)
        m_ramKb->setPlaceholderText(tr("默认取 pack：0x%1 (%2 KB)")
                                        .arg(dataMem->size, 8, 16, QLatin1Char('0'))
                                        .arg(dataMem->size / 1024));
    bool hasRam2 = false;
    if (dataMem) {
        for (const auto &m : m_device.memories) {
            if (m.id.compare(dataMem->id, Qt::CaseInsensitive) == 0)
                continue;
            if (m.id.startsWith(QLatin1String("IRAM"), Qt::CaseInsensitive) && m.size > 0
                && m.start != dataMem->start) {
                hasRam2 = true;
                break;
            }
        }
    }
    if (!hasRam2)
        m_ram2Enabled->setChecked(false);
    m_ram2Enabled->setEnabled(m_hasDevice && hasRam2);
    m_ramKb->setPlaceholderText(m_hasDevice && dataMem ? m_ramKb->placeholderText()
                                                       : tr("默认取 pack（KB）"));

    // M68-①：代码区范围喂给拖动条（无器件 = 整条占位）
    if (const auto *code = m_device.codeMemory(); code && code->size > 0)
        m_bar->setCodeRange(code->start, code->size);
    else
        m_bar->setCodeRange(0, 0);

    refreshState();
}

Domain::PartitionLayout PartitionPage::partitionLayout() const
{
    Domain::PartitionLayout layout;
    QString unused;
    collectLayout(&layout, &unused);
    return layout;
}

quint32 PartitionPage::ramSizeOverride() const
{
    const QString text = m_ramKb->text().trimmed();
    if (text.isEmpty())
        return 0;   // 空 = 取 pack 默认
    bool ok = false;
    const quint32 kb = text.toUInt(&ok, 10);
    return ok ? kb * 1024u : 0;   // 非法值在 ramValid() 拦下
}

bool PartitionPage::useRam2() const
{
    return m_ram2Enabled->isEnabled() && m_ram2Enabled->isChecked();
}

bool PartitionPage::ramValid() const
{
    const QString text = m_ramKb->text().trimmed();
    if (text.isEmpty())
        return true;
    bool ok = false;
    text.toUInt(&ok, 10);
    return ok;
}

bool PartitionPage::isComplete() const
{
    return m_layoutOk;
}

void PartitionPage::addRow(const QString &name, Domain::PartitionKind kind, quint32 start,
                           quint32 sizeKb)
{
    addRowAt(m_table->rowCount(), name, kind, start, sizeKb);
}

// v2.66：按类型添加分区。上限 BOOT≤2 / App≤2（OTA 双槽与引导双 bank 的语义
// 上限，校验器同口径再挡一道）；自动落位 = 表尾追加（行序即地址序），紧贴
// 最后一行终点，容量默认 16 KB 钳到剩余空间。false = 拒绝并给状态行提示。
void PartitionPage::setAddRejectPopup(bool on)
{
    m_addRejectPopup = on;
}

namespace {

// 当前布局一览（名称 类型 大小），给拒绝弹窗用——用户要知道「满在哪」才能决定缩谁
QString layoutSummary(const QTableWidget *table)
{
    QStringList lines;
    for (int r = 0; r < table->rowCount(); ++r) {
        const auto *kind = qobject_cast<const QComboBox *>(table->cellWidget(r, 1));
        const auto *box = qobject_cast<const QSpinBox *>(table->cellWidget(r, 3));
        if (!table->item(r, 0) || !kind || !box)
            continue;
        lines << QStringLiteral("· %1（%2）%3 KB")
                     .arg(table->item(r, 0)->text().trimmed(), kind->currentText())
                     .arg(box->value());
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace

bool PartitionPage::addPartition(Domain::PartitionKind kind)
{
    QString base;
    int limit = 0;
    switch (kind) {
    case Domain::PartitionKind::Boot:
        base = QStringLiteral("BOOT");
        limit = 2;
        break;
    case Domain::PartitionKind::App:
        base = QStringLiteral("APP");
        limit = 2;
        break;
    default:
        base = QStringLiteral("PARAM");
        limit = 0;   // 不限
        break;
    }

    if (limit > 0) {
        int count = 0;
        for (int r = 0; r < m_table->rowCount(); ++r) {
            const auto *kc = qobject_cast<const QComboBox *>(m_table->cellWidget(r, 1));
            if (kc && Domain::PartitionKind(kc->currentData().toInt()) == kind)
                ++count;
        }
        if (count >= limit) {
            const QString msg = tr("%1 类型分区已达上限（%2 个）——OTA 双槽/引导双 bank"
                                   "的语义边界，请先删除或重新生成工程。")
                                    .arg(base)
                                    .arg(limit);
            m_state->setText(tr("🟡 %1").arg(msg));
            m_state->setStyleSheet(statusStyle(statusWarning()));
            if (m_addRejectPopup)
                QMessageBox::information(this, tr("无法添加分区"), msg);
            return false;
        }
    }

    // 无器件：没有代码区事实可依，落基址 16K，合法性在选器件后校验
    if (!m_hasDevice) {
        for (int n = 1;; ++n) {
            const QString candidate = n == 1 ? base : QStringLiteral("%1%2").arg(base).arg(n);
            bool taken = false;
            for (int r = 0; r < m_table->rowCount(); ++r) {
                if (m_table->item(r, 0)->text().compare(candidate, Qt::CaseInsensitive) == 0) {
                    taken = true;
                    break;
                }
            }
            if (!taken) {
                addRow(candidate, kind, 0x08000000u, 16);
                break;
            }
        }
        refreshState();
        return true;
    }
    const auto *code = m_device.codeMemory();
    if (!code || code->size == 0)
        return false;

    // 自动落位：行序 = 地址序，表尾追加 → 紧贴最后一行终点
    quint32 cursor = code->start;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (!m_table->item(r, 2))
            continue;
        QString hex = m_table->item(r, 2)->text().trimmed();
        if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
            hex.remove(0, 2);
        quint32 sizeKb = 0;
        if (const auto *box = qobject_cast<const QSpinBox *>(m_table->cellWidget(r, 3)))
            sizeKb = quint32(box->value());
        cursor = hex.toUInt(nullptr, 16) + sizeKb * 1024u;
    }
    const quint32 codeEnd = code->start + code->size;
    if (cursor >= codeEnd || codeEnd - cursor < 1024u) {
        const QString msg = tr("当前布局已占满代码区，剩余空间不足 1 KB，无法新增分区。\n\n"
                               "现布局：\n%1\n\n"
                               "请先把某个分区改小腾出空间，再点「添加分区」；"
                               "要参数区也可以直接勾选上方「含参数区」，自动从 App 尾部切出。")
                               .arg(layoutSummary(m_table));
        m_state->setText(tr("🟡 剩余空间不足 1 KB，无法新增分区（已用到 %1，"
                            "代码区上限 %2）——请先缩小某个分区。")
                             .arg(hexAddr(cursor), hexAddr(codeEnd)));
        m_state->setStyleSheet(statusStyle(statusWarning()));
        if (m_addRejectPopup)
            QMessageBox::information(this, tr("代码区已满，无法添加分区"), msg);
        return false;
    }
    const quint32 sizeKb = std::min<quint32>(16u, (codeEnd - cursor) / 1024u);

    for (int n = 1;; ++n) {
        const QString candidate = n == 1 ? base : QStringLiteral("%1%2").arg(base).arg(n);
        bool taken = false;
        for (int r = 0; r < m_table->rowCount(); ++r) {
            if (m_table->item(r, 0)->text().compare(candidate, Qt::CaseInsensitive) == 0) {
                taken = true;
                break;
            }
        }
        if (!taken) {
            addRow(candidate, kind, cursor, sizeKb);
            break;
        }
    }
    refreshState();
    return true;
}

void PartitionPage::addRowAt(int row, const QString &name, Domain::PartitionKind kind,
                             quint32 start, quint32 sizeKb)
{
    row = qBound(0, row, m_table->rowCount());
    m_table->insertRow(row);

    {
        const QSignalBlocker blocker(m_table);
        m_table->setItem(row, 0, new QTableWidgetItem(name));
        // 起始地址是派生值（紧贴前一行 / 参数区贴顶），恒只读——几何输入走
        // 容量与拖动条，手改这里只会被下次重排吞掉（L4 用户实测的「改了没变化」）
        auto *startItem = new QTableWidgetItem(hexAddr(start));
        startItem->setFlags(startItem->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(row, 2, startItem);
    }

    auto *kindCombo = new QComboBox(m_table);
    kindCombo->addItem(tr("boot"), int(Domain::PartitionKind::Boot));
    kindCombo->addItem(tr("app"), int(Domain::PartitionKind::App));
    kindCombo->addItem(tr("param"), int(Domain::PartitionKind::Param));
    {
        const QSignalBlocker blocker(kindCombo);
        kindCombo->setCurrentIndex(int(kind));
    }
    connect(kindCombo, &QComboBox::currentIndexChanged, this, [this](int) { refreshState(); });
    kindCombo->installEventFilter(this);   // 点类型下拉也选中所在行
    m_table->setCellWidget(row, 1, kindCombo);

    auto *sizeBox = new QSpinBox(m_table);
    sizeBox->setRange(1, 65536);
    sizeBox->setFrame(false);
    {
        const QSignalBlocker blocker(sizeBox);
        sizeBox->setValue(int(sizeKb));
    }
    // 行号必须运行时反查：捕获构造时的行会在 moveRow/删行/重建后过期
    // （relayoutFrom 指错行 → 满布局钳错行、「改了弹回」，L4 实测）。
    // 点击容量框同时选中所在行（FocusIn eventFilter），上移/下移与高亮一致。
    connect(sizeBox, &QSpinBox::valueChanged, this, [this, sizeBox](int) {
        // D63：用户主动改了大小，载入时的非整 KB 警告就过时了——清掉
        const int row = rowOfWidget(sizeBox);
        if (row >= 0)
            if (auto *nameItem = m_table->item(row, 0))
                m_nonKbPartitions.removeAll(nameItem->text());
        relayoutFrom(row);
    });
    sizeBox->installEventFilter(this);
    // 真正接收键盘焦点的是内部 QLineEdit（lineEdit() 是 protected，findChild 取）
    if (auto *editor = sizeBox->findChild<QLineEdit *>())
        editor->installEventFilter(this);
    m_table->setCellWidget(row, 3, sizeBox);
}

int PartitionPage::rowOfWidget(const QWidget *w) const
{
    if (!w)
        return -1;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        for (int c = 0; c < m_table->columnCount(); ++c) {
            if (m_table->cellWidget(r, c) == w)
                return r;
        }
    }
    return -1;
}

bool PartitionPage::eventFilter(QObject *obj, QEvent *ev)
{
    if (ev->type() == QEvent::FocusIn) {
        // 焦点可能落在 cellWidget 或其内部子控件（spinbox 的 QLineEdit）——
        // 沿父链找到 cellWidget 再映射行
        for (const QObject *o = obj; o; o = o->parent()) {
            const auto *w = qobject_cast<const QWidget *>(o);
            if (!w)
                break;
            const int r = rowOfWidget(w);
            if (r >= 0) {
                m_table->selectRow(r);
                break;
            }
        }
    }
    return QWizardPage::eventFilter(obj, ev);
}

// 行重排 = 位置调整：行序即地址序，移完整表重排把起始列重算一遍。
// 控件不搬运——重建（addRowAt）保证信号连接与只读标志完好。
void PartitionPage::moveRow(int from, int to)
{
    if (from < 0 || from >= m_table->rowCount())
        return;
    to = qBound(0, to, m_table->rowCount() - 1);
    if (from == to)
        return;
    const QString name = m_table->item(from, 0)->text().trimmed();
    const auto *kc = qobject_cast<const QComboBox *>(m_table->cellWidget(from, 1));
    const auto kind = kc ? Domain::PartitionKind(kc->currentData().toInt())
                         : Domain::PartitionKind::App;
    const auto *box = qobject_cast<const QSpinBox *>(m_table->cellWidget(from, 3));
    const quint32 sizeKb = box ? quint32(box->value()) : 1u;
    QString hex = m_table->item(from, 2)->text().trimmed();
    if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
        hex.remove(0, 2);
    const quint32 start = hex.toUInt(nullptr, 16);

    const QSignalBlocker blocker(m_table);
    m_table->removeRow(from);
    addRowAt(to, name, kind, start, int(sizeKb));
    relayoutFrom(-1);
    // 选中跟随分区移动：removeRow 移的正是当前选中行，Qt 会把 current 清成
    // -1 或挪到邻近行——不显式选回 to，第二次点按钮就作用在错位行上，
    // 表现为「再点一次分区又回去了」（L4 实测）。
    m_table->selectRow(to);
}

void PartitionPage::removeSelectedRows()
{
    QList<QModelIndex> rows;
    if (const auto *sel = m_table->selectionModel())
        rows = sel->selectedRows();
    QList<int> rowIdx;
    for (const QModelIndex &idx : rows)
        rowIdx << idx.row();
    if (rowIdx.isEmpty() && m_table->currentRow() >= 0)
        rowIdx << m_table->currentRow();
    if (rowIdx.isEmpty()) {
        m_state->setText(tr("🟡 先选中要删除的分区行（或点进某一行），再点「删除选中行」。"));
        m_state->setStyleSheet(statusStyle(statusWarning()));
        return;
    }

    // v2.67 删除开放（与添加对称）：至少保留 1 BOOT + 1 APP——多 target 产物
    // 链（ld/CMakeLists/target 集）的最小形态，删空了 compute/校验器都会拒
    int bootAfter = 0;
    int appAfter = 0;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (rowIdx.contains(r))
            continue;
        const auto *kc = qobject_cast<const QComboBox *>(m_table->cellWidget(r, 1));
        if (!kc)
            continue;
        const auto kind = Domain::PartitionKind(kc->currentData().toInt());
        if (kind == Domain::PartitionKind::Boot)
            ++bootAfter;
        else if (kind == Domain::PartitionKind::App)
            ++appAfter;
    }
    if (bootAfter == 0 || appAfter == 0) {
        const QString msg = tr("至少要保留 1 个 BOOT 分区与 1 个 App 分区"
                               "（多 target 工程的最小形态）——当前选择会删空其中一类。");
        m_state->setText(tr("🟡 %1").arg(msg));
        m_state->setStyleSheet(statusStyle(statusWarning()));
        if (m_addRejectPopup)
            QMessageBox::information(this, tr("无法删除分区"), msg);
        return;
    }

    const QSignalBlocker blocker(m_table);
    std::sort(rowIdx.begin(), rowIdx.end(), std::greater<int>());
    for (int r : rowIdx)
        m_table->removeRow(r);
    // 删行留缝 → 全表补缝重排（行序 = 地址序，与 moveRow 同口径），不然
    // 中间行删除后下半区悬空，下一次「添加分区」的落位会跟着悬空地址走
    relayoutFrom(-1);
    refreshState();
}

void PartitionPage::applyPreset(int preset)
{
    if (preset == PresetSingle) {
        const QSignalBlocker blocker(m_table);
        m_table->clearContents();
        m_table->setRowCount(0);
        refreshState();
        return;
    }
    if (!m_hasDevice)
        return;
    const auto *code = m_device.codeMemory();
    if (!code || code->size == 0)
        return;
    const quint32 base = code->start;
    const quint32 total = code->size;

    {
        const QSignalBlocker blocker(m_table);
        m_table->clearContents();
        m_table->setRowCount(0);
    }

    if (preset == PresetBootAppParam) {
        // BOOT 16K + APP 其余 + PARAM 16K；不足 48 KB 放不下这条预设，不硬塞
        if (total < 48u * 1024u) {
            m_layoutOk = false;
            m_state->setText(tr("🟡 代码区 %1 KB 放不下 16K boot + 16K param，请手动划或换器件。")
                                 .arg(total / 1024));
            emit completeChanged();
            return;
        }
        addRow(QStringLiteral("BOOT"), Domain::PartitionKind::Boot, base, 16);
        addRow(QStringLiteral("APP"), Domain::PartitionKind::App, base + 0x4000,
               (total - 32u * 1024u) / 1024u);
        addRow(QStringLiteral("PARAM"), Domain::PartitionKind::Param, base + total - 0x4000, 16);
        setActiveImage(QStringLiteral("APP"));
    } else {
        // 双 App OTA：BL 16K，剩余对半；对半不齐时后半区吃掉余数
        const quint32 appSize = (total - 16u * 1024u) / 2u;
        if (appSize < 512u) {
            m_layoutOk = false;
            m_state->setText(tr("🟡 代码区 %1 KB 划不出两个 App 区，请手动划或换器件。")
                                 .arg(total / 1024));
            emit completeChanged();
            return;
        }
        addRow(QStringLiteral("BOOT"), Domain::PartitionKind::Boot, base, 16);
        addRow(QStringLiteral("OTA_A"), Domain::PartitionKind::App, base + 0x4000,
               appSize / 1024u);
        addRow(QStringLiteral("OTA_B"), Domain::PartitionKind::App, base + 0x4000 + appSize,
               (total - 16u * 1024u - appSize) / 1024u);
        setActiveImage(QStringLiteral("OTA_A"));
    }
    refreshState();
}

void PartitionPage::setActiveImage(const QString &name)
{
    refreshActiveCombo();
    const int idx = m_active->findText(name);
    if (idx < 0)
        return;
    const QSignalBlocker blocker(m_active);
    m_active->setCurrentIndex(idx);
}

void PartitionPage::loadLayout(const Domain::PartitionLayout &layout,
                               quint32 ramSizeOverrideBytes, bool useRam2)
{
    // RAM 覆写与第二 RAM 块同源于工程存档（v2.48 M64-④⑤），随布局一起还原
    if (ramSizeOverrideBytes > 0)
        m_ramKb->setText(QString::number(ramSizeOverrideBytes / 1024u));
    if (useRam2 && m_ram2Enabled->isEnabled())
        m_ram2Enabled->setChecked(true);
    {
        const QSignalBlocker blocker(m_table);
        m_table->clearContents();
        m_table->setRowCount(0);
    }
    // 页面的数据模型是 KB 粒度（大小旋钮、预设、collectLayout 都是 KB）——
    // 生成工程经校验器的 512 对齐 + 预设/旋钮只产整 KB。D63：历史存档可能
    // 是 512 粒度（手改 JSON / 旧版生成），整除截断曾静默缩界——记下分区名，
    // refreshState 在状态行明示「保存将缩界」。
    m_nonKbPartitions.clear();
    for (const auto &p : layout.partitions) {
        if (p.size % 1024u != 0)
            m_nonKbPartitions << p.name;
        addRow(p.name, p.kind, p.start, p.size / 1024u);
    }
    // 行序 = 地址序（relayoutFrom 的重排基准）：历史工程存档的分区数组顺序
    // 不保证按地址排列，这里按起始地址归一化，一次到位
    {
        const QSignalBlocker blocker(m_table);
        QVector<QPair<quint32, int>> order;
        for (int r = 0; r < m_table->rowCount(); ++r) {
            QString hex = m_table->item(r, 2)->text().trimmed();
            if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
                hex.remove(0, 2);
            order << qMakePair(hex.toUInt(nullptr, 16), r);
        }
        std::stable_sort(order.begin(), order.end(),
                         [](const auto &a, const auto &b) { return a.first < b.first; });
        bool sorted = true;
        for (int r = 0; r < order.size(); ++r) {
            if (order.at(r).second != r) {
                sorted = false;
                break;
            }
        }
        if (!sorted) {
            // 全部取出再按地址序重插
            struct RowData {
                QString name;
                Domain::PartitionKind kind;
                quint32 start;
                quint32 sizeKb;
            };
            QVector<RowData> rows;
            for (const auto &entry : std::as_const(order)) {
                const int r = entry.second;
                const auto *kc = qobject_cast<const QComboBox *>(m_table->cellWidget(r, 1));
                const auto *box = qobject_cast<const QSpinBox *>(m_table->cellWidget(r, 3));
                rows << RowData{m_table->item(r, 0)->text().trimmed(),
                                kc ? Domain::PartitionKind(kc->currentData().toInt())
                                   : Domain::PartitionKind::App,
                                entry.first,
                                box ? quint32(box->value()) : 1u};
            }
            m_table->clearContents();
            m_table->setRowCount(0);
            for (const auto &rd : rows)
                addRow(rd.name, rd.kind, rd.start, rd.sizeKb);
        }
    }
    if (!layout.activeImage.isEmpty())
        setActiveImage(layout.activeImage);
    refreshState();
}

void PartitionPage::setStructureLocked(bool locked)
{
    m_structureLocked = locked;
    // v2.67 定盘：锁结构 = 锁「现有分区的类型/名字」，添加（三类型，BOOT≤2/
    // App≤2 上限）与删除（守卫保底 ≥1 BOOT + ≥1 APP）与行重排（上移/下移）
    // 仍开放——数量与位置在允许结构内可调，多 target 产物链按行现状动态生成。
    m_add->setVisible(true);
    m_remove->setVisible(true);
    for (QPushButton *btn : std::as_const(m_presets))
        btn->setVisible(!locked);
    m_active->setEnabled(!locked);
    // setFlags 会触发 itemChanged → 页面 refreshState 把启动镜像下拉重新启用——
    // 锁定/解锁的整批改动期间屏蔽表格信号，一次锁到底
    const QSignalBlocker tableBlocker(m_table);
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (auto *item = m_table->item(r, 0)) {
            item->setFlags(locked ? (item->flags() & ~Qt::ItemIsEditable)
                                  : (item->flags() | Qt::ItemIsEditable));
        }
        if (auto *w = m_table->cellWidget(r, 1))
            w->setEnabled(!locked);
    }
}

bool PartitionPage::collectLayout(Domain::PartitionLayout *out, QString *error) const
{
    out->partitions.clear();
    for (int r = 0; r < m_table->rowCount(); ++r) {
        Domain::MemoryPartition p;
        p.name = m_table->item(r, 0)->text().trimmed();
        const auto *kindCombo = qobject_cast<const QComboBox *>(m_table->cellWidget(r, 1));
        if (!kindCombo) {
            if (error)
                *error = tr("第 %1 行类型控件丢失").arg(r + 1);
            return false;
        }
        p.kind = Domain::PartitionKind(kindCombo->currentData().toInt());

        QString hex = m_table->item(r, 2)->text().trimmed();
        if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
            hex.remove(0, 2);
        bool ok = false;
        p.start = hex.toUInt(&ok, 16);
        if (!ok) {
            if (error)
                *error = tr("第 %1 行起始地址不是合法十六进制（形如 0x08004000）").arg(r + 1);
            return false;
        }

        const auto *sizeKb = qobject_cast<const QSpinBox *>(m_table->cellWidget(r, 3));
        if (!sizeKb) {
            if (error)
                *error = tr("第 %1 行大小控件丢失").arg(r + 1);
            return false;
        }
        p.size = quint32(sizeKb->value()) * 1024u;
        out->partitions << p;
    }
    out->activeImage = m_active->currentText();
    return true;
}

void PartitionPage::updateBar()
{
    QVector<PartitionBar::Block> blocks;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (!m_table->item(r, 0) || !m_table->item(r, 2))
            continue;
        PartitionBar::Block b;
        b.row = r;
        b.name = m_table->item(r, 0)->text().trimmed();
        if (const auto *kindCombo = qobject_cast<const QComboBox *>(m_table->cellWidget(r, 1)))
            b.kind = Domain::PartitionKind(kindCombo->currentData().toInt());
        QString hex = m_table->item(r, 2)->text().trimmed();
        if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
            hex.remove(0, 2);
        b.start = hex.toUInt(nullptr, 16);
        if (const auto *box = qobject_cast<const QSpinBox *>(m_table->cellWidget(r, 3)))
            b.size = quint32(box->value()) * 1024u;
        if (b.size > 0)
            blocks << b;
    }
    m_bar->setBlocks(blocks);
}

void PartitionPage::applyEdgeMove(int row, bool startEdge, quint32 addr)
{
    if (row < 0 || row >= m_table->rowCount() || !m_hasDevice)
        return;
    const auto *code = m_device.codeMemory();
    if (!code || code->size == 0)
        return;

    // 行 → [start, end)。地址表是唯一事实，拖动条只是可视化编辑器
    auto rowStartEnd = [this](int r, quint32 *s, quint32 *e) {
        QString hex = m_table->item(r, 2)->text().trimmed();
        if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
            hex.remove(0, 2);
        *s = hex.toUInt(nullptr, 16);
        const auto *box = qobject_cast<const QSpinBox *>(m_table->cellWidget(r, 3));
        *e = *s + (box ? quint32(box->value()) * 1024u : 0u);
    };

    quint32 start = 0, end = 0;
    rowStartEnd(row, &start, &end);
    if (end <= start)
        return;

    // A11：邻居按"地址上最近的一侧"取（不论是否邻接）——邻接粘连双向跟进；
    // 有缝隙时边界在缝隙内自由（不动邻居），吃进邻居则邻居缩到边界。
    // 旧版只认 e == start / s == end 的紧贴邻居，缝隙场景拖过邻居直接重叠。
    int leftNb = -1, rightNb = -1;
    quint32 leftStart = 0, leftEnd = 0, rightStart = 0, rightEnd = 0;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (r == row)
            continue;
        quint32 s = 0, e = 0;
        rowStartEnd(r, &s, &e);
        if (e <= start && (leftNb < 0 || e > leftEnd)) {
            leftNb = r;
            leftStart = s;
            leftEnd = e;
        }
        if (s >= end && (rightNb < 0 || s < rightStart)) {
            rightNb = r;
            rightStart = s;
            rightEnd = e;
        }
    }

    addr &= ~(PartitionBar::kAlign - 1);
    auto *thisSize = qobject_cast<QSpinBox *>(m_table->cellWidget(row, 3));
    auto *thisAddrItem = m_table->item(row, 2);
    if (!thisSize || !thisAddrItem)
        return;

    if (startEdge) {
        const quint32 lo = leftNb >= 0 ? leftStart + PartitionBar::kMinSize : code->start;
        addr = std::min(std::max(addr, lo), end - PartitionBar::kMinSize);
        if (addr < lo)   // 对齐下取可能低于下限（邻居起始未对齐的瞬态）：直接钉回
            addr = lo;
        // 原子写表：逐个写会各自触发一次带中间态的重排（BOOT 已改、APP 起始
        // 未改 → 瞬态越界 → 误钳制）。全部屏蔽信号写完（块作用域结束自动
        // 解锁），最后一次重排到位。
        {
            const QSignalBlocker tableBlocker(m_table);
            const QSignalBlocker thisSizeBlocker(thisSize);
            thisAddrItem->setText(hexAddr(addr));
            thisSize->setValue(int((end - addr) / 1024));
            // 邻接：共享边界双向跟进；缝隙内自由（addr > leftEnd）不动邻居；
            // 吃进邻居（addr < leftEnd）则邻居缩到边界
            if (leftNb >= 0 && (leftEnd == start || addr < leftEnd)) {
                if (auto *nb = qobject_cast<QSpinBox *>(m_table->cellWidget(leftNb, 3))) {
                    const QSignalBlocker nbBlocker(nb);
                    nb->setValue(int((addr - leftStart) / 1024));
                }
            }
        }
    } else {
        const quint32 hi = rightNb >= 0 ? rightEnd - PartitionBar::kMinSize
                                        : code->start + code->size;
        addr = std::min(std::max(addr, start + PartitionBar::kMinSize), hi);
        if (addr > hi)
            addr = hi;
        {
            const QSignalBlocker tableBlocker(m_table);
            const QSignalBlocker thisSizeBlocker(thisSize);
            thisSize->setValue(int((addr - start) / 1024));
            // 邻接：共享边界双向跟进；缝隙内自由（addr < rightStart）不动邻居；
            // 吃进邻居（addr > rightStart）则邻居缩到边界
            if (rightNb >= 0 && (rightStart == end || addr > rightStart)) {
                m_table->item(rightNb, 2)->setText(hexAddr(addr));
                if (auto *nb = qobject_cast<QSpinBox *>(m_table->cellWidget(rightNb, 3))) {
                    const QSignalBlocker nbBlocker(nb);
                    nb->setValue(int((rightEnd - addr) / 1024));
                }
            }
        }
    }
    // 拖完不只落两行：从被拖行起向后紧贴重排（行序 = 地址序），
    // 表格/条/校验一起刷新——只在全部写完后做这一次
    relayoutFrom(row);
}

// M70-⑤-b：编辑一处（拖边界/改容量）→ 其余分区自动重排。规则（v2.66 定盘）：
//  - 第一行 start 不动（一般是 0x08000000 的 boot）；
//  - 所有分区（含 param）按表格行序依次紧贴前一行结束——行序 = 地址序，
//    上移/下移即位置调整；预设布局 param 在最后一行，紧贴后恰为贴顶，行为不变；
//  - 越界处理两级：优先让尾部行（非被编辑行）缩小让位保住编辑值；
//    没人能让位才把被编辑行钳制到最大可用容量并提示范围。
void PartitionPage::relayoutFrom(int changedRow)
{
    if (!m_hasDevice)
        return;
    const auto *code = m_device.codeMemory();
    if (!code || code->size == 0)
        return;

    struct Row {
        quint32 start = 0;
        quint32 sizeKb = 0;
    };
    // 收集 + 全表重排 + 写回。返回推进终点（最后一行的结束地址）。
    auto doRelayout = [this]() {
        QVector<Row> rows;
        rows.reserve(m_table->rowCount());
        for (int r = 0; r < m_table->rowCount(); ++r) {
            Row row;
            if (!m_table->item(r, 2))
                continue;
            QString hex = m_table->item(r, 2)->text().trimmed();
            if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
                hex.remove(0, 2);
            row.start = hex.toUInt(nullptr, 16);
            if (const auto *box = qobject_cast<const QSpinBox *>(m_table->cellWidget(r, 3)))
                row.sizeKb = quint32(box->value());
            rows << row;
        }
        if (rows.isEmpty())
            return quint32(0);

        quint32 cursor = rows.at(0).start;
        for (int r = 0; r < rows.size(); ++r) {
            if (r > 0)
                rows[r].start = cursor;
            cursor = rows.at(r).start + rows.at(r).sizeKb * 1024u;
        }

        for (int r = 0; r < rows.size(); ++r) {
            if (auto *it = m_table->item(r, 2))
                it->setText(hexAddr(rows.at(r).start));
        }
        return cursor;
    };

    quint32 cursorEnd = doRelayout();

    // 越界处理：推进终点超出代码区。
    const quint32 limit = code->start + code->size;
    if (cursorEnd > limit) {
        const quint32 overflowKb = (cursorEnd - limit + 1023u) / 1024u;

        // ① 优先让被编辑行下方的行让位（行序 = 地址序，"前面改、后面跟着动"）：
        // 从最后一行往前逐个缩，每行保底 1 KB，直到吃掉全部溢出。
        // v2.186 修复"改前面锁死"——旧逻辑只试最后一行且要求严格大于溢出
        // （BOOT 48→+16 时尾行恰好 16K 放不下 → 直接钳制弹回），满布局扩 BOOT
        // 必败；现在尾行不够继续吃上一行。v2.186 补丁：让位失败（键入超大值，
        // 全员让位也吃不掉）必须回滚所有已让位行，再走钳制——用户敲 1000 的
        // 语义是"设个上限看看"，不是"把其他分区清空"。
        quint32 remainingKb = overflowKb;
        QStringList shrunk;
        struct Yielded {
            QSpinBox *box = nullptr;
            int prevKb = 0;
        };
        QVector<Yielded> yielded;
        for (int r = m_table->rowCount() - 1; r > changedRow && remainingKb > 0; --r) {
            auto *box = qobject_cast<QSpinBox *>(m_table->cellWidget(r, 3));
            if (!box)
                continue;
            const quint32 sz = quint32(box->value());
            const quint32 give = std::min<quint32>(remainingKb, sz > 1u ? sz - 1u : 0u);
            if (give == 0)
                continue;
            const QSignalBlocker blocker(box);   // 让位不再触发递归重排
            box->setValue(int(sz - give));
            remainingKb -= give;
            yielded << Yielded{box, int(sz)};
            if (auto *item = m_table->item(r, 0))
                shrunk << QStringLiteral("%1 已自动缩至 %2 KB")
                              .arg(item->text().trimmed())
                              .arg(sz - give);
        }
        if (remainingKb == 0) {
            doRelayout();
            updateBar();
            refreshState();
            m_state->setText(tr("🟡 为容纳 %1 的新容量：%2（代码区 %3 KB，布局仍合法）。")
                                 .arg(changedRow >= 0 && m_table->item(changedRow, 0)
                                          ? m_table->item(changedRow, 0)->text().trimmed()
                                          : Tr::tr("该分区"))
                                 .arg(shrunk.join(QStringLiteral("、")))
                                 .arg(code->size / 1024u));
            m_state->setStyleSheet(statusStyle(statusWarning()));
            return;
        }

        // ①' 让位失败：回滚本次让位的所有行，保持其余分区原样再钳制
        for (const Yielded &y : yielded) {
            const QSignalBlocker blocker(y.box);
            y.box->setValue(y.prevKb);
        }

        // ② 没人能让位：钳制被编辑行到最大可用容量
        quint32 otherBytes = 0;
        for (int r = 0; r < m_table->rowCount(); ++r) {
            if (r == changedRow)
                continue;
            if (const auto *box = qobject_cast<const QSpinBox *>(m_table->cellWidget(r, 3)))
                otherBytes += quint32(box->value()) * 1024u;
        }
        const quint32 room = otherBytes < code->size ? (code->size - otherBytes) : 0u;
        int allowedKb = int(room / 1024u);
        if (allowedKb < 1)
            allowedKb = 1;
        QString clampedName;
        if (changedRow >= 0 && changedRow < m_table->rowCount()) {
            if (auto *item = m_table->item(changedRow, 0))
                clampedName = item->text().trimmed();
            if (auto *box = qobject_cast<QSpinBox *>(m_table->cellWidget(changedRow, 3))) {
                const QSignalBlocker blocker(box);   // 钳制不再触发递归重排
                box->setValue(allowedKb);
            }
        }
        doRelayout();

        updateBar();
        refreshState();
        // refreshState 会按合法布局显示绿字，这里覆盖成范围提示——
        // 用户要的是「禁止超出 + 告诉我还剩多少」。
        m_state->setText(tr("🟡 %1 最大可设 %2 KB：其余分区已占 %3 KB / 代码区 %4 KB，"
                            "已按上限钳制。")
                             .arg(clampedName.isEmpty() ? Tr::tr("该分区") : clampedName)
                             .arg(allowedKb)
                             .arg(otherBytes / 1024u)
                             .arg(code->size / 1024u));
        m_state->setStyleSheet(statusStyle(statusWarning()));
        return;
    }

    updateBar();
    refreshState();
}

void PartitionPage::refreshActiveCombo()
{
    const QString prev = m_active->currentText();
    {
        const QSignalBlocker blocker(m_active);
        m_active->clear();
        for (int r = 0; r < m_table->rowCount(); ++r) {
            const auto *kindCombo = qobject_cast<const QComboBox *>(m_table->cellWidget(r, 1));
            if (!kindCombo)
                continue;
            const auto kind = Domain::PartitionKind(kindCombo->currentData().toInt());
            if (kind == Domain::PartitionKind::Boot || kind == Domain::PartitionKind::App)
                m_active->addItem(m_table->item(r, 0)->text().trimmed());
        }
        const int idx = m_active->findText(prev);
        if (idx >= 0)
            m_active->setCurrentIndex(idx);
        else if (m_active->count() > 0)
            // D29：改过名/删过行后旧名找不回——回退首项，别把 -1 空键的
            // activeImage 写进布局（校验器会拒，但 wizard 只在生成时才报）
            m_active->setCurrentIndex(0);
    }
}

void PartitionPage::refreshState()
{
    refreshActiveCombo();
    updateBar();   // M68-①：条永远反映表格现状（含未通过校验的中间态）

    // M64-④：覆写值必须是合法的十进制 KB 数字
    if (!ramValid()) {
        m_layoutOk = false;
        m_state->setText(tr("🔴 RAM 覆写不是合法的 KB 数字（留空 = 默认取 pack）。"));
        m_state->setStyleSheet(statusStyle(statusError()));
        emit completeChanged();
        return;
    }

    Domain::PartitionLayout layout;
    QString err;
    if (!collectLayout(&layout, &err)) {
        m_layoutOk = false;
        m_state->setText(tr("🔴 %1").arg(err));
        m_state->setStyleSheet(statusStyle(statusError()));
        emit completeChanged();
        return;
    }

    if (layout.isEmpty()) {
        m_layoutOk = true;
        m_state->setText(tr("🟢 单镜像（不分区）：与既有行为一致"));
        m_state->setStyleSheet(statusStyle(statusSuccess()));
        emit completeChanged();
        return;
    }

    if (!m_hasDevice) {
        m_layoutOk = false;
        m_state->setText(tr("🟡 已填分区但还没选器件：回上一页选 pack / 器件后才能按代码区校验。"));
        m_state->setStyleSheet(statusStyle(statusWarning()));
        emit completeChanged();
        return;
    }

    QString vErr;
    if (!Domain::PartitionLayoutValidator::validate(layout, m_device, &vErr)) {
        m_layoutOk = false;
        m_state->setText(tr("🔴 %1").arg(vErr));
        m_state->setStyleSheet(statusStyle(statusError()));
        emit completeChanged();
        return;
    }

    quint32 total = 0;
    int bootCount = 0;
    int appCount = 0;
    for (const auto &p : std::as_const(layout.partitions)) {
        total += p.size;
        if (p.kind == Domain::PartitionKind::Boot)
            ++bootCount;
        else if (p.kind == Domain::PartitionKind::App)
            ++appCount;
    }
    // M70-④ / v2.66 泛化定盘：多 target = BOOT≥1 且 App≥1 且（出现第二个
    // BOOT 或第二个 App）；恰好 1 BOOT + 1 App 保持分区单镜像（启动镜像下拉
    // 有语义）。多 target 时下拉语义被多目标取代——禁用并在状态行说明。
    const bool multiTarget =
        bootCount >= 1 && appCount >= 1 && (bootCount > 1 || appCount > 1);
    // D6：结构锁（升级/调整对话框）期间下拉恒禁用——refreshState 被表格编辑
    // 反复触发，不能无条件覆盖 setStructureLocked 的禁用（旧代码锁只写不读，
    // 锁定后一编辑就失效重新启用）。
    m_active->setEnabled(!m_structureLocked && !multiTarget);
    m_layoutOk = true;
    if (multiTarget) {
        QStringList bootNames;
        QStringList appNames;
        for (const auto &p : std::as_const(layout.partitions)) {
            if (p.kind == Domain::PartitionKind::Boot)
                bootNames << p.name.toLower();
            else if (p.kind == Domain::PartitionKind::App)
                appNames << p.name.toLower();
        }
        QStringList targets;
        targets << bootNames << appNames;
        m_state->setText(tr("🟢 %1 个分区共 %2 KB / 代码区 %3 KB；多 target：%4 一次编出"
                            "（每 BOOT/App 分区一个目标，用户代码放 src/boot/ 与 src/app/，"
                            "启动镜像不用选）。")
                             .arg(layout.partitions.size())
                             .arg(total / 1024)
                             .arg(m_device.codeSizeBytes() / 1024)
                             .arg(targets.join(QStringLiteral(".elf / ")) + QStringLiteral(".elf")));
    } else {
        m_state->setText(tr("🟢 %1 个分区共 %2 KB / 代码区 %3 KB；启动镜像 %4。"
                            "生成时链接脚本按分区改写，并额外产出 src/partitions.h。")
                             .arg(layout.partitions.size())
                             .arg(total / 1024)
                             .arg(m_device.codeSizeBytes() / 1024)
                             .arg(layout.activeImage));
    }
    // D63：非整 KB 分区明示缩界后果（页面按 KB 模型只能截断显示；保存即缩界，
    // 请重新生成分区工程或手动改回整 KB）
    if (!m_nonKbPartitions.isEmpty()) {
        m_state->setText(m_state->text() + tr("\n⚠ 分区 %1 载入时大小不足整 KB，"
                                              "已按 KB 取整显示——保存将缩界。")
                             .arg(m_nonKbPartitions.join(QStringLiteral("、"))));
        m_state->setStyleSheet(statusStyle(statusWarning()));
        emit completeChanged();
        return;
    }
    m_state->setStyleSheet(statusStyle(statusSuccess()));
    emit completeChanged();
}

} // namespace McuPack::Ui
