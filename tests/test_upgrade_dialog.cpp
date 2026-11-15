// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦ 第 3 项：独立「结构升级」对话框的接线冒烟测试。
// offscreen 真建控件树，验三件事：能生成完整清单预览、现状不合法时禁用落盘、
// pack 缺失时给人话。真正落盘由 test_build_upgrade_artifacts 端到端覆盖，
// 这里不点「应用升级」（会弹二次确认框，自动化里不该阻塞）。

#include "upgrade_partitions_dialog.h"

#include "project_renderer.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QtTest>

namespace {

QString repoRoot()
{
    return QStringLiteral("E:/work/mcuPlugin");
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
