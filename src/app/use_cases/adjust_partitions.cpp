// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "adjust_partitions.h"

#include "mcupacktr.h"
#include "project_layout_record.h"
#include "project_renderer.h"
#include "template_catalog.h"

#include "domain/partitions.h"
#include "cmake_block_scan.h"
#include "mcu_project_file.h"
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

// M51（v2.165）No-Giant：PRIVATE/SYSTEM 两个 include 块按类回读。
// A10（对齐 build_upgrade_artifacts）：新模板把头目录引起来，旧版裸写——两种
// 格式都要剥掉引号读回来，否则带引号的整行进白名单会被拒、目录静默丢失。
// 旧生成物没有 SYSTEM 块、include/vendor 混在 PRIVATE 块里——按固定名搬进
// SYSTEM 分类；本来就没有（REG/SPL）则不造。
void parseIncludeClassifications(const QString &cmakeText, QStringList &includeDirs,
                                 QStringList &vendorIncludeDirs)
{
    const QString prefix = QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/");
    const auto stripQuotes = [](const QString &line) {
        QString dir = line.trimmed();
        if (dir.size() >= 2 && dir.startsWith(QLatin1Char('"')) && dir.endsWith(QLatin1Char('"')))
            dir = dir.mid(1, dir.size() - 2);
        return dir;
    };
    for (const QString &line : blockLines(
             cmakeText, QStringLiteral("target_include_directories(${t} PRIVATE"))) {
        const QString dir = stripQuotes(line);
        if (dir == prefix + QStringLiteral("include"))
            continue;
        includeDirs << (dir.startsWith(prefix) ? dir.mid(prefix.size()) : dir);
    }
    for (const QString &line : blockLines(
             cmakeText, QStringLiteral("target_include_directories(${t} SYSTEM PRIVATE"))) {
        const QString dir = stripQuotes(line);
        // include/vendor 不跳过——SYSTEM 块里的 vendor 目录也要进分类
        vendorIncludeDirs << (dir.startsWith(prefix) ? dir.mid(prefix.size()) : dir);
    }
    if (includeDirs.contains(QStringLiteral("include/vendor"))) {
        includeDirs.removeAll(QStringLiteral("include/vendor"));
        if (!vendorIncludeDirs.contains(QStringLiteral("include/vendor")))
            vendorIncludeDirs << QStringLiteral("include/vendor");
    }
}

// target 集变化时从现有 CMakeLists 抽上下文重渲染（v2.66 泛化配套）：
// 共享 defines/include 目录在 foreach(${t}) 块里；boot/app 的显式额外源在各自
// add_executable 块里（排除 main 与 glob 变量——它们由渲染器重出）。
QString rerenderMultiTargetCMakeLists(const QString &projectDir,
                                      const AdjustPartitionsFacts &facts,
                                      const QVector<ProjectRenderer::MultiTargetSpec> &specsNew,
                                      const QVector<ProjectRenderer::MultiTargetSpec> &specsOld,
                                      const QStringList &ensureRtSources,
                                      const QStringList &stripRtSources,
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
                        : Tr::tr("CMakeLists.txt 为空或读不到"));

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
        return fail(Tr::tr("确定不了工程名（CMakeLists.txt 缺 project()，"
                           "mcu_project.json 也没有 projectName）"));

    QStringList defines;
    for (const QString &line : blockLines(
             cmakeText, QStringLiteral("target_compile_definitions(${t} PRIVATE"))) {
        // 多 target 版的槽名定义逐 target 在 add_executable 之后生成，不在
        // foreach 块里；这里抽的是共享 defines，槽名由渲染器按 specsNew 重出
        if (!line.startsWith(QStringLiteral("MCUPACK_SLOT_NAME=")))
            defines << line;
    }

    QStringList includeDirs;
    QStringList vendorIncludeDirs;
    // M51（v2.165）：PRIVATE/SYSTEM 两个 include 块按类回读（No-Giant 拆 helper）
    parseIncludeClassifications(cmakeText, includeDirs, vendorIncludeDirs);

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
    QStringList bootExtraSources = extraSourcesOf(specsOld, true);
    QStringList appExtraSources = extraSourcesOf(specsOld, false);
    // M70-⑤：rt 源 boot + app 双侧同补/同摘——app 侧 confirm/switch_to 也要
    // 写表，store.c 引用编译期分区表，partitions.c 同样双侧必备（生成器同口径）。
    // 存量工程（旧生成物）app 侧没有 partitions.c，补 rt 源时连带补上；
    // 摘除时 partitions.c 留守（几十字节常量，用户代码可能直接引用，不碰）
    if (!ensureRtSources.isEmpty()) {
        if (!bootExtraSources.contains(QStringLiteral("src/partitions.c")))
            bootExtraSources << QStringLiteral("src/partitions.c");
        if (!appExtraSources.contains(QStringLiteral("src/partitions.c")))
            appExtraSources << QStringLiteral("src/partitions.c");
    }
    for (const QString &src : ensureRtSources) {
        if (!bootExtraSources.contains(src))
            bootExtraSources << src;
        if (!appExtraSources.contains(src))
            appExtraSources << src;
    }
    // 反向跃迁（v2.67/M70-⑤）：参数区被删，把运行期表源从两侧源清单里摘掉
    for (const QString &src : stripRtSources) {
        bootExtraSources.removeAll(src);
        appExtraSources.removeAll(src);
    }

    return ProjectRenderer::cmakeListsMultiTargetSource(
        projectName, defines, includeDirs, bootExtraSources, appExtraSources, specsNew,
        facts.project.cpp, facts.project.gccDir, vendorIncludeDirs);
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

