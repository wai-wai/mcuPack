// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦ 第 3 项：独立「结构升级」对话框的接线冒烟测试。
// offscreen 真建控件树，验三件事：能生成完整清单预览、现状不合法时禁用落盘、
// pack 缺失时给人话。真正落盘由 test_build_upgrade_artifacts 端到端覆盖，
// 这里不点「应用升级」（会弹二次确认框，自动化里不该阻塞）。

#include "upgrade_partitions_dialog.h"

#include "devicedescriptor.h"
#include "fs/file_writer.h"
#include "partitions.h"
#include "use_cases/build_upgrade_artifacts.h"
#include "use_cases/scan_devices.h"
#include "use_cases/upgrade_project_structure.h"
#include "wizard/partition_page.h"
#include "project_renderer.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QtTest>

using namespace McuPack;

namespace {

QString repoRoot()
{
    // D48：优先环境变量，其次从可执行文件往上找仓库根（tests/data/packs 为锚），
    // 都落空返回空路径——夹具存在性断言会给出清晰报错，不写死开发机盘符
    const QString env = qEnvironmentVariable("MCUPACK_REPO");
    if (!env.isEmpty())
        return QDir::fromNativeSeparators(env);
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("tests/data/packs/mini-f1.pack"))))
            return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    return {};
}

QString miniPack()
{
    const QString env = qEnvironmentVariable("MCUPACK_F1_PACK");
    return env.isEmpty() ? repoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack")
                         : env;
}

void put(const QString &root, const QString &rel, const QString &text)
{
    const QString path = QDir(root).filePath(rel);
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile out(path);
    QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Text));
    const QByteArray bytes = text.toUtf8();
    QCOMPARE(out.write(bytes), qint64(bytes.size()));
    out.close();
}

QString projectJson(const QString &packPath)
{
    return QStringLiteral(R"({
  "schema": "mcupack/1",
  "projectName": "uptest",
  "device": { "name": "STM32F103ZE", "pack": "Keil.STM32F1xx_DFP", "packPath": "%1", "svd": "" },
  "link": { "script": "ld/uptest.ld", "stackSize": 1024, "heapSize": 512,
            "ramSizeOverride": 0, "useRam2": false }
})").arg(packPath);
}

void makeSingleAppProject(const QString &root, const QString &packPath)
{
    put(root, QStringLiteral("mcupack/mcu_project.json"), projectJson(packPath));
    put(root, QStringLiteral("src/user/main.c"), QStringLiteral("int main(void){return 0;}\n"));
    put(root, QStringLiteral("src/user/sensor.c"), QStringLiteral("int sensor(void){return 1;}\n"));
    put(root, QStringLiteral("ld/uptest.ld"), QStringLiteral("/* old single ld */\n"));
    put(root, QStringLiteral("CMakeLists.txt"),
        McuPack::App::ProjectRenderer::cmakeListsSource(
            QStringLiteral("uptest"), {QStringLiteral("STM32F10X_HD")},
            {QStringLiteral("src/spl/stm32f10x_gpio.c")}, {}, QString(), false));
    put(root, QStringLiteral("CMakePresets.json"), QStringLiteral(R"({
  "version": 3,
  "configurePresets": [
    { "name": "debug", "cacheVariables": {
        "MCU_GCC_DIR": "E:/tools/gcc",
        "MCU_LD_SCRIPT": "${sourceDir}/ld/uptest.ld" } }
  ]
})"));
}

} // namespace

class TestUpgradeDialog : public QObject
{
    Q_OBJECT

private slots:
    void previewsFullUpgradeForSingleAppProject();
    void paramCheckboxAddsRuntimeTableToPreview();
    void disablesWhenAppDirectoryAlreadyHasFiles();
    void reportsMissingDevicePack();
    void sizeEditsStillWorkAfterClamp();
    void typedEditsStillWorkAfterClamp();
    void addPartitionAutoRefreshesPreviewAndApply();
    void upgradeApplyResetsBuildCache();
    void structureLockKeepsActiveImageDisabled();   // D6
};

