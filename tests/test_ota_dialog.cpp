// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// D7 回归：OTA「更新备用槽」对话框的 QProcess 接线冒烟。
// 旧实现只连 finished：QProcess::FailedToStart 不发 finished，而 runDebugTool
// 已把「检测槽」「开始更新」双按钮禁用、状态行停死 → UI 永久卡死（探针工具
// 被 AV 拦截 / 依赖 DLL 丢失 / 文件损坏时必现）。修 = 补 errorOccurred 连接，
// FailedToStart 归位按钮 + 报错（Crashed 仍走 finished 正常失败路径）。
// 触发方式：MCUPACK_DEBUG_TOOL 指向「存在但非法」的伪工具——locateDebugTool
// 的 QFileInfo::exists 过得去，CreateProcess 必败，稳定复现 FailedToStart。

#include "ota_update_dialog.h"

#include "partitions.h"
#include "project_renderer.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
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

QString projectJson()
{
    // D48：夹具路径拼 repoRoot()，不写死开发机盘符
    return QStringLiteral(R"({
  "schema": "mcupack/1",
  "projectName": "otatest",
  "device": { "name": "STM32F103ZE", "pack": "Keil.STM32F1xx_DFP",
              "packPath": "%1", "svd": "" },
  "toolchain": { "gccDir": "%2" },
  "link": { "script": "ld/otatest.ld", "stackSize": 1024, "heapSize": 512,
            "ramSizeOverride": 0, "useRam2": false }
})")
        .arg(repoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack"),
             repoRoot() + QStringLiteral("/tools/sdk/gcc-12.3"));
}

} // namespace

class TestOtaDialog : public QObject
{
    Q_OBJECT

private slots:
    void failedToStartReenablesDetectButton();   // D7
};

void TestOtaDialog::failedToStartReenablesDetectButton()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    put(dir.path(), QStringLiteral("mcupack/mcu_project.json"), projectJson());

    // 真渲染器生成 src/partitions.c：BOOT + 双 App + PARAM（F1 高密度 2KB 页对齐）
    Domain::PartitionLayout layout;
    layout.activeImage = QStringLiteral("OTA_A");
    layout.partitions = {
        {QStringLiteral("BOOT"), Domain::PartitionKind::Boot, 0x08000000u, 0x4000u},
        {QStringLiteral("OTA_A"), Domain::PartitionKind::App, 0x08004000u, 0x3E000u},
        {QStringLiteral("OTA_B"), Domain::PartitionKind::App, 0x08042000u, 0x3E000u},
        {QStringLiteral("PARAM"), Domain::PartitionKind::Param, 0x08082000u, 0x1000u}};
    put(dir.path(), QStringLiteral("src/partitions.c"),
        App::ProjectRenderer::partitionsTableSource(layout));
    put(dir.path(), QStringLiteral("firmware.bin"), QStringLiteral("binpayload"));

    // 存在但非法的伪工具：exists() 过 → collectInputs 过 → start FailedToStart
    const QString fakeTool = QDir(dir.path()).filePath(QStringLiteral("mcupack_debug_fake.exe"));
    put(dir.path(), QStringLiteral("mcupack_debug_fake.exe"),
        QStringLiteral("definitely not an executable"));
    qputenv("MCUPACK_DEBUG_TOOL", QDir::toNativeSeparators(fakeTool).toLocal8Bit());

    McuPack::Internal::OtaUpdateDialog dialog(dir.path());
    auto *detect = [&dialog]() -> QPushButton * {
        for (QPushButton *b : dialog.findChildren<QPushButton *>()) {
            if (b->text() == QStringLiteral("检测槽"))
                return b;
        }
        return nullptr;
    }();
    QVERIFY(detect);
    QVERIFY(detect->isEnabled());

    // 镜像路径是第二个非工程目录的行编辑（控件无 objectName，按文本定位）
    auto *imageEdit = [&dialog, &dir]() -> QLineEdit * {
        for (QLineEdit *le : dialog.findChildren<QLineEdit *>()) {
            if (le->text() != dir.path() && !le->text().contains(QDir::separator()))
                return le;
        }
        return nullptr;
    }();
    QVERIFY(imageEdit);
    imageEdit->setText(QDir(dir.path()).filePath(QStringLiteral("firmware.bin")));

    // FailedToStart 的 errorOccurred 会在 start() 内同步发出 → onProcessError 的
    // 模态告警可能阻塞 click() 本身；预排常驻定时器在嵌套事件循环里关模态。
    QTimer closer;
    closer.setInterval(100);
    connect(&closer, &QTimer::timeout, this, []() {
        if (QWidget *modal = QApplication::activeModalWidget())
            modal->close();
    });
    closer.start();

    detect->click();   // collectInputs 过 → 双按钮禁用 → start（伪工具）→ FailedToStart

    // FailedToStart 异步送达时模态在 qWait 里弹出，同样被 closer 关掉
    for (int i = 0; i < 100 && !detect->isEnabled(); ++i)
        QTest::qWait(100);
    closer.stop();
    QVERIFY2(detect->isEnabled(), "FailedToStart 后「检测槽」必须归位（D7）");

    auto *logEdit = dialog.findChild<QPlainTextEdit *>();
    QVERIFY(logEdit);
    QVERIFY2(logEdit->toPlainText().contains(QStringLiteral("[error]")),
             qPrintable(logEdit->toPlainText().right(200)));

    // 复位环境，不污染同进程后续用例
    qunsetenv("MCUPACK_DEBUG_TOOL");
}

int main(int argc, char *argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestOtaDialog tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_ota_dialog.moc"
