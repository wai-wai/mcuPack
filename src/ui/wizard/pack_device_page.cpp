// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "wizard/pack_device_page.h"

#include "chip_catalog_task.h"
#include "core_profile.h"
#include "error_codes.h"
#include "pack_scan_task.h"
#include "pack_store_dialog.h"
#include "settings_store.h"
#include "use_cases/check_pack_updates.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSplitter>
#include <QTextBrowser>
#include <QThread>
#include <QVBoxLayout>

namespace McuPack::Ui {

PackDevicePage::PackDevicePage(App::SettingsStore &settings, QWidget *parent)
    : QWizardPage(parent)
    , m_settings(settings)
{
    setTitle(tr("P2 · 芯片与器件"));
    setSubTitle(tr("按厂家·系列选芯片，或直接搜索器件名/订购型号；非芯片包自动过滤。"));

    m_seriesCombo = new QComboBox(this);
    m_seriesCombo->setMinimumWidth(320);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("搜索器件或订购型号（当前系列内过滤；输入厂家名如 apm32 可跨系列搜索）"));
    m_search->setClearButtonEnabled(true);

    m_devices = new QListWidget(this);
    m_devices->setMinimumWidth(220);

    m_facts = new QTextBrowser(this);
    m_facts->setOpenExternalLinks(false);
    m_facts->setPlaceholderText(tr("选中器件后显示 Flash/RAM/算法/SVD 等事实"));

    // v2.168（M39，§6.6.27）：多来源手选下拉——同名器件被多个 pack 描述时
    // 显示全部来源（聚合默认在前），切换即换事实卡与后续生成用的 pack。
    m_sourceCombo = new QComboBox(this);
    m_sourceCombo->setVisible(false);

    QSplitter *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(m_devices);
    split->addWidget(m_facts);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);

    QHBoxLayout *seriesRow = new QHBoxLayout;
    seriesRow->addWidget(new QLabel(tr("芯片系列："), this));
    seriesRow->addWidget(m_seriesCombo, 1);
    m_storeBtn = new QPushButton(tr("在线下载…"), this);
    m_storeBtn->setToolTip(tr("打开 Pack 商店：从 Keil 官方索引下载安装 pack，装完自动重扫"));
    seriesRow->addWidget(m_storeBtn);

    QHBoxLayout *sourceRow = new QHBoxLayout;
    sourceRow->addWidget(new QLabel(tr("来源："), this));
    sourceRow->addWidget(m_sourceCombo, 1);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(seriesRow);
    root->addWidget(m_search);
    root->addWidget(split, 1);
    root->addLayout(sourceRow);
    root->addWidget(m_status);

    connect(m_seriesCombo, &QComboBox::currentIndexChanged, this, [this] { fillDevices(); });
    connect(m_search, &QLineEdit::textChanged, this, [this] { fillDevices(); });
    connect(m_devices, &QListWidget::currentRowChanged, this, [this] { showFacts(); });
    connect(m_sourceCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!m_winner || idx < 0 || idx == m_sourceIdx)
            return;
        m_sourceIdx = idx;
        m_entry = idx == 0 ? m_winner : &m_winner->alternatives[idx - 1];
        m_device = &m_entry->device;
        renderFacts();
    });
    // v2.51 M69-①：商店装完 pack → 重扫本页（pack 根目录多了新版本目录）
    connect(m_storeBtn, &QPushButton::clicked, this, [this] {
        PackStoreDialog dialog(m_settings, this);
        connect(&dialog, &PackStoreDialog::packsChanged, this, [this] { startScan(); });
        dialog.exec();
    });

    // v2.180：扫描目录与 Pack 商店安装目录必须同一口径。商店用
    // App::resolvePacksRoot（packRoots → <toolsRoot>/packs → ~/.mcupack/packs，
    // 并 mkpath 保证存在）；这里原来只看原始 packRoots()——全新目标机推导为空
    // 时直接挂 MCU-E011 死路，商店装完（或手动导入成功）本页也永远扫不到，
    // 表现为「下载/导入后还是看不到芯片」。空时回落 resolvePacksRoot 同源目录。
    m_roots = settings.env().packRoots();
    if (m_roots.isEmpty())
        m_roots << App::resolvePacksRoot(settings);

    if (m_roots.isEmpty()) {
        // v2.89 M28：UI 一行式挂 MCU-E011（tr 字面量不动，i18n .ts 不受影响）
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E011"))
                          + tr("没有 pack 根目录：先到「工具 → 选项 → MCU Pack → 环境与路径」设一个，"
                               "或设环境变量 MCUPACK_TOOLS_ROOT。"));
    } else {
        startScan();
    }
    refreshState();
}

