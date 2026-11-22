// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tool_center_dialog.h"

#include "net/aria2_downloader.h"
#include "net/download_engine.h"
#include "net/pack_downloader.h"
#include "pack/pack_archive.h"
#include "settings_store.h"
#include "error_codes.h"
#include "tool_catalog.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressBar>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace McuPack::Internal {

using App::ReleaseInfo;
using App::ToolDef;

ToolCenterDialog::ToolCenterDialog(App::SettingsStore *store, QWidget *parent)
    : QDialog(parent)
    , m_store(store)
{
    setWindowTitle(tr("工具链下载中心"));
    resize(720, 380);

    auto *layout = new QVBoxLayout(this);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels({tr("工具"), tr("本地"), tr("官方最新"), tr("资产大小")});
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(m_table, 1);

    const QVector<ToolDef> tools = App::toolCatalog();
    m_table->setRowCount(tools.size());
    for (int row = 0; row < tools.size(); ++row)
        m_table->setItem(row, 0, new QTableWidgetItem(tools.at(row).displayName));

    auto *buttons = new QHBoxLayout(this);
    m_queryBtn = new QPushButton(tr("查询最新版本"), this);
    m_installBtn = new QPushButton(tr("下载安装"), this);
    m_localBtn = new QPushButton(tr("从本地文件安装…"), this);
    m_homeBtn = new QPushButton(tr("打开官网"), this);
    buttons->addWidget(m_queryBtn);
    buttons->addWidget(m_installBtn);
    buttons->addWidget(m_localBtn);
    buttons->addWidget(m_homeBtn);
    buttons->addStretch();
    layout->addLayout(buttons);

    m_progress = new QProgressBar(this);
    m_progress->hide();
    layout->addWidget(m_progress);
    m_status = new QLabel(this);
    layout->addWidget(m_status);

    connect(m_queryBtn, &QPushButton::clicked, this, &ToolCenterDialog::queryLatest);
    connect(m_installBtn, &QPushButton::clicked, this, &ToolCenterDialog::downloadInstall);
    connect(m_localBtn, &QPushButton::clicked, this, &ToolCenterDialog::installFromLocalFile);
    connect(m_homeBtn, &QPushButton::clicked, this, &ToolCenterDialog::openHomepage);

    fillLocalColumn();
}

void ToolCenterDialog::fillLocalColumn()
{
    const App::EnvironmentOptions env = m_store->env().read();
    const QVector<ToolDef> tools = App::toolCatalog();
    for (int row = 0; row < tools.size() && row < m_table->rowCount(); ++row) {
        const QString ver = App::detectLocalVersion(tools.at(row), env);
        m_table->setItem(row, 1,
                         new QTableWidgetItem(ver.isEmpty() ? tr("未装")
                                                            : (ver == QLatin1String("installed")
                                                                   ? tr("已装")
                                                                   : ver)));
    }
}

// ---------------------------------------------------------------- 查询最新版

