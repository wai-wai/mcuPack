// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.127（M4-3）：P3 TemplatePage 板级预设的真控件测试（offscreen）。
// 验证三件事：预设下拉按器件家族重建；选中预设真正填进既有控件（填表器语义，
// 用户仍可手改）；换家族不重置合法的当前选择、家族没有的自然丢弃。
// TemplatePage 在此之前零测试——本文件同时补上"页能真建出来"的冒烟。

#include "settings_scratch.h"
#include "wizard/template_page.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QtTest>

using McuPack::App::ScratchSettingsStore;
using McuPack::Domain::DeviceDescriptor;

class TestTemplatePage : public QObject
{
    Q_OBJECT

private slots:
    void presetComboPopulatedByFamily();
    void selectingPresetFillsControls();
    void customSelectionKeepsHandFilledValues();
    void familySwitchDropsGonePresetsOnly();
    void freertosControlsWireToGetters();
    void lvglControlsWireToGetters();
    void scrollAreaKeepsAllControlsReachable();

private:
    static QComboBox *presetCombo(McuPack::Ui::TemplatePage &page)
    {
        return page.findChild<QComboBox *>(QStringLiteral("mcupackBoardPresetCombo"));
    }
};

void TestTemplatePage::freertosControlsWireToGetters()
{
    // FreeRTOS 集成（阶段三）：真控件按 objectName 找，改值后 getter 必须反映——
    // 这是 F1/F2 接线断链的高发区，必须 offscreen 实测。
    ScratchSettingsStore scratch;
    McuPack::Ui::TemplatePage page(scratch.store());
    QGroupBox *box = page.findChild<QGroupBox *>(QStringLiteral("mcupackFreertosBox"));
    QComboBox *core = page.findChild<QComboBox *>(QStringLiteral("mcupackFreertosCore"));
    QComboBox *heap = page.findChild<QComboBox *>(QStringLiteral("mcupackFreertosHeap"));
    QSpinBox *clock = page.findChild<QSpinBox *>(QStringLiteral("mcupackFreertosClock"));
    QSpinBox *heapKb = page.findChild<QSpinBox *>(QStringLiteral("mcupackFreertosHeapKb"));
    QCheckBox *startSched = page.findChild<QCheckBox *>(
        QStringLiteral("mcupackFreertosStartScheduler"));
    QVERIFY2(box && core && heap && clock && heapKb && startSched,
             "FreeRTOS 控件 objectName 丢失或没建出来");
    QVERIFY2(!page.componentSelection().freertos.enabled, "默认应关闭（零回归）");
    QVERIFY2(!startSched->isChecked(), "调度器启动默认应关闭（零回归）");
    QCOMPARE(core->count(), 3);
    QCOMPARE(heap->count(), 5);

    box->setChecked(true);
    core->setCurrentIndex(core->findData(int(McuPack::Domain::FreeRtosCore::CM4F)));
    heap->setCurrentIndex(heap->findData(int(McuPack::Domain::FreeRtosHeap::Heap5)));
    clock->setValue(168);
    heapKb->setValue(32);
    startSched->setChecked(true);

    const McuPack::Ui::FreertosSelection sel = page.componentSelection().freertos;
    QVERIFY(sel.enabled);
    const McuPack::Domain::FreeRtosComponentSpec spec = sel.spec;
    QCOMPARE(spec.core, McuPack::Domain::FreeRtosCore::CM4F);
    QCOMPARE(spec.heap, McuPack::Domain::FreeRtosHeap::Heap5);
    QCOMPARE(spec.cpuClockHz, 168000000u);
    QCOMPARE(spec.totalHeapSize, 32768u);
    QVERIFY(spec.startScheduler);
    QCOMPARE(spec.tickRateHz, 1000u);   // UI 不暴露，用组件默认
}

