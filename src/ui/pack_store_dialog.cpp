// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_store_dialog.h"

#include "installed_packs.h"
#include "net/pack_downloader.h"
#include "pack_store_task.h"
#include "settings_store.h"

#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace McuPack::Ui {

namespace {
// §6.8.1 优先级 1：Keil 官方索引（与 Keil 器件库同源）
const QUrl kKeilIndexUrl(QStringLiteral("https://www.keil.com/pack/index.pidx"));
} // namespace

PackStoreDialog::PackStoreDialog(App::SettingsStore &settings, QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
    , m_packsRoot(resolvePacksRoot())
{
    setWindowTitle(tr("Pack 商店"));
    resize(760, 520);

    m_refreshBtn = new QPushButton(tr("刷新"), this);
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("关键字过滤（厂商 / pack 名）"));
    m_filter->setClearButtonEnabled(true);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderLabels({tr("厂商"), tr("Pack"), tr("版本"), tr("大小"), tr("日期"),
                             tr("状态")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);

    m_progress = new QProgressBar(this);
    m_progress->setVisible(false);
    m_progress->setRange(0, 100);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);

    m_installBtn = new QPushButton(tr("下载安装"), this);
    m_urlBtn = new QPushButton(tr("手动 URL…"), this);
    m_localBtn = new QPushButton(tr("从本地文件安装…"), this);
    QPushButton *closeBtn = new QPushButton(tr("关闭"), this);

    QHBoxLayout *toolRow = new QHBoxLayout;
    toolRow->addWidget(m_refreshBtn);
    toolRow->addWidget(m_filter, 1);

    QHBoxLayout *btnRow = new QHBoxLayout;
    btnRow->addWidget(m_installBtn);
    btnRow->addWidget(m_urlBtn);
    btnRow->addWidget(m_localBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(toolRow);
    root->addWidget(m_tree, 1);
    root->addWidget(m_progress);
    root->addWidget(m_status);
    root->addLayout(btnRow);

    connect(m_refreshBtn, &QPushButton::clicked, this, [this] { refreshIndex(true); });
    connect(m_filter, &QLineEdit::textChanged, this, [this] { fillTree(); });
    connect(m_installBtn, &QPushButton::clicked, this, [this] { installFromIndex(); });
    connect(m_urlBtn, &QPushButton::clicked, this, [this] { installFromUrl(); });
    connect(m_localBtn, &QPushButton::clicked, this, [this] { installFromLocalFile(); });
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);

    setBusy(false);
    refreshIndex(false);   // 打开即用缓存；没有缓存才自动拉一次
}

QString PackStoreDialog::resolvePacksRoot() const
{
    // §6.8.7：第一个存在的 pack 根；都没有则 toolsRoot()/packs 创建
    const QStringList roots = m_settings.env().packRoots();
    for (const QString &r : roots) {
        if (QFileInfo::exists(r))
            return QDir(r).absolutePath();
    }
    QString fallback = roots.isEmpty() ? QString() : roots.first();
    if (fallback.isEmpty()) {
        const QString toolsRoot = m_settings.env().toolsRoot();
        if (!toolsRoot.isEmpty())
            fallback = QDir(toolsRoot).filePath(QStringLiteral("packs"));
    }
    if (fallback.isEmpty())
        fallback = QDir(QDir::homePath()).filePath(QStringLiteral(".mcupack/packs"));
    QDir().mkpath(fallback);
    return QDir(fallback).absolutePath();
}

// ---------------------------------------------------------------- 索引

bool PackStoreDialog::refreshIndex(bool force)
{
    Infra::PackIndexCache cache(m_packsRoot);
    QString error;
    const bool offline = m_settings.network().read().offline;

    // 先把缓存展示出来（哪怕是过期的）：离线用户也要能看到"本地有什么"
    if (cache.load(&m_entries, &error)) {
        m_installed = App::InstalledPacks::load(m_packsRoot);
        fillTree();
        if (!force && cache.isFresh()) {
            m_status->setText(tr("已加载本地缓存索引（%1 个 pack 版本）。").arg(m_entries.size()));
            return true;
        }
        if (offline) {
            m_status->setText(tr("当前处于离线模式，显示的是缓存索引（可能过期）。"
                                 "仍可「手动 URL…」或「从本地文件安装…」。"));
            return false;
        }
        // 过期缓存 + 在线：继续往下重下更新
    } else if (offline) {
        m_status->setText(tr("当前处于离线模式：无法获取索引。"
                             "仍可「手动 URL…」或「从本地文件安装…」。"));
        return false;
    }

    setBusy(true);
    m_status->setText(tr("正在下载索引 %1…").arg(kKeilIndexUrl.toString()));

    Infra::PackDownloader::Options opts;
    const App::NetworkOptions net = m_settings.network().read();
    opts.offline = net.offline;
    opts.proxyMode = net.proxyMode;
    opts.proxyHost = net.proxyHost;
    opts.proxyPort = net.proxyPort;
    Infra::PackDownloader downloader(opts);
    QEventLoop loop;
    QString downloadError;
    // QueuedConnection：防 download() 同步 emit 时 quit() 先于 exec()（同 pack_store_task）
    QObject::connect(&downloader, &Infra::PackDownloader::finished, this,
                     [&](const QString &, const QString &err) {
                         downloadError = err;
                         loop.quit();
                     },
                     Qt::QueuedConnection);
    downloader.download(kKeilIndexUrl, cache.filePath());
    loop.exec();
    setBusy(false);

    if (!downloadError.isEmpty()) {
        m_status->setText(tr("索引下载失败：%1。仍可「手动 URL…」或「从本地文件安装…」。")
                              .arg(downloadError));
        return false;
    }
    if (!cache.load(&m_entries, &error)) {
        m_status->setText(tr("索引解析失败：%1").arg(error));
        return false;
    }
    m_installed = App::InstalledPacks::load(m_packsRoot);
    fillTree();
    m_status->setText(tr("索引已更新：%1 个 pack 版本。").arg(m_entries.size()));
    return true;
}

