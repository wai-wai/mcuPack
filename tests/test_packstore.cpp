// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-① 单测：pidx 解析/缓存 → 下载器（https-only/离线/大小上限/本地 HTTP）
// → 安装用例校验链各失败分支 → 落库与 installed.json → PackStoreTask 在线闭环。
//
// 网络夹具：QTcpServer 在 127.0.0.1 随机端口起本地 HTTP（PackDownloader 对回环
// 地址放行 http，真实流量仍然 https-only）——同进程无外部依赖。

#include "installed_packs.h"
#include "net/download_engine.h"
#include "net/pack_downloader.h"
#include "pack/pack_archive.h"
#include "pack/pack_index.h"
#include "pack/pack_locator.h"
#include "pack_store_task.h"
#include "use_cases/check_pack_updates.h"
#include "use_cases/install_pack.h"
#include "use_cases/scan_devices.h"

#include <QtCore/private/qzipwriter_p.h>
#include <QCryptographicHash>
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
#include <QTimer>
#include <QtTest>

using McuPack::App::InstalledPackRecord;
using McuPack::App::InstalledPacks;
using McuPack::App::PackStoreTask;
using McuPack::App::checkPackUpdates;
using McuPack::App::installPackFromFile;
using McuPack::App::isNewerVersion;
using McuPack::Infra::DownloadEngine;
using McuPack::Infra::PackDownloader;
using McuPack::Infra::PackIndexCache;
using McuPack::Infra::PackIndexEntry;
using McuPack::Infra::PackIndexParser;
using McuPack::Infra::chooseDownloadEngine;
using McuPack::Infra::formatCacheAge;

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
    // D48：不写死开发机盘符——找不到时返回空，由调用方的存在性断言报清晰错误
    return {};
}

