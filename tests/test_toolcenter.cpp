// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-② 单测：工具链下载中心的纯判定面——
//   * GitHub Releases JSON 解析（资产挑选 / 限流报错 / 缺资产）
//   * 版本串抓取
//   * aria2 路径解析（显式 → 约定 → PATH）与 CLI 摘要解析
//   * zip 解压进 sdk（复用 PackArchive 的 zip-slip 防护）
// aria2 真进程用例：aria2c.exe 缺席即 QSKIP（插件默认不捆绑 GPL 组件）。

#include "net/aria2_downloader.h"
#include "net/pack_downloader.h"
#include "pack/pack_archive.h"
#include "tool_catalog.h"

#include <QtCore/private/qzipwriter_p.h>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

using McuPack::App::ReleaseInfo;
using McuPack::App::ToolDef;
using McuPack::App::detectLocalVersion;
using McuPack::App::extractVersion;
using McuPack::App::newestGccToolchainDir;
using McuPack::App::parseReleaseJson;
using McuPack::App::toolCatalog;
using McuPack::Infra::Aria2Downloader;
using McuPack::Infra::PackArchive;

namespace {

ToolDef gccDef()
{
    return {QStringLiteral("gcc"),
            QStringLiteral("arm-none-eabi-gcc（xPack）"),
            QStringLiteral("xpack-dev-tools/arm-none-eabi-gcc-xpack"),
            QStringLiteral("https://xpack-dev-tools.github.io/"),
            false,
            QStringLiteral("win32-x64")};
}

QString releaseJsonBody(const QString &assetName)
{
    return QStringLiteral(
               "{\"tag_name\": \"v12.3.0-1.1\", \"assets\": ["
               "{\"name\": \"%1\", \"size\": 52428800, "
               "\"browser_download_url\": \"https://github.com/x/x/releases/download/v/%1\"},"
               "{\"name\": \"source.tar.gz\", \"size\": 100, "
               "\"browser_download_url\": \"https://github.com/x/x/releases/download/v/source.tar.gz\"}"
               "]}")
        .arg(assetName);
}

} // namespace

class TestToolCenter : public QObject
{
    Q_OBJECT

private slots:
    void parsesReleaseJson();
    void releaseWithoutWindowsAsset();
    void releaseRateLimited();
    void extractsVersions();
    void catalogCoversSevenTools();
    void resolvesAria2Path();
    void parsesCliProgress();
    void extractsZipIntoSdk();
    void picksNewestGccDir();
    void downloadsViaAria2WhenPresent();
};

void TestToolCenter::parsesReleaseJson()
{
    const ReleaseInfo info = parseReleaseJson(
        releaseJsonBody(QStringLiteral("xpack-arm-none-eabi-gcc-12.3.0-1.1-win32-x64.zip"))
            .toUtf8(),
        gccDef());
    QVERIFY2(info.error.isEmpty(), qPrintable(info.error));
    QCOMPARE(info.version, QStringLiteral("v12.3.0-1.1"));
    QCOMPARE(info.assetName, QStringLiteral("xpack-arm-none-eabi-gcc-12.3.0-1.1-win32-x64.zip"));
    QVERIFY(info.assetUrl.startsWith(QStringLiteral("https://github.com/")));
    QCOMPARE(info.assetSize, 52428800LL);
}

void TestToolCenter::releaseWithoutWindowsAsset()
{
    // 只有 linux 资产 → 报「没有 Windows zip」，version 清空（不误导 UI）
    const ReleaseInfo info = parseReleaseJson(
        releaseJsonBody(QStringLiteral("xpack-arm-none-eabi-gcc-12.3.0-1.1-linux-x64.tar.gz"))
            .toUtf8(),
        gccDef());
    QVERIFY2(!info.error.isEmpty(), "缺 Windows 资产必须报错");
    QVERIFY(info.version.isEmpty());
    QVERIFY(info.assetUrl.isEmpty());
}

void TestToolCenter::releaseRateLimited()
{
    const ReleaseInfo info = parseReleaseJson(
        QByteArrayLiteral("{\"message\": \"API rate limit exceeded\"}"), gccDef());
    QVERIFY2(info.error.contains(QStringLiteral("API rate limit")), qPrintable(info.error));
}