PackDevicePage::~PackDevicePage()
{
    // 页面销毁时扫描可能还在跑：先断开再接住线程，避免 "QThread destroyed while running"
    if (m_task) {
        m_task->disconnect(this);
        delete m_task;   // PackScanTask 析构里会 wait
        m_task = nullptr;
    }
    if (m_catalogTask) {
        m_catalogTask->disconnect(this);
        delete m_catalogTask;   // ChipCatalogTask 析构里同样会 wait
        m_catalogTask = nullptr;
    }
}

void PackDevicePage::startScan()
{
    // R8：商店装完 pack 触发的重扫可能与首次扫描重叠（上轮 m_task 还没
    // finished 就再 new 一个会把指针覆盖、旧线程失控）。扫完再开商店即可。
    if (m_task || m_catalogTask)
        return;
    m_storeBtn->setEnabled(false);
    m_status->setText(tr("正在扫描 %1 个目录…").arg(m_roots.size()));
    m_seriesCombo->setEnabled(false);

    m_task = new App::PackScanTask(m_roots, this);
    connect(m_task, &QThread::finished, this, [this] {
        if (!m_task)
            return;
        m_packs = m_task->packs();
        m_task->deleteLater();
        m_task = nullptr;

        QStringList chipPackPaths;
        for (const Infra::PackEntry &p : m_packs) {
            if (p.isUsable())
                chipPackPaths << p.path;
        }
        if (chipPackPaths.isEmpty()) {
            // v2.89 M28：pack 全解析失败挂 MCU-E003
            m_status->setText(Domain::errorTag(QStringLiteral("MCU-E003"))
                              + tr("扫到 %1 个 .pack，但没有一个能解析出器件。").arg(m_packs.size()));
            m_storeBtn->setEnabled(true);
            refreshState();
            return;
        }
        startCatalog(chipPackPaths);
    });
    m_task->start();
}

void PackDevicePage::startCatalog(const QStringList &packPaths)
{
    m_status->setText(tr("正在解析 %1 个芯片包…").arg(packPaths.size()));

    m_catalogTask = new App::ChipCatalogTask(packPaths, this);
    connect(m_catalogTask, &QThread::finished, this, [this] {
        if (!m_catalogTask)
            return;
        m_catalog = m_catalogTask->catalog();
        const QVector<QPair<QString, QString>> errors = m_catalogTask->parseErrors();
        m_catalogTask->deleteLater();
        m_catalogTask = nullptr;
        fillSeries();

        QStringList notes;
        if (!m_catalog.filteredPacks.isEmpty())
            notes << tr("已过滤非芯片包：%1").arg(m_catalog.filteredPacks.join(tr("、")));
        if (!errors.isEmpty())
            notes << tr("%1 个包解析失败").arg(errors.size());
        m_status->setText(tr("扫到 %1 个芯片包，聚合为 %2 系列 / %3 款器件。%4")
                              .arg(m_catalog.chipPackCount)
                              .arg(m_catalog.series.size())
                              .arg(m_catalog.deviceCount())
                              .arg(notes.isEmpty() ? QString() : notes.join(tr("；"))));
        m_storeBtn->setEnabled(true);
    });
    m_catalogTask->start();
}

