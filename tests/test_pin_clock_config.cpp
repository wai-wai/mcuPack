// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 阶段四 T4.7：引脚与时钟配置对话框的真控件测试（offscreen）。
// 验证：引脚表增删 + 冲突实时刷新（T4.5）、F1/F4 切换 + 时钟实时计算（T4.6）、
// 非法参数给人话、objectName 可从外部查找。不点 exec()（模态阻塞自动化）。

#include "pin_clock_config_dialog.h"

#include "pin_conflict.h"

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QtTest>

using namespace McuPack;
using McuPack::Domain::PinAssignment;
using McuPack::Ui::PinClockConfigDialog;

class TestPinClockConfig : public QObject
{
    Q_OBJECT

private slots:
    void controlsHaveObjectNames();
    void pinTableAddRemoveAndConflict();
    void setPinAssignmentsDetectsConflict();
    void f1ClockRealtime();
    void f4ClockRealtime();
    void invalidClockGivesHumanError();
    void familySwitchRecomputes();

private:
    template <typename T> static T *find(PinClockConfigDialog &d, const char *name)
    {
        T *w = d.findChild<T *>(QString::fromLatin1(name));
        return w;
    }
};

void TestPinClockConfig::controlsHaveObjectNames()
{
    PinClockConfigDialog d;
    QVERIFY2(find<QTableWidget>(d, "mcupackPinTable"), "引脚表 objectName 丢失");
    QVERIFY2(find<QLabel>(d, "mcupackPinStatus"), "引脚状态 objectName 丢失");
    QVERIFY2(find<QPushButton>(d, "mcupackAddPin"), "添加按钮 objectName 丢失");
    QVERIFY2(find<QComboBox>(d, "mcupackFamilyCombo"), "家族下拉 objectName 丢失");
    QVERIFY2(find<QLabel>(d, "mcupackClockStatus"), "时钟状态 objectName 丢失");
    QVERIFY2(find<QSpinBox>(d, "mcupackHseSpin"), "HSE 输入 objectName 丢失");
}

void TestPinClockConfig::pinTableAddRemoveAndConflict()
{
    PinClockConfigDialog d;
    auto *table = find<QTableWidget>(d, "mcupackPinTable");
    auto *add = find<QPushButton>(d, "mcupackAddPin");
    auto *remove = find<QPushButton>(d, "mcupackRemovePin");
    QVERIFY(table && add && remove);

    QCOMPARE(table->rowCount(), 0);
    emit add->clicked();
    QCOMPARE(table->rowCount(), 1);
    emit add->clicked();
    QCOMPARE(table->rowCount(), 2);

    // 两行改成同一 PA9 → 冲突实时出现
    table->item(0, 0)->setText(QStringLiteral("A"));
    table->item(0, 1)->setText(QStringLiteral("9"));
    table->item(0, 2)->setText(QStringLiteral("USART1_TX"));
    table->item(1, 0)->setText(QStringLiteral("GPIOA"));
    table->item(1, 1)->setText(QStringLiteral("9"));
    table->item(1, 2)->setText(QStringLiteral("TIM1_CH2"));
    QCOMPARE(d.pinConflicts().size(), 1);
    QVERIFY(find<QLabel>(d, "mcupackPinStatus")->text().contains(QStringLiteral("冲突")));

    table->setCurrentCell(1, 0);
    emit remove->clicked();
    QCOMPARE(table->rowCount(), 1);
    QVERIFY(d.pinConflicts().isEmpty());
}

void TestPinClockConfig::setPinAssignmentsDetectsConflict()
{
    PinClockConfigDialog d;
    d.setPinAssignments({PinAssignment{QStringLiteral("A"), 5, QStringLiteral("LED"), 0u},
                         PinAssignment{QStringLiteral("GPIOA"), 5, QStringLiteral("SPI1_SCK"), 0u}});
    QCOMPARE(d.pinAssignments().size(), 2);
    QCOMPARE(d.pinConflicts().size(), 1);
    QCOMPARE(d.pinConflicts().at(0).location, QStringLiteral("PA5"));
}

void TestPinClockConfig::f1ClockRealtime()
{
    PinClockConfigDialog d;
    d.setFamily(QStringLiteral("F1"));
    // 默认 8MHz ×9、APB1=÷2 → 72/72/36，合法
    QVERIFY2(d.clockResult().valid, qPrintable(d.clockResult().errors.join(QLatin1Char(';'))));
    QCOMPARE(d.clockResult().sysclkHz, 72000000u);
    QCOMPARE(d.clockResult().pclk1Hz, 36000000u);

    // 改倍数为 1 → 越界，状态给人话
    find<QSpinBox>(d, "mcupackMulSpin")->setValue(1);
    QVERIFY(!d.clockResult().valid);
    QVERIFY(find<QLabel>(d, "mcupackClockStatus")->text().contains(QStringLiteral("非法")));
}

void TestPinClockConfig::f4ClockRealtime()
{
    PinClockConfigDialog d;
    d.setFamily(QStringLiteral("F4"));
    // 8MHz ÷4 ×168 ÷2 → 168/84/42（APB1=÷2 需改成 ÷4）
    find<QComboBox>(d, "mcupackApb1Combo")->setCurrentText(QStringLiteral("4"));
    find<QSpinBox>(d, "mcupackPllMSpin")->setValue(4);
    find<QSpinBox>(d, "mcupackPllNSpin")->setValue(168);
    find<QSpinBox>(d, "mcupackPllPSpin")->setValue(2);
    QVERIFY2(d.clockResult().valid, qPrintable(d.clockResult().errors.join(QLatin1Char(';'))));
    QCOMPARE(d.clockResult().sysclkHz, 168000000u);
    QCOMPARE(d.clockResult().pclk1Hz, 42000000u);
    QCOMPARE(d.clockResult().tim1ClkHz, 168000000u);
}

void TestPinClockConfig::invalidClockGivesHumanError()
{
    PinClockConfigDialog d;
    d.setFamily(QStringLiteral("F1"));
    find<QSpinBox>(d, "mcupackHseSpin")->setValue(12);
    find<QSpinBox>(d, "mcupackMulSpin")->setValue(9);  // 12×9=108 > 72 上限
    QVERIFY(!d.clockResult().valid);
    const QString text = find<QLabel>(d, "mcupackClockStatus")->text();
    QVERIFY(text.contains(QStringLiteral("上限")) || text.contains(QStringLiteral("非法")));
}

void TestPinClockConfig::familySwitchRecomputes()
{
    PinClockConfigDialog d;
    d.setFamily(QStringLiteral("F1"));
    QCOMPARE(d.clockResult().sysclkHz, 72000000u);

    // 切 F4 后同一组控件按 F4 规则重算（默认 M=4/N=168/P=2 可达 168）
    d.setFamily(QStringLiteral("F4"));
    QCOMPARE(d.family(), QStringLiteral("F4"));
    QVERIFY2(d.clockResult().valid, qPrintable(d.clockResult().errors.join(QLatin1Char(';'))));
    QCOMPARE(d.clockResult().sysclkHz, 168000000u);
    // F1 的倍频控件在 F4 下禁用，避免误用
    QVERIFY(!find<QSpinBox>(d, "mcupackMulSpin")->isEnabled());
}

int main(int argc, char *argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestPinClockConfig tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_pin_clock_config.moc"
