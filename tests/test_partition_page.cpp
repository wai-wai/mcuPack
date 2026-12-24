// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 分区向导页的真控件测试。校验规则本体在 Domain::PartitionLayoutValidator
// （test_domain 已覆盖 27 例），这里只验"页 ↔ 域"的接线：
// 预设真点、表格真改，断言布局还原与 isComplete 联动。
// 控件树建在 offscreen 平台上（本机无 GUI 会话，见 test_settings_ui.cpp 的说明）。

#include "partitions.h"
#include "wizard/partition_bar.h"
#include "wizard/partition_page.h"

#include <QApplication>
#include <QComboBox>
#include <QDebug>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QLabel>
#include <QTableWidget>
#include <QtTest>

#include <algorithm>

using McuPack::Domain::DeviceDescriptor;
using McuPack::Domain::MemoryRegion;
using McuPack::Domain::PartitionKind;
using McuPack::Domain::PartitionLayout;
using McuPack::Ui::PartitionBar;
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
    void edgeDragResizesGluedNeighboursAndWritesBackTable();
    void middleRowResizeRelayoutsFollowingNonParamRows();
    void middleRowResizeRelayoutsInsideUpgradeDialogShell();
    void tailPartitionAbsorbsOverflowKeepingEditedValue();
    void overLimitResizeIsClampedWithRangeHint();
    void addedPartitionAutoPlacesAfterLastNonParam();
    void paramOnlyAddGluesToTopWhenStructureLocked();
    void moveRowReordersAddressesAndRelayouts();
    void editAfterMoveTargetsCorrectRow();
    void moveWithoutSelectionShowsHint();
    void focusOnCellWidgetSelectsRow();
    void removeSelectedRowsGuardsAndRelayouts();
    void liveSizesVisibleDuringDrag();
    void dragAcrossGapClampsToNeighborBoundary();
    void edgeMoveAcrossGapGeometricConsensus();
    void loadLayoutRoundTripsAndLocksStructure();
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

    // 2026-12-24 定盘：BOOT + 1 App 也出 boot/app_a 双目标——启动镜像下拉禁用，
    // 状态行写明两个目标，构建/运行处可直接选 boot 与 app_a。
    auto *active = page.findChild<QComboBox *>(QStringLiteral("partitionActive"));
    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(active && state);
    QVERIFY(!active->isEnabled());
    QVERIFY(state->text().contains(QStringLiteral("多 target")));
    QVERIFY(state->text().contains(QStringLiteral("boot.elf")));
    QVERIFY(state->text().contains(QStringLiteral("app_a.elf")));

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

    // M70-④：BOOT + 恰两 App = 多 target——「启动镜像」下拉禁用（产物无歧义），
    // 状态行写明三产物与 src/boot、src/app 两个用户代码目录
    auto *active2 = page.findChild<QComboBox *>(QStringLiteral("partitionActive"));
    QVERIFY(active2);
    QVERIFY(!active2->isEnabled());
    auto *state2 = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(state2);
    QVERIFY(state2->text().contains(QStringLiteral("多 target")));
    QVERIFY(state2->text().contains(QStringLiteral("boot.elf")));
    QVERIFY(state2->text().contains(QStringLiteral("src/app")));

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
    page.addPartition(PartitionKind::App);
    QVERIFY(page.isComplete());

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    tbl->item(0, 2)->setText(QStringLiteral("zz"));
    QVERIFY(!page.isComplete());

    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(state);
    QVERIFY(state->text().contains(QStringLiteral("十六进制")));
}

