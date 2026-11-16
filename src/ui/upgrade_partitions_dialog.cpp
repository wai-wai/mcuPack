// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "upgrade_partitions_dialog.h"

#include "wizard/partition_page.h"

#include "use_cases/build_upgrade_artifacts.h"
#include "use_cases/scan_devices.h"

#include "rt_table.h"

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

namespace McuPack::Internal {

using Ui::PartitionPage;

namespace {

QString previewText(const QStringList &notes, const App::UpgradeOutcome &outcome)
{
    QStringList lines;
    lines << QStringLiteral("== 变换说明 ==");
    for (const QString &note : notes)
        lines << QStringLiteral("  · ") + note;
    for (const QString &warning : outcome.warnings)
        lines << QStringLiteral("  ⚠ ") + warning;

    const auto section = [&lines, &outcome](Infra::FileOpKind kind, const QString &title) {
        lines << QString();
        lines << title;
        for (const Infra::FileOp &op : outcome.ops) {
            if (op.kind != kind)
                continue;
            lines << (kind == Infra::FileOpKind::Move
                          ? QStringLiteral("  %1 → %2").arg(op.path, op.to)
                          : QStringLiteral("  %1").arg(op.path));
        }
    };
    section(Infra::FileOpKind::Delete,
            QStringLiteral("== 将删除（%1）==").arg(outcome.deletes));
    section(Infra::FileOpKind::Move,
            QStringLiteral("== 将移动，内容一字不改（%1）==").arg(outcome.moves));
    section(Infra::FileOpKind::Write,
            QStringLiteral("== 将写入/重写生成物（%1）==").arg(outcome.writes));
    return lines.join(QLatin1Char('\n'));
}

} // namespace

UpgradePartitionsDialog::UpgradePartitionsDialog(const QString &projectDir, QWidget *parent)
    : QDialog(parent)
    , m_projectDir(projectDir)
{
    setWindowTitle(tr("升级为 Boot + 双 App（McuPack）"));
    resize(700, 680);

    auto *intro = new QLabel(this);
    intro->setWordWrap(true);
    intro->setText(tr(
        "把「单 App 工程」升级成 boot + app_a + app_b 三目标结构：用户代码 src/user/ 会整体搬到 "
        "src/app/（内容一字不改），新建 src/boot/ 跳转样板，删除旧链接脚本，并重写 "
        "CMakeLists.txt / CMakePresets.json / mcupack/mcu_project.json。\n"
        "目标结构为 1 BOOT + 2 App，可勾选「包含参数区」再加 1 个 PARAM（运行期活动镜像表，"
        "OTA 才可用）；类型/名字锁定，分区行可增删（至少留 1 BOOT + 1 App）与调容量基址。"
        "切换参数区会重算默认布局。"
        "落盘前请先核对下方清单，任一校验失败会整体放弃、不留半拉子工程。"));

    m_page = new PartitionPage(this);
    m_paramCheck = new QCheckBox(
        tr("包含参数区 PARAM（运行期活动镜像表 / OTA 可用；切换会重算默认分区）"), this);
    m_paramCheck->setObjectName(QStringLiteral("upgradePartitionsParamCheck"));
    m_paramCheck->setChecked(false);   // 默认与向导「双 App OTA」一致：不带参数区
    connect(m_paramCheck, &QCheckBox::toggled, this, [this](bool) {
        m_page->loadLayout(defaultLayout());
        m_page->setStructureLocked(true);
        refreshPreview();
    });
    m_preview = new QPlainTextEdit(this);
    m_preview->setReadOnly(true);
    m_preview->setObjectName(QStringLiteral("upgradePartitionsPreview"));
    m_preview->setMinimumHeight(190);
    m_state = new QLabel(this);
    m_state->setWordWrap(true);
    m_state->setObjectName(QStringLiteral("upgradePartitionsState"));

    // L4 实测「添加分区后点应用升级没反应」：预览/apply 状态只在构造和手动
    // 「刷新预览」时重算——分区页任何变化（添加/移动/改容量/拖边界/参数勾选）
    // 之后 apply 仍停留在旧状态（初始失败即永久禁用）。refreshState 是分区页
    // 所有变化的汇聚点且每条路径 emit completeChanged，接上它 + 150ms 防抖
    // （拖边界时 relayout 高频触发，避免每次重扫文件系统）。
    m_previewDebounce = new QTimer(this);
    m_previewDebounce->setSingleShot(true);
    m_previewDebounce->setInterval(150);
    connect(m_previewDebounce, &QTimer::timeout, this,
            &UpgradePartitionsDialog::refreshPreview);
    connect(m_page, &QWizardPage::completeChanged, this, [this] {
        if (!m_page->isEnabled())
            return;
        m_previewDebounce->start();
    });

    auto *refreshBtn = new QPushButton(tr("刷新预览"), this);
    refreshBtn->setObjectName(QStringLiteral("upgradePartitionsRefresh"));
    connect(refreshBtn, &QPushButton::clicked, this, &UpgradePartitionsDialog::refreshPreview);
    auto *applyBtn = new QPushButton(tr("应用升级…"), this);
    applyBtn->setObjectName(QStringLiteral("upgradePartitionsApply"));
    connect(applyBtn, &QPushButton::clicked, this, &UpgradePartitionsDialog::apply);
    auto *closeBtn = new QPushButton(tr("关闭"), this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    m_applyBtn = applyBtn;

    // 分区页（表格 min 160 + 图条 + 说明）与预览（min 190）在主窗口较小或
    // 低分屏上会超过对话框高度，直接平铺会把按钮行挤出可视区（L4 实测
    // 「应用升级/关闭」完全不可见）。可变内容整体放进滚动区，按钮行固定底部。
    auto *content = new QWidget(this);
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->addWidget(intro);
    contentLayout->addWidget(m_paramCheck);
    contentLayout->addWidget(m_page, 1);
    contentLayout->addWidget(m_preview, 1);
    contentLayout->addWidget(m_state);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);

    auto *root = new QVBoxLayout(this);
    root->addWidget(scroll, 1);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(refreshBtn);
    btnRow->addWidget(applyBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);

    const auto disable = [this](const QString &msg) {
        m_state->setText(msg);
        m_page->setEnabled(false);
        m_paramCheck->setEnabled(false);
        m_preview->setEnabled(false);
        m_applyBtn->setEnabled(false);
    };

    // ---- 现状：单 App 工程没有 src/partitions.c，不能复用 AdjustPartitionsFacts ----
    const App::UpgradeFacts facts = App::readUpgradeFacts(m_projectDir);
    if (!facts.ok) {
        disable(facts.error);
        return;
    }

    // ---- 器件：Flash 上界、链接脚本、分区页都要它。取一份值拷贝，避免 index 析构后悬空 ----
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(facts.project.devicePackPath);
    const Domain::DeviceDescriptor *found =
        dev.ok ? dev.index.find(facts.project.deviceName) : nullptr;
    if (!found) {
        disable(tr("打不开器件描述（%1 @ %2）：%3。确认 pack 还在原位，或先在环境诊断里刷新。")
                    .arg(facts.project.deviceName, facts.project.devicePack,
                         dev.ok ? tr("器件不在包里") : dev.error));
        return;
    }
    m_device = *found;
    m_page->setDevice(&m_device);
    m_page->setAddRejectPopup(true);

    // ---- 代码区放不下默认布局时直接禁用，不把非法布局灌进分区页 ----
    const Domain::MemoryRegion *code = m_device.codeMemory();
    if (!code || code->size < 48u * 1024u) {
        disable(tr("器件的代码区放不下 16 KB BOOT + 两个 App 分区，无法自动给出目标布局。"));
        return;
    }
    m_page->loadLayout(defaultLayout(), facts.project.ramSizeOverride, facts.project.useRam2);
    // 这里的「结构锁」含义是类型/名字列不可变：隐藏预设、禁用名字与类型列，
    // 增删（v2.67：守卫保底 ≥1 BOOT + 1 App）与几何（容量/起始/拖动）仍可改。
    // 与「调整分区…」的锁是同一套控件行为。
    m_page->setStructureLocked(true);

    refreshPreview();
}

Domain::PartitionLayout UpgradePartitionsDialog::defaultLayout() const
{
    Domain::PartitionLayout target;
    const Domain::MemoryRegion *code = m_device.codeMemory();
    if (!code || code->size < 48u * 1024u)
        return target;   // 构造里已守卫；这里只防御性兜底

    // 等价向导「双 App OTA」预设，但按 KB 对齐（分区页是 KB 粒度）
    const quint32 totalKb = code->size / 1024u;
    const quint32 appAKb = (totalKb - 16u) / 2u;
    const quint32 appBKb = totalKb - 16u - appAKb;   // 余数归后半个 App
    target.activeImage = QStringLiteral("BOOT");      // 多 target 固定从 BOOT 启动
    target.partitions = {
        Domain::MemoryPartition{QStringLiteral("BOOT"), Domain::PartitionKind::Boot,
                                code->start, 16u * 1024u},
        Domain::MemoryPartition{QStringLiteral("OTA_A"), Domain::PartitionKind::App,
                                code->start + 16u * 1024u, appAKb * 1024u},
        Domain::MemoryPartition{QStringLiteral("OTA_B"), Domain::PartitionKind::App,
                                code->start + (16u + appAKb) * 1024u, appBKb * 1024u},
    };

    // 参数区从最后一个 App 的尾部切出，大小 = 运行期表双槽（与 domain/rt_table
    // 的 rtSlotSize 同源：F1 高密度 2KB/槽，其余 1KB/槽），天然 512 对齐。
    if (m_paramCheck && m_paramCheck->isChecked()) {
        const quint32 paramBytes = 2u * Domain::rtSlotSize(m_device.name);
        const quint32 appBBytes = appBKb * 1024u;
        if (appBBytes > paramBytes) {
            target.partitions[2].size = appBBytes - paramBytes;
            target.partitions.append(
                Domain::MemoryPartition{QStringLiteral("PARAM"),
                                        Domain::PartitionKind::Param,
                                        code->start + code->size - paramBytes, paramBytes});
        }
    }
    return target;
}

bool UpgradePartitionsDialog::prepare(const Domain::PartitionLayout &layout)
{
    const auto artifacts =
        App::buildUpgradeArtifacts(m_projectDir, m_device, layout.partitions);
    if (!artifacts.ok) {
        m_state->setText(artifacts.error);
        m_preview->clear();
        m_applyBtn->setEnabled(false);
        return false;
    }
    const App::UpgradeOutcome outcome =
        App::planProjectUpgrade(m_projectDir, m_device, layout.partitions, artifacts.artifacts);
    if (!outcome.ok) {
        m_state->setText(outcome.error);
        m_preview->clear();
        m_applyBtn->setEnabled(false);
        return false;
    }

    m_artifacts = artifacts.artifacts;
    m_outcome = outcome;
    m_preview->setPlainText(previewText(artifacts.notes, outcome));
    m_state->setText(tr("预览已生成：删除 %1 / 移动 %2 / 写入 %3 个文件。"
                        "启动镜像 = %4；请逐项核对后再点「应用升级」。")
                         .arg(outcome.deletes).arg(outcome.moves).arg(outcome.writes)
                         .arg(outcome.activeImage));
    m_applyBtn->setEnabled(true);
    return true;
}

void UpgradePartitionsDialog::refreshPreview()
{
    prepare(m_page->partitionLayout());
}

void UpgradePartitionsDialog::apply()
{
    const Domain::PartitionLayout layout = m_page->partitionLayout();
    if (!prepare(layout))   // 应用前按当前几何重算一次，不用可能过期的旧预览
        return;

    const QString text = tr(
        "将删除 %1 个文件、移动 %2 个用户文件、写入 %3 个生成物（清单见预览）。\n\n"
        "· 用户代码 src/user/ → src/app/ 只搬不改；src/app/ 或 src/boot/ 已有文件时整体拒绝。\n"
        "· CMakeLists.txt / CMakePresets.json / mcupack/mcu_project.json 会被重写。\n"
        "· 分区几何是编译期事实：升级后必须重新构建并全烧 boot + app_a + app_b "
        "三个镜像，flash 里的旧单 App 镜像不会自动搬家。\n\n确定继续吗？")
                             .arg(m_outcome.deletes).arg(m_outcome.moves).arg(m_outcome.writes);
    if (QMessageBox::question(this, tr("确认结构升级"), text,
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes)
        return;

    QString error;
    if (!App::applyProjectUpgrade(m_projectDir, m_device, layout.partitions, m_artifacts,
                                  &error)) {
        QMessageBox::critical(this, tr("结构升级"), error);
        return;
    }
    QMessageBox::information(
        this, tr("结构升级"),
        tr("已完成：删除 %1 / 移动 %2 / 写入 %3 个文件，用户代码内容未改动。\n\n"
           "接下来请重新构建工程（boot / app_a / app_b 三个目标）并全部重烧；"
           "flash 里的旧镜像不会自动搬家。")
            .arg(m_outcome.deletes).arg(m_outcome.moves).arg(m_outcome.writes));
    accept();
}

} // namespace McuPack::Internal
