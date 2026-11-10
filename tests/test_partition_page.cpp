// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 分区向导页的真控件测试。校验规则本体在 Domain::PartitionLayoutValidator
// （test_domain 已覆盖 27 例），这里只验"页 ↔ 域"的接线：
// 预设真点、表格真改，断言布局还原与 isComplete 联动。
// 控件树建在 offscreen 平台上（本机无 GUI 会话，见 test_settings_ui.cpp 的说明）。

#include "wizard/partition_page.h"

#include <QApplication>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
#include <QtTest>

using McuPack::Domain::DeviceDescriptor;
using McuPack::Domain::MemoryRegion;
using McuPack::Ui::PartitionPage;

namespace {

// F103ZE 事实：IROM1 0x08000000/512K（startup+default），IRAM1 0x20000000/64K
DeviceDescriptor f103ze()
{
    DeviceDescriptor dev;
    dev.name = QStringLiteral("STM32F103ZE");
    MemoryRegion irom;
    irom.id = QStringLiteral("IROM1");
    irom.start = 0x08000000u;
    irom.size = 0x80000u;
    irom.isStartup = true;
    irom.isDefault = true;
    dev.memories << irom;
    MemoryRegion iram;
    iram.id = QStringLiteral("IRAM1");
    iram.start = 0x20000000u;
    iram.size = 0x10000u;
    dev.memories << iram;
    return dev;
}

} // namespace

class TestPartitionPage : public QObject
{
    Q_OBJECT

private slots:
    void singleImageDefaultIsEmptyAndComplete();
    void bootAppParamPresetFillsFromCodeRegion();
    void otaPresetSplitsRemainderIntoTwoApps();
    void overlapMarksPageIncomplete();
    void nonEmptyWithoutDeviceIsIncomplete();
    void badHexAddressIsFlagged();
};

// 默认（没点任何东西）= 单镜像：空布局且放行 —— 这正是"和没有这一页完全一样"
void TestPartitionPage::singleImageDefaultIsEmptyAndComplete()
{
    PartitionPage page;
    QVERIFY(page.partitionLayout().isEmpty());
    QVERIFY(page.isComplete());

    // 没选器件时预设不可用（地址无从谈起）
    QVERIFY(!page.findChild<QPushButton *>(QStringLiteral("partitionPreset1"))->isEnabled());
}

// Boot+App+Param 预设：地址从器件代码区推出来，正好铺满 512K，启动镜像 = APP
void TestPartitionPage::bootAppParamPresetFillsFromCodeRegion()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);

    auto *bap = page.findChild<QPushButton *>(QStringLiteral("partitionPreset1"));
    QVERIFY(bap);
    QVERIFY(bap->isEnabled());
    bap->click();

    const auto layout = page.partitionLayout();
    QCOMPARE(layout.partitions.size(), 3);
    QCOMPARE(layout.activeImage, QStringLiteral("APP"));

    QCOMPARE(layout.partitions.at(0).name, QStringLiteral("BOOT"));
    QCOMPARE(layout.partitions.at(0).start, 0x08000000u);
    QCOMPARE(layout.partitions.at(0).size, 0x4000u);

    QCOMPARE(layout.partitions.at(1).name, QStringLiteral("APP"));
    QCOMPARE(layout.partitions.at(1).start, 0x08004000u);
    QCOMPARE(layout.partitions.at(1).size, 0x78000u);

    QCOMPARE(layout.partitions.at(2).name, QStringLiteral("PARAM"));
    QCOMPARE(layout.partitions.at(2).start, 0x0807C000u);
    QCOMPARE(layout.partitions.at(2).size, 0x4000u);

    QVERIFY(page.isComplete());

    // 单镜像预设把它清回空布局，且状态恢复放行
    page.findChild<QPushButton *>(QStringLiteral("partitionPreset0"))->click();
    QVERIFY(page.partitionLayout().isEmpty());
    QVERIFY(page.isComplete());
}

// 双 App OTA 预设：BL 16K，剩余对半，启动镜像 = OTA_A
void TestPartitionPage::otaPresetSplitsRemainderIntoTwoApps()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);

    auto *ota = page.findChild<QPushButton *>(QStringLiteral("partitionPreset2"));
    QVERIFY(ota);
    ota->click();

    const auto layout = page.partitionLayout();
    QCOMPARE(layout.partitions.size(), 3);
    QCOMPARE(layout.activeImage, QStringLiteral("OTA_A"));

    QCOMPARE(layout.partitions.at(0).name, QStringLiteral("BOOT"));
    QCOMPARE(layout.partitions.at(0).size, 0x4000u);

    QCOMPARE(layout.partitions.at(1).name, QStringLiteral("OTA_A"));
    QCOMPARE(layout.partitions.at(1).start, 0x08004000u);
    QCOMPARE(layout.partitions.at(1).size, 0x3E000u);

    QCOMPARE(layout.partitions.at(2).name, QStringLiteral("OTA_B"));
    QCOMPARE(layout.partitions.at(2).start, 0x08042000u);
    QCOMPARE(layout.partitions.at(2).size, 0x3E000u);

    QVERIFY(page.isComplete());
}

// 手改表格造成 BOOT/APP 重叠：页面必须当场拦下（isComplete=false），错误点名重叠；
// 改回去之后恢复放行 —— 校验不是一次性的。
void TestPartitionPage::overlapMarksPageIncomplete()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    page.findChild<QPushButton *>(QStringLiteral("partitionPreset1"))->click();
    QVERIFY(page.isComplete());

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    tbl->item(1, 2)->setText(QStringLiteral("0x08001000"));   // APP 起始改进 BOOT 区
    QVERIFY(!page.isComplete());

    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(state);
    QVERIFY(state->text().contains(QStringLiteral("重叠")));

    tbl->item(1, 2)->setText(QStringLiteral("0x08004000"));
    QVERIFY(page.isComplete());
}

// 没选器件就手动加分区：布局能还原，但不能放行 —— 校验要等器件事实
void TestPartitionPage::nonEmptyWithoutDeviceIsIncomplete()
{
    PartitionPage page;
    QVERIFY(page.isComplete());

    page.findChild<QPushButton *>(QStringLiteral("partitionAdd"))->click();
    QVERIFY(!page.partitionLayout().isEmpty());
    QVERIFY(!page.isComplete());

    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(state);
    QVERIFY(state->text().contains(QStringLiteral("器件")));
}

// 起始地址格式错误：不许带着"zz"静默当成 0，要给可读错误
void TestPartitionPage::badHexAddressIsFlagged()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    page.findChild<QPushButton *>(QStringLiteral("partitionAdd"))->click();
    QVERIFY(page.isComplete());

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    tbl->item(0, 2)->setText(QStringLiteral("zz"));
    QVERIFY(!page.isComplete());

    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(state);
    QVERIFY(state->text().contains(QStringLiteral("十六进制")));
}

int main(int argc, char *argv[])
{
    // 本机没有可用的 GUI 会话，强制 offscreen：控件树真建、布局真算，只是不出窗口
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestPartitionPage tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_partition_page.moc"