void ToolCenterDialog::queryLatest()
{
    const App::NetworkOptions net = m_store->network().read();
    m_releases.clear();
    // R-P2 批4：查询走嵌套 QEventLoop（每工具一次 loop.exec 等 reply），期间
    // 事件循环活着，任何未禁用的按钮都能重入——尤其「从本地文件安装」会在
    // 嵌套循环里弹 QFileDialog 并改写同一张表/状态行。四个按钮全部禁用，
    // 结束统一恢复。
    m_queryBtn->setEnabled(false);
    m_installBtn->setEnabled(false);
    m_localBtn->setEnabled(false);
    m_homeBtn->setEnabled(false);
    m_status->setText(tr("正在查询 GitHub Releases…"));
    QApplication::processEvents();

    QNetworkAccessManager nam(this);
    int reachable = 0;
    int apiCandidates = 0;   // D64：分母按实际走 API 查询的工具数算，不硬编码 size-1
    const QVector<ToolDef> tools = App::toolCatalog();
    for (int row = 0; row < tools.size(); ++row) {
        const ToolDef &def = tools.at(row);
        ReleaseInfo info;
        if (def.repo.isEmpty()) {
            info.error = tr("仅官网链接");
        } else if (net.offline) {
            info.error = tr("离线模式");
        } else {
            ++apiCandidates;
            QNetworkRequest req(
                QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(def.repo)));
            req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("mcuPlugin"));
            req.setRawHeader("Accept", "application/vnd.github+json");
            req.setTransferTimeout(15000);
            QNetworkReply *reply = nam.get(req);
            QEventLoop loop;
            // D27：finished 可能同步发出（本地立即失败/缓存错误），直接连接时
            // loop.quit() 在 exec() 之前调用而失效 → 嵌套事件循环永不退出。
            // 与 pack_store_task 同款改 QueuedConnection。
            QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit,
                             Qt::QueuedConnection);
            loop.exec();
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError)
                info = App::parseReleaseJson(reply->readAll(), def);
            else
                info.error = reply->errorString();
            if (info.error.isEmpty())
                ++reachable;
        }
        m_releases.insert(row, info);

        // 最新列与大小列
        const QString latest = info.error.isEmpty()
                                   ? info.version
                                   : tr("—（%1）").arg(info.error);
        m_table->setItem(row, 2, new QTableWidgetItem(latest));
        m_table->setItem(row, 3,
                         new QTableWidgetItem(info.assetSize >= 0
                                                  ? QStringLiteral("%1 MB")
                                                        .arg(info.assetSize / (1024.0 * 1024.0),
                                                             0, 'f', 1)
                                                  : QString()));
    }

    m_queryBtn->setEnabled(true);
    m_installBtn->setEnabled(true);
    m_localBtn->setEnabled(true);
    m_homeBtn->setEnabled(true);
    if (reachable == 0) {
        // §6.8.4：取不到联网数据 → 整页降级「手动安装」，不报错不阻塞
        // v2.90 M28：UI 一行式挂 MCU-E050（tr 字面量不动，i18n .ts 不受影响）
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E050"))
                          + tr("无法访问 GitHub（离线/限流/防火墙）：已切换手动安装模式，"
                               "仍可用「从本地文件安装…」与「打开官网」。"));
        return;
    }
    // D64：离线时 apiCandidates=0，但上面 reachable==0 已提前 return 走到降级文案，
    // 不会到这里；这里分母恒 >0。
    m_status->setText(tr("查询完成：%1/%2 个工具有最新版本信息。")
                          .arg(reachable)
                          .arg(apiCandidates));
}

// ---------------------------------------------------------------- 下载安装

void ToolCenterDialog::downloadInstall()
{
    const int row = m_table->currentRow();
    if (row < 0 || !m_releases.contains(row)) {
        m_status->setText(tr("先「查询最新版本」并选中一行。"));
        return;
    }
    const ReleaseInfo info = m_releases.value(row);
    if (info.assetUrl.isEmpty()) {
        m_status->setText(tr("该行没有可下载资产（%1）。").arg(
            info.error.isEmpty() ? tr("未查询") : info.error));
        return;
    }

    const App::EnvironmentOptions env = m_store->env().read();
    const QString downloads = QDir(env.toolsRoot).filePath(QStringLiteral("sdk/downloads"));
    QDir().mkpath(downloads);
    const QString zipPath = QDir(downloads).filePath(info.assetName);

    m_queryBtn->setEnabled(false);
    m_installBtn->setEnabled(false);
    m_localBtn->setEnabled(false);
    m_homeBtn->setEnabled(false);   // D2-M11：下载/解压走嵌套 QEventLoop，主页按钮同样不许重入
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->show();
    m_status->setText(tr("正在下载 %1…").arg(info.assetName));

    const QString error = downloadFile(QUrl(info.assetUrl), zipPath, info.assetSize);
    if (!error.isEmpty()) {
        QFile::remove(zipPath);
        m_progress->hide();
        m_queryBtn->setEnabled(true);
        m_installBtn->setEnabled(true);
        m_localBtn->setEnabled(true);
        m_homeBtn->setEnabled(true);
        // v2.90 M28：下载失败挂 MCU-E051
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E051"))
                          + tr("下载失败：%1。可「打开官网」手动下载后「从本地文件安装…」。").arg(error));
        return;
    }

    m_progress->setRange(0, 0);   // 解压阶段忙碌指示
    QString extractError;
    if (extractZipToSdk(zipPath, &extractError)) {
        QFile::remove(zipPath);
        fillLocalColumn();
        m_status->setText(tr("安装完成（解压到 %1）。路径可在「设置 → 环境与路径」里指定。")
                              .arg(QDir(env.toolsRoot).filePath(QStringLiteral("sdk"))));
    } else {
        // v2.90 M28：解压失败挂 MCU-E052（在线下载与本地安装两路径同码）
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E052"))
                          + tr("解压失败：%1").arg(extractError));
    }

    m_progress->hide();
    m_queryBtn->setEnabled(true);
    m_installBtn->setEnabled(true);
    m_localBtn->setEnabled(true);
    m_homeBtn->setEnabled(true);
}

