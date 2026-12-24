// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "theme_palette.h"
#include "wizard/template_page.h"

#include "board_presets.h"
#include "settings_store.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

namespace McuPack::Ui {

namespace {

QString ledPinFromSettings(const QString &s)
{
    return s.trimmed().isEmpty() ? QStringLiteral("A5") : s.trimmed();
}

// 用户实测反馈（2026-12-24）：P3 的外设导入勾选区在向导窗口里"显示不全"——
// 内容直接铺在 QWizardPage 上，超过页高度就被底边裁掉，连分组框底边都看不见。
// 加滚动区包住整页内容，并给有界 sizeHint：QWizard 不会为了塞下全部内容把
// 窗口撑出屏幕，用户始终能滚到每个外设勾选框与底部状态提示。
class BoundedScrollArea : public QScrollArea
{
public:
    explicit BoundedScrollArea(QWidget *parent = nullptr)
        : QScrollArea(parent)
    {
        setWidgetResizable(true);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    QSize sizeHint() const override { return QSize(860, 520); }
    QSize minimumSizeHint() const override { return QSize(320, 220); }
};

} // namespace

TemplatePage::TemplatePage(App::SettingsStore &settings, QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("P3 · 模板与时钟"));
    setSubTitle(tr("模板决定源码形态；HSE、栈/堆、printf 串口与 LED 引脚都会写进生成的工程。"));

    m_defaultHse = settings.generate().read().hseHz;
    m_defaultStack = settings.generate().read().stackSize;
    m_defaultHeap = settings.generate().read().heapSize;

    auto *content = new QWidget(this);
    content->setObjectName(QStringLiteral("mcupackTemplateContent"));

    // ---- 模板 ----
    QGroupBox *kindBox = new QGroupBox(tr("模板"), content);
    QVBoxLayout *kindLayout = new QVBoxLayout(kindBox);
    QButtonGroup *group = new QButtonGroup(this);
    const QVector<App::TemplateSpec> specs = App::TemplateCatalog::all();
    for (const App::TemplateSpec &spec : specs) {
        QRadioButton *btn = new QRadioButton(
            spec.implemented ? spec.displayName
                             : Tr::tr("%1（未实现：%2）").arg(spec.displayName,
                                                                      spec.implementedNote),
            kindBox);
        btn->setEnabled(spec.implemented);
        btn->setChecked(spec.kind == TemplateKind::Reg && spec.implemented);
        btn->setProperty("kind", int(spec.kind));
        group->addButton(btn);
        m_kindButtons.append(btn);
        kindLayout->addWidget(btn);
    }

    // ---- 板级预设（v2.127 / M4-3）----
    // 预设只是"填表器"：选中即填充下方既有控件，用户仍可手改任何字段。
    // 列表按器件家族在 setDevice → rebuildBoardPresets 里重建（家族没变不重入）。
    m_boardPreset = new QComboBox(content);
    m_boardPreset->setObjectName(QStringLiteral("mcupackBoardPresetCombo"));
    m_boardPreset->addItem(tr("自定义（手动填写）"), QString());

    // ---- 时钟 ----
    m_hse = new QComboBox(content);
    m_hse->addItem(QStringLiteral("8 MHz"), 8000000);
    m_hse->addItem(QStringLiteral("12 MHz"), 12000000);
    m_hse->addItem(QStringLiteral("16 MHz"), 16000000);
    m_hse->addItem(QStringLiteral("25 MHz"), 25000000);
    m_hse->addItem(tr("自定义"), 0);
    int hseIndex = 0;
    bool hseFound = false;
    for (int i = 0; i < m_hse->count(); ++i) {
        if (m_hse->itemData(i).toUInt() == m_defaultHse) {
            hseIndex = i;
            hseFound = true;
            break;
        }
    }
    // D61：默认频率不在预设档（如 9MHz）时循环不命中，hseIndex 停在 0（8MHz）
    // 且下方旧判断（itemData(0)==0）不成立 → 静默显示 8MHz、自定义值被吞。
    // 未命中任何档且频率非 0 时直接落“自定义”档，让 spinbox 显出真实值。
    if (!hseFound && m_defaultHse != 0)
        hseIndex = m_hse->count() - 1;   // 落到“自定义”
    m_hse->setCurrentIndex(hseIndex);