void TestUpgradeDialog::previewsFullUpgradeForSingleAppProject()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pack = miniPack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(pack));
    makeSingleAppProject(dir.path(), pack);

    McuPack::Internal::UpgradePartitionsDialog dialog(dir.path());
    auto *applyBtn = dialog.findChild<QPushButton *>(QStringLiteral("upgradePartitionsApply"));
    auto *preview = dialog.findChild<QPlainTextEdit *>(QStringLiteral("upgradePartitionsPreview"));
    auto *state = dialog.findChild<QLabel *>(QStringLiteral("upgradePartitionsState"));
    QVERIFY(applyBtn);
    QVERIFY(preview);
    QVERIFY(state);
    QVERIFY2(applyBtn->isEnabled(), qPrintable(state->text()));
    QVERIFY(state->text().contains(QStringLiteral("预览已生成")));
    const QString text = preview->toPlainText();
    QVERIFY(text.contains(QStringLiteral("将删除（1）")));
    QVERIFY(text.contains(QStringLiteral("将移动，内容一字不改（2）")));
    QVERIFY(text.contains(QStringLiteral("将写入/重写生成物（9）")));
    QVERIFY(text.contains(QStringLiteral("src/user/main.c → src/app/main.c")));
    QVERIFY(text.contains(QStringLiteral("ld/boot.ld")));
    QVERIFY(text.contains(QStringLiteral("MCU_LD_SCRIPT")));   // 变换说明里要点名
}

void TestUpgradeDialog::paramCheckboxAddsRuntimeTableToPreview()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pack = miniPack();
    QVERIFY2(QFileInfo::exists(pack), qPrintable(pack));
    makeSingleAppProject(dir.path(), pack);

    McuPack::Internal::UpgradePartitionsDialog dialog(dir.path());
    auto *check = dialog.findChild<QCheckBox *>(QStringLiteral("upgradePartitionsParamCheck"));
    auto *preview = dialog.findChild<QPlainTextEdit *>(QStringLiteral("upgradePartitionsPreview"));
    auto *state = dialog.findChild<QLabel *>(QStringLiteral("upgradePartitionsState"));
    auto *applyBtn = dialog.findChild<QPushButton *>(QStringLiteral("upgradePartitionsApply"));
    QVERIFY(check);
    QVERIFY(preview);
    QVERIFY(state);
    QVERIFY(applyBtn);
    QVERIFY(!check->isChecked());
    QVERIFY2(applyBtn->isEnabled(), qPrintable(state->text()));
    QVERIFY(preview->toPlainText().contains(QStringLiteral("将写入/重写生成物（9）")));

    // 勾选 → 重算默认几何（从 app_b 尾部切出 PARAM 双槽）→ 自动刷新预览
    check->setChecked(true);
    const QString text = preview->toPlainText();
    QVERIFY2(state->text().contains(QStringLiteral("预览已生成")), qPrintable(state->text()));
    QVERIFY2(applyBtn->isEnabled(), qPrintable(state->text()));
    QVERIFY(text.contains(QStringLiteral("将写入/重写生成物（11）")));
    QVERIFY(text.contains(QStringLiteral("src/partition_store.c")));
    QVERIFY(text.contains(QStringLiteral("src/partition_flash_f1.c")));
    QVERIFY(text.contains(QStringLiteral("PARAM")));
    QVERIFY(text.contains(QStringLiteral("参数区")));

    // 取消勾选 → 回到无参数区口径，运行期表源文件从清单里消失
    check->setChecked(false);
    QVERIFY(preview->toPlainText().contains(QStringLiteral("将写入/重写生成物（9）")));
    QVERIFY(!preview->toPlainText().contains(QStringLiteral("src/partition_store.c")));
}

void TestUpgradeDialog::disablesWhenAppDirectoryAlreadyHasFiles()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path(), miniPack());
    put(dir.path(), QStringLiteral("src/app/main.c"), QStringLiteral("// user's own\n"));

    McuPack::Internal::UpgradePartitionsDialog dialog(dir.path());
    auto *applyBtn = dialog.findChild<QPushButton *>(QStringLiteral("upgradePartitionsApply"));
    auto *state = dialog.findChild<QLabel *>(QStringLiteral("upgradePartitionsState"));
    QVERIFY(applyBtn);
    QVERIFY(!applyBtn->isEnabled());
    QVERIFY(state->text().contains(QStringLiteral("src/app/")));
}

