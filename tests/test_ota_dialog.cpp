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

#include "repo_root.h"
#include "ota_update_dialog.h"

#include "executable_locator.h"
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
    // D48：夹具路径拼 mcupackRepoRoot()，不写死开发机盘符
    return QStringLiteral(R"({
  "schema": "mcupack/1",
  "projectName": "otatest",
  "device": { "name": "STM32F103ZE", "pack": "Keil.STM32F1xx_DFP",
              "packPath": "%1", "svd": "" },
  "toolchain": { "gccDir": "%2" },
  "link": { "script": "ld/otatest.ld", "stackSize": 1024, "heapSize": 512,
            "ramSizeOverride": 0, "useRam2": false }
})")
        .arg(mcupackRepoRoot() + QStringLiteral("/tests/data/packs/mini-f1.pack"),
             mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3"));
}

} // namespace

class TestOtaDialog : public QObject
{
    Q_OBJECT

private slots:
    void failedToStartReenablesDetectButton();   // D7
    void allPhasesCarryGdbPath();                // v2.161
    void gbkOutputRendersWithoutGarbage();       // v2.162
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

// v2.161：OTA 对话框烧镜像两阶段（FlashImage / FlashRecord）此前只拼
// debugBaseArguments() 而漏 --gdb（只有 startDetect 手工追加）——
// --flash-image 模式 toolRootForGdb("") 空 → pyocd 解析只剩 PATH → E061 exit 2。
// 修 = --gdb 收进 debugBaseArguments() 唯一来源。用例借 D7 的 FailedToStart
// 路径让 collectInputs 跑通（m_gdbPath 已按 gccDir 解析），直连断言基础参数。
void TestOtaDialog::allPhasesCarryGdbPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    put(dir.path(), QStringLiteral("mcupack/mcu_project.json"), projectJson());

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

    QTimer closer;
    closer.setInterval(100);
    connect(&closer, &QTimer::timeout, this, []() {
        if (QWidget *modal = QApplication::activeModalWidget())
            modal->close();
    });
    closer.start();

    detect->click();   // collectInputs 过 → start（伪工具）→ FailedToStart

    for (int i = 0; i < 100 && !detect->isEnabled(); ++i)
        QTest::qWait(100);
    closer.stop();
    QVERIFY2(detect->isEnabled(), "FailedToStart 后「检测槽」必须归位");

    // 至此 collectInputs 已跑通，m_gdbPath 已按 gcc-12.3 解析——
    // 基础参数必须自带 --gdb（FlashImage / FlashRecord 两阶段同源）
    const QStringList args = dialog.debugBaseArguments();
    const int gdbIdx = args.indexOf(QStringLiteral("--gdb"));
    QVERIFY2(gdbIdx >= 0, "debugBaseArguments 必须含 --gdb（v2.161）");
    QVERIFY2(gdbIdx + 1 < args.size(), "--gdb 后必须跟 gdb 路径");
    // 期望值与 collectInputs 同一解析函数（gcc-12.3 里有 gdb-py3.exe，优先 py3 版）
    const QString expectedGdb = App::resolveArmGdbExecutable(
        mcupackRepoRoot() + QStringLiteral("/tools/sdk/gcc-12.3"));
    QCOMPARE(args.at(gdbIdx + 1), expectedGdb);

    qunsetenv("MCUPACK_DEBUG_TOOL");
}

// v2.162：OTA 日志解码回归——onProcessFinished 此前按本地代码页硬解子进程输出，
// mcupack_debug / pyocd 的 UTF-8 中文行全部乱码。修 = 换 infra 的
// decodeProcessOutput（严格 UTF-8 往返校验、非法序列回退本地代码页）。
// 用例让伪工具输出真 GBK 字节：MCUPACK_DEBUG_TOOL 指向真 cmd.exe，它对
// '--target …' 参数报「不是内部或外部命令」（936 系统固定输出，stderr 为 GBK），
// 走 Detect 失败路径但日志照记——断言 GBK 行被正确回退解码、无 U+FFFD。
// UTF-8 优先路径由 test_debugserver 的纯函数用例覆盖，不在此重复。
void TestOtaDialog::gbkOutputRendersWithoutGarbage()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    put(dir.path(), QStringLiteral("mcupack/mcu_project.json"), projectJson());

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

    const QString cmd = qEnvironmentVariable("COMSPEC");
    QVERIFY2(!cmd.isEmpty(), "COMSPEC 不可用——找不到 cmd.exe");
    qputenv("MCUPACK_DEBUG_TOOL", QDir::toNativeSeparators(cmd).toLocal8Bit());

    McuPack::Internal::OtaUpdateDialog dialog(dir.path());
    auto *detect = [&dialog]() -> QPushButton * {
        for (QPushButton *b : dialog.findChildren<QPushButton *>()) {
            if (b->text() == QStringLiteral("检测槽"))
                return b;
        }
        return nullptr;
    }();
    QVERIFY(detect);

    auto *imageEdit = [&dialog, &dir]() -> QLineEdit * {
        for (QLineEdit *le : dialog.findChildren<QLineEdit *>()) {
            if (le->text() != dir.path() && !le->text().contains(QDir::separator()))
                return le;
        }
        return nullptr;
    }();
    QVERIFY(imageEdit);
    imageEdit->setText(QDir(dir.path()).filePath(QStringLiteral("firmware.bin")));

    // cmd 对未知命令可能弹窗/交互分支，预排常驻定时器兜底关模态
    QTimer closer;
    closer.setInterval(100);
    connect(&closer, &QTimer::timeout, this, []() {
        if (QWidget *modal = QApplication::activeModalWidget())
            modal->close();
    });
    closer.start();

    detect->click();   // cmd.exe 启动成功 → 报错退出 → Detect 失败路径

    for (int i = 0; i < 100 && !detect->isEnabled(); ++i)
        QTest::qWait(100);
    closer.stop();
    QVERIFY2(detect->isEnabled(), "失败后「检测槽」必须归位");

    auto *logEdit = dialog.findChild<QPlainTextEdit *>();
    QVERIFY(logEdit);
    const QString logText = logEdit->toPlainText();
    // GBK 行正确回退解码：中文报错可读（英文系统的 cmd 走 not recognized 分支）
    QVERIFY2(logText.contains(QStringLiteral("不是内部或外部命令"))
                 || logText.contains(QStringLiteral("not recognized")),
             qPrintable(logText.right(300)));
    // 解码失败最直观的破相标记是 U+FFFD 替换符，一行都不许有
    QVERIFY2(!logText.contains(QChar(0xFFFD)),
             qPrintable(logText.right(300)));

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