    m_hseCustom = new QSpinBox(content);
    m_hseCustom->setRange(1, 50);
    m_hseCustom->setSuffix(QStringLiteral(" MHz"));
    m_hseCustom->setValue(int(m_defaultHse / 1000000));
    m_hseCustom->setEnabled(m_hse->currentData().toUInt() == 0);

    QHBoxLayout *hseRow = new QHBoxLayout;
    hseRow->addWidget(m_hse);
    hseRow->addWidget(m_hseCustom);
    hseRow->addStretch(1);

    // ---- 内存 ----
    m_stackKb = new QSpinBox(content);
    m_stackKb->setRange(1, 256);
    m_stackKb->setSuffix(QStringLiteral(" KB"));
    m_stackKb->setValue(int(m_defaultStack / 1024));

    m_heapKb = new QSpinBox(content);
    m_heapKb->setRange(1, 256);
    m_heapKb->setSuffix(QStringLiteral(" KB"));
    m_heapKb->setValue(int(m_defaultHeap / 1024));

    // ---- 串口 ----
    m_uart = new QComboBox(content);
    // 名字与取值都要进 userData：printfUart() 读 currentData()，只放文本的话
    // 选 USART2/3 会拿到空串，生成器静默回退 USART1（审核问题 7）。
    for (const char *u : {"USART1", "USART2", "USART3"})
        m_uart->addItem(QString::fromLatin1(u), QString::fromLatin1(u));
    m_uart->addItem(tr("关闭（不用 printf）"), QStringLiteral("-"));
    const QString defaultUart = settings.generate().read().printfUart;
    for (int i = 0; i < m_uart->count(); ++i) {
        if (m_uart->itemData(i).toString() == defaultUart) {
            m_uart->setCurrentIndex(i);
            break;
        }
    }

    // ---- LED ----
    m_ledPort = new QComboBox(content);
    // 行内有「低电平点亮（阳极接 3.3V）」这种长文案复选框，会把下拉挤到
    // "GPIOA" 显示不全（L4 用户实测）。保住最小可读宽度，超宽弹下拉列表。
    m_ledPort->setMinimumContentsLength(7);
    m_ledPort->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_ledPort->addItem(tr("不点灯"), QStringLiteral("-"));
    for (const char *p : {"A", "B", "C", "D", "E", "F", "G"})
        m_ledPort->addItem(QStringLiteral("GPIO%1").arg(QString::fromLatin1(p)), QString::fromLatin1(p));

    m_ledPin = new QSpinBox(content);
    m_ledPin->setRange(0, 15);

    const QString led = ledPinFromSettings(settings.generate().read().ledPin);
    if (led == QLatin1String("-")) {
        m_ledPort->setCurrentIndex(0);
    } else {
        const QString port = led.left(1);
        bool ok = false;
        const int pin = led.mid(1).toInt(&ok);
        for (int i = 0; i < m_ledPort->count(); ++i) {
            if (m_ledPort->itemData(i).toString() == port)
                m_ledPort->setCurrentIndex(i);
        }
        if (ok)
            m_ledPin->setValue(qBound(0, pin, 15));
    }

    m_ledLow = new QCheckBox(tr("低电平点亮（阳极接 3.3V）"), content);

    m_state = new QLabel(content);
    m_state->setObjectName(QStringLiteral("mcupackTemplateState"));
    m_state->setWordWrap(true);