QString ToolCenterDialog::downloadFile(const QUrl &url, const QString &destPath, qint64 expectedSize)
{
    const App::NetworkOptions net = m_store->network().read();
    if (net.offline)
        return tr("离线模式不联网下载");
    const App::EnvironmentOptions env = m_store->env().read();

    // v2.53：引擎选择（§6.8.6）走统一入口——≥50MB 且 aria2c 在位 → aria2，
    // 失败静默回退 Qt 原生；候选 URL 改写（加速前缀）也在入口里一并返回
    const Infra::DownloadEngineChoice engine = Infra::chooseDownloadEngine(
        url, net.mirrorPrefix, expectedSize, env.aria2Path, env.toolsRoot, net.offline);

    if (engine.engine == Infra::DownloadEngine::Aria2) {
        Infra::Aria2Downloader::Options aopts;
        aopts.aria2Path = engine.aria2Executable;   // 已解析的在位路径
        aopts.toolsRoot = env.toolsRoot;
        aopts.proxyHost = net.proxyHost;
        aopts.proxyPort = net.proxyPort;
        Infra::Aria2Downloader aria2(aopts);
        QObject::connect(&aria2, &Infra::Aria2Downloader::progress, this,
                         [this](qint64 rec, qint64 total) {
                             if (total > 0)
                                 m_progress->setValue(int(rec * 100 / total));
                         });
        QEventLoop loop;
        QString error;
        QObject::connect(&aria2, &Infra::Aria2Downloader::finished, &loop,
                         [&](const QString &, const QString &e) {
                             error = e;
                             loop.quit();
                         },
                         Qt::QueuedConnection);
        aria2.download(engine.urls, destPath);
        loop.exec();
        if (error.isEmpty())
            return QString();
        QFile::remove(destPath);   // 半截文件不留
    }

    Infra::PackDownloader::Options opts;
    opts.offline = net.offline;
    opts.proxyMode = net.proxyMode;
    opts.proxyHost = net.proxyHost;
    opts.proxyPort = net.proxyPort;
    Infra::PackDownloader downloader(opts);
    QObject::connect(&downloader, &Infra::PackDownloader::progress, this,
                     [this](qint64 rec, qint64 total) {
                         if (total > 0)
                             m_progress->setValue(int(rec * 100 / total));
                     });
    QEventLoop loop;
    QString error;
    QObject::connect(&downloader, &Infra::PackDownloader::finished, &loop,
                     [&](const QString &, const QString &e) {
                         error = e;
                         loop.quit();
                     },
                     Qt::QueuedConnection);
    downloader.downloadUrls(engine.urls, destPath);
    loop.exec();
    return error;
}

bool ToolCenterDialog::extractZipToSdk(const QString &zipPath, QString *error)
{
    const App::EnvironmentOptions env = m_store->env().read();
    const QString sdkDir = QDir(env.toolsRoot).filePath(QStringLiteral("sdk"));
    QDir().mkpath(sdkDir);

    Infra::PackArchive zip(zipPath);
    if (!zip.isOpen()) {
        *error = zip.errorString();
        return false;
    }
    const QStringList entries = zip.filePaths();
    for (const QString &entry : entries) {
        QString why;
        if (!zip.extractEntry(entry, sdkDir, &why)) {
            *error = QStringLiteral("%1（%2）").arg(entry, why);
            return false;
        }
    }
    return true;
}

void ToolCenterDialog::installFromLocalFile()
{
    const QString file = QFileDialog::getOpenFileName(this, tr("从本地文件安装"), QString(),
                                                      tr("压缩包 (*.zip)"));
    if (file.isEmpty())
        return;
    m_progress->setRange(0, 0);
    m_progress->show();
    m_queryBtn->setEnabled(false);
    m_installBtn->setEnabled(false);
    m_localBtn->setEnabled(false);
    m_homeBtn->setEnabled(false);

    QString error;
    if (extractZipToSdk(file, &error)) {
        fillLocalColumn();
        m_status->setText(tr("安装完成（%1）。").arg(file));
    } else {
        // v2.90 M28：本地安装解压失败同样挂 MCU-E052
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E052"))
                          + tr("解压失败：%1").arg(error));
    }

    m_progress->hide();
    m_queryBtn->setEnabled(true);
    m_installBtn->setEnabled(true);
    m_localBtn->setEnabled(true);
    m_homeBtn->setEnabled(true);
}

void ToolCenterDialog::openHomepage()
{
    const int row = m_table->currentRow();
    const QVector<ToolDef> tools = App::toolCatalog();
    if (row < 0 || row >= tools.size())
        return;
    QDesktopServices::openUrl(QUrl(tools.at(row).homepage));
}

} // namespace McuPack::Internal