// M68-③：参数区 = 运行期活动镜像表的存在前提（partitions.h 的 MCUPACK_RT_*
// 宏、main.c 的 #ifdef MCUPACK_RT_BASE 分支都随它开关）
bool hasParamPartition(const QVector<OtaPartition> &partitions)
{
    for (const OtaPartition &p : partitions) {
        if (p.kind == OtaPartitionKindParam)
            return true;
    }
    return false;
}

// 运行期表的实现件清单（与生成器 project_generator 的 rtSources /
// 升级 planProjectUpgrade 的 hasParam 分支同口径）：有参数区 →
// src/partition_store.c；F1 家族再加内置 Flash 驱动（强符号覆盖 weak 钩子）。
// M70-⑤：boot + app 双侧都要挂（app 侧 confirm/switch_to 写表）
QStringList rtTableSourceFiles(const Domain::DeviceDescriptor &device)
{
    QStringList out;
    out << QStringLiteral("src/partition_store.c");
    if (familyTraitsFor(device.name).key == QLatin1String("f1"))
        out << QStringLiteral("src/partition_flash_f1.c");
    return out;
}

// 单 target CMakeLists 定点补源行：向 add_executable(${PROJECT_NAME} 块里插
// 缺失的源行（插在第一个 ${glob} 变量行之前，保持生成物形状）。文本按生成器
// 惯例出 CRLF；找不到块/没有缺行返回空串（调用方据此跳过）。
QString insertMissingSourcesIntoSingleCMake(const QString &cmakeText,
                                            const QStringList &sources, bool *changed)
{
    if (changed)
        *changed = false;
    const QStringList lines = cmakeText.split(QLatin1Char('\n'));
    int blockStart = -1;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).contains(QStringLiteral("add_executable(${PROJECT_NAME}"))) {
            blockStart = i;
            break;
        }
    }
    if (blockStart < 0)
        return {};
    int blockEnd = -1;
    for (int i = blockStart + 1; i < lines.size(); ++i) {
        if (lines.at(i).trimmed().startsWith(QLatin1Char(')'))) {
            blockEnd = i;
            break;
        }
    }
    if (blockEnd < 0)
        return {};
    int insertAt = blockEnd;
    for (int i = blockStart + 1; i < blockEnd; ++i) {
        if (lines.at(i).trimmed().startsWith(QStringLiteral("${"))) {
            insertAt = i;
            break;
        }
    }
    QStringList out = lines;
    int added = 0;
    for (const QString &src : sources) {
        bool present = false;
        for (int i = blockStart + 1; i < blockEnd; ++i) {
            if (lines.at(i).trimmed() == src) {
                present = true;
                break;
            }
        }
        if (present)
            continue;
        out.insert(insertAt + added, QStringLiteral("    ") + src);
        ++added;
    }
    if (added == 0)
        return {};
    if (changed)
        *changed = true;
    return out.join(QStringLiteral("\r\n"));
}

