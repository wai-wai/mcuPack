// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-① 单测：pidx 解析/缓存 → 下载器（https-only/离线/大小上限/本地 HTTP）
// → 安装用例校验链各失败分支 → 落库与 installed.json → PackStoreTask 在线闭环。
//
// 网络夹具：QTcpServer 在 127.0.0.1 随机端口起本地 HTTP（PackDownloader 对回环
// 地址放行 http，真实流量仍然 https-only）——同进程无外部依赖。

#include "installed_packs.h"
#include "net/pack_downloader.h"
#include "pack/pack_archive.h"
#include "pack/pack_index.h"
#include "pack_store_task.h"
#include "use_cases/install_pack.h"

#include <QtCore/private/qzipwriter_p.h>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

using McuPack::App::InstalledPackRecord;
using McuPack::App::InstalledPacks;
using McuPack::App::PackStoreTask;
using McuPack::App::installPackFromFile;
using McuPack::Infra::PackDownloader;
using McuPack::Infra::PackIndexCache;
using McuPack::Infra::PackIndexEntry;
using McuPack::Infra::PackIndexParser;

namespace {

// 仓库夹具：tests/data/packs/mini-f1.pack（Keil.STM32F1xx_DFP 2.4.0，95 器件）
QString packPath()
{
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        const QString candidate = dir.filePath(QStringLiteral("tests/data/packs/mini-f1.pack"));
        if (QFileInfo::exists(candidate))
            return candidate;
        if (!dir.cdUp())
            break;
    }
    return QStringLiteral("E:/work/mcuPlugin/tests/data/packs/mini-f1.pack");
}

// 本地 HTTP 夹具：按路径回 200 + 正文，够 PackDownloader 用
class LocalHttpServer
{
public:
    LocalHttpServer()
    {
        QObject::connect(&server, &QTcpServer::newConnection, [this] { accept(); });
        server.listen(QHostAddress::LocalHost);
    }

    QUrl url(const QString &path) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(server.serverPort()).arg(path));
    }

    QByteArray pidxBody;      // /pack/index.pidx
    QByteArray packBody;      // /pack/Keil.STM32F1xx_DFP.2.4.0.pack
    QByteArray bigBody;       // /pack/big.bin（大小上限用）
    int requests = 0;

private:
    void accept()
    {
        while (server.hasPendingConnections()) {
            QTcpSocket *s = server.nextPendingConnection();
            QObject::connect(s, &QTcpSocket::readyRead, s, [this, s] { serve(s); });
            QObject::connect(s, &QTcpSocket::disconnected, s, &QTcpSocket::deleteLater);
        }
    }

    void serve(QTcpSocket *s)
    {
        QByteArray &buf = m_buffers[s];
        buf += s->readAll();
        if (!buf.contains("\r\n\r\n"))
            return;
        const QString req = QString::fromLatin1(buf.left(buf.indexOf("\r\n")));
        const QString path = req.section(QLatin1Char(' '), 1, 1);   // "GET /x HTTP/1.1"
        buf.clear();
        ++requests;

        QByteArray body;
        if (path.endsWith(QStringLiteral("index.pidx")))
            body = pidxBody;
        else if (path.contains(QStringLiteral(".pack")))
            body = packBody;
        else if (path.contains(QStringLiteral("big.bin")))
            body = bigBody;
        if (body.isEmpty())
            body = "not found";

        QByteArray resp;
        resp += "HTTP/1.0 200 OK\r\n";
        resp += "Content-Type: application/octet-stream\r\n";
        resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
        resp += "Connection: close\r\n\r\n";
        resp += body;
        s->write(resp);
        s->flush();
        s->disconnectFromHost();
    }

    QTcpServer server;
    QHash<QTcpSocket *, QByteArray> m_buffers;
};

// 等一次 PackDownloader::finished：先连接（QueuedConnection，兼容 download() 里
// 同步 emit 的拒绝路径）→ 看门狗 → exec()。done=false = 看门狗先响（超时算失败）。
struct DownloadWait
{
    QEventLoop loop;
    bool done = false;
    QString error;

