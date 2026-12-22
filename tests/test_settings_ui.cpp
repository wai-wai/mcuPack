// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 设置页的真控件测试（v2.32）。
//
// 为什么这么写：设置页以前只能靠"点开看看"验收，而本机没有 GUI 自动化
// （computer-use 三次初始化都超时）。于是"五个子页拆开了、行为没变"这句话
// 没有任何证据 —— 这正是审计反复点的那种"看着对、没人验"。
//
// 这里用 offscreen 平台真建出控件树：真 setValue / 真 setText / 真点 apply，
// 然后读 SettingsStore 断言字段落地。它验的是**字段映射**（哪个控件对哪个键），
// 不能替人判断"摆得好不好看"，但能挡住 95% 的拆分事故：某个 tab 忘了 load、
// 忘了 save、或 save 里拷错键。
//
// 也验证 PathsTab 的"探测填充"：真建临时目录树（sdk/gcc-12.3/bin/arm-none-eabi-gcc.exe
// + sdk/cmsis/Include/core_cm3.h + packs/），真调 refreshDerivedFields() 看它填不填。

#include "pack_manager_dialog.h"
#include "settings_page/mcupack_settings_widget.h"
#include "settings_page/settings_tabs.h"
#include "settings_scratch.h"
#include "settings_store.h"
#include "theme_palette.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QtTest>

using McuPack::App::ScratchSettingsStore;
using McuPack::App::SettingsStore;
using McuPack::Internal::McuPackSettingsWidget;
using McuPack::Internal::PathsTab;
using McuPack::Ui::PackManagerDialog;

namespace {

// 造一棵"像个工具根"的目录树：gcc 的 exe 必须真实存在，填充逻辑才会认
bool makeFakeToolsRoot(const QString &root)
{
    const QDir dir(root);
    const QStringList subdirs = {
        QStringLiteral("sdk/gcc-12.3/bin"),
        QStringLiteral("sdk/cmsis/Include"),
        QStringLiteral("packs"),
    };
    for (const QString &sub : subdirs) {
        if (!dir.mkpath(sub))
            return false;
    }
    const QString gccExe = dir.filePath(QStringLiteral("sdk/gcc-12.3/bin/arm-none-eabi-gcc.exe"));
    QFile gcc(gccExe);
    if (!gcc.open(QIODevice::WriteOnly))
        return false;
    gcc.write("stub");
    gcc.close();
    QFile coreHeader(dir.filePath(QStringLiteral("sdk/cmsis/Include/core_cm3.h")));
    if (!coreHeader.open(QIODevice::WriteOnly))
        return false;
    coreHeader.write("/* stub */");
    coreHeader.close();
    return true;
}

} // namespace

class TestSettingsUi : public QObject
{
    Q_OBJECT

private slots:
    void defaultsAreClean();
    void editInAnyTabMakesItDirty();
    void applyWritesAllFiveTabs();
    void revertDropsEdits();
    void derivedFieldsFillOnlyEmptyOnes();
    void uiThemeAdaptsToPalette();   // v2.166：M41-① 语义色按亮/暗主题自适应
    void packManagerButtonsFollowSelection();   // F1：选中版本才可操作，刷新后按选中态恢复
};