void TestUpgradeDialog::reportsMissingDevicePack()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path(), QStringLiteral("E:/no/such/pack.pack"));

    McuPack::Internal::UpgradePartitionsDialog dialog(dir.path());
    auto *applyBtn = dialog.findChild<QPushButton *>(QStringLiteral("upgradePartitionsApply"));
    auto *state = dialog.findChild<QLabel *>(QStringLiteral("upgradePartitionsState"));
    QVERIFY(applyBtn);
    QVERIFY(!applyBtn->isEnabled());
    QVERIFY(state->text().contains(QStringLiteral("器件描述")));
}

// L4 回归：钳位发生后再改小 / 再添加，任何操作都无效（用户实测）。
// 复现用户操作序列：BOOT 16→48（尾部让位）→ OTA_A 232→280（钳到上限）
// → 之后改小 OTA_A、再点添加分区，必须仍然生效。
namespace {

QSpinBox *sizeBoxAt(QTableWidget *table, int row)
{
    return qobject_cast<QSpinBox *>(table->cellWidget(row, 3));
}

} // namespace

void TestUpgradeDialog::sizeEditsStillWorkAfterClamp()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path(), miniPack());

    McuPack::Internal::UpgradePartitionsDialog dialog(dir.path());
    auto *table = dialog.findChild<QTableWidget *>();
    auto *addBtn = dialog.findChild<QPushButton *>(QStringLiteral("partitionAdd"));
    auto *page = dialog.findChild<McuPack::Ui::PartitionPage *>();
    QVERIFY(table);
    QVERIFY(addBtn);
    QVERIFY(page);
    QCOMPARE(table->rowCount(), 3);

    // 初始默认布局：BOOT 16 / OTA_A 248 / OTA_B 248（代码区 512 KB）
    QCOMPARE(sizeBoxAt(table, 0)->value(), 16);
    QCOMPARE(sizeBoxAt(table, 1)->value(), 248);
    QCOMPARE(sizeBoxAt(table, 2)->value(), 248);

    // ① BOOT 16→48：尾部 OTA_B 让位 248→216
    sizeBoxAt(table, 0)->setValue(48);
    QCOMPARE(sizeBoxAt(table, 2)->value(), 216);

    // ② OTA_A 248→280：尾部 OTA_B 再让位 216→184
    sizeBoxAt(table, 1)->setValue(280);
    QCOMPARE(sizeBoxAt(table, 2)->value(), 184);

    // ③ 超大值触发钳制：OTA_A 钳回 280（其余已占 232）
    sizeBoxAt(table, 1)->setValue(1000);
    QCOMPARE(sizeBoxAt(table, 1)->value(), 280);

    // ④ 钳位后再改小：必须仍然生效（L4 实测改小无效）
    sizeBoxAt(table, 1)->setValue(100);
    QVERIFY2(sizeBoxAt(table, 1)->value() == 100,
             qPrintable(QStringLiteral("改小后 OTA_A=%1").arg(sizeBoxAt(table, 1)->value())));

    // ⑤ 钳位后再添加分区：必须仍然生效（L4 实测添加无反应）
    QVERIFY2(addBtn->isEnabled(), "添加分区按钮应可用");
    QVERIFY2(page->addPartition(McuPack::Domain::PartitionKind::Param),
             "钳位后添加 param 分区应成功");
    QCOMPARE(table->rowCount(), 4);
}