// 本地 HTTP 夹具：按路径回 200 + 正文，够 PackDownloader 用。
// v2.52 扩展：/bad* 路径回 404（降级链换源用）；honorRange=true 时按 Range 头回
// 206 分片（双连接用）；lieAboutRange=true 时声明 Accept-Ranges 却对 Range 请求
// 回 200 全量（模拟「服务器造假」→ 分片长度对不上 → 下载器应退回单连接）。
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
    QByteArray bigBody;       // /pack/big.bin（大小上限 / 双连接用）
    int requests = 0;
    bool honorRange = false;      // true = Range 请求回 206 分片
    bool lieAboutRange = false;   // true = 声明 Accept-Ranges 但回 200 全量
    int trickleBytes = 0;         // >0 = 全量响应先发前 N 字节、50ms 后发剩余
                                  // （v2.180：控制单连接探测期样本量，进度单调断言用）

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
        const QByteArray head = buf.left(buf.indexOf("\r\n\r\n"));
        const QString reqLine = QString::fromLatin1(head.left(head.indexOf("\r\n")));
        const QString path = reqLine.section(QLatin1Char(' '), 1, 1);   // "GET /x HTTP/1.1"

        // 头区找 Range: bytes=a-b / bytes=a-
        QByteArray rangeHeader;
        const QList<QByteArray> lines = head.split('\n');
        for (const QByteArray &line : lines) {
            if (line.startsWith("Range:"))
                rangeHeader = line.mid(6).trimmed();
        }

        // 非法 Range（ab < 0 或 ab >= 总长）当无 Range 处理
        qint64 from = -1, to = -1;
        bool hasValidRange = false;
        if (rangeHeader.startsWith("bytes=")) {
            const QString spec = QString::fromLatin1(rangeHeader.mid(6));
            const int dash = spec.indexOf(QLatin1Char('-'));
            if (dash > 0) {
                from = spec.left(dash).toLongLong();
                to = dash + 1 < spec.size() ? spec.mid(dash + 1).toLongLong() : -1;
                hasValidRange = from >= 0;
            }
        }

        buf.clear();
        ++requests;

        QByteArray body;
        if (path.endsWith(QStringLiteral("index.pidx")))
            body = pidxBody;
        else if (path.contains(QStringLiteral(".pack")))
            body = packBody;
        else if (path.contains(QStringLiteral("big.bin")))
            body = bigBody;

        QByteArray resp;
        if (path.startsWith(QStringLiteral("/bad"))) {
            // 降级链换源用：明确的 404
            resp += "HTTP/1.0 404 Not Found\r\n";
            resp += "Content-Length: 0\r\nConnection: close\r\n\r\n";
        } else if (hasValidRange && honorRange && !lieAboutRange) {
            // 206 分片：close-ended 用 to，open-ended 到文件尾
            if (to < 0 || to >= body.size())
                to = body.size() - 1;
            const QByteArray slice = body.mid(int(from), int(to - from + 1));
            resp += "HTTP/1.0 206 Partial Content\r\n";
            resp += "Accept-Ranges: bytes\r\n";
            resp += "Content-Range: bytes " + QByteArray::number(from) + "-"
                    + QByteArray::number(to) + "/" + QByteArray::number(body.size()) + "\r\n";
            resp += "Content-Type: application/octet-stream\r\n";
            resp += "Content-Length: " + QByteArray::number(slice.size()) + "\r\n";
            resp += "Connection: close\r\n\r\n";
            resp += slice;
        } else {
            // 普通全量响应；声明了 Accept-Ranges 的服务器（哪怕说谎）都要带这个头，
            // 双连接升级判定只认它
            resp += "HTTP/1.0 200 OK\r\n";
            if (honorRange || lieAboutRange)
                resp += "Accept-Ranges: bytes\r\n";
            resp += "Content-Type: application/octet-stream\r\n";
            resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
            resp += "Connection: close\r\n\r\n";

            // v2.180：trickle 模式——先发前 N 字节，剩余 50ms 后补发。让被测方
            // 的单连接「首块探测」阶段只见到这一小块（升级双连接的判定点），
            // 进度样本量由此可控，单调性断言才站得住。
            if (trickleBytes > 0 && body.size() > trickleBytes) {
                s->write(resp + body.left(trickleBytes));
                s->flush();
                const QByteArray rest = body.mid(trickleBytes);
                QTimer::singleShot(50, s, [s, rest] {
                    if (s->state() == QAbstractSocket::ConnectedState) {
                        s->write(rest);
                        s->flush();
                        s->disconnectFromHost();
                    }
                });
                return;
            }
            resp += body;
        }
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
        runUrls(d, {url}, dest, timeoutMs);
    }

    void runUrls(PackDownloader &d, const QVector<QUrl> &urls, const QString &dest,
                 int timeoutMs = 15000)
    {
        QObject::connect(&d, &PackDownloader::finished, &loop,
                         [&](const QString &, const QString &e) {
                             error = e;
                             done = true;
                             loop.quit();
                         },
                         Qt::QueuedConnection);
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        d.downloadUrls(urls, dest);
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
    void formatCacheAgeSpeaksHuman();
    void cacheAgeMsFollowsMtime();
    void downloaderRejectsNonHttps();
    void downloaderRejectsOffline();
    void downloadsOverLocalHttp();
    void downloadsCreateMissingParentDirs();   // v2.180：目标父目录不存在必须自动 mkpath（E051 实锤根因）
    void enforcesSizeCap();
    void candidateUrlsRewritesGithubOnly();
    void fallbackChainTriesNextSource();
    void dualRangeMergesParts();
    void dualRangeFallsBackWhenServerLies();
    void installFromLocalFile();
    void installRejectsBadPacks();
    void installDevicelessPackWarns();
    void locatorSeesExtractedInstalls();   // v2.181：解压落库形态必须被向导扫描看见（E003 实锤根因）
    void chooseEngineBySizeAndAria2();
    void isNewerVersionComparesNumerically();
    void checkUpdatesFlagsOutdatedPacks();
    void checkUpdatesNeedsLocalFacts();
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

// v2.55 M70-②：状态栏过期提示的人话时长（纯函数边界）
void TestPackStore::formatCacheAgeSpeaksHuman()
{
    QCOMPARE(formatCacheAge(-1), QStringLiteral("未知时间"));
    QCOMPARE(formatCacheAge(0), QStringLiteral("1 分钟前"));          // 最小 1 分钟
    QCOMPARE(formatCacheAge(30LL * 60000), QStringLiteral("30 分钟前"));
    QCOMPARE(formatCacheAge(59LL * 60000), QStringLiteral("59 分钟前"));
    QCOMPARE(formatCacheAge(60LL * 60000), QStringLiteral("1 小时前"));
    QCOMPARE(formatCacheAge(5LL * 3600000), QStringLiteral("5 小时前"));
    QCOMPARE(formatCacheAge(23LL * 3600000 + 59 * 60000), QStringLiteral("23 小时前"));
    QCOMPARE(formatCacheAge(25LL * 3600000), QStringLiteral("1 天前"));
    QCOMPARE(formatCacheAge(72LL * 3600000), QStringLiteral("3 天前"));
}

// v2.55 M70-②：ageMs 语义——不存在 = -1；刚保存 ≈ 0；拨老 25h 后 > 24h 且不新鲜
void TestPackStore::cacheAgeMsFollowsMtime()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    PackIndexCache cache(root.path());
    QCOMPARE(cache.ageMs(), -1LL);

    QString error;
    QVERIFY2(cache.save(makePidx("http://x/"), &error), qPrintable(error));
    const qint64 fresh = cache.ageMs();
    QVERIFY2(fresh >= 0 && fresh < 60000, "刚保存的缓存 age 应在 1 分钟内");

    // Windows 上 setFileTime 需要写句柄（v2.51 实测坑）
    QFile f(cache.filePath());
    QVERIFY(f.open(QIODevice::ReadWrite));
    QVERIFY(f.setFileTime(QDateTime::currentDateTime().addSecs(-25 * 3600),
                          QFileDevice::FileModificationTime));
    f.close();
    QVERIFY2(cache.ageMs() > 24LL * 3600000, "拨老 25h 后 age 必须超过 24h");
    QVERIFY(!cache.isFresh());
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

void TestPackStore::downloadsCreateMissingParentDirs()
{
    // v2.180 回归钉（MCU-E051 实锤）：全新目标机 <packsRoot>/store/ 从未生成，
    // 旧 PackDownloader 直接 QSaveFile 落盘 → 「系统找不到指定的路径」，
    // 商店索引永远刷新不出来。现在必须自动 mkpath 目标父目录。
    LocalHttpServer server;
    server.pidxBody = makePidx(server.url(QStringLiteral("/pack/")).toString());

    const QString root = QDir::temp().filePath(
        QStringLiteral("mcupack-mkpath-%1").arg(QDateTime::currentMSecsSinceEpoch()));
    const QString dest = QDir(root).filePath(QStringLiteral("store/deep/index.pidx"));
    QVERIFY(!QFileInfo(dest).dir().exists());   // 前置：目标父目录确实不存在

    PackDownloader d({});
    DownloadWait wait;
    wait.run(d, server.url(QStringLiteral("/pack/index.pidx")), dest);
    QVERIFY2(wait.done, qPrintable(QStringLiteral("下载超时：") + wait.error));
    QVERIFY2(wait.error.isEmpty(), qPrintable(wait.error));
    QCOMPARE(QFileInfo(dest).size(), qint64(server.pidxBody.size()));

    QDir(root).removeRecursively();   // 清理临时树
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

void TestPackStore::candidateUrlsRewritesGithubOnly()
{
    // GitHub 类 URL：官方在前、加速前缀改写在后
    const QUrl official(QStringLiteral(
        "https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/"
        "download/v12.3.0-1.1/xpack-arm-none-eabi-gcc-12.3.0-1.1-win32-x64.zip"));
    const QVector<QUrl> urls = PackDownloader::candidateUrls(official, QStringLiteral("https://ghfast.top/"));
    QCOMPARE(urls.size(), 2);
    QCOMPARE(urls.at(0), official);
    QVERIFY(urls.at(1).toString().startsWith(QStringLiteral("https://ghfast.top/https://github.com/")));

    // 非 GitHub 域不套前缀；空前缀不加候选；非 https 前缀不合法（回环例外留给本地夹具）
    QCOMPARE(PackDownloader::candidateUrls(QUrl(QStringLiteral("https://www.keil.com/pack/index.pidx")),
                                           QStringLiteral("https://ghfast.top/"))
                 .size(),
             1);
    QCOMPARE(PackDownloader::candidateUrls(official, QString()).size(), 1);
    QCOMPARE(PackDownloader::candidateUrls(official, QStringLiteral("http://ghfast.top/")).size(), 1);
}

void TestPackStore::fallbackChainTriesNextSource()
{
    LocalHttpServer server;
    server.packBody = QByteArray("real-payload");

    // 两个坏源（404）→ 第三个好源：应换源成功
    PackDownloader d({});
    const QString dest = QDir::temp().filePath(QStringLiteral("mcupack-test-chain.pack"));
    QFile::remove(dest);
    DownloadWait wait;
    wait.runUrls(d, {server.url(QStringLiteral("/bad/a.pack")),
                     server.url(QStringLiteral("/bad2/a.pack")),
                     server.url(QStringLiteral("/ok/x.pack"))},
                 dest);
    QVERIFY2(wait.done, qPrintable(QStringLiteral("降级链超时：") + wait.error));
    QVERIFY2(wait.error.isEmpty(), qPrintable(wait.error));
    QFile f(dest);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), QByteArray("real-payload"));
    f.close();
    QCOMPARE(server.requests, 3);   // 一源一请求：404 不重试，直接换下一源

    // 全部失败：错误串拼出各源原因（用「；」分隔）
    const QString dest2 = QDir::temp().filePath(QStringLiteral("mcupack-test-chain2.pack"));
    QFile::remove(dest2);
    DownloadWait wait2;
    wait2.runUrls(d, {server.url(QStringLiteral("/bad/a.pack")),
                      server.url(QStringLiteral("/bad2/a.pack"))},
                  dest2);
    QVERIFY2(wait2.done, "全部源失败必须返回");
    QVERIFY2(!wait2.error.isEmpty(), "全部源失败必须报错");
    QVERIFY2(wait2.error.contains(QStringLiteral("；")), qPrintable(wait2.error));
}

