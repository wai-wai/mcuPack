// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wizard/pack_device_page.h"

#include "pack_parse_task.h"
#include "pack_scan_task.h"
#include "settings_store.h"

#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSplitter>
#include <QTextBrowser>
#include <QThread>
#include <QVBoxLayout>

namespace McuPack::Ui {

PackDevicePage::PackDevicePage(const App::SettingsStore &settings, QWidget *parent)
    : QWizardPage(parent)
{
    setTitle(tr("P2 · Pack 与器件"));
    setSubTitle(tr("选择 pack 与器件；订购型号（如 ZET6）也能搜到对应的 Dname。"));

    m_packCombo = new QComboBox(this);
    m_packCombo->setMinimumWidth(320);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("搜索器件或订购型号（如 F103 / ZET6）"));
    m_search->setClearButtonEnabled(true);

    m_devices = new QListWidget(this);
    m_devices->setMinimumWidth(220);

    m_facts = new QTextBrowser(this);
    m_facts->setOpenExternalLinks(false);
    m_facts->setPlaceholderText(tr("选中器件后显示 Flash/RAM/算法/SVD 等事实"));

    QSplitter *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(m_devices);
    split->addWidget(m_facts);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);

    QHBoxLayout *packRow = new QHBoxLayout;
    packRow->addWidget(new QLabel(tr("Pack："), this));
    packRow->addWidget(m_packCombo, 1);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->addLayout(packRow);
    root->addWidget(m_search);
    root->addWidget(split, 1);
    root->addWidget(m_status);

    connect(m_packCombo, &QComboBox::currentIndexChanged, this, [this] { fillDevices(); });
    connect(m_search, &QLineEdit::textChanged, this, [this] { fillDevices(); });
    connect(m_devices, &QListWidget::currentRowChanged, this, [this] { showFacts(); });

    m_roots = settings.packRoots();
    m_locator.setRoots(m_roots);

    if (m_roots.isEmpty()) {
        m_status->setText(tr("没有 pack 根目录：先到「工具 → 选项 → MCU Pack → 环境与路径」设一个，"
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
    if (m_parseTask) {
        m_parseTask->disconnect(this);
        delete m_parseTask;   // PackParseTask 析构里同样会 wait
        m_parseTask = nullptr;
    }
}

void PackDevicePage::startScan()
{
    m_status->setText(tr("正在扫描 %1 个目录…").arg(m_roots.size()));
    m_packCombo->setEnabled(false);

    m_task = new App::PackScanTask(m_roots, this);
    connect(m_task, &QThread::finished, this, [this] {
        if (!m_task)
            return;
        m_packs = m_task->packs();
        m_task->deleteLater();
        m_task = nullptr;
        fillPacks();
    });
    m_task->start();
}

void PackDevicePage::fillPacks()
{
    m_packCombo->clear();
    int usable = 0;
    for (const Infra::PackEntry &p : m_packs) {
        const QString label = p.isUsable()
            ? QStringLiteral("%1（%2 款）").arg(p.displayName()).arg(p.deviceCount)
            : QStringLiteral("%1 —— 不可用：%2").arg(p.fileName, p.error);
        m_packCombo->addItem(label, p.path);
        if (p.isUsable())
            ++usable;
    }

    m_packCombo->setEnabled(usable > 0);
    if (usable == 0) {
        m_status->setText(tr("扫到 %1 个 .pack，但没有一个能解析出器件。原因见下拉框。").arg(m_packs.size()));
    } else {
        m_status->setText(tr("扫到 %1 个 .pack，其中 %2 个可用。").arg(m_packs.size()).arg(usable));
        // 默认选第一个可用项
        for (int i = 0; i < m_packs.size(); ++i) {
            if (m_packs.at(i).isUsable()) {
                m_packCombo->setCurrentIndex(i);
                break;
            }
        }
    }
    fillDevices();
}

void PackDevicePage::fillDevices()
{
    const QString packPath = m_packCombo->currentData().toString();
    m_devices->clear();
    m_device = nullptr;
    m_index = nullptr;
    emit deviceChanged(nullptr);

    if (packPath.isEmpty()) {
        refreshState();
        return;
    }

    // 缓存命中：UI 线程里只是查表，不碰 zip
    if (m_locator.hasCachedIndex(packPath)) {
        m_index = m_locator.deviceIndex(packPath);
        populateDevices();
        return;
    }

    // 未缓存：读 zip + 解析 pdsc 可能一秒以上（M61 实测走外部解压的包更久），
    // 这一步不能再压在 UI 线程上 —— v2.27 审计第 8 条的第二处
    startIndexLoad(packPath);
}

void PackDevicePage::startIndexLoad(const QString &packPath)
{
    // 用户快速切 pack：旧的先收掉（析构里 wait，不会留下野线程）
    if (m_parseTask) {
        m_parseTask->disconnect(this);
        delete m_parseTask;
        m_parseTask = nullptr;
    }

    m_status->setText(tr("正在解析 %1…").arg(QFileInfo(packPath).fileName()));
    m_devices->setEnabled(false);

    auto *task = new App::PackParseTask(packPath, this);
    m_parseTask = task;
    connect(task, &QThread::finished, this, [this, task, packPath] {
        if (m_parseTask == task)
            m_parseTask = nullptr;
        const App::PackParseResult r = task->result();
        if (!r.error.isEmpty()) {
            task->deleteLater();
            m_devices->setEnabled(true);
            m_status->setText(tr("解析失败：%1").arg(r.error));
            refreshState();
            return;
        }
        // 索引在主线程 prime 进 locator：之后 deviceIndex() 是纯缓存命中，
        // 指针指向本对象缓存，模板页/汇总页持有也安全。
        m_locator.primeIndex(packPath, task->deviceIndex());
        task->deleteLater();
        m_devices->setEnabled(true);

        if (m_packCombo->currentData().toString() != packPath) {
            fillDevices();   // 期间用户换过 pack：这次结果作废，重来
            return;
        }
        m_index = m_locator.deviceIndex(packPath);
        populateDevices();
    });
    task->start();
}

void PackDevicePage::populateDevices()
{
    m_devices->clear();
    m_device = nullptr;
    emit deviceChanged(nullptr);
    if (!m_index) {
        refreshState();
        return;
    }

    const QString filter = m_search->text().trimmed();
    for (const Domain::DeviceDescriptor &d : m_index->devices) {
        if (!filter.isEmpty()) {
            bool hit = d.name.contains(filter, Qt::CaseInsensitive);
            if (!hit) {
                for (const QString &v : d.variants) {
                    if (v.contains(filter, Qt::CaseInsensitive)) {
                        hit = true;
                        break;
                    }
                }
            }
            if (!hit)
                continue;
        }
        QListWidgetItem *item = new QListWidgetItem(d.name, m_devices);
        item->setToolTip(d.variants.isEmpty() ? d.name
                                             : tr("订购型号：%1").arg(d.variants.join(QStringLiteral(", "))));
        item->setData(Qt::UserRole, d.name);
    }

    if (m_devices->count() > 0)
        m_devices->setCurrentRow(0);
    else
        m_status->setText(tr("没有匹配的器件：%1").arg(filter));

    refreshState();
}

void PackDevicePage::showFacts()
{
    QListWidgetItem *item = m_devices->currentItem();
    m_device = nullptr;

    // 索引已在 fillDevices 里 prime 好，这里只查表（不再调 m_locator.deviceIndex）
    if (item && m_index)
        m_device = m_index->find(item->data(Qt::UserRole).toString());

    if (!m_device) {
        m_facts->clear();
        emit deviceChanged(nullptr);
        refreshState();
        return;
    }

    QStringList lines;
    lines << QStringLiteral("<b>%1</b>").arg(m_device->name.toHtmlEscaped());
    if (!m_device->variants.isEmpty())
        lines << tr("订购型号：%1").arg(m_device->variants.join(QStringLiteral(", ")));
    lines << tr("内核：%1").arg(m_device->processorName.isEmpty() ? QStringLiteral("(pack 未写，按 cortex-m3)")
                                                                 : m_device->processorName);
    lines << tr("Flash：%1 KB @ 0x%2").arg(m_device->codeSizeBytes() / 1024)
                 .arg(m_device->codeMemory() ? m_device->codeMemory()->start : 0, 8, 16, QLatin1Char('0'));
    lines << tr("RAM：%1 KB").arg(m_device->dataSizeBytes() / 1024);
    lines << tr("编译宏：%1").arg(m_device->compileDefines.join(QLatin1Char(' ')));
    lines << tr("core 头：%1").arg(m_device->compileHeader);
    lines << tr("SVD：%1").arg(m_device->svdPath.isEmpty() ? tr("(无)") : m_device->svdPath);
    lines << tr("Flash 算法：%1 个").arg(m_device->algorithms.size());
    if (!m_device->svdPath.isEmpty())
        lines << tr("中断数：解析 SVD 后补（P4）");

    m_facts->setHtml(lines.join(QStringLiteral("<br>")));
    emit deviceChanged(m_device);
    refreshState();
}

QString PackDevicePage::packPath() const
{
    return m_packCombo->currentData().toString();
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