// v2.166（M41-①，§6.6.25）：语义状态色按 IDE 亮/暗主题自适应——
// 亮色档与历史硬编码常量逐字节一致（防漂移基线）；把 QApplication palette
// 调暗后取到亮变体（GitHub Dark 系）。offscreen 真建 QApplication，可真换调色板。
void TestSettingsUi::uiThemeAdaptsToPalette()
{
    // 亮色基线：显式设回默认（浅色）调色板，不依赖 offscreen 环境初始值
    const QPalette light;
    QApplication::setPalette(light);
    QCOMPARE(McuPack::Ui::statusError().name(QColor::HexRgb), QStringLiteral("#c0392b"));
    QCOMPARE(McuPack::Ui::statusWarning().name(QColor::HexRgb), QStringLiteral("#b8860b"));
    QCOMPARE(McuPack::Ui::statusSuccess().name(QColor::HexRgb), QStringLiteral("#1e8449"));
    QCOMPARE(McuPack::Ui::statusNote().name(QColor::HexRgb), QStringLiteral("#7f8c8d"));

    // 调暗窗底 → 暗色变体（深底可读），还原时回到亮色档
    QPalette dark = light;
    dark.setColor(QPalette::Window, QColor(0x1e, 0x1f, 0x22));
    QApplication::setPalette(dark);
    QCOMPARE(McuPack::Ui::statusError().name(QColor::HexRgb), QStringLiteral("#ff7b72"));
    QCOMPARE(McuPack::Ui::statusWarning().name(QColor::HexRgb), QStringLiteral("#e3b341"));
    QCOMPARE(McuPack::Ui::statusSuccess().name(QColor::HexRgb), QStringLiteral("#3fb950"));
    QCOMPARE(McuPack::Ui::statusNote().name(QColor::HexRgb), QStringLiteral("#8b949e"));

    // 暗色主题真渲染截图（M41-① 真机验收附证：同一控件管线，深底上四色可读）。
    // 落 .workbuddy 供验收台账引用；offscreen 平台 grab() 也有效。
    {
        QWidget canvas;
        canvas.resize(420, 150);
        canvas.setAutoFillBackground(true);
        canvas.setPalette(dark);
        auto *layout = new QVBoxLayout(&canvas);
        const auto addLabel = [&layout](const QString &text, const QColor &c) {
            auto *l = new QLabel(text);
            l->setStyleSheet(McuPack::Ui::statusStyle(c));
            layout->addWidget(l);
        };
        addLabel(QStringLiteral("🟢 找到：C:/Qt/qtcreator-20.0.2/bin（成功）"),
                 McuPack::Ui::statusSuccess());
        addLabel(QStringLiteral("⚠ 没探测到工具根：请手动选择（警告）"),
                 McuPack::Ui::statusWarning());
        addLabel(QStringLiteral("✗ 未找到探针驱动（错误）"), McuPack::Ui::statusError());
        addLabel(QStringLiteral("说明：路径留空则按 SDK 目录兜底（灰注）"),
                 McuPack::Ui::statusNote());
        canvas.show();
        const QString shot = qEnvironmentVariable("MCUPACK_REPO")
                             + QStringLiteral("/.workbuddy/v2166-dark-render.png");
        QVERIFY(canvas.grab().save(shot));
    }
    QApplication::setPalette(light);
    QCOMPARE(McuPack::Ui::statusError().name(QColor::HexRgb), QStringLiteral("#c0392b"));
}

void TestSettingsUi::defaultsAreClean()
{
    // load 之后界面 == 存储，脏检查必须是 false（否则设置页一打开就提示"有未保存改动"）
    ScratchSettingsStore store;
    McuPackSettingsWidget widget(&store.store());
    QVERIFY(!widget.isDirtyNow());
}

void TestSettingsUi::editInAnyTabMakesItDirty()
{
    ScratchSettingsStore store;
    McuPackSettingsWidget widget(&store.store());
    auto *portBase = widget.findChild<QSpinBox *>(QStringLiteral("portBase"));
    QVERIFY2(portBase, "调试子页的端口控件没找到：子页可能没被建出来，或 objectName 丢了");
    portBase->setValue(4444);
    QVERIFY(widget.isDirtyNow());
}

void TestSettingsUi::applyWritesAllFiveTabs()
{
    // 五个子页各改一个字段，apply 后逐个确认落地。
    // 拆分类最典型的翻车方式就是"某个 tab 的 save 没被调用"，这条能直接抓住。
    ScratchSettingsStore store;
    McuPackSettingsWidget widget(&store.store());

    auto *toolsRoot = widget.findChild<QLineEdit *>(QStringLiteral("toolsRoot"));
    auto *hse = widget.findChild<QSpinBox *>(QStringLiteral("hseMhz"));
    auto *portBase = widget.findChild<QSpinBox *>(QStringLiteral("portBase"));
    auto *concurrent = widget.findChild<QSpinBox *>(QStringLiteral("concurrent"));
    auto *logLevel = widget.findChild<QComboBox *>(QStringLiteral("logLevel"));
    QVERIFY(toolsRoot && hse && portBase && concurrent && logLevel);

    toolsRoot->setText(QStringLiteral("C:/mcupack-test-tools"));
    hse->setValue(12);
    portBase->setValue(4567);
    concurrent->setValue(7);
    logLevel->setCurrentText(QStringLiteral("debug"));

    widget.applyToStore();

    QCOMPARE(store.store().env().read().toolsRoot, QStringLiteral("C:/mcupack-test-tools"));   // 子页 1
    QCOMPARE(store.store().generate().read().hseHz, 12000000u);                                    // 子页 2
    QCOMPARE(store.store().debug().read().portBase, 4567);                                      // 子页 3
    QCOMPARE(store.store().network().read().concurrent, 7);                                       // 子页 4
    QCOMPARE(store.store().log().read().level, QStringLiteral("debug"));                   // 子页 5
    QVERIFY(!widget.isDirtyNow());   // apply 之后快照已刷新
}

void TestSettingsUi::revertDropsEdits()
{
    ScratchSettingsStore store;
    McuPackSettingsWidget widget(&store.store());
    auto *portBase = widget.findChild<QSpinBox *>(QStringLiteral("portBase"));
    QVERIFY(portBase);
    const int original = portBase->value();
    portBase->setValue(original + 1);
    QVERIFY(widget.isDirtyNow());

    widget.revert();
    QVERIFY(!widget.isDirtyNow());
    QCOMPARE(portBase->value(), original);
    QCOMPARE(store.store().debug().read().portBase, original);   // revert 不许碰存储
}