void TestPackStore::dualRangeMergesParts()
{
    LocalHttpServer server;
    server.honorRange = true;
    server.trickleBytes = 8192;   // 探测期只让单连接见到 8KB（升级判定点），进度样本量可控
    QByteArray payload(64 * 1024, 0);
    for (int i = 0; i < payload.size(); ++i)
        payload[i] = char(i % 251);
    server.bigBody = payload;

    PackDownloader::Options opts;
    opts.dualMinBytes = 10000;   // 夹具小文件也能触发双连接
    PackDownloader d(opts);
    // v2.180 回归钉：进度必须是两分片之和。旧实现按 offset+分片值各报各的，
    // 两个 reply 交替触发 → 序列在「分片0 小值」与「中点+分片1」之间反复大幅
    // 回落（目标机实测进度条乱闪）。trickle 保证探测期只产生 ≤8KB 样本，切换
    // 后的合并流不得再出现 >12KB 的回落。
    QVector<qint64> recs;
    QObject::connect(&d, &PackDownloader::progress,
                     [&](qint64 rec, qint64) { recs.append(rec); });
    const QString dest = QDir::temp().filePath(QStringLiteral("mcupack-test-dual.bin"));
    QFile::remove(dest);
    DownloadWait wait;
    wait.runUrls(d, {server.url(QStringLiteral("/pack/big.bin"))}, dest);
    QVERIFY2(wait.done, qPrintable(QStringLiteral("双连接下载超时：") + wait.error));
    QVERIFY2(wait.error.isEmpty(), qPrintable(wait.error));

    QFile f(dest);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), payload);
    f.close();
    QVERIFY(server.requests >= 3);   // 1 次首块探测 + 2 个分片
    QVERIFY(!QFileInfo::exists(dest + QStringLiteral(".part0")));   // 分片不残留
    QVERIFY(!QFileInfo::exists(dest + QStringLiteral(".part1")));

    // 进度流：最终值 == 总长；合并流无大幅回落
    QVERIFY2(!recs.isEmpty() && recs.last() == qint64(payload.size()),
             qPrintable(QStringLiteral("进度终值必须等于总长，实际末样本=")
                        + (recs.isEmpty() ? QStringLiteral("(无)") : QString::number(recs.last()))));
    int bigDrops = 0;
    for (int i = 1; i < recs.size(); ++i) {
        if (recs.at(i) < recs.at(i - 1) && recs.at(i - 1) - recs.at(i) > 12288)
            ++bigDrops;
    }
    QVERIFY2(bigDrops == 0, "双连接进度流出现大幅回落（旧 offset 各报各的病征）");
}

