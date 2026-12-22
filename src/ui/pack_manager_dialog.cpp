// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack_manager_dialog.h"

#include "installed_packs.h"
#include "pack/pack_locator.h"
#include "settings_store.h"
#include "use_cases/check_pack_updates.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QBrush>
#include <QPushButton>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace McuPack::Ui {

namespace {

// 与 PackLocator::scanExtractedLayout 的过滤同源：禁用标记文件名唯一事实源。
// 改名必须两处同步（这里 + pack_locator.cpp），test_packstore 有回归钉。
constexpr auto kDisabledMarker = ".mcupack-disabled";

struct VersionRow
{
    QString vendor;
    QString pack;
    QString version;
    QString path;        // 版本目录绝对路径
    bool disabled = false;
    bool registered = false;   // installed.json 是否有这条记录
    int deviceCount = -1;      // 解析失败 = -1（显示 "?）
    QString error;
};

// 磁盘事实枚举：三级布局 <root>/<vendor>/<pack>/<version>/。不走 PackLocator
// 的全量扫描（那里会跳过禁用目录），这里禁用的也要列出来。
QVector<VersionRow> enumerateVersions(const QString &packsRoot,
                                      const QVector<App::InstalledPackRecord> &records,
                                      Infra::PackLocator &locator)
{
    QVector<VersionRow> rows;
    const QDir rootDir(packsRoot);
    if (!rootDir.exists())
        return rows;
    for (const QString &vendor : rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir vendorDir(rootDir.filePath(vendor));
        if (vendor == QStringLiteral("store") || vendor == QStringLiteral("cache"))
            continue;   // 登记簿/下载缓存不是包
        for (const QString &pack : vendorDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QDir packDir(vendorDir.filePath(pack));
            for (const QString &version : packDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                VersionRow row;
                row.vendor = vendor;
                row.pack = pack;
                row.version = version;
                row.path = QFileInfo(packDir.filePath(version)).absoluteFilePath();
                row.disabled = QFile::exists(QDir(row.path).filePath(kDisabledMarker));
                row.registered = App::InstalledPacks::isInstalled(records, vendor, pack, version);
                // deviceIndex 直查任意路径（不受扫描过滤影响）；失败给可读错误
                if (const auto *index = locator.deviceIndex(row.path)) {
                    row.deviceCount = index->count();
                } else {
                    row.error = locator.lastError();
                }
                rows << row;
            }
        }
    }
    std::sort(rows.begin(), rows.end(), [](const VersionRow &a, const VersionRow &b) {
        if (a.vendor != b.vendor)
            return a.vendor < b.vendor;
        if (a.pack != b.pack)
            return a.pack < b.pack;
        return a.version < b.version;
    });
    return rows;
}

} // namespace