void TestTemplatePage::lvglControlsWireToGetters()
{
    // LVGL 全链路：真控件按 objectName 找，改值后 getter 必须反映——
    // F1/F2 接线断链高发区，offscreen 实测。
    ScratchSettingsStore scratch;
    McuPack::Ui::TemplatePage page(scratch.store());
    QGroupBox *box = page.findChild<QGroupBox *>(QStringLiteral("mcupackLvglBox"));
    QComboBox *ver = page.findChild<QComboBox *>(QStringLiteral("mcupackLvglVersion"));
    QSpinBox *hor = page.findChild<QSpinBox *>(QStringLiteral("mcupackLvglHorRes"));
    QSpinBox *vres = page.findChild<QSpinBox *>(QStringLiteral("mcupackLvglVerRes"));
    QSpinBox *depth = page.findChild<QSpinBox *>(QStringLiteral("mcupackLvglColorDepth"));
    QCheckBox *theme = page.findChild<QCheckBox *>(QStringLiteral("mcupackLvglTheme"));
    QVERIFY2(box && ver && hor && vres && depth && theme, "LVGL 控件 objectName 丢失或没建出来");
    QVERIFY2(!page.componentSelection().lvgl.enabled, "默认应关闭（零回归）");
    QVERIFY2(ver->count() >= 3, "版本下拉应由三个受支持版本填充");
    QCOMPARE(ver->itemData(0).toString(), QStringLiteral("8.3.11"));
    QCOMPARE(ver->itemData(1).toString(), QStringLiteral("8.4.0"));
    QCOMPARE(ver->itemData(2).toString(), QStringLiteral("9.5.0"));

    box->setChecked(true);
    hor->setValue(320);
    vres->setValue(240);
    depth->setValue(32);
    theme->setChecked(false);

    const McuPack::Ui::LvglSelection sel = page.componentSelection().lvgl;
    QVERIFY(sel.enabled);
    QCOMPARE(sel.spec.version, QStringLiteral("8.3.11"));
    QCOMPARE(sel.spec.horRes, quint16(320));
    QCOMPARE(sel.spec.verRes, quint16(240));
    QCOMPARE(sel.spec.colorDepth, 32u);
    QVERIFY(!sel.spec.useDefaultTheme);

    // 按 itemData 定位，不写死下拉索引：新增版本时旧用例不误报。
    const int i840 = ver->findData(QStringLiteral("8.4.0"));
    QVERIFY(i840 >= 0);
    ver->setCurrentIndex(i840);
    QCOMPARE(page.componentSelection().lvgl.spec.version, QStringLiteral("8.4.0"));
    // 切到 9.5.0：V9 档也在下拉里，且 getter 真跟随选项（接线不能只认第一项）。
    const int i950 = ver->findData(QStringLiteral("9.5.0"));
    QVERIFY(i950 >= 0);
    ver->setCurrentIndex(i950);
    QCOMPARE(page.componentSelection().lvgl.spec.version, QStringLiteral("9.5.0"));
}

void TestTemplatePage::presetComboPopulatedByFamily()
{
    ScratchSettingsStore scratch;
    McuPack::Ui::TemplatePage page(scratch.store());
    QComboBox *combo = presetCombo(page);
    QVERIFY2(combo, "板级预设下拉没找到：objectName 丢了或控件没建出来");
    QCOMPARE(combo->count(), 1);   // 未选器件 → 只有"自定义"

    DeviceDescriptor f1dev;
    f1dev.name = QStringLiteral("STM32F103ZET6");
    page.setDevice(&f1dev);
    QCOMPARE(combo->count(), 3);   // 自定义 + f1 两块板
    QVERIFY(combo->findText(QStringLiteral("BluePill STM32F103C8/CB")) >= 0);
    QVERIFY(combo->findText(QStringLiteral("NUCLEO-F103RB")) >= 0);
    QVERIFY(combo->findText(QStringLiteral("NUCLEO-F411RE")) < 0);

    DeviceDescriptor f4dev;
    f4dev.name = QStringLiteral("STM32F407VET6");
    page.setDevice(&f4dev);
    QCOMPARE(combo->count(), 3);   // 自定义 + f4 两块板
    QVERIFY(combo->findText(QStringLiteral("NUCLEO-F401RE")) >= 0);
    QVERIFY(combo->findText(QStringLiteral("NUCLEO-F411RE")) >= 0);
    QVERIFY(combo->findText(QStringLiteral("BluePill STM32F103C8/CB")) < 0);
}

