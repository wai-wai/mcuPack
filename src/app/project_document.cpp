// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "project_document.h"

#include "mcupacktr.h"

#include <QHash>
#include <QRegularExpression>

namespace McuPack::App {

namespace {

// 标记行识别：忽略行首空白与注释符号，靠 USER CODE BEGIN/END 关键字定位。
// 捕获组 1 = 保护区名（BEGIN/END 后到行尾，去掉尾随注释符号）。
const QRegularExpression &beginMarker()
{
    static const QRegularExpression re(QStringLiteral("USER CODE BEGIN\\s+([A-Za-z0-9_]+)"));
    return re;
}
const QRegularExpression &endMarker()
{
    static const QRegularExpression re(QStringLiteral("USER CODE END\\s+([A-Za-z0-9_]+)"));
    return re;
}

struct Region
{
    QString name;
    int beginLine = -1;   // BEGIN 行索引
    int endLine = -1;     // END 行索引
};

// 解析一个文本里的保护区。畸形（BEGIN/END 不配对、名字不符、嵌套）→ ok=false。
bool parseRegions(const QStringList &lines, QVector<Region> *out, QString *error)
{
    QVector<Region> open;   // 栈，仅允许一层（不嵌套）
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i);
        const QRegularExpressionMatch b = beginMarker().match(line);
        if (b.hasMatch()) {
            if (!open.isEmpty()) {
                *error = Tr::tr("保护区嵌套：%1 在 %2 内")
                             .arg(b.captured(1), open.last().name);
                return false;
            }
            open.append({b.captured(1), i, -1});
            continue;
        }
        const QRegularExpressionMatch e = endMarker().match(line);
        if (e.hasMatch()) {
            if (open.isEmpty() || open.last().name != e.captured(1)) {
                *error = Tr::tr("USER CODE END「%1」没有配对的 BEGIN（行 %2）")
                             .arg(e.captured(1)).arg(i + 1);
                return false;
            }
            open.last().endLine = i;   // 记录 END 行，供调用方截取区内部
            out->append(open.takeLast());
        }
    }
    if (!open.isEmpty()) {
        *error = Tr::tr("保护区 %1 缺少 USER CODE END").arg(open.last().name);
        return false;
    }
    return true;
}

// 模板 id（reg/spl/ll/hal）→ TemplateKind。与原样本的 s.id 一一对应；不认识
// 的 id 返回 false —— 宁可拒绝回填也不静默降级成 REG 生成错的模板。
bool templateKindFromId(const QString &id, TemplateKind *out)
{
    if (id == QLatin1String("reg")) {
        *out = TemplateKind::Reg;
        return true;
    }
    if (id == QLatin1String("spl")) {
        *out = TemplateKind::Spl;
        return true;
    }
    if (id == QLatin1String("ll")) {
        *out = TemplateKind::Ll;
        return true;
    }
    if (id == QLatin1String("hal")) {
        *out = TemplateKind::Hal;
        return true;
    }
    return false;
}

} // namespace