PackManagerDialog::PackManagerDialog(App::SettingsStore &settings, QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
    , m_packsRoot(App::resolvePacksRoot(settings))
{
    setWindowTitle(tr("Pack 管理器"));
    resize(780, 480);

    m_rootLabel = new QLabel(tr("包根目录：%1").arg(m_packsRoot));
    m_rootLabel->setWordWrap(true);

    m_table = new QTableWidget(0, 5);
    m_table->setHorizontalHeaderLabels({ tr("厂商"), tr("包"), tr("版本"),
                                         tr("器件数"), tr("状态") });
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->verticalHeader()->setVisible(false);

    m_toggleBtn = new QPushButton(tr("禁用"));
    m_toggleBtn->setObjectName(QStringLiteral("packManagerToggle"));
    m_removeBtn = new QPushButton(tr("删除此版本…"));
    m_removeBtn->setObjectName(QStringLiteral("packManagerRemove"));
    m_openBtn = new QPushButton(tr("打开目录"));
    m_openBtn->setObjectName(QStringLiteral("packManagerOpen"));
    m_refreshBtn = new QPushButton(tr("刷新"));
    m_hint = new QLabel;
    m_hint->setWordWrap(true);

    auto *btns = new QHBoxLayout;
    btns->addWidget(m_toggleBtn);
    btns->addWidget(m_removeBtn);
    btns->addWidget(m_openBtn);
    btns->addWidget(m_refreshBtn);
    btns->addStretch();

    auto *lay = new QVBoxLayout(this);
    lay->addWidget(m_rootLabel);
    lay->addWidget(m_table);
    lay->addLayout(btns);
    lay->addWidget(m_hint);

    connect(m_toggleBtn, &QPushButton::clicked, this, &PackManagerDialog::toggleDisabled);
    connect(m_removeBtn, &QPushButton::clicked, this, &PackManagerDialog::removeVersion);
    connect(m_openBtn, &QPushButton::clicked, this, &PackManagerDialog::openPackDir);
    connect(m_refreshBtn, &QPushButton::clicked, this, &PackManagerDialog::refreshTable);
    connect(m_table, &QTableWidget::itemSelectionChanged, this,
            &PackManagerDialog::syncActionButtons);

    refreshTable();
}

void PackManagerDialog::refreshTable()
{
    // 刷新（禁用/删除后）按路径恢复选中：重建 cell item 会清掉选中态，
    // 不恢复的话用户点一次「禁用」后三个按钮立刻全灰，得重新点行才能继续。
    const QString selectedBefore = selectedPackDir();

    // 登记簿读 + 磁盘枚举 + 解析计数一并与登记簿对账（孤儿记录在状态列点名）
    QString regError;
    const auto records = App::InstalledPacks::load(m_packsRoot, &regError);
    Infra::PackLocator locator;
    locator.setRoots({ m_packsRoot });   // 只为复用 deviceIndex 的按需解析与缓存
    const auto rows = enumerateVersions(m_packsRoot, records, locator);

    m_table->setRowCount(int(rows.size()));
    for (int i = 0; i < int(rows.size()); ++i) {
        const VersionRow &r = rows.at(i);
        QStringList status;
        status << (r.disabled ? tr("已禁用") : tr("已启用"));
        if (!r.registered)
            status << tr("登记簿无记录（手动拷入？）");
        if (r.deviceCount < 0)
            status << (r.error.isEmpty() ? tr("解析失败") : r.error);
        if (!regError.isEmpty())
            status << tr("登记簿读取失败：%1").arg(regError);

        auto *vendorItem = new QTableWidgetItem(r.vendor);
        vendorItem->setData(Qt::UserRole, r.path);   // 全列都带路径，选中任一格都可用
        m_table->setItem(i, 0, vendorItem);
        m_table->setItem(i, 1, new QTableWidgetItem(r.pack));
        m_table->setItem(i, 2, new QTableWidgetItem(r.version));
        m_table->setItem(i, 3, new QTableWidgetItem(
            r.deviceCount >= 0 ? QString::number(r.deviceCount) : QStringLiteral("?")));
        auto *statusItem = new QTableWidgetItem(status.join(tr("；")));
        statusItem->setForeground(r.disabled ? QBrush(Qt::gray) : QBrush());
        m_table->setItem(i, 4, statusItem);
    }

    if (rows.isEmpty()) {
        m_hint->setText(tr("这个包根目录下还没有已安装的 pack——到「工具 → Pack 商店」下载，"
                           "或手动导入 .pack 文件。"));
    } else {
        const int disabledCount = int(std::count_if(rows.cbegin(), rows.cend(),
            [](const VersionRow &r) { return r.disabled; }));
        m_hint->setText(tr("共 %1 个版本，其中 %2 个已禁用。禁用的 pack 不会出现在向导的"
                           "芯片列表里，文件保留在磁盘上，随时可再启用。")
                            .arg(rows.size()).arg(disabledCount));
    }
    // 按路径恢复选中（版本可能被删，找不到就保持无选中）
    if (!selectedBefore.isEmpty()) {
        for (int i = 0; i < m_table->rowCount(); ++i) {
            const QTableWidgetItem *item = m_table->item(i, 0);
            if (item && item->data(Qt::UserRole).toString() == selectedBefore) {
                m_table->selectRow(i);
                break;
            }
        }
    }
    syncActionButtons();
}

void PackManagerDialog::syncActionButtons()
{
    // 选中版本才允许操作；刷新表格后按当前选中态恢复（F1：原来此处只禁用不启用，
    // 三个按钮永久不可点）。切换选中时也同步「禁用/启用」文案。
    const QString dir = selectedPackDir();
    const bool hasSelection = !dir.isEmpty();
    m_toggleBtn->setEnabled(hasSelection);
    m_removeBtn->setEnabled(hasSelection);
    m_openBtn->setEnabled(hasSelection);
    if (!hasSelection)
        return;
    const bool disabled = QFile::exists(QDir(dir).filePath(kDisabledMarker));
    m_toggleBtn->setText(disabled ? tr("启用") : tr("禁用"));
}

QString PackManagerDialog::selectedPackDir() const
{
    const auto sel = m_table->selectedItems();
    if (sel.isEmpty())
        return {};
    return sel.first()->data(Qt::UserRole).toString();
}

void PackManagerDialog::toggleDisabled()
{
    const QString dir = selectedPackDir();
    if (dir.isEmpty())
        return;
    const QString marker = QDir(dir).filePath(kDisabledMarker);
    if (QFile::exists(marker)) {
        if (!QFile::remove(marker)) {
            QMessageBox::warning(this, windowTitle(),
                                 tr("移除禁用标记失败：%1").arg(marker));
            return;
        }
    } else {
        QFile f(marker);
        if (!f.open(QIODevice::WriteOnly)) {
            QMessageBox::warning(this, windowTitle(), tr("写禁用标记失败：%1").arg(marker));
            return;
        }
    }
    refreshTable();
}

void PackManagerDialog::removeVersion()
{
    const QString dir = selectedPackDir();
    if (dir.isEmpty())
        return;
    if (QMessageBox::question(
            this, windowTitle(),
            tr("确定删除 %1 ？\n\n磁盘上的整个版本目录（含全部器件描述）会被删除；"
               "installed.json 里的登记一并移除。要保留只是暂时不用，请用「禁用」。")
                .arg(QDir::toNativeSeparators(dir)),
            QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes)
        return;

    if (!QDir(dir).removeRecursively()) {
        QMessageBox::warning(this, windowTitle(),
                             tr("目录删除失败（可能有文件被占用）：%1").arg(dir));
        return;
    }
    // 登记簿同步去记录（物理目录是事实本体，登记簿只是账面——留着就是孤儿）。
    // 目录结构 <root>/<vendor>/<pack>/<version> 与登记键一一对应。
    QFileInfo fi(dir);
    const QDir packDir = fi.dir();   // <root>/<vendor>/<pack>
    const QString pack = packDir.dirName();
    QDir vendorDir = packDir;
    const QString vendor = vendorDir.cdUp() ? vendorDir.dirName() : QString();
    const QString version = fi.fileName();
    QString err;
    auto records = App::InstalledPacks::load(m_packsRoot, &err);
    records.erase(std::remove_if(records.begin(), records.end(),
                                 [&](const App::InstalledPackRecord &rec) {
                                     return rec.vendor == vendor && rec.pack == pack
                                            && rec.version == version;
                                 }),
                  records.end());
    if (!App::InstalledPacks::save(m_packsRoot, records, &err) && !err.isEmpty())
        QMessageBox::warning(this, windowTitle(), tr("登记簿更新失败：%1").arg(err));
    refreshTable();
}

void PackManagerDialog::openPackDir()
{
    const QString dir = selectedPackDir();
    if (!dir.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

} // namespace McuPack::Ui