// M68-①：拖动条上拖 BOOT/APP 共享边界。两段验证：
//   ① 真拖（QTest 鼠标）：像素→地址有 ±1px 的整型量化，只断不变量——
//      边界确实动了、邻接粘连保持、PARAM 不被波及、页面放行；
//   ② 回写契约（直接给边界地址）：表格必须精确落位，512 对齐 + 邻接联动。
void TestPartitionPage::edgeDragResizesGluedNeighboursAndWritesBackTable()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    page.findChild<QPushButton *>(QStringLiteral("partitionPreset1"))->click();
    QVERIFY(page.isComplete());

    page.resize(800, 400);
    page.show();

    // D50：固定 qWait(100) 后直接做像素换算，offscreen 首帧布局慢时假红。
    // 改为轮询等条宽真正稳定（连续两轮同值），语义不变、只去掉错误的时长假设。
    auto *bar = page.findChild<PartitionBar *>(QStringLiteral("partitionBar"));
    QVERIFY(bar);
    QTRY_VERIFY_WITH_TIMEOUT(bar->width() > 16, 3000);
    int lastWidth = bar->width();
    int stableRounds = 0;
    QElapsedTimer layoutTimer;
    layoutTimer.start();
    while (stableRounds < 2 && layoutTimer.elapsed() < 3000) {
        QTest::qWait(20);
        if (bar->width() == lastWidth)
            ++stableRounds;
        else {
            lastWidth = bar->width();
            stableRounds = 0;
        }
    }
    QVERIFY2(stableRounds >= 2, "offscreen 布局在 3s 内未稳定");

    // 与 partition_bar.cpp 的几何共识：条宽 w、两端留白 8px、线性映射地址
    const int w = bar->width() - 16;
    auto xForAddr = [w](quint32 addr) {
        const quint32 base = 0x08000000u;
        const quint32 total = 0x80000u;
        return 8 + int(quint64(addr - base) * quint64(w) / total);
    };

    const QPoint grab(xForAddr(0x08004000u), bar->height() / 2);   // BOOT/APP 共享边界
    QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier, grab);
    const QPoint drop(xForAddr(0x08008000u), bar->height() / 2);
    QTest::mouseMove(bar, drop);
    QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier, drop);

    auto layout = page.partitionLayout();
    QVERIFY(layout.partitions.at(0).size != 0x4000u);   // 拖动确实改了 BOOT 边界
    QCOMPARE(layout.partitions.at(1).start,
             layout.partitions.at(0).start + layout.partitions.at(0).size);   // 粘连保持
    QCOMPARE(layout.partitions.at(2).start, 0x0807C000u);   // PARAM 没被波及
    QCOMPARE(layout.partitions.at(2).size, 0x4000u);
    QVERIFY(layout.partitions.at(1).size >= 512u);
    QVERIFY(page.isComplete());

    // 回写契约：BOOT 终点 → 0x08008000（APP 联动缩，起点对齐共享边界；
    // 边界取 1KB 粒度——表格大小列是 KB 旋钮）
    page.applyEdgeMove(0, false, 0x08008000u);
    layout = page.partitionLayout();
    QCOMPARE(layout.partitions.at(0).start, 0x08000000u);
    QCOMPARE(layout.partitions.at(0).size, 0x8000u);
    QCOMPARE(layout.partitions.at(1).start, 0x08008000u);
    QCOMPARE(layout.partitions.at(1).size, 0x74000u);
    QVERIFY(page.isComplete());

    // 回写契约：APP 起点 → 0x08006000（BOOT 粘连缩）
    page.applyEdgeMove(1, true, 0x08006000u);
    layout = page.partitionLayout();
    QCOMPARE(layout.partitions.at(0).size, 0x6000u);
    QCOMPARE(layout.partitions.at(1).start, 0x08006000u);
    QCOMPARE(layout.partitions.at(1).size, 0x76000u);
    QVERIFY(page.isComplete());

    // M70-⑤-b / v2.66 定盘：容量旋钮编辑同样联动——APP 缩到 256K，行序=地址序
    // 全表紧贴，PARAM 跟随 APP 终点（0x08046000），不再强制贴顶锚死
    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    auto *appSize = qobject_cast<QSpinBox *>(tbl->cellWidget(1, 3));
    QVERIFY(appSize);
    appSize->setValue(256);
    layout = page.partitionLayout();
    QCOMPARE(layout.partitions.at(1).start, 0x08006000u);
    QCOMPARE(layout.partitions.at(1).size, 256u * 1024u);
    QCOMPARE(layout.partitions.at(2).start, 0x08046000u);
    QCOMPARE(layout.partitions.at(2).size, 0x4000u);
    QVERIFY(page.isComplete());
}

// L4 用户实测回归：双 App OTA 预设下，BOOT 16→48 后再改 OTA_A 248→48，
// OTA_B 的起始必须紧贴重排到 0x08018000——不能停在 0x0804A000 留缝，
// 否则 OTA_B 尾部超出代码区被校验拦红（0x0804A000 + 248K > 0x08080000）。
void TestPartitionPage::middleRowResizeRelayoutsFollowingNonParamRows()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    auto *otaPreset = page.findChild<QPushButton *>(QStringLiteral("partitionPreset2"));
    QVERIFY(otaPreset);
    otaPreset->click();
    QVERIFY(page.isComplete());

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    auto *bootSize = qobject_cast<QSpinBox *>(tbl->cellWidget(0, 3));
    auto *appASize = qobject_cast<QSpinBox *>(tbl->cellWidget(1, 3));
    QVERIFY(bootSize && appASize);

    // 第一步：OTA_A 248→48（合法编辑），OTA_B 起始紧贴到 0x08010000
    appASize->setValue(48);
    PartitionLayout layout = page.partitionLayout();
    QCOMPARE(layout.partitions.at(1).start, 0x08004000u);
    QCOMPARE(layout.partitions.at(1).size, 48u * 1024u);
    QCOMPARE(layout.partitions.at(2).start, 0x08010000u);

    // 第二步：BOOT 16→48，OTA_A 起始紧贴到 0x0800C000，OTA_B 跟到 0x08018000
    bootSize->setValue(48);
    layout = page.partitionLayout();
    QCOMPARE(layout.partitions.at(0).start, 0x08000000u);
    QCOMPARE(layout.partitions.at(0).size, 48u * 1024u);
    QCOMPARE(layout.partitions.at(1).start, 0x0800C000u);
    QCOMPARE(layout.partitions.at(2).start, 0x08018000u);
    QCOMPARE(layout.partitions.at(2).size, 248u * 1024u);
    QVERIFY(page.isComplete());
}

