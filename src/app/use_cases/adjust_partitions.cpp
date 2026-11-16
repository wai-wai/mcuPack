// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "adjust_partitions.h"

#include "project_layout_record.h"
#include "project_renderer.h"

#include "domain/partitions.h"
#include "domain/ld_script_builder.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>

#include <algorithm>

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

// 生成器输出的是多行块；这里只认这种形状，单行手写块解析不出来就报人话，
// 不猜、不把后面的语句误当成源清单。（与 build_upgrade_artifacts.cpp 同源）
QStringList blockLines(const QString &text, const QString &marker)
{
    QStringList result;
    const QStringList lines = text.split(QLatin1Char('\n'));
    int start = -1;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (!lines.at(i).contains(marker))
            continue;
        if (lines.at(i).contains(QLatin1Char(')')))
            return result;   // 单行形式，交给调用方报错
        start = int(i) + 1;
        break;
    }
    if (start < 0)
        return result;
    for (qsizetype i = start; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.startsWith(QLatin1Char(')')))
            break;
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        result << line;
    }
    return result;
}

// target 集变化时从现有 CMakeLists 抽上下文重渲染（v2.66 泛化配套）：
// 共享 defines/include 目录在 foreach(${t}) 块里；boot/app 的显式额外源在各自
// add_executable 块里（排除 main 与 glob 变量——它们由渲染器重出）。
QString rerenderMultiTargetCMakeLists(const QString &projectDir,
                                      const AdjustPartitionsFacts &facts,
                                      const QVector<ProjectRenderer::MultiTargetSpec> &specsNew,
                                      const QVector<ProjectRenderer::MultiTargetSpec> &specsOld,
                                      QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return QString();
    };
    const QString cmakeText =
        readTextFile(projectDir + QStringLiteral("/CMakeLists.txt"), error);
    if (cmakeText.isEmpty())
        return fail(error && !error->isEmpty()
                        ? *error
                        : QStringLiteral("CMakeLists.txt 为空或读不到"));

    QString projectName;
    const QRegularExpression projectRe(
        QStringLiteral("^project\\(\\s*([A-Za-z_][A-Za-z0-9_\\-]*)"),
        QRegularExpression::MultilineOption);
    const QRegularExpressionMatch m = projectRe.match(cmakeText);
    if (m.hasMatch())
        projectName = m.captured(1);
    if (projectName.isEmpty())
        projectName = facts.project.projectName;
    if (projectName.isEmpty())
        return fail(QStringLiteral("确定不了工程名（CMakeLists.txt 缺 project()，"
                                   "mcu_project.json 也没有 projectName）"));

    QStringList defines;
    for (const QString &line : blockLines(
             cmakeText, QStringLiteral("target_compile_definitions(${t} PRIVATE"))) {
        // 多 target 版的槽名定义逐 target 在 add_executable 之后生成，不在
        // foreach 块里；这里抽的是共享 defines，槽名由渲染器按 specsNew 重出
        if (!line.startsWith(QStringLiteral("MCUPACK_SLOT_NAME=")))
            defines << line;
    }

    const QString prefix = QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/");
    QStringList includeDirs;
    for (const QString &line : blockLines(
             cmakeText, QStringLiteral("target_include_directories(${t} PRIVATE"))) {
        if (line == prefix + QStringLiteral("include"))
            continue;
        includeDirs << (line.startsWith(prefix) ? line.mid(prefix.size()) : line);
    }

    auto extraSourcesOf = [&cmakeText](const QVector<ProjectRenderer::MultiTargetSpec> &specs,
                                       bool boot) {
        QStringList out;
        for (const auto &s : specs) {
            if (s.isBoot != boot)
                continue;
            const QString mainSrc = boot ? QStringLiteral("src/boot/main.")
                                         : QStringLiteral("src/app/main.");
            for (const QString &line : blockLines(cmakeText,
                                                  QStringLiteral("add_executable(%1").arg(s.target))) {
                if (line.startsWith(mainSrc))
                    continue;
                if (line.startsWith(QStringLiteral("${")))
                    continue;
                out << line;
            }
            break;   // 各 target 的显式额外源相同，取第一个即可
        }
        return out;
    };
    const QStringList bootExtraSources = extraSourcesOf(specsOld, true);
    const QStringList appExtraSources = extraSourcesOf(specsOld, false);

    return ProjectRenderer::cmakeListsMultiTargetSource(
        projectName, defines, includeDirs, bootExtraSources, appExtraSources, specsNew,
        facts.project.cpp, facts.project.gccDir);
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

    // 多 target 判定与 v2.59 ⑤-a 软启动同口径：ld/ 下存在 boot*.ld
    //（v2.66 泛化：1 boot → boot.ld；2 boot → boot_a.ld/boot_b.ld 都算）
    const QStringList bootLds = QDir(projectDir + QStringLiteral("/ld"))
                                    .entryList(QStringList{QStringLiteral("boot*.ld")},
                                               QDir::Files);
    f.multiTarget = !bootLds.isEmpty();
    f.ok = true;
    return f;
}