    void run(PackDownloader &d, const QUrl &url, const QString &dest, int timeoutMs = 15000)
    {
        QObject::connect(&d, &PackDownloader::finished, &loop,
                         [&](const QString &, const QString &e) {
                             error = e;
                             done = true;
                             loop.quit();
                         },
                         Qt::QueuedConnection);
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        d.download(url, dest);
        loop.exec();
    }
};

QByteArray makePidx(const QString &urlBase)
{
    return QStringLiteral(
               "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<pidx schemaVersion=\"1.0\">\n"
               "  <vendor id=\"Keil\" url=\"%1\"/>\n"
               "  <releases>\n"
               "    <pdsc url=\"%1\" vendor=\"Keil\" name=\"STM32F1xx_DFP\""
               " version=\"2.4.0\" date=\"2024-06-14\"/>\n"
               "    <pdsc url=\"%1\" vendor=\"V\" name=\"NoVersion\"/>\n"
               "    <pdsc vendor=\"NoUrl\" name=\"X\" version=\"1.0.0\"/>\n"
               "  </releases>\n"
               "</pidx>\n")
        .arg(urlBase)
        .toUtf8();
}

QByteArray makeBadZip(const QString &onlyFile, const QByteArray &content)
{
    const QString path = QDir::temp().filePath(
        QStringLiteral("mcupack-test-%1.zip").arg(QDateTime::currentMSecsSinceEpoch()));
    QZipWriter zip(path);
    zip.addFile(onlyFile, content);
    zip.close();
    QFile f(path);
    f.open(QIODevice::ReadOnly);
    const QByteArray bytes = f.readAll();
    f.close();
    QFile::remove(path);
    return bytes;
}

} // namespace

class TestPackStore : public QObject
{
    Q_OBJECT

private slots:
    void parsesPidx();
    void cachesIndexWithFreshness();
    void downloaderRejectsNonHttps();
    void downloaderRejectsOffline();
    void downloadsOverLocalHttp();
    void enforcesSizeCap();
    void installFromLocalFile();
    void installRejectsBadPacks();
    void storeTaskOnlineClosesLoop();
    void storeTaskOfflineRejected();
};

void TestPackStore::parsesPidx()
{
    const QByteArray pidx = makePidx(QStringLiteral("http://127.0.0.1:1/pack/"));
    QString error;
    const QVector<PackIndexEntry> entries = PackIndexParser::parse(pidx, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    // 缺 version 的条目被跳过；缺 url 的保留（url 拼出来是相对路径，允许）
    QCOMPARE(entries.size(), 2);
    QCOMPARE(entries.at(0).vendor, QStringLiteral("Keil"));
    QCOMPARE(entries.at(0).pack, QStringLiteral("STM32F1xx_DFP"));
    QCOMPARE(entries.at(0).version, QStringLiteral("2.4.0"));
    QVERIFY(entries.at(0).url.endsWith(QStringLiteral("Keil.STM32F1xx_DFP.2.4.0.pack")));
    QCOMPARE(entries.at(0).size, -1LL);   // pidx 没有大小信息

    // 畸形 XML / 空索引 → 报错
    error.clear();
    QVERIFY(PackIndexParser::parse("<pidx><releases>", &error).isEmpty());
    QVERIFY2(!error.isEmpty(), "畸形 XML 必须报错");
    error.clear();
    QVERIFY(PackIndexParser::parse("<pidx/>", &error).isEmpty());
    QVERIFY2(!error.isEmpty(), "没有条目必须报错");
}

void TestPackStore::cachesIndexWithFreshness()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    PackIndexCache cache(root.path());
    QVERIFY(!cache.exists());
    QVERIFY(!cache.isFresh());

    QString error;
    QVERIFY(cache.save(makePidx("http://x/"), &error));
    QVERIFY(cache.exists());
    QVERIFY(cache.isFresh());

    QVector<PackIndexEntry> entries;
    QVERIFY2(cache.load(&entries, &error), qPrintable(error));
    QCOMPARE(entries.size(), 2);

    // 把 mtime 拨回 25h 前 → 不新鲜（Windows 上 setFileTime 需要写句柄）
    QFile f(cache.filePath());
    QVERIFY(f.open(QIODevice::ReadWrite));
    QVERIFY(f.setFileTime(QDateTime::currentDateTime().addSecs(-25 * 3600),
                          QFileDevice::FileModificationTime));
    f.close();
    QVERIFY(!cache.isFresh());

    // 坏缓存 → load 报错
    QFile(cache.filePath()).remove();
    QVERIFY(cache.save("not xml", nullptr));
    error.clear();
    QVERIFY(!cache.load(&entries, &error));
    QVERIFY2(!error.isEmpty(), "坏缓存必须报错");
}

