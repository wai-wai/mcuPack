// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_store_dialog.h"

#include "use_cases/check_pack_updates.h"
#include "installed_packs.h"
#include "net/pack_downloader.h"
#include "pack_store_task.h"
#include "settings_store.h"
#include "error_codes.h"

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

PackStoreDialog::PackStoreDialog(App::SettingsStore &settings, QWidget *parent,
                                 const QString &initialFilter)
    : QDialog(parent)
    , m_settings(settings)
    , m_packsRoot(App::resolvePacksRoot(settings))
{
    setWindowTitle(tr("Pack 商店"));
    resize(760, 520);

    m_refreshBtn = new QPushButton(tr("刷新"), this);
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(tr("关键字过滤（厂商 / pack 名）"));
    m_filter->setClearButtonEnabled(true);
    if (!initialFilter.isEmpty())
        m_filter->setText(initialFilter);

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
    connect(closeBtn, &QPushButton::clicked, this, &PackStoreDialog::reject);

    setBusy(false);
    refreshIndex(false);   // 打开即用缓存；没有缓存才自动拉一次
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
            // v2.55 M70-②：过期不再只说「可能过期」，直接报缓存多老（不阻塞展示）
            m_status->setText(tr("当前处于离线模式：缓存索引更新于 %1。"
                                 "仍可「手动 URL…」或「从本地文件安装…」。")
                                  .arg(Infra::formatCacheAge(cache.ageMs())));
            return false;
        }
        // 过期缓存 + 在线：继续往下重下更新
    } else if (offline) {
        // v2.90 M28：离线模式取不到索引挂 MCU-E050
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E050"))
                          + tr("当前处于离线模式：无法获取索引。"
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
        // v2.55 M70-②：重下失败时树上还是过期缓存——把这点说清楚，不让用户误当最新
        // v2.90 M28：索引下载失败挂 MCU-E051
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E051"))
                          + tr("索引下载失败：%1。当前显示的是更新于 %2 的缓存索引，"
                               "仍可「手动 URL…」或「从本地文件安装…」。")
                              .arg(downloadError, Infra::formatCacheAge(cache.ageMs())));
        return false;
    }
    if (!cache.load(&m_entries, &error)) {
        // v2.90 M28：索引解析失败挂 MCU-E053
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E053"))
                          + tr("索引解析失败：%1").arg(error));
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
    connect(m_task, &QThread::finished, this, &PackStoreDialog::onTaskFinished);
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

// ---------------------------------------------------------------- 关闭（D28）

void PackStoreDialog::reject()
{
    if (!m_task) {
        QDialog::reject();
        return;
    }
    // 任务运行中：关闭 = 取消安装。直接 reject 会让对话框析构 → m_task 析构
    // → stopThread 阻塞主线程等 worker，且 finished 收尾永不执行（packsChanged
    // 不发）。改为 requestInterruption 走 D23 的体面取消出口，收尾在
    // onTaskFinished 里完成后（m_closePending）再真正关闭。
    if (QMessageBox::question(this, tr("Pack 商店"),
                              tr("安装仍在进行，取消并关闭？"))
        != QMessageBox::Yes)
        return;
    // question 是模态但有事件循环：确认期间任务可能恰好收尾（finished 是
    // 排队信号，内层循环照样分发），m_task 已被置空——复查后再动手
    if (!m_task) {
        QDialog::reject();
        return;
    }
    m_closePending = true;
    m_status->setText(tr("正在取消安装…"));
    m_task->requestInterruption();   // ≤200ms 轮询粒度，很快走到取消出口
}

void PackStoreDialog::onTaskFinished()
{
    const QString err = m_task->error();
    const bool cancelled = m_task->cancelled();
    const QString warn = m_task->warning();
    const QString dir = m_task->installDir();
    m_task->deleteLater();
    m_task = nullptr;
    setBusy(false);
    const bool closeNow = m_closePending;
    m_closePending = false;

    if (cancelled) {
        // D28：用户主动取消 ≠ 安装失败，不弹「安装失败」框
        m_status->setText(tr("安装已取消。"));
    } else if (!err.isEmpty()) {
        if (!closeNow)
            QMessageBox::warning(this, tr("安装失败"), err);
    } else {
        m_installed = App::InstalledPacks::load(m_packsRoot);
        fillTree();
        // v2.53：无器件描述的驱动/中间件包也能装上，但要带出提示（不静默）
        if (!warn.isEmpty())
            m_status->setText(tr("安装完成：%1（%2）").arg(dir, warn));
        else
            m_status->setText(tr("安装完成：%1。向导立即可选。").arg(dir));
        emit packsChanged();
    }
    // 挂起的关闭在收尾之后执行：取消→关；确认期间恰好装好→也照常登记刷新+关
    if (closeNow)
        QDialog::reject();
}

} // namespace McuPack::Ui