void TestToolCenter::extractsVersions()
{
    QCOMPARE(extractVersion(QStringLiteral("arm-none-eabi-gcc (xPack GCC) 12.3.0 20230530")),
             QStringLiteral("12.3.0"));
    QCOMPARE(extractVersion(QStringLiteral("Open On-Chip Debugger 0.12.0+dev")), QStringLiteral("0.12.0"));
    QCOMPARE(extractVersion(QStringLiteral("pyOCD 0.46.1")), QStringLiteral("0.46.1"));
    // D58：日期样式（4 位年份开头）不得被当版本，须跳到真正的版本号
    QCOMPARE(extractVersion(QStringLiteral("build 2024.03.15, tool 1.2.9")),
             QStringLiteral("1.2.9"));
    QVERIFY(extractVersion(QStringLiteral("built 2024.03.15")).isEmpty());
    QVERIFY(extractVersion(QStringLiteral("no version here")).isEmpty());
}

void TestToolCenter::catalogCoversSevenTools()
{
    const QVector<ToolDef> tools = toolCatalog();
    QCOMPARE(tools.size(), 7);
    // J-Link 只给链接（官网要过许可页，禁止机器人直下）
    for (const ToolDef &t : tools) {
        if (t.id == QLatin1String("jlink")) {
            QVERIFY(t.linkOnly);
            QVERIFY(t.repo.isEmpty());
        } else {
            QVERIFY2(!t.repo.isEmpty(), qPrintable(t.id + QStringLiteral(" 应有 Releases 仓库")));
            QVERIFY2(!t.assetHint.isEmpty(), qPrintable(t.id + QStringLiteral(" 应有资产线索")));
        }
    }
}

void TestToolCenter::resolvesAria2Path()
{
    // 显式路径存在 → 用它；显式路径不存在 → 不偷换（返回空）
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fake = dir.filePath(QStringLiteral("aria2c.exe"));
    QFile f(fake);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();
    QCOMPARE(Aria2Downloader::resolveAria2Executable(fake, QString()), QFileInfo(fake).absoluteFilePath());
    QVERIFY(Aria2Downloader::resolveAria2Executable(dir.filePath(QStringLiteral("missing.exe")), QString())
                .isEmpty());

    // 约定路径：<toolsRoot>/sdk/aria2/aria2c.exe
    QDir().mkpath(dir.filePath(QStringLiteral("sdk/aria2")));
    const QString conventional = dir.filePath(QStringLiteral("sdk/aria2/aria2c.exe"));
    QVERIFY(QFile::copy(fake, conventional));
    QCOMPARE(Aria2Downloader::resolveAria2Executable(QString(), dir.path()),
             QFileInfo(conventional).absoluteFilePath());
}

void TestToolCenter::parsesCliProgress()
{
    qint64 rec = 0, total = 0;
    // aria2c 控制台摘要行（真实格式）
    QVERIFY(Aria2Downloader::parseCliProgress(
        QStringLiteral("[#a1b2c3 5.0MiB/20MiB(25%) CN:4 DL:2.1MiB ETA:8s]"), &rec, &total));
    QCOMPARE(rec, 5LL * 1024 * 1024);
    QCOMPARE(total, 20LL * 1024 * 1024);

    QVERIFY(Aria2Downloader::parseCliProgress(
        QStringLiteral("[#a1b2c3 20MiB/20MiB(100%) CN:1]"), &rec, &total));
    QCOMPARE(rec, total);

    QVERIFY(!Aria2Downloader::parseCliProgress(QStringLiteral("Download complete: x.zip"), nullptr, nullptr));
}

void TestToolCenter::extractsZipIntoSdk()
{
    // 与 PackArchive 同一底座：单层目录 zip 解压 + zip-slip 防护
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString zipPath = dir.filePath(
        QStringLiteral("xpack-test-%1.zip").arg(QDateTime::currentMSecsSinceEpoch()));
    {
        QZipWriter zip(zipPath);
        zip.addFile(QStringLiteral("xpack-arm-none-eabi-gcc-12.3.0/bin/arm-none-eabi-gcc.exe"),
                    QByteArray("fake-elf"));
        zip.addFile(QStringLiteral("xpack-arm-none-eabi-gcc-12.3.0/share/doc/readme.txt"),
                    QByteArray("hi"));
        zip.close();
    }

    const QString sdkDir = dir.filePath(QStringLiteral("sdk"));
    QDir().mkpath(sdkDir);
    PackArchive archive(zipPath);
    QVERIFY2(archive.isOpen(), qPrintable(archive.errorString()));
    const QStringList entries = archive.filePaths();
    QCOMPARE(entries.size(), 2);
    for (const QString &entry : entries) {
        QString why;
        QVERIFY2(archive.extractEntry(entry, sdkDir, &why), qPrintable(why));
    }
    QVERIFY(QFileInfo(sdkDir + QStringLiteral("/xpack-arm-none-eabi-gcc-12.3.0/bin/arm-none-eabi-gcc.exe"))
                .isFile());

    // zip-slip：../ 逃逸必须被拒
    const QString evil = dir.filePath(QStringLiteral("evil.zip"));
    {
        QZipWriter zip(evil);
        zip.addFile(QStringLiteral("../escape.txt"), QByteArray("nope"));
        zip.close();
    }
    PackArchive evilArchive(evil);
    QVERIFY(evilArchive.isOpen());
    for (const QString &entry : evilArchive.filePaths()) {
        QString why;
        QVERIFY2(!evilArchive.extractEntry(entry, sdkDir, &why),
                 qPrintable(QStringLiteral("zip-slip 必须被拒绝：") + entry));
    }
    QVERIFY(!QFileInfo(dir.filePath(QStringLiteral("escape.txt"))).isFile());
}

