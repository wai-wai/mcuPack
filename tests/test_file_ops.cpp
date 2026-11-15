// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trae 需求⑦：结构升级落盘事务（Write / Move / Delete + 失败整体回滚）的脱机单测。
// 全部在 QTemporaryDir 里跑，不碰任何真实工程目录。

#include "fs/file_writer.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace McuPack::Infra;

namespace {

void put(const QString &root, const QString &rel, const QString &text)
{
    const QString path = QDir(root).filePath(rel);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile out(path);
    QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Text));
    QCOMPARE(out.write(text.toUtf8()), qint64(text.toUtf8().size()));
    out.close();
}

QString take(const QString &root, const QString &rel)
{
    QFile in(QDir(root).filePath(rel));
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
        return QStringLiteral("<missing>");
    return QString::fromUtf8(in.readAll());
}

FileOp writeOp(const QString &path, const QString &text)
{
    return FileOp{FileOpKind::Write, path, {}, text};
}

FileOp moveOp(const QString &from, const QString &to)
{
    return FileOp{FileOpKind::Move, from, to, {}};
}

FileOp deleteOp(const QString &path)
{
    return FileOp{FileOpKind::Delete, path, {}, {}};
}

} // namespace

class TestFileOps : public QObject
{
    Q_OBJECT

private slots:
    void appliesWriteMoveDeleteAtomically();
    void emptyOpsIsNoOp();
    void rejectsUnsafeOpsWithoutTouchingFiles();
    void rollsBackWhenLaterOpFails();
    void overwrittenFileIsRestoredOnRollback();
};

void TestFileOps::appliesWriteMoveDeleteAtomically()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    put(root, QStringLiteral("src/user/main.c"), QStringLiteral("USER MAIN"));
    put(root, QStringLiteral("src/user/sensor.c"), QStringLiteral("SENSOR"));
    put(root, QStringLiteral("ld/old.ld"), QStringLiteral("OLD LD"));
    put(root, QStringLiteral("CMakeLists.txt"), QStringLiteral("OLD CMAKE"));

    const QVector<FileOp> ops = {
        deleteOp(QStringLiteral("ld/old.ld")),
        moveOp(QStringLiteral("src/user/main.c"), QStringLiteral("src/app/main.c")),
        moveOp(QStringLiteral("src/user/sensor.c"), QStringLiteral("src/app/sensor.c")),
        writeOp(QStringLiteral("ld/boot.ld"), QStringLiteral("BOOT LD")),
        writeOp(QStringLiteral("CMakeLists.txt"), QStringLiteral("NEW CMAKE")),
        writeOp(QStringLiteral("src/boot/main.c"), QStringLiteral("BOOT MAIN")),
    };
    QString error;
    QVERIFY2(applyFileOps(root, ops, &error), qPrintable(error));

    QVERIFY(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("ld/old.ld"))));
    QCOMPARE(take(root, QStringLiteral("src/app/main.c")), QStringLiteral("USER MAIN"));
    QCOMPARE(take(root, QStringLiteral("src/app/sensor.c")), QStringLiteral("SENSOR"));
    QCOMPARE(take(root, QStringLiteral("ld/boot.ld")), QStringLiteral("BOOT LD"));
    QCOMPARE(take(root, QStringLiteral("CMakeLists.txt")), QStringLiteral("NEW CMAKE"));
    QCOMPARE(take(root, QStringLiteral("src/boot/main.c")), QStringLiteral("BOOT MAIN"));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("src/user/main.c"))));
    // 暂存目录提交后自动清掉，不能留在工程里
    QVERIFY(QDir(root).entryList({QStringLiteral(".mcupack-upgrade-*")},
                                 QDir::Dirs | QDir::Hidden)
                .isEmpty());
}

void TestFileOps::emptyOpsIsNoOp()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QString error;
    QVERIFY2(applyFileOps(dir.path(), {}, &error), qPrintable(error));
    QVERIFY(error.isEmpty());
}

