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
    void unifiedDiffTwoChangesSeparatedByContext();
    void unifiedDiffTallCoreDegradesGracefully();   // v2.134：维度护栏——细高核心退化不挂   // v2.132：hunk 聚合差一死循环回归
    void mergeReportsDroppedAndNewRegions();   // v2.135 / F5-3：旧有新区无告警、新有旧无不告警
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

// v2.132 回归：「变更段 + 恰好 >2*context 的等于段 + 尾部内容」曾把 hunk 聚合的
// 回退起点算到变更行上（probe-equalRun 差一），c 永不前进、hunks 无限 append，
// 真机再生成 mcu_project.json 单行变更即工作集 9GB 挂死。此用例若回退即超时/爆内存。
void TestProjectDocument::unifiedDiffTwoChangesSeparatedByContext()
{
    // 33 行同文 → 改 1 行 → 46 行同文（复刻 mcu_project.json 的触发形态）
    QString oldText, newText;
    for (int i = 0; i < 33; ++i) {
        oldText += QStringLiteral("common%1\n").arg(i);
        newText += QStringLiteral("common%1\n").arg(i);
    }
    oldText += QStringLiteral("packPath: old\n");
    newText += QStringLiteral("packPath: new\n");
    for (int i = 0; i < 46; ++i) {
        oldText += QStringLiteral("tail%1\n").arg(i);
        newText += QStringLiteral("tail%1\n").arg(i);
    }
    const QString diff = unifiedDiffText(oldText, newText);
    QVERIFY(!diff.isEmpty());
    // 恰一个 hunk 头（"@@ … @@" 首尾各含一次 "@@" → 计 2），且只动那一行
    QCOMPARE(diff.count(QStringLiteral("@@")), 2);
    QVERIFY(diff.contains(QStringLiteral("-packPath: old")));
    QVERIFY(diff.contains(QStringLiteral("+packPath: new")));

    // 两处变更被 7 行等于段隔开（> 2*3 上下文）：应切成两个独立 hunk，不崩不挂
    QString o2 = QStringLiteral("a\nx\n");
    QString n2 = QStringLiteral("A\nx\n");
    for (int i = 0; i < 7; ++i) { o2 += QStringLiteral("m%1\n").arg(i); n2 += QStringLiteral("m%1\n").arg(i); }
    o2 += QStringLiteral("y\nb\n");
    n2 += QStringLiteral("y\nB\n");
    const QString diff2 = unifiedDiffText(o2, n2, QStringLiteral("o"), QStringLiteral("n"), 1);
    // 两处变更相距 9 行同文（> 2*1 上下文）→ 两个独立 hunk（2 头 × 2 = 4 次 "@@"）
    QCOMPARE(diff2.count(QStringLiteral("@@")), 4);
    QVERIFY(diff2.contains(QStringLiteral("-a")));
    QVERIFY(diff2.contains(QStringLiteral("+A")));
    QVERIFY(diff2.contains(QStringLiteral("-b")));
    QVERIFY(diff2.contains(QStringLiteral("+B")));
}

// v2.134 回归：核心区细高（任一维度 > 20000 行）时走护栏退化（整段 -/+），
// 不允许退回去分配 O(n) 个 DP 行对象。此用例若回退即显著变慢/爆内存。
void TestProjectDocument::unifiedDiffTallCoreDegradesGracefully()
{
    // 前 5 行同文 + 20010 行逐行不同 + 后 5 行同文 → 核心 20010×20010 全行不同：
    // cells 与维度护栏双双超限，必须秒级退化完成且 diff 结构合法
    QString oldText, newText;
    for (int i = 0; i < 5; ++i) {
        oldText += QStringLiteral("head%1\n").arg(i);
        newText += QStringLiteral("head%1\n").arg(i);
    }
    for (int i = 0; i < 20010; ++i) {
        oldText += QStringLiteral("old%1\n").arg(i);
        newText += QStringLiteral("new%1\n").arg(i);
    }
    for (int i = 0; i < 5; ++i) {
        oldText += QStringLiteral("tail%1\n").arg(i);
        newText += QStringLiteral("tail%1\n").arg(i);
    }
    const QString diff = unifiedDiffText(oldText, newText);
    QVERIFY(!diff.isEmpty());
    // 退化 = 整段删除+整段添加：至少含一条删除与一条新增
    QVERIFY(diff.contains(QLatin1Char('\n')) && diff.contains(QStringLiteral("-old0")));
    QVERIFY(diff.contains(QStringLiteral("+new0")));
    QVERIFY(diff.contains(QStringLiteral("-old20009")));
    QVERIFY(diff.contains(QStringLiteral("+new20009")));
}

void TestProjectDocument::mergeReportsDroppedAndNewRegions()
{
    // v2.135 / F5-3：旧文本有、新模板没有的区 → droppedFromNew（必须告警）；
    // 新模板新增、旧文本没有的区 → missingInNew（正常，无用户代码可丢）。
    const QString oldText = QStringLiteral(
        "line1\n"
        "// USER CODE BEGIN GoneInNew\n"
        "int precious = 42;\n"
        "// USER CODE END GoneInNew\n"
        "line2\n");
    const QString newText = QStringLiteral(
        "line1-new\n"
        "// USER CODE BEGIN BrandNew\n"
        "// USER CODE END BrandNew\n"
        "line2-new\n");
    const MergePreservedOutcome r = mergePreservedRegions(newText, oldText);
    QVERIFY2(r.ok, qPrintable(r.error));
    QVERIFY2(r.droppedFromNew.contains(QStringLiteral("GoneInNew")),
             "旧有新区无的保护区必须记入 droppedFromNew 才能告警");
    QVERIFY2(!r.droppedFromNew.contains(QStringLiteral("BrandNew")),
             "新模板新增的区不是丢弃，不得混入 droppedFromNew");
    // v2.137（F6-2）：除名字外必须带出原始用户行，否则 plan 层无法抢救备份
    QCOMPARE(r.droppedRegions.size(), 1);
    QCOMPARE(r.droppedRegions.at(0).name, QStringLiteral("GoneInNew"));
    QCOMPARE(r.droppedRegions.at(0).lines,
             QStringList{QStringLiteral("int precious = 42;")});
    QVERIFY2(r.missingInNew.contains(QStringLiteral("BrandNew")),
             "新有旧无的区记入 missingInNew（保留新默认内部，非缺陷）");
    QVERIFY(!r.text.contains(QStringLiteral("int precious = 42;")));
    QVERIFY(r.text.contains(QStringLiteral("line1-new")));
}

QTEST_MAIN(TestProjectDocument)
#include "test_project_document.moc"