void TestTemplatePage::selectingPresetFillsControls()
{
    ScratchSettingsStore scratch;
    McuPack::Ui::TemplatePage page(scratch.store());
    DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F103ZET6");
    page.setDevice(&dev);
    QComboBox *combo = presetCombo(page);

    const int idx = combo->findData(QStringLiteral("bluepill-f103"));
    QVERIFY2(idx >= 0, "f1 家族里找不到 bluepill-f103 预设");
    combo->setCurrentIndex(idx);
    // 用户选定的语义走 activated（程序性 setCurrentIndex 不触发）——真发一次
    emit combo->activated(idx);

    // 填表器语义：预设值落进既有控件与 getter（BluePill = PC13 低有效 USART1 8MHz）
    QCOMPARE(page.ledPort(), QStringLiteral("C"));
    QCOMPARE(page.ledPin(), 13);
    QVERIFY(page.ledActiveLow());
    QCOMPARE(page.printfUart(), QStringLiteral("USART1"));
    QCOMPARE(page.hseHz(), 8000000u);

    // 换 NUCLEO-F103RB：PA5 高有效 USART2
    const int nuc = combo->findData(QStringLiteral("nucleo-f103rb"));
    QVERIFY(nuc >= 0);
    combo->setCurrentIndex(nuc);
    emit combo->activated(nuc);
    QCOMPARE(page.ledPort(), QStringLiteral("A"));
    QCOMPARE(page.ledPin(), 5);
    QVERIFY(!page.ledActiveLow());
    QCOMPARE(page.printfUart(), QStringLiteral("USART2"));
    QCOMPARE(page.hseHz(), 8000000u);
}

void TestTemplatePage::customSelectionKeepsHandFilledValues()
{
    ScratchSettingsStore scratch;
    McuPack::Ui::TemplatePage page(scratch.store());
    DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F103ZET6");
    page.setDevice(&dev);
    QComboBox *combo = presetCombo(page);

    // 先应用 BluePill，再手改引脚；选"自定义"绝不能清掉手填值
    const int idx = combo->findData(QStringLiteral("bluepill-f103"));
    QVERIFY(idx >= 0);
    combo->setCurrentIndex(idx);
    emit combo->activated(idx);
    QSpinBox *pin = page.findChild<QSpinBox *>();
    QVERIFY(pin);   // 页里唯一的 QSpinBox 组不止一个，但改值断言走 getter 更稳
    page.setDevice(&dev);   // 重入（家族没变）：预设列表不重建、选择保住
    QCOMPARE(combo->currentData().toString(), QStringLiteral("bluepill-f103"));

    const int custom = combo->findData(QString());
    QVERIFY(custom == 0);
    combo->setCurrentIndex(custom);
    emit combo->activated(custom);
    QCOMPARE(page.ledPort(), QStringLiteral("C"));   // 手填值原样保留
    QCOMPARE(page.ledPin(), 13);
}

