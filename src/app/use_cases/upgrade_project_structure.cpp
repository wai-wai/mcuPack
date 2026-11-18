// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "upgrade_project_structure.h"

#include "project_layout_record.h"
#include "project_renderer.h"
#include "template_catalog.h"
#include "use_cases/ota_slots.h"

#include "ld_script_builder.h"
#include "partitions.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QDirIterator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace McuPack::App {

namespace {

QStringList filesIn(const QString &dir)
{
    QStringList names;
    if (!QFileInfo::exists(dir) || !QFileInfo(dir).isDir())
        return names;
    const QFileInfoList infos =
        QDir(dir).entryInfoList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
    for (const QFileInfo &info : infos)
        names << info.fileName();
    return names;
}

QString readText(const QString &path, QString *error)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = QStringLiteral("读 %1 失败：%2").arg(path, in.errorString());
        return {};
    }
    return QString::fromUtf8(in.readAll());
}

QString artifactText(const UpgradeArtifacts &artifacts, const QString &path, bool *found)
{
    for (const Infra::TextFile &file : artifacts.files) {
        if (file.relativePath.compare(path, Qt::CaseInsensitive) == 0) {
            *found = true;
            return file.text;
        }
    }
    *found = false;
    return {};
}

Infra::FileOp writeOp(const QString &path, const QString &text)
{
    return Infra::FileOp{Infra::FileOpKind::Write, path, {}, text};
}

} // namespace

UpgradeFacts readUpgradeFacts(const QString &projectDir)
{
    UpgradeFacts f;
    const QString jsonPath = projectDir + QStringLiteral("/mcupack/mcu_project.json");
    f.project = McuProject::read(jsonPath);
    if (!f.project.valid) {
        f.error = QStringLiteral("这不是可读的 McuPack 工程（%1：%2）")
                      .arg(jsonPath,
                           f.project.error.isEmpty() ? QStringLiteral("读不到") : f.project.error);
        return f;
    }
    f.oldLdFile = f.project.ldScript;

    // 先收集结构证据并分类，再谈「迁移 src/user」。已升级工程（Boot + 双 App）
    // 的 src/user 早已整体搬到 src/app，如果先查 src/user 就会把正常的多 target
    // 工程误报成「工程可能被手工改过」（L4 真实工程实测踩中）。
    const QStringList bootFiles = filesIn(projectDir + QStringLiteral("/src/boot"));
    f.appFiles = filesIn(projectDir + QStringLiteral("/src/app"));
    f.userFiles = filesIn(projectDir + QStringLiteral("/src/user"));

    const QString partitionsC = projectDir + QStringLiteral("/src/partitions.c");
    if (QFileInfo::exists(partitionsC)) {
        // D25：读失败/解析失败不再吞错——结构分类只能拿到「无分区表」的假证据，
        // 会把 PartitionedSingle 误判成 SingleApp 走错升级路径。宁可拦停让人
        // 手动处理，不做基于坏证据的自动迁移。
        QString err;
        const QString text = readText(partitionsC, &err);
        const QVector<OtaPartition> parts =
            text.isEmpty() ? QVector<OtaPartition>{} : parseGeneratedPartitionTable(text, &err);
        if (!err.isEmpty()) {
            f.error = QStringLiteral("分区表 %1 不可读（%2）——升级前提证据不全，"
                                     "请先重新生成分区工程或手动检查该文件")
                          .arg(partitionsC, err);
            return f;
        }
        f.structure.hasPartitionTable = !parts.isEmpty();
        f.structure.partitionCount = parts.size();
    }
    f.structure.hasBootLd = QFileInfo::exists(projectDir + QStringLiteral("/ld/boot.ld"));
    for (const QString &name : {QStringLiteral("src/partition_store.c"),
                                QStringLiteral("src/partition_flash_f1.c")}) {
        if (QFileInfo::exists(QDir(projectDir).filePath(name)))
            f.staleRtFiles << name;
    }

    const Domain::ProjectStructure current = Domain::classifyStructure(f.structure);
    if (current == Domain::ProjectStructure::BootDualApp) {
        f.error = QStringLiteral("工程已经是 Boot + 双 App 多 target 结构，无需升级；"
                                 "只改容量/基址请用「调整分区…」");
        return f;
    }
    if (current == Domain::ProjectStructure::Unknown) {
        f.error = QStringLiteral("工程现状自相矛盾（分区表与 ld/boot.ld 对不上），"
                                 "不能自动升级；请先重新生成工程");
        return f;
    }

    // 走到这里是 SingleApp / PartitionedSingle：迁移前提才是 src/user 必须存在。
    if (f.userFiles.isEmpty()) {
        f.error = QStringLiteral("找不到可迁移的用户代码（%1 为空或不存在）；"
                                 "工程可能被手工改过，不能判定用户代码边界")
                      .arg(QDir::toNativeSeparators(projectDir + QStringLiteral("/src/user")));
        return f;
    }
    // 结构升级只认「干净的目标目录」：已有的 src/app、src/boot 文件一律不覆盖。
    if (!f.appFiles.isEmpty()) {
        f.error = QStringLiteral("src/app/ 下已有 %1 个文件，为避免覆盖用户代码，"
                                 "本次升级整体放弃").arg(f.appFiles.size());
        return f;
    }
    if (!bootFiles.isEmpty()) {
        f.error = QStringLiteral("src/boot/ 下已有 %1 个文件，为避免覆盖用户代码，"
                                 "本次升级整体放弃").arg(bootFiles.size());
        return f;
    }

    f.ok = true;
    return f;
}

