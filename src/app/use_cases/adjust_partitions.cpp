// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "adjust_partitions.h"

#include "project_renderer.h"

#include "domain/partitions.h"
#include "domain/ld_script_builder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace McuPack::App {

namespace {

QString readTextFile(const QString &path, QString *error)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = QStringLiteral("读 %1 失败：%2").arg(QDir::toNativeSeparators(path),
                                                         in.errorString());
        return {};
    }
    return QString::fromUtf8(in.readAll());
}

// OtaPartition（解析产物）→ Domain 布局行（校验器/ld 渲染吃这一套）
Domain::PartitionLayout toLayout(const QVector<OtaPartition> &partitions,
                                 const QString &activeImage)
{
    Domain::PartitionLayout layout;
    layout.activeImage = activeImage;
    for (const OtaPartition &p : partitions) {
        Domain::MemoryPartition mp;
        mp.name = p.name;
        mp.kind = p.kind == OtaPartitionKindBoot ? Domain::PartitionKind::Boot
                  : p.kind == OtaPartitionKindParam ? Domain::PartitionKind::Param
                                                    : Domain::PartitionKind::App;
        mp.start = p.start;
        mp.size = p.size;
        layout.partitions.append(mp);
    }
    return layout;
}

} // namespace

AdjustPartitionsFacts readAdjustPartitionsFacts(const QString &projectDir)
{
    AdjustPartitionsFacts f;
    const QString jsonPath = projectDir + QStringLiteral("/mcupack/mcu_project.json");
    f.project = McuProject::read(jsonPath);
    if (!f.project.valid) {
        f.error = QStringLiteral("这不是 McuPack 生成的工程（%1：%2）")
                      .arg(QDir::toNativeSeparators(jsonPath),
                           f.project.error.isEmpty() ? QStringLiteral("读不到") : f.project.error);
        return f;
    }

    QString err;
    const QString partitionsC = readTextFile(projectDir + QStringLiteral("/src/partitions.c"), &err);
    if (partitionsC.isEmpty()) {
        f.error = err.isEmpty() ? QStringLiteral("该工程未启用分区（src/partitions.c 不存在），无可调整项")
                                : err;
        return f;
    }
    f.partitions = parseGeneratedPartitionTable(partitionsC, &err);
    if (f.partitions.isEmpty()) {
        f.error = QStringLiteral("解析 src/partitions.c 失败：%1").arg(err);
        return f;
    }

    // 启动镜像：partitions.h 的 MCUPACK_ACTIVE_IMAGE_<名> 1（生成器固定格式）
    const QString partitionsH = readTextFile(projectDir + QStringLiteral("/src/partitions.h"), &err);
    if (!partitionsH.isEmpty()) {
        static const QRegularExpression re(
            QStringLiteral("^#define MCUPACK_ACTIVE_IMAGE_([A-Za-z0-9_]+) 1"),
            QRegularExpression::MultilineOption);
        const QRegularExpressionMatch m = re.match(partitionsH);
        if (m.hasMatch())
            f.activeImage = m.captured(1);
    }

    // 多 target 判定与 v2.59 ⑤-a 软启动同口径：ld/boot.ld 存在
    f.multiTarget = QFileInfo::exists(projectDir + QStringLiteral("/ld/boot.ld"));
    f.ok = true;
    return f;
}