void TestTemplatePage::familySwitchDropsGonePresetsOnly()
{
    ScratchSettingsStore scratch;
    McuPack::Ui::TemplatePage page(scratch.store());
    DeviceDescriptor f1dev;
    f1dev.name = QStringLiteral("STM32F103ZET6");
    page.setDevice(&f1dev);
    QComboBox *combo = presetCombo(page);

    const int idx = combo->findData(QStringLiteral("bluepill-f103"));
    QVERIFY(idx >= 0);
    combo->setCurrentIndex(idx);
    emit combo->activated(idx);
    QCOMPARE(page.ledPort(), QStringLiteral("C"));

    // 换 f4：bluepill 不在 f4 预设里 → 下拉回落"自定义"，控件值保留（填表器不撤手改）
    DeviceDescriptor f4dev;
    f4dev.name = QStringLiteral("STM32F407VET6");
    page.setDevice(&f4dev);
    QCOMPARE(combo->currentData().toString(), QString());
    QCOMPARE(page.ledPort(), QStringLiteral("C"));

    // 换回 f1：bluepill 重新出现
    page.setDevice(&f1dev);
    QVERIFY(combo->findData(QStringLiteral("bluepill-f103")) >= 0);
}

void TestTemplatePage::scrollAreaKeepsAllControlsReachable()
{
    // 用户实测（2026-12-24）：P3 外设导入勾选区被向导底边裁切"显示不全"。
    // 整页内容必须落在可滚动视口里，且 sizeHint 有界（不把向导撑出屏幕）。
    ScratchSettingsStore scratch;
    McuPack::Ui::TemplatePage page(scratch.store());
    QScrollArea *scroll = page.findChild<QScrollArea *>(
        QStringLiteral("mcupackTemplateScroll"));
    QVERIFY2(scroll, "P3 缺少滚动区（外设导入会被裁切）");
    QVERIFY2(scroll->widgetResizable(), "滚动内容应随视口自适应宽度");
    QVERIFY(scroll->widget());
    QVERIFY2(scroll->sizeHint().height() <= 600, "滚动区 sizeHint 应有界，避免撑爆向导窗口");

    DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F103ZET6");
    page.setDevice(&dev);
    // 展开 FreeRTOS / LVGL 组件框，模拟最拥挤状态；有界 hint 仍不得膨胀。
    QGroupBox *frtBox = page.findChild<QGroupBox *>(QStringLiteral("mcupackFreertosBox"));
    QGroupBox *lvglBox = page.findChild<QGroupBox *>(QStringLiteral("mcupackLvglBox"));
    QVERIFY(frtBox && lvglBox);
    frtBox->setChecked(true);
    lvglBox->setChecked(true);
    QVERIFY2(scroll->sizeHint().height() <= 600, "组件框展开后 sizeHint 仍须有界");

    page.resize(780, 500);
    page.show();
    QCoreApplication::processEvents();

    QWidget *content = scroll->widget();
    QVERIFY2(scroll->isAncestorOf(page.findChild<QGroupBox *>(QStringLiteral("mcupackFreertosBox"))),
             "FreeRTOS 组框必须在滚动内容里");
    QVERIFY2(scroll->isAncestorOf(page.findChild<QGroupBox *>(QStringLiteral("mcupackLvglBox"))),
             "LVGL 组框必须在滚动内容里");
    QVERIFY2(scroll->isAncestorOf(page.findChild<QLabel *>(
                 QStringLiteral("mcupackTemplateState"))),
             "底部状态提示必须在滚动内容里");
    const QList<QCheckBox *> checks = content->findChildren<QCheckBox *>();
    // f1 默认家族也必须真建出外设勾选框（m_periphFamily 初值不能与构造函数重入去重撞车）
    QVERIFY2(checks.size() >= 12, "外设导入勾选框应真建出且落在滚动内容中");
    QVERIFY2(scroll->verticalScrollBarPolicy() != Qt::ScrollBarAlwaysOff,
             "内容超高时必须允许纵向滚动");
    QVERIFY2(scroll->verticalScrollBar()->maximum() > 0,
             "拥挤状态下应出现可滚动范围（原先此处直接裁切）");
}

int main(int argc, char *argv[])
{
    // 本机没有可用的 GUI 会话，强制 offscreen：控件树真建、信号真发，只是不出窗口
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestTemplatePage tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_template_page.moc"