void TestPackStore::downloaderRejectsNonHttps()
{
    QVERIFY(PackDownloader::isUrlAllowed(QUrl(QStringLiteral("https://www.keil.com/pack/index.pidx"))));
    QVERIFY(PackDownloader::isUrlAllowed(QUrl(QStringLiteral("http://127.0.0.1:8080/x.pack"))));
    QVERIFY(PackDownloader::isUrlAllowed(QUrl(QStringLiteral("http://localhost/x.pack"))));
    QVERIFY(!PackDownloader::isUrlAllowed(QUrl(QStringLiteral("http://www.keil.com/pack/index.pidx"))));
    QVERIFY(!PackDownloader::isUrlAllowed(QUrl(QStringLiteral("ftp://x/y.pack"))));

    PackDownloader d({});
    DownloadWait wait;
    wait.run(d, QUrl(QStringLiteral("http://www.keil.com/pack/index.pidx")),
             QStringLiteral("out.pack"));
    QVERIFY2(wait.done, "拒绝非 https 应立即返回");
    QVERIFY2(wait.error.contains(QStringLiteral("https")), qPrintable(wait.error));
}

void TestPackStore::downloaderRejectsOffline()
{
    PackDownloader::Options opts;
    opts.offline = true;
    PackDownloader d(opts);
    DownloadWait wait;
    wait.run(d, QUrl(QStringLiteral("https://www.keil.com/pack/index.pidx")),
             QStringLiteral("out.pack"));
    QVERIFY2(wait.done, "离线拒绝应立即返回");
    QVERIFY2(wait.error.contains(QStringLiteral("离线")), qPrintable(wait.error));
}

void TestPackStore::downloadsOverLocalHttp()
{
    LocalHttpServer server;
    server.pidxBody = makePidx(server.url(QStringLiteral("/pack/")).toString());

    PackDownloader d({});
    qint64 lastReceived = -1, lastTotal = -1;
    QObject::connect(&d, &PackDownloader::progress,
                     [&](qint64 rec, qint64 total) {
                         lastReceived = rec;
                         lastTotal = total;
                     });
    const QString dest = QDir::temp().filePath(QStringLiteral("mcupack-test-index.pidx"));
    QFile::remove(dest);
    DownloadWait wait;
    wait.run(d, server.url(QStringLiteral("/pack/index.pidx")), dest);
    QVERIFY2(wait.done, qPrintable(QStringLiteral("下载超时：") + wait.error));
    QVERIFY2(wait.error.isEmpty(), qPrintable(wait.error));
    QCOMPARE(QFileInfo(dest).size(), server.pidxBody.size());
    QVERIFY(lastReceived == lastTotal && lastTotal > 0);   // 进度信号有来过
    QFile::remove(dest);
}