std::optional<AdjustPartitionsPlan> computeAdjustPartitionsFiles(
    const AdjustPartitionsFacts &facts, const Domain::DeviceDescriptor &device,
    const QVector<OtaPartition> &newPartitions, QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return std::nullopt;
    };

    // 结构锁死再挡一道：数量/类型/启动镜像必须与现状一致（对话框已锁 UI，
    // 编排层不能信任调用方）
    if (newPartitions.size() != facts.partitions.size()) {
        return fail(QStringLiteral("分区数量变了（%1 → %2）：增删分区要重新生成工程")
                        .arg(facts.partitions.size()).arg(newPartitions.size()));
    }
    for (int i = 0; i < newPartitions.size(); ++i) {
        if (newPartitions.at(i).kind != facts.partitions.at(i).kind
            || newPartitions.at(i).name.compare(facts.partitions.at(i).name, Qt::CaseInsensitive) != 0) {
            return fail(QStringLiteral("第 %1 个分区的名字/类型变了：结构变化要重新生成工程")
                            .arg(i + 1));
        }
    }
    QString activeImage = facts.activeImage;
    if (activeImage.isEmpty()) {
        // 多 target 的 partitions.h 一定有启动镜像行（生成器校验过）；真没有就退
        // 回 BOOT 分区——三份 ld 各挂各的锚点，这个值只喂校验器与头文件注释
        for (const OtaPartition &p : newPartitions) {
            if (p.kind == OtaPartitionKindBoot) {
                activeImage = p.name;
                break;
            }
        }
    }
    if (activeImage.isEmpty())
        return fail(QStringLiteral("还原不出发起镜像（src/partitions.h 缺 MCUPACK_ACTIVE_IMAGE 行）"));

    const Domain::PartitionLayout layout = toLayout(newPartitions, activeImage);
    QString vError;
    if (!Domain::PartitionLayoutValidator::validate(layout, device, &vError))
        return fail(QStringLiteral("分区布局不合法：%1").arg(vError));

    AdjustPartitionsPlan plan;
    if (facts.multiTarget) {
        // 与生成器 M70-④ 同源：每 target 一份 ld，锚点各指各的分区
        QString bootName;
        QVector<QString> appNames;
        for (const OtaPartition &p : newPartitions) {
            if (p.kind == OtaPartitionKindBoot && bootName.isEmpty())
                bootName = p.name;
            else if (p.kind == OtaPartitionKindApp)
                appNames.append(p.name);
        }
        if (bootName.isEmpty() || appNames.size() < 2)
            return fail(QStringLiteral("多 target 工程必须有 BOOT + 两个 App 分区（工程现状与布局不符）"));
        const auto layoutFor = [&layout](const QString &active) {
            Domain::PartitionLayout l = layout;
            l.activeImage = active;
            return l;
        };
        QString ldError;
        const QString bootLd = Domain::LdScriptBuilder::buildForLayout(
            device, layoutFor(bootName), &ldError, facts.project.stackSize,
            facts.project.heapSize, facts.project.ramSizeOverride, facts.project.useRam2);
        const QString appALd = Domain::LdScriptBuilder::buildForLayout(
            device, layoutFor(appNames.at(0)), &ldError, facts.project.stackSize,
            facts.project.heapSize, facts.project.ramSizeOverride, facts.project.useRam2);
        const QString appBLd = Domain::LdScriptBuilder::buildForLayout(
            device, layoutFor(appNames.at(1)), &ldError, facts.project.stackSize,
            facts.project.heapSize, facts.project.ramSizeOverride, facts.project.useRam2);
        if (bootLd.isEmpty() || appALd.isEmpty() || appBLd.isEmpty())
            return fail(QStringLiteral("生成链接脚本失败：%1").arg(ldError));
        plan.files.append({QStringLiteral("ld/boot.ld"), bootLd});
        plan.files.append({QStringLiteral("ld/app_a.ld"), appALd});
        plan.files.append({QStringLiteral("ld/app_b.ld"), appBLd});
    } else {
        // 单 target：ld 文件名跟 mcu_project.json 的 link.script（不改名 = preset/CMake 零变动）
        const QString ldFile = QFileInfo(facts.project.ldScript).fileName();
        if (ldFile.isEmpty())
            return fail(QStringLiteral("mcu_project.json 的 link.script 为空，无法重挂链接脚本"));
        QString ldError;
        const QString ld = Domain::LdScriptBuilder::buildForLayout(
            device, layout, &ldError, facts.project.stackSize, facts.project.heapSize,
            facts.project.ramSizeOverride, facts.project.useRam2);
        if (ld.isEmpty())
            return fail(QStringLiteral("生成链接脚本失败：%1").arg(ldError));
        plan.files.append({QStringLiteral("ld/") + ldFile, ld});
    }
    plan.files.append({QStringLiteral("src/partitions.h"),
                       ProjectRenderer::partitionsHeader(layout)});
    plan.files.append({QStringLiteral("src/partitions.c"),
                       ProjectRenderer::partitionsTableSource(layout)});
    return plan;
}

bool applyAdjustPartitions(const QString &projectDir, const QVector<Infra::TextFile> &files,
                           QString *error)
{
    return Infra::writeTextFiles(projectDir, files, true, error);
}

} // namespace McuPack::App
