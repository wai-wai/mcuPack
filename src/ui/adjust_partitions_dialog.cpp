// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "adjust_partitions_dialog.h"

#include "wizard/partition_page.h"

#include "devicedescriptor.h"
#include "partitions.h"
#include "use_cases/scan_devices.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace McuPack::Internal {

using App::AdjustPartitionsFacts;
using App::OtaPartition;
using Ui::PartitionPage;

AdjustPartitionsDialog::AdjustPartitionsDialog(const QString &projectDir, QWidget *parent)
    : QDialog(parent)
    , m_projectDir(projectDir)
{
    setWindowTitle(tr("调整分区（McuPack）"));
    resize(560, 520);

    auto *intro = new QLabel(this);
    intro->setWordWrap(true);

    m_page = new PartitionPage(this);
    m_state = new QLabel(this);
    m_state->setWordWrap(true);
    m_state->setObjectName(QStringLiteral("adjustPartitionsState"));

    auto *applyBtn = new QPushButton(tr("应用新布局"), this);
    applyBtn->setObjectName(QStringLiteral("adjustPartitionsApply"));
    connect(applyBtn, &QPushButton::clicked, this, &AdjustPartitionsDialog::apply);
    auto *closeBtn = new QPushButton(tr("关闭"), this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    m_applyBtn = applyBtn;

    auto *root = new QVBoxLayout(this);
    root->addWidget(intro);
    root->addWidget(m_page, 1);
    root->addWidget(m_state);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(applyBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);

    // ---- 读工程现状 ----
    m_facts = App::readAdjustPartitionsFacts(m_projectDir);
    if (!m_facts.ok) {
        intro->setText(tr("无法打开工程："));
        m_state->setText(m_facts.error);
        m_page->setEnabled(false);
        applyBtn->setEnabled(false);
        return;
    }

    const QString shape = m_facts.multiTarget
        ? tr("多 target 工程（boot/app_a/app_b，重写 5 个生成物：ld/boot.ld、ld/app_a.ld、ld/app_b.ld、src/partitions.h、src/partitions.c）")
        : tr("单 target 工程（重写 3 个生成物：%1、src/partitions.h、src/partitions.c）")
              .arg(m_facts.project.ldScript);
    intro->setText(tr("调整分区几何（容量/拖动），或在剩余空间新增参数区；boot/app 的数量与"
                      "类型保持不变——换结构请重新生成工程。\n"
                      "用户代码（src/boot、src/app、src/user）不会被碰。本次重写：%1").arg(shape));

    // ---- 器件：flash 上界校验与 ld 重建要用 ----
    const App::DeviceIndexOutcome dev =
        App::loadDeviceIndex(m_facts.project.devicePackPath);
    const Domain::DeviceDescriptor *device =
        dev.ok ? dev.index.find(m_facts.project.deviceName) : nullptr;
    if (!device) {
        m_state->setText(tr("打不开器件描述（%1 @ %2）：%3。ld 重建需要它——确认 pack 还在原位，"
                            "或先在环境诊断里刷新。")
                             .arg(m_facts.project.deviceName, m_facts.project.devicePack,
                                  dev.ok ? Tr::tr("器件不在包里") : dev.error));
        m_page->setEnabled(false);
        applyBtn->setEnabled(false);
        return;
    }

    // ---- 回填现状：器件 → 布局（含 RAM 存档）→ 结构锁死 ----
    m_page->setDevice(device);
    m_page->setAddRejectPopup(true);
    Domain::PartitionLayout current;
    current.activeImage = m_facts.activeImage;
    for (const OtaPartition &p : std::as_const(m_facts.partitions)) {
        Domain::MemoryPartition mp;
        mp.name = p.name;
        mp.kind = p.kind == App::OtaPartitionKindBoot ? Domain::PartitionKind::Boot
                  : p.kind == App::OtaPartitionKindParam ? Domain::PartitionKind::Param
                                                         : Domain::PartitionKind::App;
        mp.start = p.start;
        mp.size = p.size;
        current.partitions.append(mp);
    }
    m_page->loadLayout(current, m_facts.project.ramSizeOverride, m_facts.project.useRam2);
    m_page->setStructureLocked(true);
    // v2.66 定盘：添加分区三类型（BOOT≤2/App≤2/PARAM 不限）+ 行上移/下移——
    // 位置与数量在允许结构内可调
    m_state->setText(tr("当前布局已载入（启动镜像 = %1）。改容量、拖边界、上移/下移调位置，"
                        "「添加分区」可加 boot/app/param（boot≤2、app≤2），"
                        "「删除选中行」删分区（至少留 1 boot + 1 app，删参数区会同步摘掉"
                        "运行期表源），点「应用新布局」写回生成物。")
                         .arg(m_facts.activeImage.isEmpty() ? tr("(未记录)") : m_facts.activeImage));
}

void AdjustPartitionsDialog::apply()
{
    Domain::PartitionLayout layout = m_page->partitionLayout();

    QVector<OtaPartition> newPartitions;
    for (const auto &p : std::as_const(layout.partitions)) {
        OtaPartition op;
        op.name = p.name;
        op.kind = p.kind == Domain::PartitionKind::Boot ? App::OtaPartitionKindBoot
                  : p.kind == Domain::PartitionKind::Param ? App::OtaPartitionKindParam
                                                           : App::OtaPartitionKindApp;
        op.start = p.start;
        op.size = p.size;
        newPartitions.append(op);
    }

    // 器件再取一次（apply 距构造可能隔了很久）
    const App::DeviceIndexOutcome dev = App::loadDeviceIndex(m_facts.project.devicePackPath);
    const Domain::DeviceDescriptor *device =
        dev.ok ? dev.index.find(m_facts.project.deviceName) : nullptr;
    if (!device) {
        QMessageBox::warning(this, tr("调整分区"),
                             tr("打不开器件描述：%1").arg(dev.ok ? tr("器件不在包里") : dev.error));
        return;
    }

    QString error;
    const auto plan = App::computeAdjustPartitionsFiles(m_projectDir, m_facts, *device,
                                                        newPartitions, &error);
    if (!plan) {
        QMessageBox::warning(this, tr("调整分区"), error);
        return;
    }

    if (!App::applyAdjustPartitions(m_projectDir, plan->files, &error, plan->deletes)) {
        QMessageBox::critical(this, tr("调整分区"), error);
        return;
    }

    QStringList names;
    for (const auto &f : plan->files)
        names << f.relativePath;

    // L4 方案 A：逐分区标注重烧范围——分区表编译在 boot 镜像里，boot 必烧；
    // 几何未变的分区不用重烧，改了几何的分区才要重烧对应镜像。
    QStringList flashNotes;
    for (const OtaPartition &old : std::as_const(m_facts.partitions)) {
        const OtaPartition *now = nullptr;
        for (const OtaPartition &np : std::as_const(newPartitions)) {
            if (np.name.compare(old.name, Qt::CaseInsensitive) == 0) {
                now = &np;
                break;
            }
        }
        if (!now)
            flashNotes << tr("· %1：已删除（该区域闲置）").arg(old.name);
        else if (now->start == old.start && now->size == old.size)
            flashNotes << tr("· %1：几何未变，该分区镜像无需重烧").arg(old.name);
        else
            flashNotes << tr("· %1：几何有变（0x%2 + %3 KB → 0x%4 + %5 KB），需重烧该分区镜像")
                              .arg(old.name)
                              .arg(old.start, 8, 16, QLatin1Char('0'))
                              .arg(old.size / 1024u)
                              .arg(now->start, 8, 16, QLatin1Char('0'))
                              .arg(now->size / 1024u);
    }
    for (const OtaPartition &np : std::as_const(newPartitions)) {
        bool existed = false;
        for (const OtaPartition &old : std::as_const(m_facts.partitions)) {
            if (old.name.compare(np.name, Qt::CaseInsensitive) == 0) {
                existed = true;
                break;
            }
        }
        if (!existed)
            flashNotes << tr("· %1：新增分区（随 boot 分区表生效，该区域首次使用）").arg(np.name);
    }

    QMessageBox::information(
        this, tr("调整分区"),
        tr("已更新 %1 个文件：\n%2\n\n重烧范围（分区表编译在 boot 镜像里，boot 必须重烧；"
           "其余按下面标注）：\n%3\n\nflash 里的旧镜像不会自动搬家。")
            .arg(plan->files.size())
            .arg(names.join(QLatin1String("\n")))
            .arg(flashNotes.join(QLatin1String("\n"))));
    accept();
}

} // namespace McuPack::Internal
