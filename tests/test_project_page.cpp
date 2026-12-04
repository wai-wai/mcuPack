// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "test_project_page.h"

#include "wizard/project_page.h"
#include "settings_scratch.h"

#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QtTest>

using McuPack::App::ScratchSettingsStore;
using McuPack::Ui::ProjectPage;

namespace {

QLineEdit *nameField(const ProjectPage &page)
{
    return page.findChild<QLineEdit *>(QStringLiteral("projectNameField"));
}

QLineEdit *dirField(const ProjectPage &page)
{
    return page.findChild<QLineEdit *>(QStringLiteral("projectDirField"));
}

QLabel *stateLabel(const ProjectPage &page)
{
    return page.findChild<QLabel *>(QStringLiteral("projectState"));
}

} // namespace

void TestProjectPage::asciiPathIsQuietAndComplete()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    ScratchSettingsStore scratch;
    ProjectPage page(scratch.store());

    nameField(page)->setText(QStringLiteral("blink"));
    dirField(page)->setText(tmp.path());

    QVERIFY(page.isComplete());
    QVERIFY(!stateLabel(page)->text().contains(QStringLiteral("⚠")));
    QVERIFY(stateLabel(page)->styleSheet().isEmpty());
}

void TestProjectPage::nonAsciiPathWarnsAndCompletes()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    ScratchSettingsStore scratch;
    ProjectPage page(scratch.store());

    // v2.156（B11 关满）：真机批次三（v2.155）实证中文路径全链路可用，
    // 阻断降级为非阻断警示——isComplete 放行，状态栏出 ⚠ 提示。
    // mkpath 须在 setText 之前：setText 触发 refreshState 时目录得已在，
    // 否则样式先落 #c0392b 且无人再触发（isComplete 直接调用是新鲜的）
    QVERIFY(QDir().mkpath(tmp.path() + QStringLiteral("/工程目录")));
    nameField(page)->setText(QStringLiteral("blink"));
    dirField(page)->setText(tmp.path() + QStringLiteral("/工程目录"));
    QVERIFY2(page.isComplete(), "非 ASCII 路径已真机验证，不得再拦");
    QVERIFY(stateLabel(page)->text().contains(QStringLiteral("⚠")));
    QVERIFY(stateLabel(page)->text().contains(QStringLiteral("非 ASCII")));
    QVERIFY(stateLabel(page)->styleSheet().contains(QStringLiteral("#b8860b")));
}

void TestProjectPage::trailingDotInPathBlocks()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    ScratchSettingsStore scratch;
    ProjectPage page(scratch.store());

    nameField(page)->setText(QStringLiteral("blink"));
    dirField(page)->setText(tmp.path() + QStringLiteral("/bad."));

    QVERIFY2(!page.isComplete(), "结尾的点会被 Windows 静默剥掉，必须拦下");
    QVERIFY(stateLabel(page)->text().contains(QStringLiteral("空格或点结尾")));
}

void TestProjectPage::spaceInPathBlocks()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(QDir().mkpath(tmp.path() + QStringLiteral("/with space")));
    ScratchSettingsStore scratch;
    ProjectPage page(scratch.store());

    nameField(page)->setText(QStringLiteral("blink"));
    dirField(page)->setText(tmp.path() + QStringLiteral("/with space"));

    // 用户定盘（2026-11-21）：禁止空格路径——工具链对空格路径支持不完整
    QVERIFY2(!page.isComplete(), "空格路径必须拦下");
    QVERIFY(stateLabel(page)->text().contains(QStringLiteral("空格")));
    QVERIFY(stateLabel(page)->styleSheet().contains(QStringLiteral("#c0392b")));
}

void TestProjectPage::overlongPathBlocks()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    ScratchSettingsStore scratch;
    ProjectPage page(scratch.store());

    nameField(page)->setText(QString(190, QLatin1Char('a')));
    dirField(page)->setText(tmp.path());

    QVERIFY2(!page.isComplete(), "超过 200 字符的工程路径会在构建期撞 MAX_PATH");
    QVERIFY(stateLabel(page)->text().contains(QStringLiteral("太长")));
}

void TestProjectPage::moderatelyLongPathWarns()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    ScratchSettingsStore scratch;
    ProjectPage page(scratch.store());

    // 临时目录前缀约 40~60 字符，130 字符的工程名足以越过 150 的提醒线但不越过 200 的拦截线
    nameField(page)->setText(QString(130, QLatin1Char('b')));
    dirField(page)->setText(tmp.path());

    QVERIFY2(page.isComplete(), "偏长只是提醒，不是拦截");
    QVERIFY(stateLabel(page)->text().contains(QStringLiteral("偏长")));

    // v2.156 顺序修复回归：旧实现 >150 提示 early-return 在空格阻断之前，
    // 150~200 字符且含空格的路径只会看到"偏长"提示、空格阻断被吞。
    // 工程名 90 个 b：tmp 前缀约 57 字符，out ≈ 156——越过 150 偏长线但不碰
    // 200 拦截线（130 个 b 会让 out=202 先撞"太长"，空格分支根本走不到）
    QVERIFY(QDir().mkpath(tmp.path() + QStringLiteral("/长 目录")));
    nameField(page)->setText(QString(90, QLatin1Char('b')));
    dirField(page)->setText(tmp.path() + QStringLiteral("/长 目录"));

    QVERIFY2(!page.isComplete(), "偏长+空格：空格阻断（用户定盘）必须优先于偏长提醒");
    QVERIFY(stateLabel(page)->text().contains(QStringLiteral("空格")));
    QVERIFY(stateLabel(page)->styleSheet().contains(QStringLiteral("#c0392b")));
}

int main(int argc, char *argv[])
{
    // 本机没有可用的 GUI 会话，强制 offscreen：控件树真建、布局真算，只是不出窗口
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestProjectPage tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_project_page.moc"