BackfillOutcome backfillRequestFromProject(const McuProject &project,
                                           const RegenerationEnvironment &env)
{
    BackfillOutcome out;
    if (!project.valid) {
        out.error = project.error.isEmpty()
                        ? Tr::tr("工程元数据无效，无法回填")
                        : project.error;
        return out;
    }

    GenerationRequest &req = out.request;
    TemplateKind kind = TemplateKind::Reg;
    if (!templateKindFromId(project.templateId, &kind)) {
        out.error = Tr::tr("模板 id「%1」不认识，无法回填（reg/spl/ll/hal 之一）")
                        .arg(project.templateId);
        return out;
    }

    // ---- 工程参数：JSON 落了啥就回填啥 ----
    req.packPath = project.devicePackPath;
    req.deviceName = project.deviceName;
    req.kind = kind;
    req.projectName = project.projectName;
    req.gccDir = project.gccDir;
    req.cpu = project.cpu;
    req.stackSize = project.stackSize;
    req.heapSize = project.heapSize;
    req.hseHz = project.hseHz;
    req.ledPort = project.ledPort;
    req.ledPin = project.ledPin;
    req.ledActiveLow = project.ledActiveLow;
    req.selectedPeripherals = project.selectedPeripherals;
    req.userDefines = project.userDefines;
    req.userIncludeDirs = project.userIncludeDirs;
    req.extraLinkFlags = project.extraLinkFlags;
    // FreeRTOS 集成（阶段三）：spec 与开关从 JSON 回填；资产根本机环境补。
    req.freertosEnabled = project.freertosEnabled;
    req.freertosSpec = project.freertosSpec;
    req.freertosDir = env.freertosDir;
    // LVGL 集成（全链路）：spec 与开关从 JSON 回填；资产根本机环境补。
    req.lvglEnabled = project.lvglEnabled;
    req.lvglSpec = project.lvglSpec;
    req.lvglDir = env.lvglDir;
    req.warnLevel = project.warnLevel.isEmpty()
                        ? QStringLiteral("all")
                        : project.warnLevel;
    req.ramSizeOverride = project.ramSizeOverride;
    req.useRam2 = project.useRam2;
    req.optLevelDebug = project.optLevelDebug;
    req.optLevelRelease = project.optLevelRelease;
    req.cStd = project.cStd;
    req.cpp = project.cpp;
    req.printfUart = project.printfUart;

    // debug 段里参与"生成"的字段（P5 六项 + M63/M3）。probeKind 是 Run 页
    // 写回的 OpenOCD 选型、不属于生成输入，不回填。
    req.debugBackend = project.debug.backend;
    req.probeSerial = project.debug.probeSerial;
    req.connectMode = project.debug.connectMode;
    req.portBase = project.debug.portBase;
    req.freezeWatchdog = project.debug.freezeWatchdog;
    req.flashVerify = project.debug.flashVerify;
    req.eraseMode = project.debug.eraseMode;
    req.debugTimeoutSec = project.debug.timeoutSec;
    req.runAfterFlash = project.debug.runAfterFlash;
    req.resetType = project.debug.resetType;
    req.startMode = project.debug.startMode;
    req.debugSpeedKhz = project.debug.speedKhz;

    // ---- 本机环境：JSON 没有，从调用方显式补 ----
    req.toolchainFile = env.toolchainFile;
    req.cmsisIncludeDir = env.cmsisIncludeDir;
    req.cubeDir = env.cubeDir;
    req.ninjaPath = env.ninjaPath;
    req.toolchainReport = env.toolchainReport;
    req.toolchainProbed = env.toolchainProbed;
    if (!env.toolchainProbed) {
        // v2.136（F6-1）：本机没有探测结果时，JSON 的 toolchain 留档就是事实来源。
        // version/capabilities 原样填回，避免再生成把这两项抹成空串/空数组；
        // 两个开关用显式值还原（不反推 capabilities，理由见 GenerationRequest 注释）。
        req.toolchainReport.compilerVersion = project.toolchainVersion;
        req.toolchainReport.capabilities = project.toolchainCapabilities;
        if (project.hasNanoNosysInJson) {
            req.useNanoNosysFromProject = true;
            req.projectUseNano = project.useNano;
            req.projectUseNosys = project.useNosys;
            out.warnings << Tr::tr("工具链 nano/nosys 开关按工程 JSON 还原（本机未探测）");
        }
    }
    // outputDir 是"再生成写到哪"，由调用方另设（不属于工程事实）；force 保持
    // 默认 false —— 再生成走新的合并路径，绝不使用全量覆盖语义。

    if (env.toolchainFile.isEmpty())
        out.warnings << Tr::tr("工程 JSON 不含工具链文件，已用调用方提供的空路径");
    if (project.debug.probeKind.isEmpty()) {
        // 说明性提示，不阻塞：probeKind 只在 Run 页消费，再生成不动它。
        out.warnings << Tr::tr("probeKind 属运行配置、不参与生成，保持工程现状");
    }

    out.ok = true;
    return out;
}