void TestSettingsUi::derivedFieldsFillOnlyEmptyOnes()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(makeFakeToolsRoot(tmp.path()));

    PathsTab tab;
    tab.widget();   // 建控件

    // 第一次：三个派生位置都空着，应该被填上
    auto *toolsRoot = tab.widget()->findChild<QLineEdit *>(QStringLiteral("toolsRoot"));
    auto *gccDir = tab.widget()->findChild<QLineEdit *>(QStringLiteral("gccDir"));
    auto *cmsisDir = tab.widget()->findChild<QLineEdit *>(QStringLiteral("cmsisDir"));
    auto *packRoots = tab.widget()->findChild<QPlainTextEdit *>(QStringLiteral("packRoots"));
    QVERIFY(toolsRoot && gccDir && cmsisDir && packRoots);

    toolsRoot->setText(tmp.path());
    tab.refreshDerivedFields();
    // 界面与存储用同一套写法（'/' 分隔、cleanPath），否则 load→save 不幂等
    QCOMPARE(gccDir->text(),
             QDir(tmp.path()).absoluteFilePath(QStringLiteral("sdk/gcc-12.3")));
    QCOMPARE(cmsisDir->text(),
             QDir(tmp.path()).absoluteFilePath(QStringLiteral("sdk/cmsis/Include")));
    QVERIFY(packRoots->toPlainText().contains(QStringLiteral("packs")));

    // 第二次：用户手填过的值不许被覆盖
    gccDir->setText(QStringLiteral("D:/my/own/gcc"));
    tab.refreshDerivedFields();
    QCOMPARE(gccDir->text(), QStringLiteral("D:/my/own/gcc"));
}

// F1（2026-12-22 审核）：Pack 管理器的禁用/删除/打开目录三按钮必须随选中态启用。
// 原实现只在 refreshTable() 末尾 setEnabled(false)，无任何启用路径 —— 三按钮永久不可点。
// 这里真建 offscreen 控件树：造一个 <root>/<vendor>/<pack>/<version>/ 目录，选中前后断言。
void TestSettingsUi::packManagerButtonsFollowSelection()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString versionDir = QDir(root.path()).filePath(
        QStringLiteral("Vendor/Vendor.Pack/1.0.0"));
    QVERIFY(QDir().mkpath(versionDir));

    ScratchSettingsStore scratch;
    auto opt = scratch.store().env().read();
    opt.packRoots = { QDir(root.path()).absolutePath() };
    scratch.store().env().write(opt);

    PackManagerDialog dlg(scratch.store());
    auto *table = dlg.findChild<QTableWidget *>();
    auto *toggle = dlg.findChild<QPushButton *>(QStringLiteral("packManagerToggle"));
    auto *remove = dlg.findChild<QPushButton *>(QStringLiteral("packManagerRemove"));
    auto *open = dlg.findChild<QPushButton *>(QStringLiteral("packManagerOpen"));
    QVERIFY(table && toggle && remove && open);
    QCOMPARE(table->rowCount(), 1);

    // 初始无选中：三按钮禁用
    QVERIFY(!toggle->isEnabled());
    QVERIFY(!remove->isEnabled());
    QVERIFY(!open->isEnabled());

    // 选中版本：三按钮立即启用，文案按 marker 状态为「禁用」
    table->selectRow(0);
    QVERIFY(toggle->isEnabled());
    QVERIFY(remove->isEnabled());
    QVERIFY(open->isEnabled());
    QCOMPARE(toggle->text(), QStringLiteral("禁用"));

    // 放禁用 marker 后刷新：选中态保持，按钮仍可点且文案翻转为「启用」
    QFile marker(QDir(versionDir).filePath(QStringLiteral(".mcupack-disabled")));
    QVERIFY(marker.open(QIODevice::WriteOnly));
    marker.close();
    QMetaObject::invokeMethod(&dlg, "refreshTable", Qt::DirectConnection);
    QVERIFY(toggle->isEnabled());
    QCOMPARE(toggle->text(), QStringLiteral("启用"));

    // 反向防呆：取消选中立即禁用
    table->clearSelection();
    QVERIFY(!toggle->isEnabled());
    QVERIFY(!remove->isEnabled());
    QVERIFY(!open->isEnabled());
}

int main(int argc, char *argv[])
{
    // 本机没有可用的 GUI 会话（computer-use 初始化一直超时），所以这里强制 offscreen：
    // 控件树真建、布局真算，只是不出窗口。
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestSettingsUi tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_settings_ui.moc"