void TestFileOps::rejectsUnsafeOpsWithoutTouchingFiles()
{
    const auto expectReject = [](const QVector<FileOp> &ops, const QString &keyword) {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        put(dir.path(), QStringLiteral("src/user/main.c"), QStringLiteral("USER"));
        put(dir.path(), QStringLiteral("src/app/main.c"), QStringLiteral("EXISTING"));
        put(dir.path(), QStringLiteral("ld/old.ld"), QStringLiteral("OLD"));
        QDir().mkpath(QDir(dir.path()).filePath(QStringLiteral("adir")));
        QString error;
        QVERIFY2(!applyFileOps(dir.path(), ops, &error), qPrintable(error));
        QVERIFY2(error.contains(keyword), qPrintable(error));
        QCOMPARE(take(dir.path(), QStringLiteral("src/user/main.c")), QStringLiteral("USER"));
        QCOMPARE(take(dir.path(), QStringLiteral("src/app/main.c")), QStringLiteral("EXISTING"));
        QCOMPARE(take(dir.path(), QStringLiteral("ld/old.ld")), QStringLiteral("OLD"));
    };

    expectReject({writeOp(QStringLiteral("../evil.txt"), QStringLiteral("X"))},
                 QStringLiteral("非法相对路径"));
    expectReject({writeOp(QStringLiteral("/abs.txt"), QStringLiteral("X"))},
                 QStringLiteral("非法相对路径"));
    expectReject({writeOp(QStringLiteral("same.txt"), QStringLiteral("A")),
                  writeOp(QStringLiteral("same.txt"), QStringLiteral("B"))},
                 QStringLiteral("重复的输出路径"));
    expectReject({moveOp(QStringLiteral("src/user/main.c"), QStringLiteral("src/app/main.c"))},
                 QStringLiteral("已存在"));
    // 目录会在 checkPath 的「路径类型冲突」那一道被挡下，同样不许删
    expectReject({deleteOp(QStringLiteral("adir"))},
                 QStringLiteral("类型冲突"));
    expectReject({deleteOp(QStringLiteral("nope.ld"))},
                 QStringLiteral("不是普通文件"));
    // 同一路径既是移动源又是写入目标：顺序敏感，一律拒绝
    expectReject({moveOp(QStringLiteral("src/user/main.c"), QStringLiteral("src/app/new.c")),
                  writeOp(QStringLiteral("src/user/main.c"), QStringLiteral("X"))},
                 QStringLiteral("既是移动源又是输出"));
}

void TestFileOps::rollsBackWhenLaterOpFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    put(root, QStringLiteral("src/user/main.c"), QStringLiteral("USER MAIN"));

    // Move 会先创建 sub/ 目录；随后 Write 到 "sub" 这个路径时 checkPath 发现
    // 它是目录 → 执行中途失败。这时 Move 必须整体撤回。
    const QVector<FileOp> ops = {
        moveOp(QStringLiteral("src/user/main.c"), QStringLiteral("sub/main.c")),
        writeOp(QStringLiteral("sub"), QStringLiteral("CONFLICT")),
    };
    QString error;
    QVERIFY(!applyFileOps(root, ops, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(take(root, QStringLiteral("src/user/main.c")), QStringLiteral("USER MAIN"));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("sub/main.c"))));
    QVERIFY(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("sub"))));
}

void TestFileOps::overwrittenFileIsRestoredOnRollback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString root = dir.path();
    put(root, QStringLiteral("CMakeLists.txt"), QStringLiteral("OLD CMAKE"));
    put(root, QStringLiteral("src/user/main.c"), QStringLiteral("USER MAIN"));

    const QVector<FileOp> ops = {
        writeOp(QStringLiteral("CMakeLists.txt"), QStringLiteral("NEW CMAKE")),
        moveOp(QStringLiteral("src/user/main.c"), QStringLiteral("sub/main.c")),
        writeOp(QStringLiteral("sub"), QStringLiteral("CONFLICT")),
    };
    QString error;
    QVERIFY(!applyFileOps(root, ops, &error));
    QCOMPARE(take(root, QStringLiteral("CMakeLists.txt")), QStringLiteral("OLD CMAKE"));
    QCOMPARE(take(root, QStringLiteral("src/user/main.c")), QStringLiteral("USER MAIN"));
}

QTEST_MAIN(TestFileOps)
#include "test_file_ops.moc"