std::optional<AdjustPartitionsPlan> computeAdjustPartitionsFiles(
    const QString &projectDir, const AdjustPartitionsFacts &facts,
    const Domain::DeviceDescriptor &device, const QVector<OtaPartition> &newPartitions,
    QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return std::nullopt;
    };

    // 结构规则（v2.66 定盘）：既有分区必须保留（名字大小写不敏感 + 类型不变）；
    // 顺序与几何自由（行序 = 地址序，重排即位置调整）；允许新增 boot/app/param
    //（上限 BOOT≤2 / App≤2 由校验器把关）。删除/改名/改类型 = 工程形态变化，
    // 仍要重新生成工程。（对话框已锁 UI，编排层不能信任调用方）
    for (const OtaPartition &old : facts.partitions) {
        const OtaPartition *now = nullptr;
        for (const OtaPartition &p : newPartitions) {
            if (p.name.compare(old.name, Qt::CaseInsensitive) == 0) {
                now = &p;
                break;
            }
        }
        if (!now)
            return fail(QStringLiteral("分区 %1 被删除：删分区要重新生成工程").arg(old.name));
        if (now->kind != old.kind)
            return fail(QStringLiteral("分区 %1 的类型变了：类型变化要重新生成工程")
                            .arg(old.name));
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
        // 与生成器 M70-④/v2.66 泛化同源：每 BOOT/App 分区一个 target、一份 ld，
        // 锚点各指各的分区；target 列表由布局现状动态推导（boot|boot_a / app_a…）
        const auto layoutFor = [&layout](const QString &active) {
            Domain::PartitionLayout l = layout;
            l.activeImage = active;
            return l;
        };
        const QVector<ProjectRenderer::MultiTargetSpec> specsNew =
            ProjectRenderer::multiTargetSpecs(layout);
        const QVector<ProjectRenderer::MultiTargetSpec> specsOld =
            ProjectRenderer::multiTargetSpecs(toLayout(facts.partitions, activeImage));
        if (specsNew.isEmpty())
            return fail(QStringLiteral("多 target 工程必须至少一个 BOOT 与一个 App 分区"
                                       "（工程现状与布局不符）"));
        QString ldError;
        for (const auto &spec : specsNew) {
            const QString ld = Domain::LdScriptBuilder::buildForLayout(
                device, layoutFor(spec.partitionName), &ldError, facts.project.stackSize,
                facts.project.heapSize, facts.project.ramSizeOverride, facts.project.useRam2);
            if (ld.isEmpty())
                return fail(QStringLiteral("生成链接脚本失败：%1").arg(ldError));
            plan.files.append({QStringLiteral("ld/") + spec.target + QStringLiteral(".ld"), ld});
        }

        // target 集变化（新增 BOOT/App 引入改名/加目标）→ CMakeLists 必须跟着
        // 重渲染；boot target 改名时 json 的 link.script 同步，layout 段同步现状。
        QStringList oldNames;
        for (const auto &s : specsOld)
            oldNames << s.target;
        QStringList newNames;
        for (const auto &s : specsNew)
            newNames << s.target;
        QString bootTarget;
        for (const auto &s : specsNew) {
            if (s.isBoot) {
                bootTarget = s.target;
                break;
            }
        }
        if (oldNames != newNames) {
            QString cmakeError;
            const QString cmakeLists = rerenderMultiTargetCMakeLists(
                projectDir, facts, specsNew, specsOld, &cmakeError);
            if (cmakeLists.isEmpty())
                return fail(cmakeError);
            plan.files.append({QStringLiteral("CMakeLists.txt"), cmakeLists});

            const QString jsonPath = QStringLiteral("mcupack/mcu_project.json");
            const QString jsonText =
                readTextFile(projectDir + QLatin1Char('/') + jsonPath, &ldError);
            if (jsonText.isEmpty())
                return fail(ldError.isEmpty() ? QStringLiteral("mcupack/mcu_project.json 为空")
                                              : ldError);
            QJsonParseError jErr{};
            QJsonDocument jsonDoc = QJsonDocument::fromJson(jsonText.toUtf8(), &jErr);
            if (jErr.error != QJsonParseError::NoError || !jsonDoc.isObject())
                return fail(QStringLiteral("mcupack/mcu_project.json 不是合法 JSON：%1")
                                .arg(jErr.errorString()));
            QJsonObject jsonRoot = jsonDoc.object();
            QJsonObject link = jsonRoot.value(QStringLiteral("link")).toObject();
            const QString wantScript = QStringLiteral("ld/%1.ld").arg(bootTarget);
            if (link.value(QStringLiteral("script")).toString() != wantScript) {
                link.insert(QStringLiteral("script"), wantScript);
                jsonRoot.insert(QStringLiteral("link"), link);
            }
            // 工程存档的 layout 段（若有）同步为调整后的现状，避免存档与分区表分叉
            if (jsonRoot.contains(QStringLiteral("layout")))
                jsonRoot.insert(QStringLiteral("layout"), layoutSectionToJson(layout, true));
            jsonDoc.setObject(jsonRoot);
            plan.files.append(
                {jsonPath,
                 QString::fromUtf8(jsonDoc.toJson(QJsonDocument::Indented))
                     .replace(QStringLiteral("\n"), QStringLiteral("\r\n"))});
        }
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
    if (!Infra::writeTextFiles(projectDir, files, true, error))
        return false;
    // 重写了 CMakeLists（target 集变化）时重置 build 缓存：CMakeCache 是
    // sticky 的（见 upgrade_project_structure 的同款注释），残留的
    // MCU_LD_SCRIPT / CMAKE_EXE_LINKER_FLAGS 会让链接带着已不存在的旧
    // -T 脚本 → "cannot open linker script file ... Invalid argument"。
    // 删掉 CMakeCache.txt，IDE 下次构建重新 configure。删除失败不致命
    // （缓存正被占用时删不掉，用户手动「重新配置」也能解），静默放过。
    const bool cmakeRewritten =
        std::any_of(files.cbegin(), files.cend(), [](const Infra::TextFile &f) {
            return f.relativePath == QLatin1String("CMakeLists.txt");
        });
    if (cmakeRewritten) {
        const QString buildRoot = QDir(projectDir).filePath(QStringLiteral("build"));
        if (QFileInfo::exists(buildRoot)) {
            QDirIterator it(buildRoot, {QStringLiteral("CMakeCache.txt")}, QDir::Files,
                            QDirIterator::Subdirectories);
            while (it.hasNext())
                QFile::remove(it.next());
        }
    }
    return true;
}

} // namespace McuPack::App