// 精确复刻「升级为 Boot + 双 App」对话框的控件环境：PartitionPage 套在
// QScrollArea 里 + loadLayout 填表 + setStructureLocked(true)。裸页面测试绿
// 而 IDE 里没联动时，用来二分环境差异（L4 用户实测 OTA_B 不跟随）。
void TestPartitionPage::middleRowResizeRelayoutsInsideUpgradeDialogShell()
{
    const DeviceDescriptor dev = f103ze();

    // 与 UpgradePartitionsDialog 相同的壳：content → QScrollArea → 顶层
    QScrollArea scroll;
    scroll.setWidgetResizable(true);
    auto *page = new PartitionPage;
    scroll.setWidget(page);
    scroll.resize(700, 680);
    scroll.show();
    QTest::qWait(50);

    page->setDevice(&dev);
    PartitionLayout seed;
    seed.activeImage = QStringLiteral("BOOT");
    seed.partitions = {
        {QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000u, 16u * 1024u},
        {QStringLiteral("OTA_A"), PartitionKind::App, 0x08004000u, 248u * 1024u},
        {QStringLiteral("OTA_B"), PartitionKind::App, 0x08040000u, 248u * 1024u},
    };
    page->loadLayout(seed);
    page->setStructureLocked(true);

    auto *tbl = page->findChild<QTableWidget *>();
    QVERIFY(tbl);
    auto *bootSize = qobject_cast<QSpinBox *>(tbl->cellWidget(0, 3));
    auto *appASize = qobject_cast<QSpinBox *>(tbl->cellWidget(1, 3));
    QVERIFY(bootSize && appASize);

    // 先合法腾空间：OTA_A 248→48，OTA_B 起始紧贴 0x08010000
    appASize->setValue(48);
    PartitionLayout layout = page->partitionLayout();
    QCOMPARE(layout.partitions.at(1).start, 0x08004000u);
    QCOMPARE(layout.partitions.at(2).start, 0x08010000u);

    // BOOT 16→48：OTA_A 起始紧贴 0x0800C000，OTA_B 跟到 0x08018000
    bootSize->setValue(48);
    layout = page->partitionLayout();
    QCOMPARE(layout.partitions.at(0).size, 48u * 1024u);
    QCOMPARE(layout.partitions.at(1).start, 0x0800C000u);
    QCOMPARE(layout.partitions.at(2).start, 0x08018000u);
    QCOMPARE(layout.partitions.at(2).size, 248u * 1024u);
    QVERIFY(page->isComplete());
}

// L4 用户定盘 v2（回归「BOOT 调 48 立马被写回 16」）：满布局下改 BOOT 48
// 不许回写编辑行——由尾部非参数分区（OTA_B）自动让位缩小，BOOT 保住 48。
void TestPartitionPage::tailPartitionAbsorbsOverflowKeepingEditedValue()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();   // 512 KB
    page.setDevice(&dev);
    auto *otaPreset = page.findChild<QPushButton *>(QStringLiteral("partitionPreset2"));
    QVERIFY(otaPreset);
    otaPreset->click();   // BOOT 16 + OTA_A 248 + OTA_B 248 = 512K，正好占满
    QVERIFY(page.isComplete());

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    auto *bootSize = qobject_cast<QSpinBox *>(tbl->cellWidget(0, 3));
    QVERIFY(bootSize);

    // BOOT 16→48 越界 32K：OTA_B 自动缩至 216，BOOT 保持 48 不被写回
    bootSize->setValue(48);
    QCOMPARE(bootSize->value(), 48);

    PartitionLayout layout = page.partitionLayout();
    QCOMPARE(layout.partitions.at(0).start, 0x08000000u);
    QCOMPARE(layout.partitions.at(0).size, 48u * 1024u);
    QCOMPARE(layout.partitions.at(1).start, 0x0800C000u);
    QCOMPARE(layout.partitions.at(2).start, 0x0804A000u);   // 紧贴 OTA_A 末尾
    QCOMPARE(layout.partitions.at(2).size, 216u * 1024u);
    QCOMPARE(layout.partitions.at(2).start + layout.partitions.at(2).size,
             0x08080000u);   // 精确贴代码区顶，不越界
    QVERIFY(page.isComplete());

    // 状态行说明让位结果
    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(state);
    QVERIFY2(state->text().contains(QStringLiteral("已自动缩至 216 KB")),
             qPrintable(state->text()));
}

// L4 用户定盘：没有任何分区能让位（单行布局）时，才把被编辑行钳到最大
// 可用容量并整体重排，状态行提示「最大可设 N KB（其余占用/代码区）」。
void TestPartitionPage::overLimitResizeIsClampedWithRangeHint()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();   // 512 KB
    page.setDevice(&dev);

    // 单行布局：只有 APP 一个分区，没人能让位
    QVERIFY(page.addPartition(PartitionKind::App));
    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    auto *appSize = qobject_cast<QSpinBox *>(tbl->cellWidget(0, 3));
    QVERIFY(appSize);
    appSize->setValue(512);
    QVERIFY(page.isComplete());

    // APP 512→520 越界 8K：无人让位 → 钳回 512
    appSize->setValue(520);
    QCOMPARE(appSize->value(), 512);

    PartitionLayout layout = page.partitionLayout();
    QCOMPARE(layout.partitions.size(), 1);
    QCOMPARE(layout.partitions.at(0).start, 0x08000000u);
    QCOMPARE(layout.partitions.at(0).size, 512u * 1024u);
    QVERIFY(page.isComplete());

    // 状态行提示可用范围
    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(state);
    QVERIFY2(state->text().contains(QStringLiteral("最大可设 512 KB")),
             qPrintable(state->text()));
    QVERIFY(state->text().contains(QStringLiteral("0 KB")));   // 其余分区占用
}