void PackDevicePage::fillSeries()
{
    m_seriesCombo->blockSignals(true);
    m_seriesCombo->clear();
    for (const App::ChipSeries &s : m_catalog.series)
        m_seriesCombo->addItem(Tr::tr("%1（%2 款）").arg(s.label).arg(s.entries.size()));
    m_seriesCombo->blockSignals(false);
    m_seriesCombo->setEnabled(!m_catalog.series.isEmpty());

    if (m_catalog.series.isEmpty()) {
        // v2.89 M28：目录空（pack 解析不出器件/被过滤）挂 MCU-E003
        m_status->setText(Domain::errorTag(QStringLiteral("MCU-E003"))
                          + tr("没有可用的芯片包：见上方过滤/失败说明。"));
        refreshState();
        return;
    }
    fillDevices();
}

void PackDevicePage::fillDevices()
{
    m_devices->clear();
    m_device = nullptr;
    m_entry = nullptr;
    emit deviceChanged(nullptr);

    if (m_catalog.series.isEmpty()) {
        refreshState();
        return;
    }

    // 搜索口径（用户两轮反馈）：先在当前选中的系列内过滤（选完厂家搜 407
    // 不混入 GD32F407）；当前系列一条都没有时回落为全局搜索——输入厂家/
    // 系列名（apm32、stm32、GigaDevice）要能搜到别家。全局判定：器件名/
    // 订购型号命中，或整个系列名命中（命中则出全系）
    const QString filter = m_search->text().trimmed();
    const int seriesIdx = m_seriesCombo->currentIndex();

    if (seriesIdx < 0 || seriesIdx >= m_catalog.series.size()) {
        refreshState();
        return;
    }

    auto addDevice = [this](int si, int ei, const Domain::DeviceDescriptor &d) {
        // v2.168（M39）：同名器件被多个 pack 描述时列表可见——名字加来源数
        // 后缀，tooltip 列出全部来源；单来源器件显示逐字节不变。
        const App::ChipEntry &entry = m_catalog.series.at(si).entries.at(ei);
        const int sources = 1 + entry.alternatives.size();
        QListWidgetItem *item = new QListWidgetItem(
            sources > 1 ? tr("%1（%2 来源）").arg(d.name).arg(sources) : d.name, m_devices);
        QString tip = d.variants.isEmpty()
                          ? d.name
                          : tr("订购型号：%1").arg(d.variants.join(QStringLiteral(", ")));
        if (sources > 1)
            tip += QLatin1Char('\n') + tr("多来源（事实卡可手选）：%1")
                       .arg(App::chipSourceLabels(entry).join(tr("；")));
        item->setToolTip(tip);
        item->setData(Qt::UserRole, si);
        item->setData(Qt::UserRole + 1, ei);
    };
    auto deviceMatch = [&filter](const Domain::DeviceDescriptor &d) {
        if (d.name.contains(filter, Qt::CaseInsensitive))
            return true;
        for (const QString &v : d.variants) {
            if (v.contains(filter, Qt::CaseInsensitive))
                return true;
        }
        return false;
    };

    const QVector<App::ChipEntry> &entries = m_catalog.series.at(seriesIdx).entries;
    for (int ei = 0; ei < entries.size(); ++ei) {
        const Domain::DeviceDescriptor &d = entries.at(ei).device;
        if (filter.isEmpty() || deviceMatch(d))
            addDevice(seriesIdx, ei, d);
    }

    if (!filter.isEmpty() && m_devices->count() == 0) {
        for (int si = 0; si < m_catalog.series.size(); ++si) {
            if (si == seriesIdx)
                continue;
            const App::ChipSeries &s = m_catalog.series.at(si);
            const bool seriesHit = s.label.contains(filter, Qt::CaseInsensitive);
            for (int ei = 0; ei < s.entries.size(); ++ei) {
                const Domain::DeviceDescriptor &d = s.entries.at(ei).device;
                if (seriesHit || deviceMatch(d))
                    addDevice(si, ei, d);
            }
        }
        if (m_devices->count() > 0)
            m_status->setText(tr("当前系列无匹配，已跨系列搜索（可输入厂家名如 stm32 / apm32）"));
    }

    if (m_devices->count() > 0)
        m_devices->setCurrentRow(0);
    else if (!filter.isEmpty())
        m_status->setText(tr("没有匹配的器件：%1").arg(filter));

    refreshState();
}