    // ---- v2.46-B 外设导入 ----
    // 勾选框按外设目录生成；某模板没有的模块（如 LL 的 CAN）在 refreshState 里隐藏。
    // REG 直写没有库可导，整组隐藏。
    // v2.47：目录按器件家族给（F4 无 SPL/BKP 行），器件换家族时在 setDevice 重建。
    // v2.186：加 全选/反选（用户实测 15 个框逐个点太苦）——只作用于当前模板
    // 可见的勾选框（isVisibleTo 判定，REG 隐藏态与家族缺模块不误伤）。
    m_periphBox = new QGroupBox(tr("外设导入（随库一起拷进工程并开好配置）"), content);
    m_periphBox->setObjectName(QStringLiteral("mcupackPeriphBox"));
    auto *periphRoot = new QVBoxLayout(m_periphBox);
    auto *periphBtnRow = new QHBoxLayout;
    m_selectAllPeriph = new QPushButton(tr("全选"), m_periphBox);
    m_invertPeriph = new QPushButton(tr("反选"), m_periphBox);
    m_selectAllPeriph->setToolTip(tr("勾选当前模板可用的全部外设（一次全拷进工程）。"));
    m_invertPeriph->setToolTip(tr("把当前模板可见的外设勾选状态全部取反。"));
    periphBtnRow->addWidget(m_selectAllPeriph);
    periphBtnRow->addWidget(m_invertPeriph);
    periphBtnRow->addStretch(1);
    periphRoot->addLayout(periphBtnRow);
    m_periphGrid = new QGridLayout;
    m_periphGrid->setColumnStretch(4, 1);
    periphRoot->addLayout(m_periphGrid);
    rebuildPeripheralChecks(QStringLiteral("f1"));
    connect(m_selectAllPeriph, &QPushButton::clicked, this, [this] {
        for (QCheckBox *cb : std::as_const(m_periphChecks))
            if (cb->isVisibleTo(m_periphBox))
                cb->setChecked(true);
    });
    connect(m_invertPeriph, &QPushButton::clicked, this, [this] {
        for (QCheckBox *cb : std::as_const(m_periphChecks))
            if (cb->isVisibleTo(m_periphBox))
                cb->setChecked(!cb->isChecked());
    });

    // ---- FreeRTOS 集成（阶段三）：默认关闭，零回归 ----
    m_freertosBox = new QGroupBox(tr("FreeRTOS（把官方内核编进生成的工程）"), content);
    m_freertosBox->setObjectName(QStringLiteral("mcupackFreertosBox"));
    m_freertosBox->setCheckable(true);
    m_freertosBox->setChecked(false);
    auto *frtForm = new QFormLayout(m_freertosBox);
    m_freertosCore = new QComboBox(m_freertosBox);
    m_freertosCore->setObjectName(QStringLiteral("mcupackFreertosCore"));
    for (Domain::FreeRtosCore core : {Domain::FreeRtosCore::CM0, Domain::FreeRtosCore::CM3,
                                      Domain::FreeRtosCore::CM4F})
        m_freertosCore->addItem(Domain::freertosCoreToString(core), int(core));
    m_freertosHeap = new QComboBox(m_freertosBox);
    m_freertosHeap->setObjectName(QStringLiteral("mcupackFreertosHeap"));
    for (Domain::FreeRtosHeap h : {Domain::FreeRtosHeap::Heap1, Domain::FreeRtosHeap::Heap2,
                                   Domain::FreeRtosHeap::Heap3, Domain::FreeRtosHeap::Heap4,
                                   Domain::FreeRtosHeap::Heap5})
        m_freertosHeap->addItem(Domain::freertosHeapToString(h), int(h));
    m_freertosClock = new QSpinBox(m_freertosBox);
    m_freertosClock->setObjectName(QStringLiteral("mcupackFreertosClock"));
    m_freertosClock->setRange(1, 1000);
    m_freertosClock->setValue(72);   // MHz，对齐 F103 默认
    m_freertosClock->setSuffix(tr(" MHz"));
    m_freertosHeapKb = new QSpinBox(m_freertosBox);
    m_freertosHeapKb->setObjectName(QStringLiteral("mcupackFreertosHeapKb"));
    m_freertosHeapKb->setRange(1, 1024);
    m_freertosHeapKb->setValue(10);  // KB
    m_freertosHeapKb->setSuffix(tr(" KB"));
    frtForm->addRow(tr("内核："), m_freertosCore);
    frtForm->addRow(tr("heap 策略："), m_freertosHeap);
    frtForm->addRow(tr("CPU 时钟："), m_freertosClock);
    frtForm->addRow(tr("堆大小："), m_freertosHeapKb);
    m_freertosStartScheduler = new QCheckBox(
        tr("main 创建示例任务并启动调度器（默认关闭，由应用代码自行启动）"), m_freertosBox);
    m_freertosStartScheduler->setObjectName(QStringLiteral("mcupackFreertosStartScheduler"));
    m_freertosStartScheduler->setChecked(false);
    frtForm->addRow(QString(), m_freertosStartScheduler);