// ---------------------------------------------------------------- 树

void PackStoreDialog::fillTree()
{
    m_tree->clear();
    const QString filter = m_filter->text().trimmed();
    QHash<QString, QTreeWidgetItem *> vendors;
    QHash<QPair<QString, QString>, QTreeWidgetItem *> packs;   // vendor → pack

    for (const Infra::PackIndexEntry &e : m_entries) {
        if (!filter.isEmpty() && !e.vendor.contains(filter, Qt::CaseInsensitive)
            && !e.pack.contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        auto vit = vendors.find(e.vendor);
        if (vit == vendors.end())
            vit = vendors.insert(e.vendor, new QTreeWidgetItem(m_tree, {e.vendor}));
        const QPair<QString, QString> pk{e.vendor, e.pack};
        auto pit = packs.find(pk);
        if (pit == packs.end())
            pit = packs.insert(pk, new QTreeWidgetItem(vit.value(), {QString(), e.pack}));

        const QString status = statusFor(e.vendor, e.pack, e.version);
        const QString sizeText =
            e.size >= 0
                ? QStringLiteral("%1 MB").arg(e.size / (1024.0 * 1024.0), 0, 'f', 1)
                : tr("未知");
        auto *item = new QTreeWidgetItem(pit.value(),
                                         {QString(), QString(), e.version, sizeText, e.date,
                                          status});
        item->setData(0, Qt::UserRole, e.url);
        item->setData(0, Qt::UserRole + 1, e.size);
    }
    m_tree->expandAll();
}

QString PackStoreDialog::statusFor(const QString &vendor, const QString &pack,
                                   const QString &version) const
{
    QString other;
    for (const App::InstalledPackRecord &r : m_installed) {
        if (r.vendor != vendor || r.pack != pack)
            continue;
        if (r.version == version)
            return tr("已装");
        other = r.version;
    }
    return other.isEmpty() ? tr("最新") : tr("可更新（已装 %1）").arg(other);
}

// ---------------------------------------------------------------- 安装

void PackStoreDialog::installFromIndex()
{
    QTreeWidgetItem *item = m_tree->currentItem();
    if (!item || item->data(0, Qt::UserRole).toString().isEmpty()) {
        QMessageBox::information(this, tr("Pack 商店"), tr("先在树里选一个具体版本。"));
        return;
    }
    startTask(item->data(0, Qt::UserRole).toString(), QString(),
              item->data(0, Qt::UserRole + 1).toLongLong());
}

void PackStoreDialog::installFromUrl()
{
    const QString url = QInputDialog::getText(this, tr("手动 URL 安装"),
                                              tr("pack 下载地址（https）："));
    if (url.trimmed().isEmpty())
        return;
    startTask(url.trimmed(), QString(), -1);
}

void PackStoreDialog::installFromLocalFile()
{
    const QString file = QFileDialog::getOpenFileName(
        this, tr("从本地文件安装"), QString(), tr("CMSIS Pack (*.pack *.zip)"));
    if (file.isEmpty())
        return;
    startTask(QString(), file, -1);
}

void PackStoreDialog::startTask(const QString &url, const QString &localFile, qint64 expectedSize)
{
    if (m_task)
        return;   // 已有任务在跑（按钮也已被禁用，双保险）

    App::PackStoreTask::Request req;
    req.url = url;
    req.localFile = localFile;
    req.packsRoot = m_packsRoot;
    req.expectedSize = expectedSize;
    const App::NetworkOptions net = m_settings.network().read();
    req.offline = net.offline;
    req.proxyMode = net.proxyMode;
    req.proxyHost = net.proxyHost;
    req.proxyPort = net.proxyPort;
    req.mirrorPrefix = net.mirrorPrefix;
    req.aria2Path = m_settings.env().read().aria2Path;
    req.toolsRoot = m_settings.env().read().toolsRoot;

    m_task = new App::PackStoreTask(req, this);
    connect(m_task, &App::PackStoreTask::statusText, m_status, &QLabel::setText);
    connect(m_task, &App::PackStoreTask::downloadProgress, this, [this](qint64 rec, qint64 total) {
        if (total > 0) {
            m_progress->setRange(0, 100);
            m_progress->setValue(int(rec * 100 / total));
        } else {
            m_progress->setRange(0, 0);   // 未知总量：忙碌指示
        }
    });
    connect(m_task, &QThread::finished, this, [this] {
        const QString err = m_task->error();
        const QString warn = m_task->warning();
        const QString dir = m_task->installDir();
        m_task->deleteLater();
        m_task = nullptr;
        setBusy(false);
        if (!err.isEmpty()) {
            QMessageBox::warning(this, tr("安装失败"), err);
            return;
        }
        m_installed = App::InstalledPacks::load(m_packsRoot);
        fillTree();
        // v2.53：无器件描述的驱动/中间件包也能装上，但要带出提示（不静默）
        if (!warn.isEmpty())
            m_status->setText(tr("安装完成：%1（%2）").arg(dir, warn));
        else
            m_status->setText(tr("安装完成：%1。向导立即可选。").arg(dir));
        emit packsChanged();
    });
    setBusy(true);
    m_progress->setValue(0);
    m_task->start();
}

void PackStoreDialog::setBusy(bool busy)
{
    m_progress->setVisible(busy);
    m_refreshBtn->setEnabled(!busy);
    m_installBtn->setEnabled(!busy);
    m_urlBtn->setEnabled(!busy);
    m_localBtn->setEnabled(!busy);
}

} // namespace McuPack::Ui