// v2.66 回归：三类型添加的落位与拒绝路径——App 上限（≤2）、剩余空间不足、
// 缩行后自动落位（紧贴最后一行终点、容量钳到剩余空间）。
void TestPartitionPage::addedPartitionAutoPlacesAfterLastNonParam()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    auto *otaPreset = page.findChild<QPushButton *>(QStringLiteral("partitionPreset2"));
    QVERIFY(otaPreset);
    otaPreset->click();   // BOOT 16 + OTA_A 248 + OTA_B 248 = 512K，满
    QVERIFY(page.isComplete());

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(state);

    // 已有 2 个 App → 第三个被类型上限拦下（OTA 双槽语义边界）
    QVERIFY(!page.addPartition(PartitionKind::App));
    QCOMPARE(tbl->rowCount(), 3);
    QVERIFY2(state->text().contains(QStringLiteral("已达上限")),
             qPrintable(state->text()));

    // 满布局加 param（类型不限）→ 剩余空间不足拒绝
    QVERIFY(!page.addPartition(PartitionKind::Param));
    QCOMPARE(tbl->rowCount(), 3);
    QVERIFY2(state->text().contains(QStringLiteral("剩余空间不足")),
             qPrintable(state->text()));

    // 缩 OTA_A 248→232：OTA_B 紧贴到 0x0803E000，OTA_B 尾后空出 16K
    auto *appASize = qobject_cast<QSpinBox *>(tbl->cellWidget(1, 3));
    QVERIFY(appASize);
    appASize->setValue(232);
    QCOMPARE(tbl->item(2, 2)->text(), QStringLiteral("0X0803E000"));

    // 添加 param → 自动落在 0x0807C000、容量钳到 16
    QVERIFY(page.addPartition(PartitionKind::Param));
    QCOMPARE(tbl->rowCount(), 4);
    QCOMPARE(tbl->item(3, 0)->text(), QStringLiteral("PARAM"));
    QCOMPARE(tbl->item(3, 2)->text(), QStringLiteral("0X0807C000"));
    auto *newSize = qobject_cast<QSpinBox *>(tbl->cellWidget(3, 3));
    QVERIFY(newSize);
    QCOMPARE(newSize->value(), 16);
    QVERIFY(page.isComplete());
}

// L4 方案 A 回归（v2.66 升级为三类型添加）：锁结构下「添加分区」仍开放，
// 删除/预设隐藏；加参数区自动贴顶落位；boot/app 几何不动，多 target 语义保持。
void TestPartitionPage::paramOnlyAddGluesToTopWhenStructureLocked()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();   // 512 KB
    page.setDevice(&dev);

    PartitionLayout seed;
    seed.activeImage = QStringLiteral("BOOT");
    seed.partitions = {
        {QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000u, 48u * 1024u},
        {QStringLiteral("OTA_A"), PartitionKind::App, 0x0800C000u, 232u * 1024u},
        {QStringLiteral("OTA_B"), PartitionKind::App, 0x08046000u, 216u * 1024u},
    };
    page.loadLayout(seed);
    page.setStructureLocked(true);   // 剩余空间 16K

    auto *addBtn = page.findChild<QPushButton *>(QStringLiteral("partitionAdd"));
    auto *removeBtn = page.findChild<QPushButton *>(QStringLiteral("partitionRemove"));
    QVERIFY(addBtn && removeBtn);
    QVERIFY2(addBtn->isVisibleTo(&page), "添加分区按钮在锁结构下应可见");
    QVERIFY2(removeBtn->isVisibleTo(&page), "删除按钮在锁结构下也应可见（v2.67 删除开放）");

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    QVERIFY(page.addPartition(PartitionKind::Param));
    QCOMPARE(tbl->rowCount(), 4);
    QCOMPARE(tbl->item(3, 0)->text(), QStringLiteral("PARAM"));
    // 参数区贴顶：0x08080000 - 16K
    QCOMPARE(tbl->item(3, 2)->text(), QStringLiteral("0X0807C000"));
    auto *kind = qobject_cast<QComboBox *>(tbl->cellWidget(3, 1));
    QVERIFY(kind);
    QCOMPARE(PartitionKind(kind->currentData().toInt()), PartitionKind::Param);

    PartitionLayout layout = page.partitionLayout();
    QCOMPARE(layout.partitions.size(), 4);
    QCOMPARE(layout.partitions.at(0).start, 0x08000000u);   // boot/app 几何不动
    QCOMPARE(layout.partitions.at(1).start, 0x0800C000u);
    QCOMPARE(layout.partitions.at(2).start, 0x08046000u);
    QVERIFY(page.isComplete());   // 1 BOOT + 2 App + 1 参数区 → 多 target 语义保持
}

// v2.66 定盘：行序 = 地址序，上移/下移即位置调整——移完整表重排，起始列自动重算。
void TestPartitionPage::moveRowReordersAddressesAndRelayouts()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();   // 512 KB
    page.setDevice(&dev);

    PartitionLayout seed;
    seed.activeImage = QStringLiteral("OTA_A");
    seed.partitions = {
        {QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000u, 16u * 1024u},
        {QStringLiteral("OTA_A"), PartitionKind::App, 0x08004000u, 232u * 1024u},
        {QStringLiteral("PARAM"), PartitionKind::Param, 0x0807C000u, 16u * 1024u},
    };
    page.loadLayout(seed);
    QVERIFY(page.isComplete());

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    auto *up = page.findChild<QPushButton *>(QStringLiteral("partitionMoveUp"));
    QVERIFY(up);

    // PARAM 行上移一行：行序变 BOOT → PARAM → OTA_A，地址按新行序紧贴重排
    tbl->selectRow(2);
    up->click();
    QCOMPARE(tbl->item(1, 0)->text(), QStringLiteral("PARAM"));
    QCOMPARE(tbl->item(1, 2)->text(), QStringLiteral("0X08004000"));
    QCOMPARE(tbl->item(2, 0)->text(), QStringLiteral("OTA_A"));
    QCOMPARE(tbl->item(2, 2)->text(), QStringLiteral("0X08008000"));

    PartitionLayout layout = page.partitionLayout();
    QCOMPARE(layout.partitions.at(1).name, QStringLiteral("PARAM"));
    QCOMPARE(layout.partitions.at(1).start, 0x08004000u);
    QCOMPARE(layout.partitions.at(2).start, 0x08008000u);
    QVERIFY(page.isComplete());

    // L4 回归：选中必须跟随分区移动。removeRow 移的正是当前选中行，Qt 会把
    // current 清成 -1 或挪到邻近行——不显式选回新位置，第二次点按钮就作用在
    // 错位行上，表现为「再点一次分区又回去了」。
    QCOMPARE(tbl->currentRow(), 1);
    up->click();   // 同一分区（PARAM）继续上移到行 0
    QCOMPARE(tbl->item(0, 0)->text(), QStringLiteral("PARAM"));
    QCOMPARE(tbl->currentRow(), 0);
    up->click();   // 已到顶：边界不动，仍在行 0
    QCOMPARE(tbl->item(0, 0)->text(), QStringLiteral("PARAM"));
    QCOMPARE(tbl->currentRow(), 0);
}