void TestPackStore::enforcesSizeCap()
{
    LocalHttpServer server;
    server.bigBody = QByteArray(64 * 1024, 'x');

    PackDownloader::Options opts;
    opts.maxBytes = 1024;   // 钳到 1 KB：正文 64 KB 必断
    PackDownloader d(opts);
    const QString dest = QDir::temp().filePath(QStringLiteral("mcupack-test-big.bin"));
    DownloadWait wait;
    wait.run(d, server.url(QStringLiteral("/pack/big.bin")), dest);
    QVERIFY2(wait.done, "大小上限判定超时");
    QVERIFY2(wait.error.contains(QStringLiteral("上限")), qPrintable(wait.error));
    QVERIFY(!QFileInfo(dest).exists());   // 半截文件不留名
}

void TestPackStore::installFromLocalFile()
{
    const QString pack = packPath();
    QVERIFY2(QFileInfo(pack).isFile(), qPrintable(QStringLiteral("夹具缺失：") + pack));

    QTemporaryDir root;
    QVERIFY(root.isValid());
    QStringList statusSeen;
    auto outcome = installPackFromFile(pack, root.path(), -1,
                                       [&](const QString &s) { statusSeen << s; });
    QVERIFY2(outcome.error.isEmpty(), qPrintable(outcome.error));
    QCOMPARE(outcome.vendor, QStringLiteral("Keil"));
    QCOMPARE(outcome.pack, QStringLiteral("Keil.STM32F1xx_DFP"));   // pdsc 的 packName 带厂商前缀
    QCOMPARE(outcome.version, QStringLiteral("2.4.0"));
    QVERIFY(QFileInfo(QDir(outcome.installDir)
                          .filePath(QStringLiteral("Keil.STM32F1xx_DFP.pdsc")))
                .isFile());
    QVERIFY(!statusSeen.isEmpty());   // 阶段回调有来过

    // installed.json：记录齐、sha256 是 64 位 hex
    QString error;
    const auto records = InstalledPacks::load(root.path(), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.at(0).vendor, outcome.vendor);
    QCOMPARE(records.at(0).version, outcome.version);
    QCOMPARE(records.at(0).sha256.size(), 64);
    QVERIFY(records.at(0).sha256 == outcome.sha256);
    QVERIFY(!records.at(0).installedAt.isEmpty());
    QVERIFY(InstalledPacks::isInstalled(records, QStringLiteral("Keil"),
                                        QStringLiteral("Keil.STM32F1xx_DFP"),
                                        QStringLiteral("2.4.0")));

    // 大小声明对得上：再装一次带正确 expectedSize → 拦在「已安装」
    outcome = installPackFromFile(pack, root.path(), QFileInfo(pack).size());
    QVERIFY2(outcome.error.contains(QStringLiteral("已安装")), qPrintable(outcome.error));

    // 大小不符：校验链第一关
    outcome = installPackFromFile(pack, root.path(), QFileInfo(pack).size() + 1);
    QVERIFY2(outcome.error.contains(QStringLiteral("大小不符")), qPrintable(outcome.error));
}