void TestPackStore::dualRangeFallsBackWhenServerLies()
{
    // 服务器声明 Accept-Ranges 但对 Range 请求回 200 全量：分片长度对不上，
    // 下载器必须整体退回单连接且不计为最终失败
    LocalHttpServer server;
    server.honorRange = true;
    server.lieAboutRange = true;
    QByteArray payload(64 * 1024, 0);
    for (int i = 0; i < payload.size(); ++i)
        payload[i] = char(255 - i % 251);
    server.bigBody = payload;

    PackDownloader::Options opts;
    opts.dualMinBytes = 10000;
    PackDownloader d(opts);
    const QString dest = QDir::temp().filePath(QStringLiteral("mcupack-test-lie.bin"));
    QFile::remove(dest);
    DownloadWait wait;
    wait.runUrls(d, {server.url(QStringLiteral("/pack/big.bin"))}, dest);
    QVERIFY2(wait.done, qPrintable(QStringLiteral("退回单连接超时：") + wait.error));
    QVERIFY2(wait.error.isEmpty(), qPrintable(wait.error));

    QFile f(dest);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), payload);
    f.close();
    QVERIFY(!QFileInfo::exists(dest + QStringLiteral(".part0")));
    QVERIFY(!QFileInfo::exists(dest + QStringLiteral(".part1")));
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

    // R-P2 校验链⑤：expectedSha256 非空才比对——不符回滚拒绝，残目录不留
    {
        // 先算夹具 pack 的真实摘要
        QFile pf(pack);
        QVERIFY(pf.open(QIODevice::ReadOnly));
        QCryptographicHash h(QCryptographicHash::Sha256);
        constexpr qint64 kChunk = 1LL << 20;
        while (!pf.atEnd())
            h.addData(pf.read(kChunk));
        const QString realSha = QString::fromLatin1(h.result().toHex());
        pf.close();

        QTemporaryDir packs;
        QVERIFY(packs.isValid());
        const QString verDir = QDir(packs.path()).filePath(
            QStringLiteral("Keil/Keil.STM32F1xx_DFP/2.4.0"));
        // 期望摘要写错：安装失败，残目录清掉（否则重装正确版本永久判重）
        const auto bad = installPackFromFile(pack, packs.path(), -1, {},
                                             QString(64, QLatin1Char('a')));
        QVERIFY2(bad.error.contains(QStringLiteral("sha256")), qPrintable(bad.error));
        QVERIFY2(!QFileInfo::exists(verDir),
                 "sha256 不符的残目录必须清理，否则重装正确版本永久判重");
        QVERIFY(InstalledPacks::load(packs.path()).isEmpty());

        // 期望摘要写对（大写 hex，验证大小写不敏感）：照常入库
        const auto good = installPackFromFile(pack, packs.path(), -1, {}, realSha.toUpper());
        QVERIFY2(good.error.isEmpty(), qPrintable(good.error));
        QVERIFY(QFileInfo(verDir).isDir());
        QVERIFY(good.sha256 == realSha);
    }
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

    // D4：zip-slip 条目让解压中途失败——半截残目录必须被清掉（判重在解压前，
    // 残目录留着会让重装同版本永久命中「已安装」，坏状态无法自愈）
    {
        const QString slipPath = QDir::temp().filePath(
            QStringLiteral("mcupack-test-slip-%1.pack").arg(QDateTime::currentMSecsSinceEpoch()));
        {
            QZipWriter zip(slipPath);
            zip.addFile(QStringLiteral("V.Slip.1.0.0.pdsc"),
                        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                        "<package schemaVersion=\"1.0\">\n"
                        "  <vendor>V</vendor>\n  <name>Slip</name>\n"
                        "  <release version=\"1.0.0\"/>\n</package>\n");
            zip.addFile(QStringLiteral("ok.c"), "int ok;\n");
            zip.addFile(QStringLiteral("../evil.c"), "evil");
            zip.close();
        }
        QTemporaryDir packs;
        QVERIFY(packs.isValid());
        const auto slip = installPackFromFile(slipPath, packs.path(), -1);
        QVERIFY2(slip.error.contains(QStringLiteral("解压")), qPrintable(slip.error));
        const QString slipDir = QDir(packs.path()).filePath(
            QStringLiteral("V/Slip/1.0.0"));
        QVERIFY2(!QFileInfo::exists(slipDir),
                 "D4：解压失败的残目录必须清理，否则重装同版本永久判重");
        QFile::remove(slipPath);
    }

    // 全部失败分支都没入库
    QVERIFY(InstalledPacks::load(root.path()).isEmpty());
}