// 单 target CMakeLists 定点摘源行：从 add_executable(${PROJECT_NAME} 块里删掉
// 与 sources 匹配的行（反向跃迁用，v2.67 删除开放）。文本按生成器惯例出 CRLF；
// 没删到东西返回空串（调用方据此跳过）。
// D21：只允许块内删行——旧实现对全文件每行 contains(trimmed) 删，用户在块外
// （子目录 CMake 场景或自定义目标）写的独立同名源行会被误删；触发条件
// cmakeStaleRt 也是整文件 contains() 级别的粗判定，双重误伤面收敛到块内。
QString removeSourcesFromSingleCMake(const QString &cmakeText, const QStringList &sources,
                                     bool *changed)
{
    if (changed)
        *changed = false;
    if (sources.isEmpty())
        return {};
    const QStringList lines = cmakeText.split(QLatin1Char('\n'));
    int blockStart = -1;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).contains(QStringLiteral("add_executable(${PROJECT_NAME}"))) {
            blockStart = i;
            break;
        }
    }
    if (blockStart < 0)
        return {};
    int blockEnd = -1;
    for (int i = blockStart + 1; i < lines.size(); ++i) {
        if (lines.at(i).trimmed().startsWith(QLatin1Char(')'))) {
            blockEnd = i;
            break;
        }
    }
    if (blockEnd < 0)
        return {};
    QStringList out;
    bool removed = false;
    for (int i = 0; i < lines.size(); ++i) {
        if (i > blockStart && i < blockEnd && sources.contains(lines.at(i).trimmed())) {
            removed = true;
            continue;
        }
        out << lines.at(i);
    }
    if (!removed)
        return {};
    if (changed)
        *changed = true;
    return out.join(QStringLiteral("\r\n"));
}

} // namespace