    // ---- LVGL 集成（全链路）：默认关闭，零回归 ----
    m_lvglBox = new QGroupBox(tr("LVGL（把官方图形库编进生成的工程）"), content);
    m_lvglBox->setObjectName(QStringLiteral("mcupackLvglBox"));
    m_lvglBox->setCheckable(true);
    m_lvglBox->setChecked(false);
    auto *lvForm = new QFormLayout(m_lvglBox);
    m_lvglVersion = new QComboBox(m_lvglBox);
    m_lvglVersion->setObjectName(QStringLiteral("mcupackLvglVersion"));
    for (const QString &v : Domain::lvglSupportedVersions())
        m_lvglVersion->addItem(v, v);
    m_lvglHorRes = new QSpinBox(m_lvglBox);
    m_lvglHorRes->setObjectName(QStringLiteral("mcupackLvglHorRes"));
    m_lvglHorRes->setRange(1, 4096);
    m_lvglHorRes->setValue(64);
    m_lvglVerRes = new QSpinBox(m_lvglBox);
    m_lvglVerRes->setObjectName(QStringLiteral("mcupackLvglVerRes"));
    m_lvglVerRes->setRange(1, 4096);
    m_lvglVerRes->setValue(64);
    m_lvglColorDepth = new QSpinBox(m_lvglBox);
    m_lvglColorDepth->setObjectName(QStringLiteral("mcupackLvglColorDepth"));
    m_lvglColorDepth->setRange(1, 32);
    m_lvglColorDepth->setValue(16);
    m_lvglTheme = new QCheckBox(tr("默认主题"), m_lvglBox);
    m_lvglTheme->setObjectName(QStringLiteral("mcupackLvglTheme"));
    m_lvglTheme->setChecked(true);
    lvForm->addRow(tr("版本："), m_lvglVersion);
    lvForm->addRow(tr("水平分辨率："), m_lvglHorRes);
    lvForm->addRow(tr("垂直分辨率："), m_lvglVerRes);
    lvForm->addRow(tr("颜色深度："), m_lvglColorDepth);
    lvForm->addRow(QString(), m_lvglTheme);

    QFormLayout *form = new QFormLayout;
    form->addRow(tr("板级预设："), m_boardPreset);
    form->addRow(tr("HSE："), hseRow);
    form->addRow(tr("栈："), m_stackKb);
    form->addRow(tr("堆："), m_heapKb);
    form->addRow(tr("printf 串口："), m_uart);
    QHBoxLayout *ledLine = new QHBoxLayout;
    ledLine->addWidget(m_ledPort);
    ledLine->addWidget(new QLabel(tr("引脚"), content));
    ledLine->addWidget(m_ledPin);
    ledLine->addWidget(m_ledLow);
    ledLine->addStretch(1);
    form->addRow(tr("LED："), ledLine);

    QVBoxLayout *root = new QVBoxLayout(content);
    root->setContentsMargins(0, 0, 0, 0);
    root->addWidget(kindBox);
    root->addLayout(form);
    root->addWidget(m_freertosBox);
    root->addWidget(m_lvglBox);
    root->addWidget(m_periphBox);
    root->addWidget(m_state);
    root->addStretch(1);