void TestPackStore::installDevicelessPackWarns()
{
    // v2.53：无 <devices> 段的 pdsc 是合法的驱动/中间件包（mdwpack 类）——
    // 安装应成功但带人话 warning，不静默也不报「解析失败」
    QTemporaryDir root;
    QVERIFY(root.isValid());

    const QByteArray pdsc =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<package schemaVersion=\"1.0\">\n"
        "  <vendor>Arm</vendor>\n"
        "  <name>CMSIS-Driver</name>\n"
        "  <release version=\"2.6.1\"/>\n"
        "</package>\n";
    const QByteArray zipBytes = makeBadZip(QStringLiteral("ARM.CMSIS-Driver.pdsc"), pdsc);
    const QString pack = QDir(root.path()).filePath(QStringLiteral("mdw.pack"));
    {
        QFile f(pack);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(zipBytes);
    }

    QTemporaryDir packs;
    QVERIFY(packs.isValid());
    const auto outcome = installPackFromFile(pack, packs.path(), -1);
    QVERIFY2(outcome.error.isEmpty(), qPrintable(outcome.error));
    QVERIFY2(outcome.warning.contains(QStringLiteral("不含器件描述")),
             qPrintable(outcome.warning));
    QCOMPARE(outcome.vendor, QStringLiteral("Arm"));
    QCOMPARE(outcome.pack, QStringLiteral("Arm.CMSIS-Driver"));   // 拼回 vendor. 前缀
    QCOMPARE(outcome.version, QStringLiteral("2.6.1"));
    QVERIFY(QFileInfo(outcome.installDir).isDir());

    // 照常登记已装索引
    const auto records = InstalledPacks::load(packs.path());
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.at(0).pack, QStringLiteral("Arm.CMSIS-Driver"));
}