// L4 回归：moveRow/删行会让行号偏移，valueChanged 若捕获构造时行号，
// 移动后编辑 relayoutFrom 指错行 → 满布局钳错行、「改了弹回」。
// 修法 = 运行时反查 cellWidget 所在行。
void TestPartitionPage::editAfterMoveTargetsCorrectRow()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();   // 512 KB
    page.setDevice(&dev);

    PartitionLayout seed;
    seed.activeImage = QStringLiteral("OTA_A");
    // 满布局：16 + 248 + 248 = 512 KB，任何一行都无让位/新增余量
    seed.partitions = {
        {QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000u, 16u * 1024u},
        {QStringLiteral("OTA_A"), PartitionKind::App, 0x08004000u, 248u * 1024u},
        {QStringLiteral("OTA_B"), PartitionKind::App, 0x08042000u, 248u * 1024u},
    };
    page.loadLayout(seed);
    QVERIFY(page.isComplete());

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    auto *down = page.findChild<QPushButton *>(QStringLiteral("partitionMoveDown"));
    QVERIFY(down);

    // BOOT 下移：行序变 OTA_A → BOOT → OTA_B，其余行号全部偏移
    tbl->selectRow(0);
    down->click();
    QCOMPARE(tbl->item(1, 0)->text(), QStringLiteral("BOOT"));

    // BOOT 下移 = 排到 OTA_A 之后，几何按新行序重排：第一行 OTA_A start 不动
    // （0x08004000），BOOT 紧随其后，总占用超 16K → 尾行 OTA_B 自动缩 248→232
    // （行序 = 地址序的自动腾挪，状态行有黄字提示）
    QCOMPARE(qobject_cast<QSpinBox *>(tbl->cellWidget(2, 3))->value(), 232);

    // 改 BOOT（行 1）超大：必须钳 BOOT 自己到 512-248-232=32（其余两行占 480）
    auto *bootBox = qobject_cast<QSpinBox *>(tbl->cellWidget(1, 3));
    QVERIFY(bootBox);
    bootBox->setValue(99999);
    QCOMPARE(bootBox->value(), 32);
    // 邻行不许被误钳（旧捕获 bug 会在 BOOT 行编辑时把 OTA_A/OTA_B 钳掉）
    QCOMPARE(qobject_cast<QSpinBox *>(tbl->cellWidget(0, 3))->value(), 248);
    QCOMPARE(qobject_cast<QSpinBox *>(tbl->cellWidget(2, 3))->value(), 232);

    // 改小也要活着：BOOT 32→8，紧贴重排
    bootBox->setValue(8);
    QCOMPARE(bootBox->value(), 8);
    QVERIFY(page.isComplete());
}

// L4 回归：点容量框/类型框不更新 currentRow，无选中行点上下移曾静默无反应
void TestPartitionPage::moveWithoutSelectionShowsHint()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    PartitionLayout seed;
    seed.partitions = {
        {QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000u, 16u * 1024u},
        {QStringLiteral("OTA_A"), PartitionKind::App, 0x08004000u, 232u * 1024u},
    };
    page.loadLayout(seed);

    auto *tbl = page.findChild<QTableWidget *>();
    auto *down = page.findChild<QPushButton *>(QStringLiteral("partitionMoveDown"));
    auto *state = page.findChild<QLabel *>(QStringLiteral("partitionState"));
    QVERIFY(tbl && down && state);

    tbl->clearSelection();
    down->click();   // 无选中行：不再静默，给出指路提示
    QVERIFY2(state->text().contains(QStringLiteral("点选")),
             qPrintable(state->text()));
}

// 点容量框（cellWidget）应选中所在行：FocusIn 反查行号 → selectRow，
// 上移/下移的 currentRow 语义因此对「点过容量框」的用户成立
void TestPartitionPage::focusOnCellWidgetSelectsRow()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    PartitionLayout seed;
    seed.partitions = {
        {QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000u, 16u * 1024u},
        {QStringLiteral("OTA_A"), PartitionKind::App, 0x08004000u, 232u * 1024u},
    };
    page.loadLayout(seed);

    page.resize(600, 300);
    page.show();
    QTest::qWait(50);

    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(tbl);
    tbl->clearSelection();

    auto *appBox = qobject_cast<QSpinBox *>(tbl->cellWidget(1, 3));
    QVERIFY(appBox);
    appBox->setFocus();
    QTest::qWait(50);
    QCOMPARE(tbl->currentRow(), 1);
}