AdjustPartitionsFacts readAdjustPartitionsFacts(const QString &projectDir)
{
    AdjustPartitionsFacts f;
    const QString jsonPath = projectDir + QStringLiteral("/mcupack/mcu_project.json");
    f.project = McuProject::read(jsonPath);
    if (!f.project.valid) {
        f.error = Tr::tr("这不是 McuPack 生成的工程（%1：%2）")
                      .arg(QDir::toNativeSeparators(jsonPath),
                           f.project.error.isEmpty() ? Tr::tr("读不到") : f.project.error);
        return f;
    }

    QString err;
    const QString partitionsC = readTextFile(projectDir + QStringLiteral("/src/partitions.c"), &err);
    if (partitionsC.isEmpty()) {
        f.error = err.isEmpty() ? Tr::tr("该工程未启用分区（src/partitions.c 不存在），无可调整项")
                                : err;
        return f;
    }
    f.partitions = parseGeneratedPartitionTable(partitionsC, &err);
    if (f.partitions.isEmpty()) {
        f.error = Tr::tr("解析 src/partitions.c 失败：%1").arg(err);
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

    // 结构规则（v2.67 定盘）：类型不可改（名字大小写不敏感）；顺序与几何自由
    //（行序 = 地址序，重排即位置调整）；允许新增 boot/app/param（上限 BOOT≤2 /
    // App≤2 由校验器把关）与删除（至少保留 1 BOOT + 1 APP——UI 守卫拦截，
    // 编排层不能信任调用方，这里再验一道）。（对话框已锁类型/名字列）
    for (const OtaPartition &old : facts.partitions) {
        const OtaPartition *now = nullptr;
        for (const OtaPartition &p : newPartitions) {
            if (p.name.compare(old.name, Qt::CaseInsensitive) == 0) {
                now = &p;
                break;
            }
        }
        if (now && now->kind != old.kind)
            return fail(Tr::tr("分区 %1 的类型变了：类型变化要重新生成工程")
                            .arg(old.name));
    }
    {
        // 删除守卫（UI 已拦，编排层不信任调用方）：多 target 产物链的最小形态
        int bootCount = 0;
        int appCount = 0;
        for (const OtaPartition &p : newPartitions) {
            if (p.kind == OtaPartitionKindBoot)
                ++bootCount;
            else if (p.kind == OtaPartitionKindApp)
                ++appCount;
        }
        if (bootCount == 0 || appCount == 0)
            return fail(Tr::tr("至少要保留 1 个 BOOT 分区与 1 个 App 分区"
                               "（多 target 工程的最小形态）"));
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
        return fail(Tr::tr("还原不出发起镜像（src/partitions.h 缺 MCUPACK_ACTIVE_IMAGE 行）"));

    // 启动镜像分区被删除（v2.67 删除开放）：回落到第一个 BOOT，没有 BOOT 才
    // 回落第一个 App——再没有就是上面的删除守卫拦下来的形态
    const auto activeExists = [&newPartitions](const QString &name) {
        for (const OtaPartition &p : newPartitions) {
            if (p.name.compare(name, Qt::CaseInsensitive) == 0)
                return true;
        }
        return false;
    };
    if (!activeExists(activeImage)) {
        for (const OtaPartition &p : newPartitions) {
            if (p.kind == OtaPartitionKindBoot) {
                activeImage = p.name;
                break;
            }
        }
        if (!activeExists(activeImage)) {
            for (const OtaPartition &p : newPartitions) {
                if (p.kind == OtaPartitionKindApp) {
                    activeImage = p.name;
                    break;
                }
            }
        }
    }

    const Domain::PartitionLayout layout = toLayout(newPartitions, activeImage);
    QString vError;
    if (!Domain::PartitionLayoutValidator::validate(layout, device, &vError))
        return fail(Tr::tr("分区布局不合法：%1").arg(vError));

    AdjustPartitionsPlan plan;

    // M68-③ 配套（L4 实测 stm321038888）：调整允许新增分区，参数区从无到有是
    // 唯一的形态跃迁——partitions.h 随新布局定义 MCUPACK_RT_BASE，main.c 的
    // 运行期表分支被激活，boot 必须链上运行期表实现件（partition_store.c +
    // F1 Flash 驱动）。生成器/升级流程都有这一层，调整此前漏了 → 链接报
    // mcupack_rt_load 未定义。这里补齐两件事：
    // ①缺实现件补实现件（partition_store.c 与布局无关，内容恒定，覆盖写幂等）；
    // ②CMakeLists 缺引用补引用（多 target 重渲染注入 boot 源 / 单 target 定点补行）。
    const bool hasParamNew = hasParamPartition(newPartitions);
    const bool hasParamOld = hasParamPartition(facts.partitions);
    if (hasParamNew) {
        const QString headerName = QFileInfo(device.compileHeader).fileName();
        // F11-4：F1 的 partition_flash_f1.c 模板会把这个头名拼进 #include，
        // 空值会生成 `#include ""` 直接编译失败。build_upgrade_artifacts 同场景
        // 已有这道校验，调整路径不能漏（chip_catalog 证实存在无头的 pack 描述）。
        if (familyTraitsFor(device.name).key == QLatin1String("f1")
            && headerName.isEmpty())
            return fail(Tr::tr("器件描述里没有 compileHeader，无法生成 F1 运行期 Flash 驱动"));
        for (const QString &rel : rtTableSourceFiles(device)) {
            if (QFileInfo::exists(QDir(projectDir).filePath(rel)))
                continue;
            plan.files.append(
                {rel, rel.endsWith(QLatin1String("partition_flash_f1.c"))
                          ? ProjectRenderer::partitionFlashF1Source(headerName)
                          : ProjectRenderer::partitionStoreSource()});
        }
    }
    // D20：读失败不再静默吞——空串可能是"文件不存在/读不了"而非"没有"，
    // 下面的 cmakeMissingRt/cmakeStaleRt 都以 !cmakeText.isEmpty() 为前提，
    // 静默继续 = 参数区跃迁补丁整体跳过，落盘产物缺 rt 源挂载（编不过）。
    // 分区工程由生成器产出、CMakeLists.txt 必在，fail-safe 拦停。
    QString cmakeReadError;
    const QString cmakeText =
        readTextFile(projectDir + QStringLiteral("/CMakeLists.txt"), &cmakeReadError);
    if (cmakeText.isEmpty()) {
        return fail(cmakeReadError.isEmpty()
                        ? Tr::tr("CMakeLists.txt 为空（损坏？），拒绝自动调整分区")
                        : Tr::tr("读 CMakeLists.txt 失败：%1").arg(cmakeReadError));
    }
    const bool cmakeMissingRt = hasParamNew && !cmakeText.isEmpty()
                                && !cmakeText.contains(QStringLiteral("src/partition_store.c"));
    // 反向跃迁（v2.67 删除开放）：参数区被删而 CMakeLists 还挂着运行期表源
    // ——partitions.h 不再定义 MCUPACK_RT_BASE，main.c 的 rt 分支关闭，挂着
    // 的 partition_store.c 会因宏缺失编不过（生成物只会加不会自己摘）
    const bool cmakeStaleRt = !hasParamNew && hasParamOld && !cmakeText.isEmpty()
                              && cmakeText.contains(QStringLiteral("src/partition_store.c"));

    // 新布局的「合法 ld 集合」（失效扫除的比对基准，v2.72）：多 target =
    // specsNew 逐 target 一份；单 target = mcu_project.json link.script 一份
    QStringList expectedLds;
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
            return fail(Tr::tr("多 target 工程必须至少一个 BOOT 与一个 App 分区"
                               "（工程现状与布局不符）"));
        for (const auto &spec : specsNew)
            expectedLds << QStringLiteral("ld/") + spec.target + QStringLiteral(".ld");
        QString ldError;
        for (const auto &spec : specsNew) {
            const QString ld = Domain::LdScriptBuilder::buildForLayout(
                device, layoutFor(spec.partitionName), &ldError, facts.project.stackSize,
                facts.project.heapSize, facts.project.ramSizeOverride, facts.project.useRam2);
            if (ld.isEmpty())
                return fail(Tr::tr("生成链接脚本失败：%1").arg(ldError));
            plan.files.append({QStringLiteral("ld/") + spec.target + QStringLiteral(".ld"), ld});
        }

        // target 集变化（新增 BOOT/App 引入改名/加目标）或参数区新加而 CMakeLists
        // 缺运行期表源 → CMakeLists 必须重渲染；boot target 改名时 json 的
        // link.script 同步，layout 段同步现状。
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
        if (oldNames != newNames || cmakeMissingRt || cmakeStaleRt) {
            // 删除 target 的 ld 进 deletes（ld/<t>.ld 只在 target 存在时有意义，
            // 残留文件会让用户误以为目标还在）
            for (const auto &s : specsOld) {
                if (!newNames.contains(s.target))
                    plan.deletes << QStringLiteral("ld/") + s.target + QStringLiteral(".ld");
            }
            QString cmakeError;
            const QString cmakeLists = rerenderMultiTargetCMakeLists(
                projectDir, facts, specsNew, specsOld,
                cmakeMissingRt ? rtTableSourceFiles(device) : QStringList(),
                cmakeStaleRt ? rtTableSourceFiles(device) : QStringList(), &cmakeError);
            if (cmakeLists.isEmpty())
                return fail(cmakeError);
            plan.files.append({QStringLiteral("CMakeLists.txt"), cmakeLists});
        }

        // F11-2：JSON 同步不能只在 target 集变化时做——只改分区大小/基址时，
        // 新 ld / partitions.h / partitions.c 已落盘，若不同步 layout 段，工程
        // 存档的布局就与实际编译期事实分叉。无段的老工程不主动新增（保持既有
        // 前向兼容口径）；link.script 与 layout 都没变则整份不写，避免无谓
        // touch 触发 CMake 重新配置。
        {
            const QString jsonPath = QLatin1String(McuPack::App::kMcuProjectJsonRelPath);
            const QString jsonText =
                readTextFile(projectDir + QLatin1Char('/') + jsonPath, &ldError);
            if (jsonText.isEmpty())
                return fail(ldError.isEmpty() ? Tr::tr("mcupack/mcu_project.json 为空")
                                              : ldError);
            QJsonParseError jErr{};
            QJsonDocument jsonDoc = QJsonDocument::fromJson(jsonText.toUtf8(), &jErr);
            if (jErr.error != QJsonParseError::NoError || !jsonDoc.isObject())
                return fail(Tr::tr("mcupack/mcu_project.json 不是合法 JSON：%1")
                                .arg(jErr.errorString()));
            QJsonObject jsonRoot = jsonDoc.object();
            QJsonObject link = jsonRoot.value(QStringLiteral("link")).toObject();
            const QString wantScript = QStringLiteral("ld/%1.ld").arg(bootTarget);
            bool jsonChanged = false;
            if (link.value(QStringLiteral("script")).toString() != wantScript) {
                link.insert(QStringLiteral("script"), wantScript);
                jsonRoot.insert(QStringLiteral("link"), link);
                jsonChanged = true;
            }
            if (jsonRoot.contains(QStringLiteral("layout"))) {
                const QJsonObject freshLayout = layoutSectionToJson(layout, true);
                if (jsonRoot.value(QStringLiteral("layout")) != QJsonValue(freshLayout)) {
                    jsonRoot.insert(QStringLiteral("layout"), freshLayout);
                    jsonChanged = true;
                }
            }
            if (jsonChanged) {
                jsonDoc.setObject(jsonRoot);
                plan.files.append(
                    {jsonPath,
                     QString::fromUtf8(jsonDoc.toJson(QJsonDocument::Indented))
                         .replace(QStringLiteral("\n"), QStringLiteral("\r\n"))});
            }
        }
    } else {
        // 单 target：ld 文件名跟 mcu_project.json 的 link.script（不改名 = preset/CMake 零变动）
        const QString ldFile = QFileInfo(facts.project.ldScript).fileName();
        if (ldFile.isEmpty())
            return fail(Tr::tr("mcu_project.json 的 link.script 为空，无法重挂链接脚本"));
        QString ldError;
        const QString ld = Domain::LdScriptBuilder::buildForLayout(
            device, layout, &ldError, facts.project.stackSize, facts.project.heapSize,
            facts.project.ramSizeOverride, facts.project.useRam2);
        if (ld.isEmpty())
            return fail(Tr::tr("生成链接脚本失败：%1").arg(ldError));
        plan.files.append({QStringLiteral("ld/") + ldFile, ld});
        expectedLds << QStringLiteral("ld/") + ldFile;
        // 单 target 的参数区跃迁：CMakeLists 不重渲染（target 名不变），只定点
        // 补缺失的运行期表源行（参数区新增）/摘失效的运行期表源行（参数区删除）
        if (cmakeMissingRt) {
            bool changed = false;
            const QString edited = insertMissingSourcesIntoSingleCMake(
                cmakeText, rtTableSourceFiles(device), &changed);
            if (edited.isEmpty())
                return fail(Tr::tr("CMakeLists.txt 里找不到 "
                                   "add_executable(${PROJECT_NAME} 块，"
                                   "无法补运行期表源；请重新生成工程"));
            if (changed)
                plan.files.append({QStringLiteral("CMakeLists.txt"), edited});
        } else if (cmakeStaleRt) {
            bool changed = false;
            const QString edited = removeSourcesFromSingleCMake(
                cmakeText, rtTableSourceFiles(device), &changed);
            if (edited.isEmpty())
                return fail(Tr::tr("CMakeLists.txt 里定位不到运行期表源行，"
                                   "无法摘除；请重新生成工程"));
            if (changed)
                plan.files.append({QStringLiteral("CMakeLists.txt"), edited});
        }
    }
    // ---- CMakeLists 兜底补丁（v2.72 存量迁移）----
    // ① RWX 静音段：早期生成物没有这段（binutils 2.39+ 每条链接刷一条
    // "LOAD segment with RWX permissions"），重渲染才会带上——这里兜底：
    // 已有补丁的（重渲染产物/已被补过）原样放过，缺的定点插入。在分支里
    // 已写过的 CMakeLists 最新文本上补，没写过的用盘上原文。
    {
        int cmakeEntry = -1;
        for (int i = 0; i < plan.files.size(); ++i) {
            if (plan.files.at(i).relativePath == QLatin1String("CMakeLists.txt")) {
                cmakeEntry = i;
                break;
            }
        }
        const QString baseCmake =
            cmakeEntry >= 0 ? plan.files.at(cmakeEntry).text : cmakeText;
        bool rwxChanged = false;
        const QString patched = ProjectRenderer::ensureRwxSilenceInCMake(baseCmake,
                                                                         &rwxChanged);
        if (rwxChanged) {
            if (cmakeEntry >= 0)
                plan.files[cmakeEntry].text = patched;
            else
                plan.files.append({QStringLiteral("CMakeLists.txt"), patched});
        }
    }

    // ② 失效生成物扫除：target 改名/收缩、删参数区后，盘上可能残留无人引用
    // 的 ld / rt 源（L4 实测 888 的 ld/boot.ld——加 BOOT2 后旧 boot 目标改名，
    // 残留 ld 没人清）。只扫生成器命名形态（boot(_x)?.ld / app_x.ld）且
    // CMakeLists 不再提及的文件，用户自放的 ld 一律不碰。
    QString cmakeForScan = cmakeText;
    for (const auto &f : plan.files) {
        if (f.relativePath == QLatin1String("CMakeLists.txt")) {
            cmakeForScan = f.text;   // 分支里已重写过的用最新文本比对
            break;
        }
    }
    const auto addDelete = [&plan](const QString &rel) {
        if (!plan.deletes.contains(rel))
            plan.deletes << rel;
    };
    const QRegularExpression genLdRe(
        QStringLiteral("^(boot(_[a-z])?|app_[a-z])\\.ld$"));
    const QStringList ldEntries = QDir(projectDir + QStringLiteral("/ld"))
                                      .entryList(QStringList{QStringLiteral("*.ld")},
                                                 QDir::Files);
    for (const QString &entry : ldEntries) {
        if (!genLdRe.match(entry).hasMatch())
            continue;
        const QString rel = QStringLiteral("ld/") + entry;
        if (expectedLds.contains(rel))
            continue;
        if (cmakeForScan.contains(rel))
            continue;
        addDelete(rel);
    }
    // 参数区没了且 CMakeLists 已摘引用 → 盘上的 rt 源也是死文件（生成器所有，
    // 内容恒定，留着只会误导「是不是还在用」）
    if (!hasParamNew && hasParamOld) {
        for (const QString &rel : rtTableSourceFiles(device)) {
            if (!QFileInfo::exists(QDir(projectDir).filePath(rel)))
                continue;
            if (cmakeForScan.contains(rel))
                continue;
            addDelete(rel);
        }
    }

    plan.files.append({QStringLiteral("src/partitions.h"),
                       ProjectRenderer::partitionsHeader(layout)});
    plan.files.append({QStringLiteral("src/partitions.c"),
                       ProjectRenderer::partitionsTableSource(layout)});
    return plan;
}

bool applyAdjustPartitions(const QString &projectDir, const QVector<Infra::TextFile> &files,
                           QString *error, const QStringList &deletes)
{
    if (!Infra::writeTextFiles(projectDir, files, true, error))
        return false;
    // 删除 target 的 ld 等生成物：挪成 *.adjust-del.bak 保留可恢复副本。
    // D59：rename 失败时保留原文件、不再硬删——否则备份承诺落空且原文件凭空消失
    //（残留没人引用的文件不致命，但静默丢文件不行）；挪 bak 前先清同名旧备份。
    for (const QString &rel : deletes) {
        const QString abs = QDir(projectDir).filePath(rel);
        if (!QFileInfo::exists(abs))
            continue;
        const QString bak = abs + QStringLiteral(".adjust-del.bak");
        QFile::remove(bak);
        // rename 失败则保留原文件（静默放过），绝不退化为硬删
        QFile::rename(abs, bak);
    }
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