void TestToolCenter::picksNewestGccDir()
{
    // D2-M1：gcc 目录扫描数字感知取最新——gcc-12.3 > gcc-9.3、gcc-10 > gcc-9
    // （旧字典序升序挑最旧、降序把 gcc-9 排到 gcc-10 前，两头都是错的）
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sdk = dir.filePath(QStringLiteral("sdk"));
    for (const QString &name :
         {QStringLiteral("gcc-9.3.1"), QStringLiteral("gcc-10.2.1"),
          QStringLiteral("gcc-12.3.0")}) {
        const QString bin = QDir(sdk).filePath(name + QStringLiteral("/bin"));
        QVERIFY(QDir().mkpath(bin));
        QFile exe(QDir(bin).filePath(QStringLiteral("arm-none-eabi-gcc.exe")));
        QVERIFY(exe.open(QIODevice::WriteOnly));
        exe.write("fake");
    }
    const QString best = newestGccToolchainDir(dir.path());
    QCOMPARE(best, QDir(sdk).filePath(QStringLiteral("gcc-12.3.0")));

    // 没有 bin/arm-none-eabi-gcc.exe 的目录不算数
    QVERIFY(QDir().mkpath(QDir(sdk).filePath(QStringLiteral("gcc-99.0"))));
    QCOMPARE(newestGccToolchainDir(dir.path()),
             QDir(sdk).filePath(QStringLiteral("gcc-12.3.0")));

    // 空 toolsRoot → 空
    QVERIFY(newestGccToolchainDir(QString()).isEmpty());
}

void TestToolCenter::downloadsViaAria2WhenPresent()
{
    // 真进程用例：本机有 aria2c.exe 才跑（插件默认不捆绑）
    const QString exe = Aria2Downloader::resolveAria2Executable(QString(), QString());
    if (exe.isEmpty()) {
        QSKIP("本机没有 aria2c.exe（约定路径/PATH 均未找到）——真进程链路在装有 aria2 的环境验证");
        return;
    }

    // 同进程 QTcpServer 本地 HTTP 夹具（回环 http 豁免通道）
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const QByteArray payload(256 * 1024, 'A');
    QByteArray received;
    QEventLoop loop;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        while (server.hasPendingConnections()) {
            QTcpSocket *s = server.nextPendingConnection();
            QObject::connect(s, &QTcpSocket::readyRead, s, [s, &received, &payload] {
                received += s->readAll();
                if (received.contains("\r\n\r\n")) {
                    const QByteArray head =
                        "HTTP/1.0 200 OK\r\nContent-Length: "
                        + QByteArray::number(payload.size()) + "\r\nConnection: close\r\n\r\n";
                    s->write(head + payload);
                    s->flush();
                    s->disconnectFromHost();
                }
            });
            QObject::connect(s, &QTcpSocket::disconnected, s, &QTcpSocket::deleteLater);
        }
    });

    const QString dest = QDir::temp().filePath(QStringLiteral("mcupack-aria2-test.bin"));
    QFile::remove(dest);

    Aria2Downloader::Options opts;
    opts.aria2Path = exe;
    Aria2Downloader aria2(opts);
    QString error;
    bool done = false;
    QObject::connect(&aria2, &Aria2Downloader::finished, &loop,
                     [&](const QString &, const QString &e) {
                         error = e;
                         done = true;
                         loop.quit();
                     },
                     Qt::QueuedConnection);
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    aria2.download({QUrl(QStringLiteral("http://127.0.0.1:%1/file.bin").arg(server.serverPort()))},
                   dest);
    loop.exec();

    QVERIFY2(done, "aria2 真进程下载超时");
    QVERIFY2(error.isEmpty(), qPrintable(QStringLiteral("aria2 报错：") + error));
    QFile f(dest);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.size(), payload.size());
}

QTEST_MAIN(TestToolCenter)
#include "test_toolcenter.moc"