// v2.67 删除开放（L4 实测「只有增加没有删除」）：删行收缩 + 补缝重排；
// 守卫保底至少 1 BOOT + 1 APP，无选中给提示不动行。
// 注意不要 setAddRejectPopup(true)：守卫拒绝走模态弹窗会阻塞测试。
void TestPartitionPage::removeSelectedRowsGuardsAndRelayouts()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    PartitionLayout seed;
    seed.activeImage = QStringLiteral("OTA_A");
    seed.partitions = {
        {QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000u, 48u * 1024u},
        {QStringLiteral("OTA_A"), PartitionKind::App, 0x0800C000u, 232u * 1024u},
        {QStringLiteral("OTA_B"), PartitionKind::App, 0x08046000u, 216u * 1024u},
    };
    page.loadLayout(seed);
    page.setStructureLocked(true);

    auto *removeBtn = page.findChild<QPushButton *>(QStringLiteral("partitionRemove"));
    auto *tbl = page.findChild<QTableWidget *>();
    QVERIFY(removeBtn && tbl);

    // 无选中 → 状态行提示，行数不变
    removeBtn->click();
    QCOMPARE(tbl->rowCount(), 3);

    // 删中间行 OTA_A → 行数收缩 + 补缝重排（OTA_B 贴住 BOOT 终点 0x0800C000）
    tbl->selectRow(1);
    removeBtn->click();
    QCOMPARE(tbl->rowCount(), 2);
    QCOMPARE(tbl->item(1, 0)->text(), QStringLiteral("OTA_B"));
    QCOMPARE(tbl->item(1, 2)->text(), QStringLiteral("0X0800C000"));
    // 启动镜像下拉不再含被删分区（refreshActiveCombo 清掉失效项）
    auto *active = page.findChild<QComboBox *>(QStringLiteral("partitionActive"));
    QVERIFY(active);
    QCOMPARE(active->findText(QStringLiteral("OTA_A")), -1);
    QVERIFY(page.isComplete());

    // 守卫：再删唯一的 App → 拒绝（状态行报「至少要保留」），行数不变
    tbl->selectRow(1);
    removeBtn->click();
    QCOMPARE(tbl->rowCount(), 2);
}

// v2.57：拖动中 liveBlocks() 就要给出新容量（不用等松手回写表格）——
// 真按下并移动后断言被拖块与粘连邻居的活尺寸，松手后确认表格回写契约不变。
// 像素→地址有 ±1px 整型量化，期望值按同一几何共识复算（对齐 1KB 后比对）。
void TestPartitionPage::liveSizesVisibleDuringDrag()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);
    page.findChild<QPushButton *>(QStringLiteral("partitionPreset1"))->click();
    QVERIFY(page.isComplete());

    // v2.57：启动镜像下拉的说明把「BOOT=引导 / App=应用落槽」写进界面
    auto *active = page.findChild<QComboBox *>(QStringLiteral("partitionActive"));
    QVERIFY(active);
    QVERIFY(active->toolTip().contains(QStringLiteral("引导")));
    QVERIFY(active->toolTip().contains(QStringLiteral("备用槽")));

    page.resize(800, 400);
    page.show();
    QTest::qWait(100);

    auto *bar = page.findChild<PartitionBar *>(QStringLiteral("partitionBar"));
    QVERIFY(bar);

    // 未拖动 = 快照原样
    const auto before = bar->liveBlocks();
    QCOMPARE(before.size(), 3);
    QCOMPARE(before.at(0).size, 0x4000u);

    // 与 partition_bar.cpp 的几何共识：条宽 w、两端留白 8px、线性映射地址
    const int w = bar->width() - 16;
    const quint32 base = 0x08000000u;
    const quint32 total = 0x80000u;
    auto xForAddr = [w, base, total](quint32 addr) {
        return 8 + int(quint64(addr - base) * quint64(w) / total);
    };
    auto addrForX = [w, base, total](int x) {
        const int rel = std::clamp(x - 8, 0, w);
        return base + quint32(quint64(rel) * total / quint64(w));
    };

    // 按住 BOOT 终点边界拖到 0x08008000 附近：活视图里容量立刻变，不用等松手
    QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier,
                      QPoint(xForAddr(0x08004000u), bar->height() / 2));
    QTest::mouseMove(bar, QPoint(xForAddr(0x08008000u), bar->height() / 2));

    // clampAddr：1KB 向下对齐 + 几何钳制（此处远离上下限，只有对齐生效）
    const quint32 want = addrForX(xForAddr(0x08008000u)) & ~1023u;
    QVERIFY(want > 0x08004000u && want < 0x0807C000u);
    const auto live = bar->liveBlocks();
    QCOMPARE(live.at(0).start, base);
    QCOMPARE(live.at(0).size, want - base);              // BOOT 活尺寸跟手
    QCOMPARE(live.at(1).start, want);                    // APP 起点粘连边界
    QCOMPARE(live.at(1).start + live.at(1).size, 0x0807C000u);   // APP 终点不变
    QCOMPARE(live.at(2).start, 0x0807C000u);             // PARAM 不被波及
    QCOMPARE(live.at(2).size, 0x4000u);

    QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier,
                        QPoint(xForAddr(0x08008000u), bar->height() / 2));

    // 松手后回写表格（既有契约），liveBlocks 回到快照态且已是新事实
    const auto layout = page.partitionLayout();
    QCOMPARE(layout.partitions.at(0).size, want - base);
    QCOMPARE(layout.partitions.at(1).start, want);
    QCOMPARE(bar->liveBlocks().at(0).size, want - base);
}