    auto *scroll = new BoundedScrollArea(this);
    scroll->setObjectName(QStringLiteral("mcupackTemplateScroll"));
    scroll->setWidget(content);
    QVBoxLayout *pageLayout = new QVBoxLayout(this);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(scroll);

    connect(group, &QButtonGroup::idClicked, this, [this, group](int id) {
        if (QAbstractButton *b = group->button(id))
            m_kind = TemplateKind(b->property("kind").toInt());
        refreshState();
    });
    for (QRadioButton *b : m_kindButtons) {
        if (b->isChecked())
            m_kind = TemplateKind(b->property("kind").toInt());
    }

    connect(m_hse, &QComboBox::currentIndexChanged, this, [this] {
        m_hseCustom->setEnabled(m_hse->currentData().toUInt() == 0);
        refreshState();
    });
    connect(m_hseCustom, &QSpinBox::valueChanged, this, &TemplatePage::refreshState);
    connect(m_stackKb, &QSpinBox::valueChanged, this, &TemplatePage::refreshState);
    connect(m_heapKb, &QSpinBox::valueChanged, this, &TemplatePage::refreshState);
    connect(m_uart, &QComboBox::currentIndexChanged, this, &TemplatePage::refreshState);
    connect(m_ledPort, &QComboBox::currentIndexChanged, this, &TemplatePage::refreshState);
    connect(m_ledPin, &QSpinBox::valueChanged, this, &TemplatePage::refreshState);
    // v2.127：activated（用户选定）而非 currentIndexChanged——rebuild 时程序性
    // setCurrentIndex 不回环触发填表，用户选"自定义"也不清手填值
    connect(m_boardPreset, &QComboBox::activated, this, [this](int index) {
        const QString key = m_boardPreset->itemData(index).toString();
        if (key.isEmpty())
            return;   // "自定义"：保持手填
        if (const App::BoardPreset *p = App::boardPresetFor(key))
            applyBoardPreset(*p);
    });