QString userCodeBeginLine(const QString &commentPrefix, const QString &name)
{
    return commentPrefix + QStringLiteral(" USER CODE BEGIN ") + name;
}

QString userCodeEndLine(const QString &commentPrefix, const QString &name)
{
    return commentPrefix + QStringLiteral(" USER CODE END ") + name;
}

MergePreservedOutcome mergePreservedRegions(const QString &newText, const QString &oldText)
{
    MergePreservedOutcome out;
    // split('\n') 末尾的换行会留下一个空串元素，join 时自动还原——不再额外补 '\n'
    const QStringList newLines = newText.split(QLatin1Char('\n'));
    const QStringList oldLines = oldText.split(QLatin1Char('\n'));

    QVector<Region> newRegions;
    QVector<Region> oldRegions;
    if (!parseRegions(newLines, &newRegions, &out.error)
        || !parseRegions(oldLines, &oldRegions, &out.error)) {
        out.text = newText;   // 畸形时安全回落：整份用新文本，绝不吞用户代码
        return out;
    }

    // 旧文本每个保护区的内部行（不含标记行本身）
    QHash<QString, QStringList> oldInner;
    for (const Region &r : oldRegions) {
        QStringList inner;
        for (int i = r.beginLine + 1; i < r.endLine; ++i)
            inner.append(oldLines.at(i));
        oldInner.insert(r.name, inner);
    }

    // 单趟重建：按新文本行走，命中新 BEGIN 就把旧区内部行接上去，跳到新 END 之后。
    // 不原地改行号，行数增减天然正确（旧区行数就是回填后的行数）。
    QStringList merged;
    QStringList newRegionNames;  // v2.135（F5-3）：新模板里的保护区名全集
    int i = 0;
    while (i < newLines.size()) {
        const QRegularExpressionMatch b = beginMarker().match(newLines.at(i));
        if (!b.hasMatch()) {
            merged.append(newLines.at(i++));
            continue;
        }
        const QString name = b.captured(1);
        newRegionNames.append(name);
        merged.append(newLines.at(i++));   // BEGIN 行用新文本（注释前缀跟随生成器）
        const auto it = oldInner.constFind(name);
        if (it != oldInner.constEnd()) {
            merged.append(it.value());     // 用户代码：用旧文本整段替换
            out.restored.append(name);
        } else {
            out.missingInNew.append(name); // 旧工程没这个区：保留新文本默认内部
        }
        // 跳过新文本该区的内部行（BEGIN 后到匹配 END 前）
        while (i < newLines.size()) {
            const QRegularExpressionMatch e = endMarker().match(newLines.at(i));
            if (e.hasMatch() && e.captured(1) == name) {
                merged.append(newLines.at(i++));   // END 行也用新文本
                break;
            }
            ++i;   // 新区内部丢弃（有 old 时已被替换，无 old 时旧工程本就没有用户代码）
        }
    }

    // v2.135（F5-3）：旧文本有、新模板没有的保护区——用户行无处回填，静默丢弃风险。
    // 单趟重建只按新文本走，这类区不会进 restored/missingInNew，必须单独记下让
    // plan 层告警（原审核把 missingInNew 误认成此语义，实际它记的是新有旧无）。
    for (const Region &r : oldRegions) {
        if (!newRegionNames.contains(r.name)) {
            out.droppedFromNew.append(r.name);
            // v2.137（F6-2）：连同行内容一起带出，plan 层才能把用户代码抢救到备份文件
            out.droppedRegions.append({r.name, oldInner.value(r.name)});
        }
    }

    out.text = merged.join(QLatin1Char('\n'));
    out.ok = true;
    return out;
}

} // namespace McuPack::App