// L4 实测「添加分区后点应用升级没反应」：预览/apply 状态只在构造和手动
// 「刷新预览」时重算，分区页变化后从不自动跟进。修 = 连 completeChanged
// → 150ms 防抖 → refreshPreview。本用例验证改容量 + 添加分区后预览自动重算。
void TestUpgradeDialog::addPartitionAutoRefreshesPreviewAndApply()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path(), miniPack());

    McuPack::Internal::UpgradePartitionsDialog dialog(dir.path());
    auto *applyBtn = dialog.findChild<QPushButton *>(QStringLiteral("upgradePartitionsApply"));
    auto *preview = dialog.findChild<QPlainTextEdit *>(QStringLiteral("upgradePartitionsPreview"));
    auto *table = dialog.findChild<QTableWidget *>();
    auto *page = dialog.findChild<McuPack::Ui::PartitionPage *>();
    QVERIFY(applyBtn && preview && table && page);
    QVERIFY(applyBtn->isEnabled());
    QCOMPARE(table->rowCount(), 3);

    // 腾空间：OTA_B 248→232（预留 16K param），再添加 param 分区
    sizeBoxAt(table, 2)->setValue(232);
    QVERIFY(page->addPartition(McuPack::Domain::PartitionKind::Param));
    QCOMPARE(table->rowCount(), 4);

    // 防抖 150ms 后预览必须自动重算（不点「刷新预览」）
    QTest::qWait(400);
    const QString text = preview->toPlainText();
    QVERIFY2(text.contains(QStringLiteral("PARAM")),
             qPrintable(QStringLiteral("预览应含 PARAM，实际：%1").arg(text.left(200))));
    QVERIFY2(applyBtn->isEnabled(),
             qPrintable(QStringLiteral("布局变化后 apply 应保持可用，状态行：")));
}

// L4 实测 stm32f103666aaa 升级后编不过：单 app 首次 configure 时 toolchain 把
// preset 的 MCU_LD_SCRIPT 固化进 CMakeCache 的 CMAKE_EXE_LINKER_FLAGS（sticky），
// 升级删 preset/改 ld 名都清不掉 → 链接带 -T"旧脚本" → Invalid argument。
// 修 = 升级计划里删 build/*/CMakeCache.txt，IDE 下次构建重新 configure。
void TestUpgradeDialog::upgradeApplyResetsBuildCache()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path(), miniPack());

    // 脏 build 缓存：首次 configure 固化的全局链接参数还指着旧 ld
    const QString cacheRel = QStringLiteral("build/debug/CMakeCache.txt");
    put(dir.path(), cacheRel,
        QStringLiteral("CMAKE_EXE_LINKER_FLAGS:STRING=-nostartfiles "
                       "-Wl,-T\"C:/x/ld/uptest.ld\"\n"
                       "MCU_LD_SCRIPT:UNINITIALIZED=C:/x/ld/uptest.ld\n"));

    const QString pack = miniPack();
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(pack);
    QVERIFY(dev.ok);
    const Domain::DeviceDescriptor *device = dev.index.find(QStringLiteral("STM32F103ZE"));
    QVERIFY(device);

    // 目标布局 = 升级对话框默认：16K BOOT + 两个 248K App（铺满 512K）
    QVector<Domain::MemoryPartition> target = {
        {QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
        {QStringLiteral("OTA_A"), Domain::PartitionKind::App, 0x08004000u, 0x3E000u},
        {QStringLiteral("OTA_B"), Domain::PartitionKind::App, 0x08042000u, 0x3E000u},
    };
    const auto artifacts = App::buildUpgradeArtifacts(dir.path(), *device, target);
    QVERIFY2(artifacts.ok, qPrintable(artifacts.error));

    const auto outcome = App::planProjectUpgrade(dir.path(), *device, target,
                                                 artifacts.artifacts, QStringLiteral("BOOT"));
    QVERIFY2(outcome.ok, qPrintable(outcome.error));
    bool cacheDeleteInPlan = false;
    QString cacheWarn;
    for (const auto &op : outcome.ops) {
        if (op.kind == McuPack::Infra::FileOpKind::Delete
            && op.path.endsWith(QStringLiteral("CMakeCache.txt"))) {
            cacheDeleteInPlan = true;
        }
    }
    QVERIFY2(cacheDeleteInPlan, "升级计划必须包含删除 build/*/CMakeCache.txt");
    QVERIFY2(!outcome.warnings.isEmpty(), "缓存重置要写进 warnings 让预览可见");

    QString err;
    QVERIFY2(App::applyProjectUpgrade(dir.path(), *device, target, artifacts.artifacts, &err,
                                      QStringLiteral("BOOT")),
             qPrintable(err));
    QVERIFY2(!QFileInfo::exists(QDir(dir.path()).filePath(cacheRel)),
             "apply 后脏缓存必须真的被删掉");
}