    refreshState();
}

void TemplatePage::rebuildBoardPresets(const QString &familyKey)
{
    if (m_boardFamily == familyKey)
        return;
    m_boardFamily = familyKey;
    // 保住当前选择（同家族换器件不重置用户已选的板子；家族里没有的自然丢弃）
    const QString current = m_boardPreset->currentData().toString();
    QSignalBlocker blocker(m_boardPreset);
    while (m_boardPreset->count() > 1)
        m_boardPreset->removeItem(m_boardPreset->count() - 1);
    int restore = 0;
    const QVector<const App::BoardPreset *> presets = App::boardPresetsForFamily(familyKey);
    for (const App::BoardPreset *p : presets) {
        m_boardPreset->addItem(p->displayName, p->key);
        if (p->key == current)
            restore = m_boardPreset->count() - 1;
    }
    m_boardPreset->setCurrentIndex(restore);
}

void TemplatePage::applyBoardPreset(const App::BoardPreset &preset)
{
    // LED：空端口 = 不点灯（下拉 userData "-" 对应 index 0）
    if (preset.ledPort.isEmpty()) {
        m_ledPort->setCurrentIndex(0);
    } else {
        for (int i = 0; i < m_ledPort->count(); ++i) {
            if (m_ledPort->itemData(i).toString() == preset.ledPort)
                m_ledPort->setCurrentIndex(i);
        }
        m_ledPin->setValue(qBound(0, preset.ledPin, 15));
        m_ledLow->setChecked(preset.ledActiveLow);
    }
    // printf 串口：userData 同域（USART1/2/3/-），不在表里则不动（防静默吞值）
    for (int i = 0; i < m_uart->count(); ++i) {
        if (m_uart->itemData(i).toString() == preset.printfUart) {
            m_uart->setCurrentIndex(i);
            break;
        }
    }
    // HSE：档位命中直接选；不命中落"自定义"档（与 D61 默认值处理同款）
    bool hseHit = false;
    for (int i = 0; i < m_hse->count(); ++i) {
        if (m_hse->itemData(i).toUInt() == preset.hseHz) {
            m_hse->setCurrentIndex(i);
            hseHit = true;
            break;
        }
    }
    if (!hseHit && preset.hseHz != 0) {
        m_hse->setCurrentIndex(m_hse->count() - 1);
        m_hseCustom->setValue(int(preset.hseHz / 1000000));
    }
}

void TemplatePage::rebuildPeripheralChecks(const QString &familyKey)
{
    if (m_periphFamily == familyKey)
        return;
    m_periphFamily = familyKey;
    // 记住旧勾选（跨家族重选器件时尽量保住用户选择，家族里没有的 key 自然丢弃）
    QSet<QString> checked;
    for (QCheckBox *cb : std::as_const(m_periphChecks))
        if (cb->isChecked())
            checked.insert(cb->property("key").toString());
    for (QCheckBox *cb : std::as_const(m_periphChecks))
        cb->deleteLater();
    m_periphChecks.clear();
    const QVector<App::PeripheralModule> catalog =
        App::TemplateCatalog::peripheralCatalog(familyKey);
    for (int i = 0; i < catalog.size(); ++i) {
        QCheckBox *cb = new QCheckBox(catalog.at(i).displayName, m_periphBox);
        cb->setProperty("key", catalog.at(i).key);
        cb->setChecked(checked.contains(catalog.at(i).key));
        connect(cb, &QCheckBox::toggled, this, &TemplatePage::refreshState);
        m_periphChecks.append(cb);
        m_periphGrid->addWidget(cb, i / 4, i % 4);
    }
    refreshState();
}

void TemplatePage::setDevice(const Domain::DeviceDescriptor *device)
{
    m_ramBytes = device ? device->dataSizeBytes() : 0;
    // v2.47：器件家族变了就重建外设勾选区（F4 没有 SPL/BKP/Flash/DbgMcu/Sdio 行）
    // v2.127：板级预设下拉随同一家族事实重建（f1 → BluePill/NUCLEO-F103 …）
    const QString familyKey = device ? App::familyTraitsFor(device->name).key
                                     : QStringLiteral("f1");
    rebuildPeripheralChecks(familyKey);
    rebuildBoardPresets(familyKey);
    refreshState();
}

TemplateKind TemplatePage::kind() const
{
    return m_kind;
}

quint32 TemplatePage::hseHz() const
{
    const uint v = m_hse->currentData().toUInt();
    return v == 0 ? quint32(m_hseCustom->value()) * 1000000u : v;
}

quint32 TemplatePage::stackSize() const
{
    return quint32(m_stackKb->value()) * 1024u;
}

quint32 TemplatePage::heapSize() const
{
    return quint32(m_heapKb->value()) * 1024u;
}

QString TemplatePage::printfUart() const
{
    return m_uart->currentData().toString();
}

QString TemplatePage::ledPort() const
{
    return m_ledPort->currentData().toString();
}

int TemplatePage::ledPin() const
{
    return m_ledPin->value();
}

bool TemplatePage::ledActiveLow() const
{
    return m_ledLow->isChecked();
}

ComponentSelection TemplatePage::componentSelection() const
{
    ComponentSelection out;
    out.freertos.enabled = m_freertosBox->isChecked();
    out.freertos.spec.core = Domain::FreeRtosCore(m_freertosCore->currentData().toInt());
    out.freertos.spec.heap = Domain::FreeRtosHeap(m_freertosHeap->currentData().toInt());
    out.freertos.spec.cpuClockHz = quint32(m_freertosClock->value()) * 1000000u;
    out.freertos.spec.totalHeapSize = quint32(m_freertosHeapKb->value()) * 1024u;
    out.freertos.spec.startScheduler = m_freertosStartScheduler->isChecked();
    // tick/prio/stack 用组件计划默认（1000/32/128），UI 不暴露第二套配置口。
    out.lvgl.enabled = m_lvglBox->isChecked();
    out.lvgl.spec.version = m_lvglVersion->currentData().toString();
    out.lvgl.spec.horRes = quint16(m_lvglHorRes->value());
    out.lvgl.spec.verRes = quint16(m_lvglVerRes->value());
    out.lvgl.spec.colorDepth = quint32(m_lvglColorDepth->value());
    out.lvgl.spec.useDefaultTheme = m_lvglTheme->isChecked();
    return out;
}

QStringList TemplatePage::selectedPeripherals() const
{
    // 只收「勾选了 且 当前模板有」的：从 SPL 切到 REG 再切回来，勾选记忆保留，
    // 但不会把 LL 没有的 CAN 之类漏进请求里。
    QStringList out;
    for (const QCheckBox *cb : m_periphChecks) {
        if (!cb->isChecked())
            continue;
        const auto m = App::TemplateCatalog::peripheralFor(cb->property("key").toString());
        if (!m)
            continue;
        const bool available = (m_kind == TemplateKind::Spl && !m->splSource.isEmpty())
                               || (m_kind == TemplateKind::Ll && !m->llSource.isEmpty())
                               || (m_kind == TemplateKind::Hal && !m->halSource.isEmpty());
        if (available)
            out << m->key;
    }
    return out;
}

bool TemplatePage::isComplete() const
{
    App::TemplateSpec spec;
    if (!App::TemplateCatalog::find(m_kind, &spec) || !spec.implemented)
        return false;

    const quint32 hse = hseHz();
    if (hse < 1000000u || hse > 50000000u)
        return false;

    if (m_ramBytes > 0 && stackSize() + heapSize() > m_ramBytes / 4)
        return false;

    return true;
}

void TemplatePage::refreshState()
{
    QString text;
    bool ok = isComplete();

    // 外设导入组：REG 没有库可导 → 整组隐藏；其余模板隐藏没有该模块的勾选框
    m_periphBox->setVisible(m_kind != TemplateKind::Reg);
    int availableCount = 0;
    for (QCheckBox *cb : m_periphChecks) {
        const auto m = App::TemplateCatalog::peripheralFor(cb->property("key").toString());
        const bool available = m
            && ((m_kind == TemplateKind::Spl && !m->splSource.isEmpty())
                || (m_kind == TemplateKind::Ll && !m->llSource.isEmpty())
                || (m_kind == TemplateKind::Hal && !m->halSource.isEmpty()));
        cb->setVisible(available);
        if (available)
            ++availableCount;
    }

    App::TemplateSpec spec;
    if (!App::TemplateCatalog::find(m_kind, &spec)) {
        text = tr("模板不存在。");
    } else if (!spec.implemented) {
        text = tr("该模板本期未实现：%1").arg(spec.implementedNote);
    } else if (hseHz() < 1000000u || hseHz() > 50000000u) {
        text = tr("HSE 必须在 1~50 MHz（当前 %1 MHz）。").arg(hseHz() / 1000000);
    } else if (m_ramBytes > 0 && stackSize() + heapSize() > m_ramBytes / 4) {
        text = tr("栈+堆 %1 KB 超过 RAM 的 1/4（%2 KB）。")
                   .arg((stackSize() + heapSize()) / 1024)
                   .arg(m_ramBytes / 4096);
    } else {
        const int selected = selectedPeripherals().size();
        text = tr("将使用 %1，HSE %2 MHz，栈 %3 KB + 堆 %4 KB%5。")
                   .arg(spec.displayName)
                   .arg(hseHz() / 1000000)
                   .arg(stackSize() / 1024)
                   .arg(heapSize() / 1024)
                   .arg(selected > 0 ? tr("，导入外设 %1/%2").arg(selected).arg(availableCount)
                                     : QString());
    }

    m_state->setText(text);
    m_state->setStyleSheet(ok ? QString() : statusStyle(statusError()));
    emit completeChanged();
}

} // namespace McuPack::Ui