UpgradeOutcome planProjectUpgrade(const QString &projectDir,
                                  const Domain::DeviceDescriptor &device,
                                  const QVector<Domain::MemoryPartition> &target,
                                  const UpgradeArtifacts &artifacts,
                                  const QString &requestedActiveImage)
{
    UpgradeOutcome out;
    const auto fail = [&out](const QString &msg) {
        out.error = msg;
        return out;
    };

    const UpgradeFacts facts = readUpgradeFacts(projectDir);
    if (!facts.ok)
        return fail(facts.error);

    const Domain::StructureUpgradePlan structure =
        Domain::planStructureUpgrade(facts.structure, target, requestedActiveImage);
    if (!structure.check.ok)
        return fail(structure.check.error);
    out.warnings += structure.check.warnings;

    Domain::PartitionLayout layout;
    layout.partitions = structure.layout;
    layout.activeImage = structure.activeImage;
    QString validatorError;
    if (!Domain::PartitionLayoutValidator::validate(layout, device, &validatorError))
        return fail(QStringLiteral("目标布局在 %1 上放不下：%2").arg(device.name, validatorError));

    const Domain::MigrationPlan migration =
        Domain::planUserCodeMigration(facts.userFiles, facts.appFiles);
    if (!migration.ok)
        return fail(migration.error);

    // 调用方给的三件生成物必须齐，且工程 JSON 的 link.script 已经指向 ld/boot.ld。
    // 用 McuProject::parse 判，不做字符串匹配——免得格式一变就误判。
    bool found = false;
    const QString projectJson = artifactText(
        artifacts, QStringLiteral("mcupack/mcu_project.json"), &found);
    if (!found)
        return fail(QStringLiteral("缺少生成物 mcupack/mcu_project.json（需要把 link.script 改为 ld/boot.ld）"));
    const McuProject newProject = McuProject::parse(projectJson.toUtf8());
    if (!newProject.valid)
        return fail(QStringLiteral("待写入的 mcupack/mcu_project.json 解析失败：%1")
                        .arg(newProject.error));
    if (newProject.ldScript != QStringLiteral("ld/boot.ld"))
        return fail(QStringLiteral("待写入的 mcupack/mcu_project.json 的 link.script 是「%1」，"
                                   "多 target 工程必须是 ld/boot.ld")
                        .arg(newProject.ldScript));
    // 第 4 项：布局回写闭环。待写入 JSON 的 layout 段必须存在、合法，且与实际
    // 要落盘的 ld/partitions/CMake 逐项一致——否则「JSON 说一套、编译期事实是另一套」。
    const QJsonObject newJsonRoot = QJsonDocument::fromJson(projectJson.toUtf8()).object();
    const LayoutRecordResult record = readLayoutSection(newJsonRoot);
    if (!record.ok)
        return fail(QStringLiteral("待写入的 mcu_project.json 的 layout 段非法：%1")
                        .arg(record.error));
    QString mismatch;
    if (!layoutRecordMatches(record.record, layout, true, &mismatch))
        return fail(QStringLiteral("待写入的 mcu_project.json 的布局与实际升级布局不一致：%1")
                        .arg(mismatch));
    artifactText(artifacts, QStringLiteral("CMakeLists.txt"), &found);
    if (!found)
        return fail(QStringLiteral("缺少生成物 CMakeLists.txt（必须是 boot/app_a/app_b 三目标版本）"));
    artifactText(artifacts, QStringLiteral("CMakePresets.json"), &found);
    if (!found)
        return fail(QStringLiteral("缺少生成物 CMakePresets.json（多 target 不能挂全局 MCU_LD_SCRIPT）"));
    if (artifacts.deviceHeader.isEmpty())
        return fail(QStringLiteral("缺少器件头文件名，无法生成 src/boot/main"));

    // 调用方不得越界供给编排层自己生成的文件，也不得写进用户代码目录。
    for (const Infra::TextFile &file : artifacts.files) {
        const QString p = file.relativePath;
        if (p.startsWith(QStringLiteral("ld/")) || p.startsWith(QStringLiteral("src/boot/"))
            || p.startsWith(QStringLiteral("src/app/"))
            || p == QStringLiteral("src/partitions.h") || p == QStringLiteral("src/partitions.c")
            || p == QStringLiteral("src/partition_store.c")
            || p == QStringLiteral("src/partition_flash_f1.c"))
            return fail(QStringLiteral("生成物 %1 由编排层生成/由用户代码迁移产生，"
                                       "不要在 artifacts 里重复提供").arg(p));
    }

    // 三份 ld：每 target 各挂各的 active 锚点，与 project_generator.cpp 同源。
    const auto layoutFor = [&layout](const QString &active) {
        Domain::PartitionLayout l = layout;
        l.activeImage = active;
        return l;
    };
    QString ldError;
    const auto makeLd = [&](const QString &active) {
        return Domain::LdScriptBuilder::buildForLayout(
            device, layoutFor(active), &ldError, facts.project.stackSize,
            facts.project.heapSize, facts.project.ramSizeOverride, facts.project.useRam2);
    };
    const QString bootLd = makeLd(structure.bootName);
    const QString appALd = makeLd(structure.appAName);
    const QString appBLd = makeLd(structure.appBName);
    if (bootLd.isEmpty() || appALd.isEmpty() || appBLd.isEmpty())
        return fail(QStringLiteral("生成三份链接脚本失败：%1").arg(ldError));

    const QString mainExt = facts.project.cpp ? QStringLiteral("cpp") : QStringLiteral("c");

    // 第 4 项：目标带参数区时补运行期活动镜像表三件套；家族判定与生成器同源。
    bool hasParam = false;
    for (const Domain::MemoryPartition &p : structure.layout) {
        if (p.kind == Domain::PartitionKind::Param) {
            hasParam = true;
            break;
        }
    }
    const bool isF1 = familyTraitsFor(device.name).key == QLatin1String("f1");

    // 顺序：先删旧生成物 → 搬用户代码 → 写新生成物。任一步失败由 applyFileOps 整体回滚。
    if (!facts.oldLdFile.isEmpty()) {
        if (!facts.oldLdFile.startsWith(QStringLiteral("ld/")))
            return fail(QStringLiteral("原工程 link.script「%1」不在 ld/ 下，拒绝删除")
                            .arg(facts.oldLdFile));
        if (QFileInfo::exists(QDir(projectDir).filePath(facts.oldLdFile))) {
            out.ops.append({Infra::FileOpKind::Delete, facts.oldLdFile, {}, {}});
            ++out.deletes;
        } else {
            out.warnings.append(QStringLiteral("未找到旧链接脚本 %1，跳过删除")
                                    .arg(facts.oldLdFile));
        }
    }
    // 单 target 分区工程遗留的运行期表源文件：目标不带参数区时不会被任何 target
    // 引用，留着就是孤儿生成物，随升级一起删（有参数区则由下面的 Write 覆盖）。
    if (!hasParam) {
        for (const QString &path : facts.staleRtFiles) {
            out.ops.append({Infra::FileOpKind::Delete, path, {}, {}});
            ++out.deletes;
        }
    }
    for (const Domain::MigrationItem &item : migration.items) {
        out.ops.append({Infra::FileOpKind::Move, item.from, item.to, {}});
        ++out.moves;
    }
    // build 缓存必须重置（L4 实测 stm32f103666aaa 编不过）：单 app 工程首次
    // configure 时 toolchain 把 preset 的 MCU_LD_SCRIPT 拼进
    // CMAKE_EXE_LINKER_FLAGS_INIT 固化到 CMakeCache——这个 cache 变量是
    // sticky 的，升级删掉 preset 里的 MCU_LD_SCRIPT 也不会让它消失。升级后
    // 旧 ld 文件改名/删除，链接命令却还带着 -T"旧脚本" → ld 报
    // "cannot open linker script file ... Invalid argument"。
    // 删掉 CMakeCache.txt 让 IDE 下次构建重新 configure（toolchain INIT 在
    // 无 MCU_LD_SCRIPT 分支下重建正确的 flags）。只删 cache 一份文件，
    // 生成物目录其余内容不动，代价 = 下次构建全量重编。
    {
        const QString buildRoot = QDir(projectDir).filePath(QStringLiteral("build"));
        if (QFileInfo::exists(buildRoot)) {
            QDirIterator it(buildRoot, {QStringLiteral("CMakeCache.txt")}, QDir::Files,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString rel =
                    QDir(projectDir).relativeFilePath(QFileInfo(it.next()).absoluteFilePath());
                if (!rel.startsWith(QStringLiteral("build/")))
                    continue;   // 只认 build/ 下（QDirIterator 不会越界，防御性兜底）
                out.ops.append({Infra::FileOpKind::Delete, rel, {}, {}});
                ++out.deletes;
                out.warnings.append(QStringLiteral("已重置构建缓存 %1（链接脚本体系变了，"
                                                    "下次构建全量重编）").arg(rel));
            }
        }
    }
    for (const Infra::TextFile &file : artifacts.files) {
        out.ops.append(writeOp(file.relativePath, file.text));
        ++out.writes;
    }
    out.ops.append(writeOp(QStringLiteral("ld/boot.ld"), bootLd));
    out.ops.append(writeOp(QStringLiteral("ld/app_a.ld"), appALd));
    out.ops.append(writeOp(QStringLiteral("ld/app_b.ld"), appBLd));
    out.ops.append(writeOp(QStringLiteral("src/partitions.h"),
                           ProjectRenderer::partitionsHeader(layout)));
    out.ops.append(writeOp(QStringLiteral("src/partitions.c"),
                           ProjectRenderer::partitionsTableSource(layout)));
    out.ops.append(writeOp(QStringLiteral("src/boot/main.") + mainExt,
                           ProjectRenderer::bootMainSource(artifacts.deviceHeader,
                                                           facts.project.cpp)));
    int extraWrites = 6;
    if (hasParam) {
        out.ops.append(writeOp(QStringLiteral("src/partition_store.c"),
                               ProjectRenderer::partitionStoreSource()));
        ++extraWrites;
        if (isF1) {
            out.ops.append(writeOp(QStringLiteral("src/partition_flash_f1.c"),
                                   ProjectRenderer::partitionFlashF1Source(
                                       artifacts.deviceHeader)));
            ++extraWrites;
        }
    }
    out.writes += extraWrites;

    out.layout = structure.layout;
    out.activeImage = structure.activeImage;
    out.ok = true;
    return out;
}

bool applyProjectUpgrade(const QString &projectDir, const Domain::DeviceDescriptor &device,
                         const QVector<Domain::MemoryPartition> &target,
                         const UpgradeArtifacts &artifacts, QString *error,
                         const QString &requestedActiveImage)
{
    if (error)
        error->clear();
    const UpgradeOutcome outcome =
        planProjectUpgrade(projectDir, device, target, artifacts, requestedActiveImage);
    if (!outcome.ok) {
        if (error)
            *error = outcome.error;
        return false;
    }
    return Infra::applyFileOps(projectDir, outcome.ops, error);
}

} // namespace McuPack::App