// v2.61 ⑦「调整分区」：现状布局回填原样出去 + 结构锁死后只能改几何
void TestPartitionPage::loadLayoutRoundTripsAndLocksStructure()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);

    PartitionLayout layout;
    layout.activeImage = QStringLiteral("OTA_A");
    const auto mk = [](const char *name, PartitionKind kind, quint32 start, quint32 size) {
        McuPack::Domain::MemoryPartition p;
        p.name = QLatin1String(name);
        p.kind = kind;
        p.start = start;
        p.size = size;
        return p;
    };
    layout.partitions << mk("BOOT", PartitionKind::Boot, 0x08000000u, 0x8000u)
                      << mk("OTA_A", PartitionKind::App, 0x08008000u, 0x38000u)
                      << mk("PARAM", PartitionKind::Param, 0x0807C000u, 0x4000u);
    page.loadLayout(layout, 64 * 1024, true);

    // 回填 = 现状：名字/几何/启动镜像一个不差（对话框的全部事实来源）
    const auto round = page.partitionLayout();
    QCOMPARE(round.partitions.size(), 3);
    QCOMPARE(round.partitions.at(0).name, QStringLiteral("BOOT"));
    QCOMPARE(round.partitions.at(0).start, 0x08000000u);
    QCOMPARE(round.partitions.at(0).size, 0x8000u);
    QCOMPARE(round.partitions.at(1).start, 0x08008000u);
    QCOMPARE(round.partitions.at(1).size, 0x38000u);
    QCOMPARE(round.partitions.at(2).kind, PartitionKind::Param);
    QCOMPARE(round.activeImage, QStringLiteral("OTA_A"));
    QVERIFY(page.isComplete());

    // RAM 存档预填（对话框只读展示，ld 重建参数以 mcu_project.json 为准）
    QCOMPARE(page.findChild<QLineEdit *>(QStringLiteral("partitionRamKb"))->text(),
             QStringLiteral("64"));

    // 结构锁死：预设隐藏、启动镜像禁用、名字列不可编辑——添加/删除与几何照常可动
    page.setStructureLocked(true);
    QVERIFY(page.findChild<QPushButton *>(QStringLiteral("partitionAdd"))->isVisibleTo(&page));
    QVERIFY(page.findChild<QPushButton *>(QStringLiteral("partitionRemove"))->isVisibleTo(&page));
    QVERIFY(!page.findChild<QPushButton *>(QStringLiteral("partitionPreset1"))->isVisible());
    QVERIFY(!page.findChild<QComboBox *>(QStringLiteral("partitionActive"))->isEnabled());
    auto *table = page.findChild<QTableWidget *>();
    QVERIFY(table);
    QVERIFY(!(table->item(0, 0)->flags() & Qt::ItemIsEditable));

    // 锁死状态下几何仍然联动：BOOT 起点 0x08000000、容量改 16K，OTA_A 顺移
    page.applyEdgeMove(0, false, 0x08004000u);
    const auto moved = page.partitionLayout();
    QCOMPARE(moved.partitions.at(0).size, 0x4000u);
    QCOMPARE(moved.partitions.at(1).start, 0x08004000u);
    QCOMPARE(moved.partitions.at(1).size, 0x3C000u);
    QCOMPARE(moved.activeImage, QStringLiteral("OTA_A"));
    QVERIFY(page.isComplete());
}

// A11：分区之间有缝隙时，边界也不能拖过邻居（旧版只在"粘住"时取邻居边界，
// 缝隙场景退回全域 → 松手前 UI 上就出现重叠区）。修复后拖动中直接钳住，
// liveBlocks 恒满足"互不重叠 + 在代码区内"。
void TestPartitionPage::dragAcrossGapClampsToNeighborBoundary()
{
    PartitionPage page;
    const DeviceDescriptor dev = f103ze();
    page.setDevice(&dev);

    PartitionLayout layout;
    layout.activeImage = QStringLiteral("OTA_A");
    const auto mk = [](const char *name, PartitionKind kind, quint32 start, quint32 size) {
        McuPack::Domain::MemoryPartition p;
        p.name = QLatin1String(name);
        p.kind = kind;
        p.start = start;
        p.size = size;
        return p;
    };
    // BOOT 与 OTA_A 之间留 0x8000 缝隙
    layout.partitions << mk("BOOT", PartitionKind::Boot, 0x08000000u, 0x8000u)
                      << mk("OTA_A", PartitionKind::App, 0x08010000u, 0x30000u)
                      << mk("PARAM", PartitionKind::Param, 0x0807C000u, 0x4000u);
    page.loadLayout(layout, 64 * 1024, true);

    page.resize(800, 400);
    page.show();
    QTest::qWait(100);

    auto *bar = page.findChild<PartitionBar *>(QStringLiteral("partitionBar"));
    QVERIFY(bar);
    const int w = bar->width() - 16;
    const quint32 base = 0x08000000u;
    const quint32 total = 0x80000u;
    auto xForAddr = [w, base, total](quint32 addr) {
        return 8 + int(quint64(addr - base) * quint64(w) / total);
    };

    // 把 OTA_A 起点拖进 BOOT 内部（跨过整条缝隙）：钳到 BOOT.start + kMinSize
    QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier,
                      QPoint(xForAddr(0x08010000u), bar->height() / 2));
    QTest::mouseMove(bar, QPoint(xForAddr(0x08001000u), bar->height() / 2));
    const auto live = bar->liveBlocks();
    QVERIFY(live.size() == 3);
    for (int i = 1; i < live.size(); ++i)
        QVERIFY(live.at(i - 1).start + live.at(i - 1).size <= live.at(i).start);
    QVERIFY(live.at(1).start >= base + 1024u);       // 至少给 BOOT 留 kMinSize
    QVERIFY(live.at(1).start < 0x08010000u);         // 越过缝隙后钳在邻居边界
    QCOMPARE(live.at(1).start & ~1023u, live.at(1).start);   // 1KB 对齐保持
    QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier,
                        QPoint(xForAddr(0x08001000u), bar->height() / 2));

    // 松手回写表格：同样的几何共识——BOOT 缩到边界，无重叠
    // （不钉精确值：QTest 坐标往返有 ±1px 粒度，钳制语义用一致性断言验）
    const auto after = page.partitionLayout();
    QCOMPARE(after.partitions.size(), 3);
    QVERIFY(after.partitions.at(0).start + after.partitions.at(0).size
            <= after.partitions.at(1).start);
    QVERIFY(after.partitions.at(1).start + after.partitions.at(1).size
            <= after.partitions.at(2).start);
    QVERIFY(after.partitions.at(1).start >= base + PartitionBar::kMinSize);
    QVERIFY(after.partitions.at(1).start < 0x08010000u);   // 跨过缝隙被钳住
    QCOMPARE(after.partitions.at(1).start % 1024u, 0u);    // 1KB 对齐保持
    QCOMPARE(after.partitions.at(0).start, base);
    QCOMPARE(after.partitions.at(0).size, after.partitions.at(1).start - base);  // BOOT 缩到边界
}