void TestPackStore::locatorSeesExtractedInstalls()
{
    // v2.181：商店/手动导入把 pack 解压成 <root>/<vendor>/<pack>/<version>/ 目录、
    // 缓存 zip 即删。PackLocator 之前只认 *.pack，向导永远"扫到 0 个 .pack"（E003 实锤）。
    // 钉：目录形态必须被扫描发现，且 deviceIndex/loadDeviceIndex 对目录直接可用。
    QTemporaryDir root;
    QVERIFY(root.isValid());

    const QByteArray pdsc =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<package schemaVersion=\"1.0\">\n"
        "  <vendor>Keil</vendor>\n"
        "  <name>STM32F1xx_DFP</name>\n"
        "  <release version=\"2.4.1\"/>\n"
        "  <devices>\n"
        "    <family Dfamily=\"STM32F1\">\n"
        "      <device Dname=\"STM32F103ZE\" Dvendor=\"STMicroelectronics:13\"/>\n"
        "    </family>\n"
        "  </devices>\n"
        "</package>\n";

    // 商店落库形态：Keil/Keil.STM32F1xx_DFP/2.4.1/<pdsc + 资产>
    const QString versionDir = QDir(root.path()).filePath(
        QStringLiteral("Keil/Keil.STM32F1xx_DFP/2.4.1"));
    QVERIFY(QDir().mkpath(versionDir));
    const QString pdscName = QStringLiteral("Keil.STM32F1xx_DFP.pdsc");
    {
        QFile f(QDir(versionDir).filePath(pdscName));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(pdsc);
    }
    {
        QFile f(QDir(versionDir).filePath(QStringLiteral("svd/stm32f103.svd")));
        QVERIFY(QDir().mkpath(QFileInfo(f).absolutePath()));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<svd/>\n");
    }
    // 杂质：installed.json 与 store/cache 不应被当成 pack（无 pdsc 的目录落空）
    {
        QFile f(QDir(root.path()).filePath(QStringLiteral("installed.json")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[]\n");
    }
    QVERIFY(QDir().mkpath(QDir(root.path()).filePath(QStringLiteral("store/cache"))));

    McuPack::Infra::PackLocator locator({root.path()});
    const QVector<McuPack::Infra::PackEntry> packs = locator.packs(/*refresh=*/true);
    QCOMPARE(packs.size(), 1);
    QCOMPARE(packs.first().packName, QStringLiteral("Keil.STM32F1xx_DFP"));   // PdscReader 拼 vendor 前缀
    QCOMPARE(packs.first().version, QStringLiteral("2.4.1"));
    QCOMPARE(packs.first().vendor, QStringLiteral("Keil"));
    QCOMPARE(packs.first().deviceCount, 1);
    QVERIFY(packs.first().error.isEmpty());
    QCOMPARE(packs.first().fileName,
             QStringLiteral("Keil/Keil.STM32F1xx_DFP/2.4.1"));   // 目录形态相对路径展示

    // deviceIndex 对目录形态直接可用（缓存 stamp 一致性：二次命中）
    const auto *index = locator.deviceIndex(versionDir);
    QVERIFY(index != nullptr);
    QCOMPARE(index->devices.size(), 1);
    QCOMPARE(index->devices.first().name, QStringLiteral("STM32F103ZE"));
    QVERIFY(locator.hasCachedIndex(versionDir));

    // App 层 loadDeviceIndex 同样吃目录形态（向导选中后解析链）
    const McuPack::App::DeviceIndexOutcome outcome = McuPack::App::loadDeviceIndex(versionDir);
    QVERIFY2(outcome.error.isEmpty(), qPrintable(outcome.error));
    QVERIFY(outcome.ok);
    QCOMPARE(outcome.deviceCount, 1);
    QCOMPARE(outcome.pdsc, pdscName);

    // PackArchive 目录模式基础语义
    McuPack::Infra::PackArchive archive(versionDir);
    QVERIFY(archive.isOpen());
    QCOMPARE(archive.findPdsc(), pdscName);
    QVERIFY(archive.filePaths().contains(pdscName));
    QCOMPARE(archive.read(pdscName), pdsc);
    QVERIFY(!archive.read(QStringLiteral("no-such-entry")).isEmpty()
            || !archive.lastError().isEmpty());   // 缺条目如实报错
    QString extractError;
    QVERIFY(!archive.extractEntry(pdscName, root.path(), &extractError));   // 目录形态拒绝再解压
    QVERIFY2(extractError.contains(QStringLiteral("无需再解压")), qPrintable(extractError));

    // v2.183：禁用标记——版本目录里放 .mcupack-disabled 后扫描跳过，deviceIndex
    // 不受影响（Pack 管理器依赖这个语义：列表自枚举磁盘，向导不可见）
    { QFile f(QDir(versionDir).filePath(QStringLiteral(".mcupack-disabled")));
      QVERIFY(f.open(QIODevice::WriteOnly)); }
    QVERIFY(locator.packs(/*refresh=*/true).isEmpty());
    QVERIFY(locator.deviceIndex(versionDir) != nullptr);   // 直查路径不走扫描过滤
    QFile::remove(QDir(versionDir).filePath(QStringLiteral(".mcupack-disabled")));
    QCOMPARE(locator.packs(/*refresh=*/true).size(), 1);   // 移除标记即恢复
}

void TestPackStore::chooseEngineBySizeAndAria2()
{
    // v2.53：引擎选择唯一入口的纯函数用例（不联网、不起进程）
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString fakeAria2 = QDir(tmp.path()).filePath(QStringLiteral("aria2c.exe"));
    {
        QFile f(fakeAria2);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("MZ");   // 内容无关，只要文件在位（选择器只探存在性）
    }
    const QUrl official(QStringLiteral("https://github.com/x/y/releases/download/v1/t.zip"));

    // 小包 → Qt（aria2 在位也轮不到；URL 无 GitHub 加速 → 单候选原样）
    const auto small = chooseDownloadEngine(official, QString(), 1024, fakeAria2, tmp.path());
    QCOMPARE(small.engine, DownloadEngine::QtDownloader);
    QCOMPARE(small.urls.size(), 1);
    QCOMPARE(small.urls.first(), official);
    QVERIFY(small.aria2Executable.isEmpty());

    // 大包 + aria2 在位 → Aria2，附解析出的可执行路径
    const auto big = chooseDownloadEngine(official, QString(), 60LL << 20, fakeAria2, tmp.path());
    QCOMPARE(big.engine, DownloadEngine::Aria2);
    QCOMPARE(big.aria2Executable, fakeAria2);

    // 大包 + 显式路径不存在（显式路径短路：不落到 PATH 探测）→ Qt
    const auto noAria2 = chooseDownloadEngine(
        official, QString(), 60LL << 20, QDir(tmp.path()).filePath(QStringLiteral("missing.exe")),
        QString());
    QCOMPARE(noAria2.engine, DownloadEngine::QtDownloader);

    // 未知大小（-1）→ 一律 Qt（aria2 判定需要知道包有多大）
    const auto unknown = chooseDownloadEngine(official, QString(), -1, fakeAria2, tmp.path());
    QCOMPARE(unknown.engine, DownloadEngine::QtDownloader);

    // 阈值可覆盖：1MB 包在 512KB 阈值下也算大包
    const auto custom = chooseDownloadEngine(official, QString(), 1LL << 20, fakeAria2,
                                             tmp.path(), false, 512LL << 10);
    QCOMPARE(custom.engine, DownloadEngine::Aria2);

    // 离线模式：大包 + aria2 在位也一律 Qt（aria2 引擎没有离线闸门，
    // 离线强制走内部带检查的 QtDownloader——D2-H3）
    const auto offline = chooseDownloadEngine(official, QString(), 60LL << 20, fakeAria2,
                                              tmp.path(), true);
    QCOMPARE(offline.engine, DownloadEngine::QtDownloader);

    // 加速前缀改写随 urls 一并返回（GitHub 类 URL：官方 + 前缀两个候选）
    const auto prefixed = chooseDownloadEngine(official, QStringLiteral("https://mirror.example/"),
                                               1024, fakeAria2, tmp.path());
    QVERIFY2(prefixed.urls.size() >= 2, "github 类 URL 应产出官方+前缀两个候选");
    QCOMPARE(prefixed.urls.first(), official);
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

// ---------------------------------------------------------------- v2.54 M70-① 更新提示

void TestPackStore::isNewerVersionComparesNumerically()
{
    // 逐段数值比较（不是字典序：2.10 > 2.9）
    QVERIFY(isNewerVersion(QStringLiteral("2.10.0"), QStringLiteral("2.9.9")));
    QVERIFY(!isNewerVersion(QStringLiteral("2.9.9"), QStringLiteral("2.10.0")));
    QVERIFY(isNewerVersion(QStringLiteral("2.4.1"), QStringLiteral("2.4.0")));
    // 相等不算新；缺段补 0（"2.4" == "2.4.0"）
    QVERIFY(!isNewerVersion(QStringLiteral("2.4.0"), QStringLiteral("2.4.0")));
    QVERIFY(!isNewerVersion(QStringLiteral("2.4"), QStringLiteral("2.4.0")));
    QVERIFY(!isNewerVersion(QStringLiteral("2.4.0"), QStringLiteral("2.4")));
    QVERIFY(isNewerVersion(QStringLiteral("2.4.0.1"), QStringLiteral("2.4")));
    // 非数字段不可比 → false（宁可漏报不误报）
    QVERIFY(!isNewerVersion(QStringLiteral("2.4.0-beta"), QStringLiteral("2.4.0")));
    QVERIFY(!isNewerVersion(QString(), QStringLiteral("2.4.0")));
    QVERIFY(!isNewerVersion(QStringLiteral("2.4.0"), QString()));
}

void TestPackStore::checkUpdatesFlagsOutdatedPacks()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());

    // 索引缓存：STM32F1xx_DFP 2.4.1（有更新）/ CMSIS 5.9.0（已最新）/ Other 1.0.0（没装过）
    const QByteArray pidx = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<pidx schemaVersion=\"1.0\">\n"
        "  <releases>\n"
        "    <pdsc url=\"https://www.keil.com/pack/\" vendor=\"Keil\""
        " name=\"STM32F1xx_DFP\" version=\"2.4.1\" date=\"2024-08-01\"/>\n"
        "    <pdsc url=\"https://www.keil.com/pack/\" vendor=\"Arm\""
        " name=\"CMSIS\" version=\"5.9.0\" date=\"2024-07-01\"/>\n"
        "    <pdsc url=\"https://www.keil.com/pack/\" vendor=\"Keil\""
        " name=\"Other\" version=\"1.0.0\"/>\n"
        "  </releases>\n"
        "</pidx>\n").toUtf8();
    PackIndexCache cache(root.path());
    QString error;
    QVERIFY2(cache.save(pidx, &error), qPrintable(error));

    // 已装：DFP 2.4.0（过期，且并存旧版 2.3.0）+ CMSIS 5.9.0（最新）
    InstalledPackRecord outdated;
    outdated.vendor = QStringLiteral("Keil");
    outdated.pack = QStringLiteral("STM32F1xx_DFP");
    outdated.version = QStringLiteral("2.4.0");
    InstalledPackRecord older;
    older.vendor = QStringLiteral("Keil");
    older.pack = QStringLiteral("STM32F1xx_DFP");
    older.version = QStringLiteral("2.3.0");
    InstalledPackRecord current;
    current.vendor = QStringLiteral("Arm");
    current.pack = QStringLiteral("CMSIS");
    current.version = QStringLiteral("5.9.0");
    QVERIFY(InstalledPacks::save(root.path(), {outdated, older, current}, &error));

    const McuPack::App::PackUpdatesOutcome out = checkPackUpdates(root.path());
    QVERIFY2(out.error.isEmpty(), qPrintable(out.error));
    QCOMPARE(out.installedCount, 3);
    QCOMPARE(out.updates.size(), 1);   // 已最新不提示；索引没有的 pack（Other）不提示
    const McuPack::App::PackUpdate &u = out.updates.first();
    QCOMPARE(u.vendor, QStringLiteral("Keil"));
    QCOMPARE(u.pack, QStringLiteral("STM32F1xx_DFP"));
    QCOMPARE(u.installedVersion, QStringLiteral("2.4.0"));   // 已装最高版本，不是 2.3.0
    QCOMPARE(u.latestVersion, QStringLiteral("2.4.1"));
    QCOMPARE(u.date, QStringLiteral("2024-08-01"));
    QVERIFY(u.url.endsWith(QStringLiteral("Keil.STM32F1xx_DFP.2.4.1.pack")));
}

