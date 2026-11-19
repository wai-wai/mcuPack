// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "build_upgrade_artifacts.h"

#include "project_layout_record.h"
#include "project_renderer.h"
#include "template_catalog.h"

#include "partition_upgrade.h"
#include "partitions.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>

namespace McuPack::App {

namespace {

QString readText(const QString &path, QString *error)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("读 %1 失败：%2").arg(QDir::toNativeSeparators(path),
                                                          in.errorString());
        return {};
    }
    return QString::fromUtf8(in.readAll());
}

// 生成器输出的是多行块；这里只认这种形状，单行手写块解析不出来就报人话，
// 不猜、不把后面的语句误当成源清单。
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

// D5：blockLines 遇到"marker 与 ')' 同行"的单行手写形式会返回空串，调用方若以
// 空串判"没有该块"就会静默丢掉 defines/include 目录（器件宏/头目录消失且不提示）。
// 这里单独探测单行形式，让 defines/include 也能按 add_executable 同口径 fail-safe。
bool hasSingleLineBlock(const QString &text, const QString &marker)
{
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines)
        if (line.contains(marker) && line.contains(QLatin1Char(')')))
            return true;
    return false;
}

QString crlf(const QJsonDocument &doc)
{
    return QString::fromUtf8(doc.toJson(QJsonDocument::Indented))
        .replace(QStringLiteral("\n"), QStringLiteral("\r\n"));
}

QJsonDocument parseJson(const QString &text, const QString &path, QString *error)
{
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("%1 不是合法 JSON 对象（偏移 %2）：%3")
                         .arg(path).arg(err.offset).arg(err.errorString());
        return {};
    }
    return doc;
}

// 单 target 生成物里由生成器/编排层负责的固定清单，不能当成 vendor 源搬进 app 目标。
bool isFixedSource(const QString &line)
{
    static const QSet<QString> fixed = {
        QStringLiteral("src/user/main.c"), QStringLiteral("src/user/main.cpp"),
        QStringLiteral("src/startup.c"), QStringLiteral("src/system_clock.c"),
        QStringLiteral("src/syscalls.c"),
        QStringLiteral("src/partitions.c"), QStringLiteral("src/partition_store.c"),
        QStringLiteral("src/partition_flash_f1.c"),
        QStringLiteral("${MCU_USER_SOURCES}"), QStringLiteral("${MCU_USER_CPP_SOURCES}"),
    };
    return fixed.contains(line);
}

} // namespace