// A11（确定性版，免 QTest 坐标往返）：直接调 applyEdgeMove 验缝隙几何共识——
// 吃进邻居 → 邻居缩到边界；缝隙内自由拖动 → 邻居不动
void TestPartitionPage::edgeMoveAcrossGapGeometricConsensus()
{
    const auto mk = [](const char *name, PartitionKind kind, quint32 start, quint32 size) {
        McuPack::Domain::MemoryPartition p;
        p.name = QLatin1String(name);
        p.kind = kind;
        p.start = start;
        p.size = size;
        return p;
    };
    const auto fill = [&mk](PartitionLayout &layout) {
        layout.activeImage = QStringLiteral("OTA_A");
        layout.partitions << mk("BOOT", PartitionKind::Boot, 0x08000000u, 0x8000u)
                          << mk("OTA_A", PartitionKind::App, 0x08010000u, 0x30000u)
                          << mk("PARAM", PartitionKind::Param, 0x0807C000u, 0x4000u);
    };

    // 起点边界吃进 BOOT（跨过 0x8000 缝隙）：OTA_A 钳到指定地址，BOOT 缩到边界
    {
        PartitionPage page;
        const DeviceDescriptor dev = f103ze();
        page.setDevice(&dev);
        PartitionLayout layout;
        fill(layout);
        page.loadLayout(layout, 64 * 1024, true);
        page.applyEdgeMove(1, true, 0x08001000u);
        const auto moved = page.partitionLayout();
        QCOMPARE(moved.partitions.at(1).start, 0x08001000u);
        QCOMPARE(moved.partitions.at(0).start, 0x08000000u);
        QCOMPARE(moved.partitions.at(0).size, 0x1000u);
        // PARAM 紧贴 OTA_A 新终点（relayoutFrom 的 v2.66 定盘：被编辑行起
        // 向后逐行紧贴重排），不再停在旧缝隙处
        QCOMPARE(moved.partitions.at(2).start, 0x08040000u);
    }

    // 起点边界只在缝隙内移动（addr > BOOT end）：BOOT 不缩（邻居未被吃进）；
    // relayoutFrom 的 v2.66 定盘随后把 OTA_A 紧贴 BOOT 终点（缝隙闭合，
    // 与"被编辑行起逐行紧贴重排"同一口径）
    {
        PartitionPage page;
        const DeviceDescriptor dev = f103ze();
        page.setDevice(&dev);
        PartitionLayout layout;
        fill(layout);
        page.loadLayout(layout, 64 * 1024, true);
        page.applyEdgeMove(1, true, 0x08009000u);
        const auto moved = page.partitionLayout();
        QCOMPARE(moved.partitions.at(1).start, 0x08008000u);
        QCOMPARE(moved.partitions.at(0).start, 0x08000000u);
        QCOMPARE(moved.partitions.at(0).size, 0x8000u);        // BOOT 不动
        // OTA_A 容量 = 旧终点 − 拖到的缝隙内地址（0x37000 = 220KB），
        // 紧贴 BOOT 终点后 PARAM 落 0x0803F000
        QCOMPARE(moved.partitions.at(1).size, 0x37000u);
        QCOMPARE(moved.partitions.at(2).start, 0x0803F000u);   // PARAM 紧贴
    }

    // 终点边界吃进 PARAM：hi 钳在 PARAM.end - kMinSize，PARAM 至少剩 1KB。
    // relayout 随后把 OTA_A 起点贴回 BOOT 终点（前移 0x8000），终点整体落
    // 0x0807C000，PARAM 紧贴其后剩 1KB——钳制语义（邻居保底）保持
    {
        PartitionPage page;
        const DeviceDescriptor dev = f103ze();
        page.setDevice(&dev);
        PartitionLayout layout;
        fill(layout);
        page.loadLayout(layout, 64 * 1024, true);
        page.applyEdgeMove(1, false, 0x08080000u);
        const auto moved = page.partitionLayout();
        // 推演链：hi 钳 0x0807FC00 → OTA_A 容量 447KB（0x6FC00）→ relayout
        // 把起点贴回 BOOT 终点 0x08008000 → 终点 0x08077C00 → PARAM 紧贴剩 1KB
        QCOMPARE(moved.partitions.at(1).start, 0x08008000u);
        QCOMPARE(moved.partitions.at(1).size, 0x6FC00u);
        QCOMPARE(moved.partitions.at(2).start, 0x08077C00u);
        QCOMPARE(moved.partitions.at(2).size, PartitionBar::kMinSize);
    }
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