void TestPackStore::installRejectsBadPacks()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    // 不是 zip
    const QString junk = QDir(root.path()).filePath(QStringLiteral("junk.pack"));
    {
        QFile f(junk);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("this is not a zip");
    }
    auto outcome = installPackFromFile(junk, root.path(), -1);
    // 实测：QZipReader 对垃圾文件可能"打开成功"但零条目 → 走 pdsc 缺失分支也拦得住
    QVERIFY2(outcome.error.contains(QStringLiteral("无法打开"))
                 || outcome.error.contains(QStringLiteral(".pdsc")),
             qPrintable(outcome.error));

    // zip 但没有 pdsc
    const QByteArray noPdsc = makeBadZip(QStringLiteral("readme.txt"), "hello");
    const QString noPdscPath = QDir(root.path()).filePath(QStringLiteral("nopdsc.pack"));
    {
        QFile f(noPdscPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(noPdsc);
    }
    outcome = installPackFromFile(noPdscPath, root.path(), -1);
    QVERIFY2(outcome.error.contains(QStringLiteral(".pdsc")), qPrintable(outcome.error));

    // pdsc 坏 XML
    const QByteArray badPdsc = makeBadZip(QStringLiteral("Keil.STM32F1xx_DFP.pdsc"), "<not-xml");
    const QString badPdscPath = QDir(root.path()).filePath(QStringLiteral("badpdsc.pack"));
    {
        QFile f(badPdscPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(badPdsc);
    }
    outcome = installPackFromFile(badPdscPath, root.path(), -1);
    QVERIFY2(outcome.error.contains(QStringLiteral("解析")), qPrintable(outcome.error));

    // 全部失败分支都没入库
    QVERIFY(InstalledPacks::load(root.path()).isEmpty());
}

void TestPackStore::storeTaskOnlineClosesLoop()
{
    LocalHttpServer server;
    const QString pack = packPath();
    QFile src(pack);
    QVERIFY(src.open(QIODevice::ReadOnly));
    server.packBody = src.readAll();
    server.pidxBody = makePidx(server.url(QStringLiteral("/pack/")).toString());

    QTemporaryDir root;
    QVERIFY(root.isValid());

    PackStoreTask::Request req;
    req.url = server.url(QStringLiteral("/pack/Keil.STM32F1xx_DFP.2.4.0.pack")).toString();
    req.packsRoot = root.path();
    req.expectedSize = server.packBody.size();   // 索引声明大小（此处已知）
    PackStoreTask task(req);
    qint64 progressTotal = -1;
    QObject::connect(&task, &PackStoreTask::downloadProgress,
                     [&](qint64, qint64 total) { progressTotal = total; });
    // 不能用 task.wait() 阻塞主线程——本地 HTTP 夹具靠主线程的事件循环收发请求
    QEventLoop loop;
    bool finished = false;
    QObject::connect(&task, &QThread::finished, &loop,
                     [&] { finished = true; loop.quit(); }, Qt::QueuedConnection);
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    task.start();
    loop.exec();
    QVERIFY2(finished, "在线安装任务超时");
    QVERIFY2(task.error().isEmpty(), qPrintable(task.error()));
    QVERIFY(progressTotal == server.packBody.size());
    QVERIFY(QFileInfo(task.installDir()).isDir());

    // 落库与登记
    const auto records = InstalledPacks::load(root.path());
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.at(0).pack, QStringLiteral("Keil.STM32F1xx_DFP"));
    QVERIFY(InstalledPacks::isInstalled(records, QStringLiteral("Keil"),
                                        QStringLiteral("Keil.STM32F1xx_DFP"),
                                        QStringLiteral("2.4.0")));

    // 下载缓存已删
    const QString cacheDir = QDir(root.path()).filePath(QStringLiteral("store/cache"));
    QVERIFY(QDir(cacheDir).isEmpty() || !QDir(cacheDir).exists());

    // 同上：等待期间保持主线程事件循环（夹具服务器要靠它）
    PackStoreTask::Request again = req;
    PackStoreTask task2(again);
    QEventLoop loop2;
    bool finished2 = false;
    QObject::connect(&task2, &QThread::finished, &loop2,
                     [&] { finished2 = true; loop2.quit(); }, Qt::QueuedConnection);
    QTimer::singleShot(30000, &loop2, &QEventLoop::quit);
    task2.start();
    loop2.exec();
    QVERIFY2(finished2, "重复安装任务超时");
    QVERIFY2(task2.error().contains(QStringLiteral("已安装")), qPrintable(task2.error()));
}

void TestPackStore::storeTaskOfflineRejected()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    PackStoreTask::Request req;
    req.url = QStringLiteral("https://www.keil.com/pack/Keil.STM32F1xx_DFP.2.4.0.pack");
    req.packsRoot = root.path();
    req.offline = true;
    PackStoreTask task(req);
    task.start();
    QVERIFY2(task.wait(15000), "离线拒绝应立即返回");
    QVERIFY2(task.error().contains(QStringLiteral("离线")), qPrintable(task.error()));
    QVERIFY(InstalledPacks::load(root.path()).isEmpty());
}

QTEST_MAIN(TestPackStore)
#include "test_packstore.moc"
