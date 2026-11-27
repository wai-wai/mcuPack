// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.124（M4-1）：工程文档回填 + USER CODE 保护区合并的纯函数单测。
// 不建工程目录、不需要 pack —— 全部喂字符串断言。

#include "project_document.h"
#include "project_diff.h"

#include <QCoreApplication>
#include <QTest>

using namespace McuPack::App;

class TestProjectDocument : public QObject
{
    Q_OBJECT

private slots:
    void mergeRestoresUserLinesBetweenMarkers();
    void mergeWithoutMarkersUsesNewText();
    void mergeMultipleRegionsIndependent();
    void mergeLineCountChange();
    void mergeRejectsMalformedMarkers();
    void markerLinesShareLiteral();
    void unifiedDiffShowsHunkAndSigns();
    void unifiedDiffIdenticalReturnsEmpty();
};

void TestProjectDocument::mergeRestoresUserLinesBetweenMarkers()
{
    const QString oldText = QStringLiteral(
        "line1\n"
        "// USER CODE BEGIN UserGlobals\n"
        "int counter = 7;\n"
        "void hook(void) { counter++; }\n"
        "// USER CODE END UserGlobals\n"
        "line2\n");
    const QString newText = QStringLiteral(
        "line1-new\n"
        "// USER CODE BEGIN UserGlobals\n"
        "// USER CODE END UserGlobals\n"
        "line2-new\n");

    const MergePreservedOutcome r = mergePreservedRegions(newText, oldText);
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(r.restored.contains(QStringLiteral("UserGlobals")));
    QVERIFY(r.text.contains(QStringLiteral("int counter = 7;")));
    QVERIFY(r.text.contains(QStringLiteral("void hook(void) { counter++; }")));
    // 区外用新文本
    QVERIFY(r.text.contains(QStringLiteral("line1-new")));
    QVERIFY(r.text.contains(QStringLiteral("line2-new")));
    QVERIFY(!r.text.contains(QStringLiteral("line1\n")));
    // 空区（old 无）不出现
    QVERIFY(r.missingInNew.isEmpty());
}

void TestProjectDocument::mergeWithoutMarkersUsesNewText()
{
    const QString oldText = QStringLiteral("user hand edit\nno markers here\n");
    const QString newText = QStringLiteral("generated fresh\n");
    const MergePreservedOutcome r = mergePreservedRegions(newText, oldText);
    QVERIFY(r.ok);
    QCOMPARE(r.text, newText);
    QVERIFY(r.restored.isEmpty());
}

void TestProjectDocument::mergeMultipleRegionsIndependent()
{
    const QString oldText = QStringLiteral(
        "// USER CODE BEGIN A\n"
        "a-user\n"
        "// USER CODE END A\n"
        "mid\n"
        "// USER CODE BEGIN B\n"
        "b-user\n"
        "// USER CODE END B\n");
    const QString newText = QStringLiteral(
        "// USER CODE BEGIN A\n"
        "// USER CODE END A\n"
        "mid-new\n"
        "// USER CODE BEGIN B\n"
        "// USER CODE END B\n");
    const MergePreservedOutcome r = mergePreservedRegions(newText, oldText);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.restored.size(), 2);
    QVERIFY(r.text.contains(QStringLiteral("a-user")));
    QVERIFY(r.text.contains(QStringLiteral("b-user")));
    QVERIFY(r.text.contains(QStringLiteral("mid-new")));
}

void TestProjectDocument::mergeLineCountChange()
{
    // 旧区 3 行，新区 1 行占位：回填后应是 3 行
    const QString oldText = QStringLiteral(
        "# USER CODE BEGIN UserCMake\n"
        "add_library(x STATIC a.c)\n"
        "target_link_libraries(x m)\n"
        "message(STATUS hi)\n"
        "# USER CODE END UserCMake\n");
    const QString newText = QStringLiteral(
        "# USER CODE BEGIN UserCMake\n"
        "placeholder\n"
        "# USER CODE END UserCMake\n");
    const MergePreservedOutcome r = mergePreservedRegions(newText, oldText);
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY(r.text.contains(QStringLiteral("add_library(x STATIC a.c)")));
    QVERIFY(r.text.contains(QStringLiteral("target_link_libraries(x m)")));
    QVERIFY(r.text.contains(QStringLiteral("message(STATUS hi)")));
    QVERIFY(!r.text.contains(QStringLiteral("placeholder")));
}

void TestProjectDocument::mergeRejectsMalformedMarkers()
{
    // END 无配对 BEGIN
    const MergePreservedOutcome bad1 = mergePreservedRegions(
        QStringLiteral("// USER CODE END Orphan\n"), QStringLiteral("x\n"));
    QVERIFY(!bad1.ok);
    QVERIFY(!bad1.error.isEmpty());
    QCOMPARE(bad1.text, QStringLiteral("// USER CODE END Orphan\n"));  // 安全回落

    // BEGIN 无 END
    const MergePreservedOutcome bad2 = mergePreservedRegions(
        QStringLiteral("// USER CODE BEGIN Unclosed\nx\n"), QStringLiteral("x\n"));
    QVERIFY(!bad2.ok);

    // BEGIN/END 名字不符
    const MergePreservedOutcome bad3 = mergePreservedRegions(
        QStringLiteral("// USER CODE BEGIN A\n// USER CODE END B\n"), QStringLiteral("x\n"));
    QVERIFY(!bad3.ok);
}

void TestProjectDocument::markerLinesShareLiteral()
{
    QCOMPARE(userCodeBeginLine(QStringLiteral("#"), QStringLiteral("UserCMake")),
             QStringLiteral("# USER CODE BEGIN UserCMake"));
    QCOMPARE(userCodeEndLine(QStringLiteral("//"), QStringLiteral("UserGlobals")),
             QStringLiteral("// USER CODE END UserGlobals"));
}

void TestProjectDocument::unifiedDiffShowsHunkAndSigns()
{
    const QString oldText = QStringLiteral("a\nb\nc\nd\n");
    const QString newText = QStringLiteral("a\nB\nc\nd\n");
    const QString diff = unifiedDiffText(oldText, newText,
                                         QStringLiteral("old.txt"), QStringLiteral("new.txt"));
    QVERIFY(diff.contains(QStringLiteral("--- old.txt")));
    QVERIFY(diff.contains(QStringLiteral("+++ new.txt")));
    QVERIFY(diff.contains(QStringLiteral("@@ -")));
    QVERIFY(diff.contains(QStringLiteral("-b")));
    QVERIFY(diff.contains(QStringLiteral("+B")));
    // 未变行作上下文保留
    QVERIFY(diff.contains(QStringLiteral(" a")));
}

void TestProjectDocument::unifiedDiffIdenticalReturnsEmpty()
{
    QVERIFY(unifiedDiffText(QStringLiteral("same\n"), QStringLiteral("same\n")).isEmpty());
}

QTEST_MAIN(TestProjectDocument)
#include "test_project_document.moc"