void TestPackStore::checkUpdatesNeedsLocalFacts()
{
    // 无缓存索引 → 报人话（先打开商店刷新），不算崩溃路径
    QTemporaryDir root;
    QVERIFY(root.isValid());
    McuPack::App::PackUpdatesOutcome out = checkPackUpdates(root.path());
    QVERIFY(out.updates.isEmpty());
    QVERIFY2(out.error.contains(QStringLiteral("商店")), qPrintable(out.error));
    QCOMPARE(out.installedCount, 0);

    // 装过 pack 但没缓存 → 同样报人话
    InstalledPackRecord r;
    r.vendor = QStringLiteral("Keil");
    r.pack = QStringLiteral("STM32F1xx_DFP");
    r.version = QStringLiteral("2.4.0");
    QString error;
    QVERIFY(InstalledPacks::save(root.path(), {r}, &error));
    out = checkPackUpdates(root.path());
    QVERIFY(out.updates.isEmpty());
    QVERIFY2(out.error.contains(QStringLiteral("商店")), qPrintable(out.error));
    QCOMPARE(out.installedCount, 1);

    // 有缓存但没装过任何 pack → 不是错误，零更新（「尚未安装」由 UI 层说）
    QTemporaryDir root2;
    QVERIFY(root2.isValid());
    PackIndexCache cache(root2.path());
    QVERIFY2(cache.save(makePidx(QStringLiteral("https://www.keil.com/pack/")), &error),
             qPrintable(error));
    out = checkPackUpdates(root2.path());
    QVERIFY2(out.error.isEmpty(), qPrintable(out.error));
    QVERIFY(out.updates.isEmpty());
    QCOMPARE(out.installedCount, 0);
}

QTEST_MAIN(TestPackStore)
#include "test_packstore.moc"