// D6 回归：结构锁（升级对话框 setStructureLocked(true)）下启动镜像下拉必须
// 恒禁用——旧代码 refreshState 末尾无条件 setEnabled(!multiTarget)，锁只写
// 不读，任何触发 refreshState 的编辑都会覆盖 setStructureLocked 的禁用。
// 判别场景：锁下删掉一个 App（删除在锁内开放，守卫保底 ≥1 BOOT + ≥1 APP），
// 布局退回「分区单镜像」multiTarget=false——旧代码此刻会把下拉重新启用。
void TestUpgradeDialog::structureLockKeepsActiveImageDisabled()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path(), miniPack());

    McuPack::Internal::UpgradePartitionsDialog dialog(dir.path());
    auto *active = dialog.findChild<QComboBox *>(QStringLiteral("partitionActive"));
    auto *table = dialog.findChild<QTableWidget *>();
    auto *removeBtn = dialog.findChild<QPushButton *>(QStringLiteral("partitionRemove"));
    QVERIFY(active);
    QVERIFY(table);
    QVERIFY(removeBtn);
    QVERIFY(removeBtn->isEnabled());   // 锁内开放（v2.67 定盘）
    QVERIFY(!active->isEnabled());     // 锁定即禁用

    // 大小编辑（同步 refreshState）——锁必须活着
    sizeBoxAt(table, 1)->setValue(100);
    QVERIFY2(!active->isEnabled(), "D6：结构锁下编辑后启动镜像下拉必须保持禁用");

    // 删掉 OTA_B：BOOT+OTA_A 双 App 退回分区单镜像（multiTarget=false）
    table->selectRow(2);
    removeBtn->click();
    QCOMPARE(table->rowCount(), 2);
    QVERIFY2(!active->isEnabled(),
             "D6：结构锁下删除行（退回单镜像）必须保持禁用——旧代码会重新启用");
}

// L4 补充：键盘真实键入路径（keyboardTracking 逐字符触发重排），钳位后仍要活着
void TestUpgradeDialog::typedEditsStillWorkAfterClamp()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    makeSingleAppProject(dir.path(), miniPack());

    McuPack::Internal::UpgradePartitionsDialog dialog(dir.path());
    auto *table = dialog.findChild<QTableWidget *>();
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 3);

    // 复现用户前置操作：BOOT 16→48（尾行让位）、OTA_A 248→280（尾行再让位）
    sizeBoxAt(table, 0)->setValue(48);
    QCOMPARE(sizeBoxAt(table, 2)->value(), 216);
    sizeBoxAt(table, 1)->setValue(280);
    QCOMPARE(sizeBoxAt(table, 2)->value(), 184);

    // ① 键盘键入超大值触发钳制（逐字符：1→10→100→1000），应钳回 280
    auto *box = sizeBoxAt(table, 1);
    QVERIFY(box);
    box->selectAll();
    QTest::keyClicks(box, QStringLiteral("1000"));
    QVERIFY2(box->value() == 280,
             qPrintable(QStringLiteral("键入 1000 后应钳到 280，实际 %1").arg(box->value())));

    // ② 键入小值改小：钳位后必须仍然生效
    box->selectAll();
    QTest::keyClicks(box, QStringLiteral("100"));
    QVERIFY2(box->value() == 100,
             qPrintable(QStringLiteral("钳位后键入 100 应生效，实际 %1").arg(box->value())));

    // ③ 键入再加大：尾行让位路径也要活着
    box->selectAll();
    QTest::keyClicks(box, QStringLiteral("300"));
    QVERIFY2(box->value() == 300,
             qPrintable(QStringLiteral("钳位后键入 300 应生效（尾行让位），实际 %1").arg(box->value())));
    QCOMPARE(sizeBoxAt(table, 2)->value(), 164);   // 512-48-300
}

int main(int argc, char *argv[])
{
    // 本机没有可用的 GUI 会话，与 test_partition_page / test_settings_ui 同口径
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestUpgradeDialog tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_upgrade_dialog.moc"
