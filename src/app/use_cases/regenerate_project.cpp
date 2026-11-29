// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "regenerate_project.h"

#include "mcupacktr.h"
#include "project_diff.h"
#include "project_document.h"

#include <QFile>
#include <QFileInfo>

namespace McuPack::App {

namespace {

// 用户代码区：这些前缀下的文件即使在 render 清单里也绝不写（保护用户代码硬约束）。
bool isUserCodePath(const QString &rel)
{
    const QString p = rel.startsWith(QLatin1Char('/')) ? rel.mid(1) : rel;
    return p.startsWith(QStringLiteral("src/user/"))
        || p.startsWith(QStringLiteral("src/app/"))
        || p.startsWith(QStringLiteral("src/boot/"));
}

} // namespace

RegenerationFacts readRegenerationFacts(const QString &projectDir,
                                       const RegenerationEnvironment &env)
{
    RegenerationFacts f;
    f.projectDir = projectDir;
    const QString jsonPath = projectDir + QLatin1Char('/')
                             + QString::fromLatin1(kMcuProjectJsonRelPath);
    f.project = McuProject::read(jsonPath);
    if (!f.project.valid) {
        f.error = f.project.error.isEmpty() ? Tr::tr("读不到工程元数据") : f.project.error;
        return f;
    }
    const BackfillOutcome back = backfillRequestFromProject(f.project, env);
    if (!back.ok) {
        f.error = back.error;
        return f;
    }
    f.request = back.request;
    f.request.outputDir = projectDir;   // 再生成写到原工程
    f.warnings = back.warnings;
    f.ok = true;
    return f;
}

RegenerationPlan planRegeneration(const RegenerationFacts &facts, bool computeDiff)
{
    RegenerationPlan plan;
    if (!facts.ok) {
        plan.error = facts.error;
        return plan;
    }

    const ProjectGenerator::RenderedProject rendered = ProjectGenerator::render(facts.request);
    if (!rendered.ok) {
        plan.error = rendered.message;
        return plan;
    }
    plan.warnings = rendered.warnings;

    for (const Infra::TextFile &file : rendered.files) {
        RegenerationChange ch;
        ch.relativePath = file.relativePath;
        if (isUserCodePath(file.relativePath)) {
            ch.userCodeSkipped = true;
            plan.changes.append(ch);
            continue;   // 用户代码硬保护：不进 writes
        }

        QString newText = file.text;
        const QString diskPath = facts.projectDir + QLatin1Char('/') + file.relativePath;
        QFile df(diskPath);
        if (df.open(QIODevice::ReadOnly)) {
            ch.existed = true;
            const QString oldText = QString::fromUtf8(df.readAll());
            const MergePreservedOutcome merged = mergePreservedRegions(newText, oldText);
            if (!merged.ok) {
                // 畸形保护区：不静默覆盖用户代码，整份拒绝这一文件并记人话
                plan.warnings << Tr::tr("%1 的保护区标记畸形，本文件跳过：%2")
                                     .arg(file.relativePath, merged.error);
                ch.userCodeSkipped = true;
                plan.changes.append(ch);
                continue;
            }
            newText = merged.text;
            if (!merged.restored.isEmpty())
                plan.preserved.append(file.relativePath);
            // v2.135（F5-3）：模板升级删掉旧保护区时，用户行无处回填——显式告警，
            // 不再静默丢弃。missingInNew 是「新有旧无」，无需告警。
            if (!merged.droppedFromNew.isEmpty()) {
                plan.warnings << Tr::tr("%1 的保护区 %2 在新模板中已不存在，原用户代码未回填，请人工检查")
                                     .arg(file.relativePath,
                                          merged.droppedFromNew.join(QLatin1String(", ")));
            }
            if (computeDiff) {
                ch.diffPreview = unifiedDiffText(oldText, newText,
                                                 file.relativePath, file.relativePath);
            }
            // v2.134：内容一致就不写。全量重写虽无害，但会 touch 所有生成物的
            // mtime，零 diff 再生成也拖 CMake 重新配置——预览对话框对这类文件
            // 本来就显示"[未变]"，writes 只留真实变更，口径一致。
            if (newText == oldText) {
                ch.upToDate = true;
                plan.changes.append(ch);
                continue;
            }
        } else if (computeDiff) {
            ch.diffPreview = unifiedDiffText(QString(), newText,
                                             QStringLiteral("/dev/null"), file.relativePath);
        }
        plan.writes.append({file.relativePath, newText});
        plan.changes.append(ch);
    }

    plan.ok = true;
    return plan;
}

bool applyRegeneration(const QString &projectDir, const RegenerationPlan &plan,
                       QString *error)
{
    if (!plan.ok) {
        if (error)
            *error = plan.error.isEmpty() ? Tr::tr("再生成计划无效") : plan.error;
        return false;
    }
    return Infra::writeTextFiles(projectDir, plan.writes, true, error);
}

} // namespace McuPack::App
