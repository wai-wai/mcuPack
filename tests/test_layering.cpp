// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 分层纪律的可执行版本（v2.32）。
//
// 为什么要有这个测试：§5.1 那条"ui 不得 include IDE"在规划里躺了三版，
// 每轮都写"仍未收"，因为它只靠人记得。现在 `mcupack_ui` 已经不链 QtCreator::Core，
// 但只要有人把 include 加回来、又恰好在别处重新链上，就没人会注意。
// 这个测试直接扫源码：任何一层 include 了不该 include 的东西，ctest 变红。
//
// 它断言的是"文件里没有那行字"，不是"编译能过"——两者互补：
// 编译能过只证明没用到那些符号，而这个测试证明连引用都没有。

#include <QtTest>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QStringList>

namespace {

struct Rule
{
    const char *layer;       // src/ 下的目录名
    QStringList forbidden;   // 禁止出现的 #include 目标前缀
    QString why;
};

QStringList scanLayer(const QString &repoRoot, const Rule &rule)
{
    QStringList hits;
    const QString dir = repoRoot + QStringLiteral("/src/") + QLatin1String(rule.layer);
    QDirIterator it(dir, {QStringLiteral("*.h"), QStringLiteral("*.cpp")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const QString rel = QDir(repoRoot).relativeFilePath(path);
        const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size(); ++i) {
            const QString line = lines.at(i).trimmed();
            if (!line.startsWith(QLatin1String("#include")))
                continue;
            for (const QString &bad : rule.forbidden) {
                if (line.contains(QLatin1String("<") + bad) || line.contains(QLatin1Char('"') + bad)) {
                    hits << QStringLiteral("%1:%2  %3").arg(rel).arg(i + 1).arg(line);
                    break;
                }
            }
        }
    }
    return hits;
}

} // namespace

class TestLayering : public QObject
{
    Q_OBJECT

private slots:
    void domainStaysPure();
    void infraStaysOffUiAndIde();
    void appStaysOffUiAndIde();
    void uiStaysOffIde();
    void uiUsesNoRawSettingsApi();
    void sideLayersExist();

private:
    QString repoRoot() const;
    void expectClean(const Rule &rule);
};

QString TestLayering::repoRoot() const
{
    const QString env = qEnvironmentVariable("MCUPACK_REPO");
    if (!env.isEmpty())
        return env;
    // build/tests/test_layering.exe → ../../ 就是仓库根
    return QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral("../.."));
}

void TestLayering::expectClean(const Rule &rule)
{
    const QStringList hits = scanLayer(repoRoot(), rule);
    if (!hits.isEmpty()) {
        qWarning().noquote() << QStringLiteral("%1 层出现了不该有的 include：").arg(rule.layer);
        for (const QString &h : hits)
            qWarning().noquote() << "  " << h;
        qWarning().noquote() << "  原因：" << rule.why;
    }
    QVERIFY2(hits.isEmpty(), qPrintable(QStringLiteral("%1 违反分层：%2 处")
                                           .arg(rule.layer).arg(hits.size())));
}

void TestLayering::domainStaysPure()
{
    // 领域层：只认 CMSIS/PDSC 与 Qt Core 的值类型，不认界面也不认 IDE
    expectClean({ "domain", {"QtWidgets/", "coreplugin/", "projectexplorer/"},
                  "领域层要能脱离 UI 单测，所以不能碰任何界面类型" });
}

void TestLayering::infraStaysOffUiAndIde()
{
    expectClean({ "infra", {"QtWidgets/", "coreplugin/", "projectexplorer/"},
                  "infra 是进程/文件/网络这一档，不该知道怎么画窗口" });
}

void TestLayering::appStaysOffUiAndIde()
{
    expectClean({ "app", {"QtWidgets/", "coreplugin/", "projectexplorer/"},
                  "用例层不该认识 IDE 类型，否则同一段编排没法脱离 IDE 复跑" });
}

void TestLayering::uiStaysOffIde()
{
    // 曾经有 3 处：设置页 IOptionsPage、向导工厂 BaseFileWizardFactory
    // 它们现在都在 ide/ 里，ui 只剩纯 Qt Widgets
    expectClean({ "ui", {"coreplugin/", "projectexplorer/", "extensionsystem/"},
                  "§5.1：IDE 类型只许出现在 ide/；ui 不得反向依赖" });
}

void TestLayering::uiUsesNoRawSettingsApi()
{
    // 页面里出现 QSettings 的键名，就意味着绕过 SettingsStore——这条纪律一直写在注释里
    expectClean({ "ui", {"QSettings"}, "设置只经 App::SettingsStore，页面里不该出现键名" });
}

void TestLayering::sideLayersExist()
{
    // 防止"目录被清空所以扫描 0 违规"这种假绿
    const QString root = repoRoot();
    for (const QString &sub : {QStringLiteral("src/domain"), QStringLiteral("src/infra"),
                               QStringLiteral("src/app"), QStringLiteral("src/ui"),
                               QStringLiteral("src/ide")}) {
        QVERIFY2(QDir(root + QLatin1Char('/') + sub).exists(), qPrintable(sub));
    }
    // ui 下至少要扫到设置页与向导页，否则上面的"零违规"没有意义
    QStringList found;
    QDirIterator it(root + QStringLiteral("/src/ui"), {QStringLiteral("*.cpp")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext())
        found << it.next();
    QVERIFY2(found.size() >= 5, qPrintable(QStringLiteral("ui 只扫到 %1 个 cpp").arg(found.size())));
}

QTEST_GUILESS_MAIN(TestLayering)
#include "test_layering.moc"