UpgradeArtifactsResult buildUpgradeArtifacts(const QString &projectDir,
                                              const Domain::DeviceDescriptor &device,
                                              const QVector<Domain::MemoryPartition> &target)
{
    UpgradeArtifactsResult out;
    const auto fail = [&out](const QString &msg) {
        out.error = msg;
        return out;
    };

    // 现状与目标结构都用既有事实/纯函数判，不自己再写一套规则。
    const UpgradeFacts facts = readUpgradeFacts(projectDir);
    if (!facts.ok)
        return fail(facts.error);
    const Domain::StructureUpgradePlan structure =
        Domain::planStructureUpgrade(facts.structure, target);
    if (!structure.check.ok)
        return fail(structure.check.error);

    // 第 4 项：目标可带 1 个参数区。有 PARAM 就按生成器同口径把运行期表读/写实现
    // 挂到 boot + app 双侧（M70-⑤：app 侧 confirm/switch_to 写表），F1 家族再带
    // 内置 Flash 驱动。
    bool hasParam = false;
    QString paramName;
    for (const Domain::MemoryPartition &p : structure.layout) {
        if (p.kind == Domain::PartitionKind::Param) {
            hasParam = true;
            paramName = p.name;
            break;
        }
    }
    const bool isF1 = familyTraitsFor(device.name).key == QLatin1String("f1");

    const QString jsonPath = projectDir + QStringLiteral("/mcupack/mcu_project.json");
    const McuProject project = McuProject::read(jsonPath);
    if (!project.valid)
        return fail(QStringLiteral("工程 JSON 读不回来：%1").arg(project.error));

    const QString cmakePath = projectDir + QStringLiteral("/CMakeLists.txt");
    const QString presetsPath = projectDir + QStringLiteral("/CMakePresets.json");
    QString readError;
    const QString cmakeText = readText(cmakePath, &readError);
    if (cmakeText.isEmpty())
        return fail(readError.isEmpty() ? QStringLiteral("CMakeLists.txt 为空") : readError);
    const QString presetsText = readText(presetsPath, &readError);
    if (presetsText.isEmpty())
        return fail(readError.isEmpty() ? QStringLiteral("CMakePresets.json 为空") : readError);
    const QString jsonText = readText(jsonPath, &readError);
    if (jsonText.isEmpty())
        return fail(readError.isEmpty() ? QStringLiteral("mcu_project.json 为空") : readError);

    // ---- 工程名：project() 是权威；旧工程缺这一行时退回 JSON 的 projectName ----
    QString projectName;
    const QRegularExpression projectRe(
        QStringLiteral("^project\\(\\s*([A-Za-z_][A-Za-z0-9_\\-]*)"),
        QRegularExpression::MultilineOption);
    const QRegularExpressionMatch match = projectRe.match(cmakeText);
    if (match.hasMatch())
        projectName = match.captured(1);
    if (projectName.isEmpty())
        projectName = project.projectName;
    if (projectName.isEmpty())
        return fail(QStringLiteral("确定不了工程名（CMakeLists.txt 缺 project()，"
                                   "mcu_project.json 也没有 projectName）"));

    // ---- 从现有单 target CMakeLists 抽出三份上下文，交给多 target 渲染器 ----
    const QStringList exeBlock = blockLines(
        cmakeText, QStringLiteral("add_executable(${PROJECT_NAME}"));
    if (exeBlock.isEmpty())
        return fail(QStringLiteral("解析不出单 target 的 add_executable(${PROJECT_NAME} ...) 块；"
                                   "CMakeLists.txt 可能被手工改过，为避免丢失配置，本次升级放弃"));
    QStringList appExtraSources;
    for (const QString &line : exeBlock) {
        // D5：带引号源行（旧版手写 "src/xxx.c"）剥引号再判后缀，否则endsWith(".c")
        // 落空、整行丢失；生成器标准输出不带引号，这一步对它是 no-op。
        QString src = line.trimmed();
        if (src.size() >= 2 && src.startsWith(QLatin1Char('"')) && src.endsWith(QLatin1Char('"')))
            src = src.mid(1, src.size() - 2);
        if (!isFixedSource(src) && (src.endsWith(QLatin1String(".c"))
                                    || src.endsWith(QLatin1String(".cpp"))
                                    || src.startsWith(QLatin1String("${"))))
            appExtraSources << src;
    }

    // D5：单行形式的 include/defines 块会让 blockLines 返回空串→头目录/器件宏静默消失。
    // 原文含该块却单行写法时 fail-safe 放弃，不猜、不带病升级。
    if (hasSingleLineBlock(cmakeText,
                           QStringLiteral("target_include_directories(${PROJECT_NAME} PRIVATE"))
        || hasSingleLineBlock(cmakeText,
                              QStringLiteral("target_compile_definitions(${PROJECT_NAME} PRIVATE")))
        return fail(QStringLiteral("CMakeLists.txt 的 include / defines 块是单行写法，"
                                   "升级解析不出芯片配置，为避免丢失器件宏与头目录，本次升级放弃"));

    const QString prefix = QStringLiteral("${CMAKE_CURRENT_SOURCE_DIR}/");
    QStringList includeDirs;
    for (const QString &line : blockLines(
             cmakeText, QStringLiteral("target_include_directories(${PROJECT_NAME} PRIVATE"))) {
        // A10：新版模板把头目录引起来（防空格/注入），旧版裸写——两种格式都要读回来，
        // 否则「先生成 → 再升级」会把带引号的整行当路径，又被白名单拒掉。
        QString dir = line.trimmed();
        if (dir.size() >= 2 && dir.startsWith(QLatin1Char('"')) && dir.endsWith(QLatin1Char('"')))
            dir = dir.mid(1, dir.size() - 2);
        if (dir == prefix + QStringLiteral("include"))
            continue;
        includeDirs << (dir.startsWith(prefix) ? dir.mid(prefix.size()) : dir);
    }
    // partitions.h 落在 src/，boot 跳转样板和用户代码都直接 include 它。
    if (!includeDirs.contains(QStringLiteral("src")))
        includeDirs << QStringLiteral("src");

    QStringList defines;
    for (const QString &line : blockLines(
             cmakeText, QStringLiteral("target_compile_definitions(${PROJECT_NAME} PRIVATE"))) {
        // 多 target 版由 slotNames 逐 target 生成，不能沿用单 target 那一条。
        if (!line.startsWith(QStringLiteral("MCUPACK_SLOT_NAME=")))
            defines << line;
    }

    // ---- 两份 JSON：只动一个键，其余原样保留 ----
    QString jsonError;
    QJsonDocument presetsDoc = parseJson(presetsText, QStringLiteral("CMakePresets.json"),
                                         &jsonError);
    if (presetsDoc.isNull())
        return fail(jsonError);
    QJsonObject presetsRoot = presetsDoc.object();
    QJsonArray presets = presetsRoot.value(QStringLiteral("configurePresets")).toArray();
    if (presets.isEmpty())
        return fail(QStringLiteral("CMakePresets.json 里没有 configurePresets，"
                                   "无法确定哪些 preset 挂了全局链接脚本"));
    int removedLdKeys = 0;
    QJsonArray newPresets;
    for (const QJsonValue &value : std::as_const(presets)) {
        QJsonObject preset = value.toObject();
        QJsonObject cache = preset.value(QStringLiteral("cacheVariables")).toObject();
        // 不依赖 QJsonObject::remove 的返回值（Qt5/Qt6 签名不同），先判存在再删。
        if (cache.contains(QStringLiteral("MCU_LD_SCRIPT"))) {
            cache.remove(QStringLiteral("MCU_LD_SCRIPT"));
            ++removedLdKeys;
        }
        preset.insert(QStringLiteral("cacheVariables"), cache);
        newPresets.append(preset);
    }
    presetsRoot.insert(QStringLiteral("configurePresets"), newPresets);
    presetsDoc.setObject(presetsRoot);

    QJsonDocument jsonDoc = parseJson(jsonText, QStringLiteral("mcupack/mcu_project.json"),
                                      &jsonError);
    if (jsonDoc.isNull())
        return fail(jsonError);
    QJsonObject jsonRoot = jsonDoc.object();
    QJsonObject link = jsonRoot.value(QStringLiteral("link")).toObject();
    if (!link.contains(QStringLiteral("script")))
        return fail(QStringLiteral("mcupack/mcu_project.json 缺 link.script，"
                                   "无法判定旧链接脚本路径"));
    link.insert(QStringLiteral("script"), QStringLiteral("ld/boot.ld"));
    jsonRoot.insert(QStringLiteral("link"), link);
    // 第 4 项：把目标布局与启动镜像回写进可选 layout 段（子版本 mcupack-layout/1）。
    // 顶层 schema 仍是 mcupack/1 —— 老读取端忽略未知段，不被升版挡在门外。
    Domain::PartitionLayout layoutRecord;
    layoutRecord.partitions = structure.layout;
    layoutRecord.activeImage = structure.activeImage;
    jsonRoot.insert(QStringLiteral("layout"), layoutSectionToJson(layoutRecord, true));
    jsonDoc.setObject(jsonRoot);

    // ---- 器件头文件名：bootMainSource 的 #include 要用 ----
    const QString deviceHeader = QFileInfo(device.compileHeader).fileName();
    if (deviceHeader.isEmpty())
        return fail(QStringLiteral("器件描述里没有 compileHeader，"
                                   "无法确定 src/boot/main 要包含哪个器件头"));

    // v2.66 泛化：target 列表由布局现状动态推导（升级目标固定 1 boot + 2 app，
    // specs 即 boot/app_a/app_b；将来放宽目标结构时这里无需再改）
    const QVector<ProjectRenderer::MultiTargetSpec> specs =
        ProjectRenderer::multiTargetSpecs([&] {
            Domain::PartitionLayout l;
            l.partitions = structure.layout;
            l.activeImage = structure.activeImage;
            return l;
        }());

    // 与 project_generator.cpp:700-730 同源：分区表恒归 boot；有参数区再加运行期表
    // 读/写实现，F1 家族补内置 Flash 驱动（强符号覆盖 store 的 weak 钩子）。
    QStringList bootExtraSources{QStringLiteral("src/partitions.c")};
    if (hasParam) {
        // M70-⑤：rt 实现件 boot + app 双侧都挂——app 侧 confirm/switch_to 也要
        // 写表（store.c 引用编译期分区表，partitions.c 连带双侧；生成器同口径）
        const QStringList rtSources = [isF1] {
            QStringList s{QStringLiteral("src/partition_store.c")};
            if (isF1)
                s << QStringLiteral("src/partition_flash_f1.c");
            return s;
        }();
        bootExtraSources << rtSources;
        appExtraSources << QStringLiteral("src/partitions.c") << rtSources;
    }
    const QString cmakeLists = ProjectRenderer::cmakeListsMultiTargetSource(
        projectName, defines, includeDirs, bootExtraSources, appExtraSources, specs,
        project.cpp, project.gccDir);

    out.artifacts.files = {
        Infra::TextFile{QStringLiteral("CMakeLists.txt"), cmakeLists},
        Infra::TextFile{QStringLiteral("CMakePresets.json"), crlf(presetsDoc)},
        Infra::TextFile{QStringLiteral("mcupack/mcu_project.json"), crlf(jsonDoc)},
    };
    out.artifacts.deviceHeader = deviceHeader;
    out.notes << QStringLiteral("目标结构：1 BOOT + 2 App%1，启动镜像 = %2")
                     .arg(hasParam ? QStringLiteral(" + 参数区 %1（运行期活动镜像表）").arg(paramName)
                                   : QStringLiteral("（无参数区）"),
                          structure.bootName);
    if (hasParam) {
        out.notes << QStringLiteral("参数区 %1：boot 与 app 目标都挂 src/partition_store.c%2"
                                    "（M70-⑤：app 侧可调 mcupack_rt_confirm/switch_to 写表）")
                         .arg(paramName,
                              isF1 ? QStringLiteral(" + src/partition_flash_f1.c（F1 Flash 驱动）")
                                   : QString());
    }
    out.notes << QStringLiteral("从现有 CMakeLists.txt 复原：%1 条器件宏、%2 条头目录、%3 个附加源文件")
                     .arg(defines.size()).arg(includeDirs.size()).arg(appExtraSources.size());
    out.notes << QStringLiteral("CMakePresets.json：移除 %1 处 MCU_LD_SCRIPT（多 target 三份 ld 各挂各的），其余原样")
                     .arg(removedLdKeys);
    out.notes << QStringLiteral("mcu_project.json：link.script %1 → ld/boot.ld；"
                                "新增 layout 段回写布局/启动镜像/多 target 标记（%2），其余字段原样")
                     .arg(project.ldScript, layoutSchemaId());
    out.notes << QStringLiteral("顶层 schema 保持 mcupack/1：layout 段带自己的子版本，"
                                "现有读取端忽略未知段，不会因升版拒绝工程");
    out.notes << QStringLiteral("用户代码 src/user/ → src/app/ 只搬不改；旧链接脚本 %1 将被删除（若存在）")
                     .arg(project.ldScript);
    out.ok = true;
    return out;
}

} // namespace McuPack::App