void PackDevicePage::showFacts()
{
    QListWidgetItem *item = m_devices->currentItem();
    m_device = nullptr;
    m_entry = nullptr;
    m_winner = nullptr;
    m_sourceIdx = 0;

    if (item) {
        const int si = item->data(Qt::UserRole).toInt();
        const int ei = item->data(Qt::UserRole + 1).toInt();
        if (si >= 0 && si < m_catalog.series.size()
            && ei >= 0 && ei < m_catalog.series.at(si).entries.size()) {
            m_winner = &m_catalog.series[si].entries[ei];
            m_entry = m_winner;
            m_device = &m_winner->device;
        }
    }
    renderFacts();
}

// v2.168（M39，§6.6.27）：事实卡渲染。多来源时来源下拉可见（聚合默认在前），
// 手选切换后 m_entry 指向 alternatives 中的完整条目，全字段与 packPath() 跟随。
void PackDevicePage::renderFacts()
{
    if (!m_device || !m_entry || !m_winner) {
        m_facts->clear();
        m_sourceCombo->setVisible(false);
        emit deviceChanged(nullptr);
        refreshState();
        return;
    }

    const QStringList sources = App::chipSourceLabels(*m_winner);
    m_sourceCombo->blockSignals(true);
    m_sourceCombo->clear();
    m_sourceCombo->addItems(sources);
    m_sourceCombo->setCurrentIndex(m_sourceIdx);
    m_sourceCombo->blockSignals(false);
    m_sourceCombo->setVisible(sources.size() > 1);

    QStringList lines;
    lines << QStringLiteral("<b>%1</b>").arg(m_device->name.toHtmlEscaped());
    if (!m_device->variants.isEmpty())
        lines << tr("订购型号：%1").arg(m_device->variants.join(QStringLiteral(", ")));
    lines << tr("来源：%1 %2").arg(m_entry->packName, m_entry->packVersion);
    // pack 常不写 Pname（F4 DFP 的 compile 标签只有 define）；显示口径与生成
    // 一致：能匹配系列档案就报档案的 -mcpu，别让用户以为会生成 cortex-m3
    QString coreText = m_device->processorName;
    if (coreText.isEmpty()) {
        if (const Domain::ICoreProfile *profile = Domain::CoreProfileCatalog::forDevice(*m_device))
            coreText = tr("%1（按系列档案 %2）").arg(profile->processor().cpu, profile->id());
        else
            coreText = tr("(pack 未写，默认 cortex-m3)");
    }
    lines << tr("内核：%1").arg(coreText);
    lines << tr("Flash：%1 KB @ 0x%2").arg(m_device->codeSizeBytes() / 1024)
                 .arg(m_device->codeMemory() ? m_device->codeMemory()->start : 0, 8, 16, QLatin1Char('0'));
    lines << tr("RAM：%1 KB").arg(m_device->dataSizeBytes() / 1024);
    lines << tr("编译宏：%1").arg(m_device->compileDefines.join(QLatin1Char(' ')));
    lines << tr("core 头：%1").arg(m_device->compileHeader);
    lines << tr("SVD：%1").arg(m_device->svdPath.isEmpty() ? tr("(无)") : m_device->svdPath);
    lines << tr("Flash 算法：%1 个").arg(m_device->algorithms.size());

    m_facts->setHtml(lines.join(QStringLiteral("<br>")));
    emit deviceChanged(m_device);
    refreshState();
}

QString PackDevicePage::packPath() const
{
    return m_entry ? m_entry->packPath : QString();
}

void PackDevicePage::refreshState()
{
    // 器件选中与否决定 Next 能不能点；文本由各流程自己写
    emit completeChanged();
}

QString PackDevicePage::deviceName() const
{
    return m_device ? m_device->name : QString();
}

bool PackDevicePage::isComplete() const
{
    return m_device != nullptr && m_device->isValid() && !packPath().isEmpty();
}

} // namespace McuPack::Ui
