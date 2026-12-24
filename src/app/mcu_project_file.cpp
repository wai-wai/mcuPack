// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcu_project_file.h"

#include "mcupacktr.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonObject>
#include <QJsonValue>
#include <QSaveFile>
#include <QVariant>

#include <cmath>

namespace McuPack::App {

namespace {

QString toSlash(QString s)
{
    return s.replace(QLatin1Char('\\'), QLatin1Char('/'));
}

// 保守物理上界：解析端拿不到器件的 RAM / 时钟规格（那要读 pack，属 M4 的
// schema 校验），这里只负责把"明显非法"挡掉，不误拒合法老工程。
constexpr quint32 kFieldMaxBytes = 64u * 1024u * 1024u;   // 64 MiB
const U32FieldSpec kStackField{"stackSize", 512u, kFieldMaxBytes, 0u};
const U32FieldSpec kHeapField{"heapSize", 0u, kFieldMaxBytes, 0u};
const U32FieldSpec kRamOverrideField{"ramSizeOverride", 0u, kFieldMaxBytes, 0u};
// hseHz: 0 = 用 HSI；非零上界放宽到 100 MHz（评审原文 4M..32M，但收紧会误拒
// 25 MHz 之外合法的老工程时钟配置，理由写进主规划 §6.6.16）。
const U32FieldSpec kHseField{"hseHz", 0u, 100000000u, 0u};
// interrupts: 外设中断数量，仅为报告展示字段（生成时从 pack vectors 重算，
// 不参与链接产物）。保守上界 65535——Cortex-M 向量表远小于此；缺键回退 0
// 兼容 v2.22 之前的旧工程，与 ledPin 缺省 -1 的口径各自独立。
const U32FieldSpec kInterruptCountField{"interrupts", 0u, 65535u, 0u};

// O1：与其余数值字段同口径——interrupts 非法值（负数/小数/越界/非数字）报人话，
// 不在 parse 内静默变 0；抽成自由函数守住 parse 的 120 行护栏。
bool readInterruptCount(const QJsonObject &rt, McuProject *p)
{
    const U32FieldResult r = readU32Field(rt, kInterruptCountField, QStringLiteral("runtime"));
    if (!r.ok) {
        p->error = r.error;
        return false;
    }
    p->interruptCount = static_cast<int>(r.value);
    return true;
}

// v2.124（M4-1）：顶层四个字符串数组字段回读。抽成自由函数而非 parse 内 lambda，
// 一是守住 parse 的 120 行护栏，二是"键存在但不是数组 → 空"的口径集中一处。
// 老工程缺键 → 空列表，与生成端"没勾选"同义。
QStringList readStringListField(const QJsonObject &root, const QString &key)
{
    QStringList out;
    const QJsonValue v = root.value(key);
    if (!v.isArray())
        return out;
    // Qt 6 没有 QJsonArray::toStringList()——逐项取字符串，非字符串项跳过
    for (const QJsonValue &item : v.toArray()) {
        if (item.isString())
            out.append(item.toString());
    }
    return out;
}

// v2.124（M4-1）：debug 段解析抽成自由函数，既内聚又把 parse() 压回 120 行护栏。
// 老工程没有 debug 段时保留结构体默认值，不报错。
void parseDebugSection(McuProject &p, const QJsonObject &dbg)
{
    if (dbg.isEmpty())
        return;
    p.debug.backend = dbg.value(QStringLiteral("backend")).toString(p.debug.backend);
    p.debug.probeSerial = dbg.value(QStringLiteral("probeSerial")).toString();
    p.debug.connectMode = dbg.value(QStringLiteral("connectMode")).toString();
    p.debug.probeKind = dbg.value(QStringLiteral("probeKind")).toString();
    p.debug.portBase = dbg.value(QStringLiteral("portBase")).toInt(p.debug.portBase);
    p.debug.freezeWatchdog = dbg.value(QStringLiteral("freezeWatchdog")).toBool(true);
    p.debug.flashVerify = dbg.value(QStringLiteral("flashVerify")).toBool(true);
    p.debug.eraseMode = dbg.value(QStringLiteral("eraseMode")).toString(p.debug.eraseMode);
    p.debug.timeoutSec = dbg.value(QStringLiteral("timeoutSec")).toInt(p.debug.timeoutSec);
    p.debug.runAfterFlash = dbg.value(QStringLiteral("runAfterFlash")).toBool(false);
    p.debug.resetType = dbg.value(QStringLiteral("resetType")).toString(p.debug.resetType);
    // v2.114（M3 attach）：读新键 startMode；老工程没这个键时从 runAfterFlash
    // 推导（true→run / false→halt），确保老工程行为逐字节不变。
    const QString mode = dbg.value(QStringLiteral("startMode")).toString();
    p.debug.startMode = mode.isEmpty()
                            ? (p.debug.runAfterFlash ? QStringLiteral("run")
                                                     : QStringLiteral("halt"))
                            : mode;
    // v2.115（M3 适配器速率）：缺键 → 0（后端默认，老工程行为不变）。
    // 非法值不在这里钳——infra 拼命令时过 clampSpeedKhz 统一收口。
    p.debug.speedKhz = dbg.value(QStringLiteral("speedKhz")).toInt(0);
}

// v2.167（M7-②）：顶层 projectName 读取 + 旧工程目录名派生兜底。v2.22 之前的
// 旧工程顶层没有 projectName——先尝试从目录名派生；派生失败（目录名没有可用
// ASCII 成分）才维持原拒绝口径：Run 配置要靠它拼 <构建目录>/<projectName> 找产物。
// 抽成自由函数（同 readStringListField / parseDebugSection 款）把 parse() 压回
// 120 行护栏。返回空 ⟺ *error 已置。
QString resolveProjectName(const QJsonObject &root, const QString &fallbackName,
                           QString *error)
{
    const QString name = root.value(QStringLiteral("projectName")).toString();
    if (!name.isEmpty())
        return name;
    const QString derived =
        fallbackName.isNull() ? QString() : McuProject::deriveProjectName(fallbackName);
    if (derived.isEmpty()) {
        *error = Tr::tr("顶层 projectName 为空，且无法从目录名派生"
                        "（v2.22 之前生成的旧工程，用当前生成器重生成一次）");
        return QString();
    }
    return derived;
}

// FreeRTOS 集成（阶段三）：freertos 段落档回读。缺段 = 未启用（老工程零回归）；
// 段在但 core/heap 字符串非法 → 保持默认 spec 且 enabled=false（人话不阻塞 parse，
// 真正合法性由生成器 planFreeRtosComponent 校验）。抽 helper 把 parse 压回 120 行护栏。
void parseFreertosSection(McuProject &p, const QJsonObject &frt)
{
    if (frt.isEmpty())
        return;
    Domain::FreeRtosComponentSpec spec;
    Domain::FreeRtosCore core;
    Domain::FreeRtosHeap heap;
    if (!Domain::freertosCoreFromString(frt.value(QStringLiteral("core")).toString(), core)
        || !Domain::freertosHeapFromString(frt.value(QStringLiteral("heap")).toString(), heap))
        return;
    spec.core = core;
    spec.heap = heap;
    spec.cpuClockHz = frt.value(QStringLiteral("cpuClockHz")).toInt(0);
    spec.tickRateHz = frt.value(QStringLiteral("tickRateHz")).toInt(1000);
    spec.totalHeapSize = frt.value(QStringLiteral("totalHeapSize")).toInt(0);
    spec.maxPriorities = frt.value(QStringLiteral("maxPriorities")).toInt(32);
    spec.minimalStackSize = frt.value(QStringLiteral("minimalStackSize")).toInt(128);
    spec.usePreemption = frt.value(QStringLiteral("usePreemption")).toBool(true);
    spec.supportStatic = frt.value(QStringLiteral("supportStatic")).toBool(true);
    spec.supportDynamic = frt.value(QStringLiteral("supportDynamic")).toBool(true);
    spec.startScheduler = frt.value(QStringLiteral("startScheduler")).toBool(false);
    p.freertosSpec = spec;
    p.freertosEnabled = frt.value(QStringLiteral("enabled")).toBool(false);
}

// LVGL 集成（全链路）：lvgl 段落档回读。缺段 = 未启用；版本字符串非法时保持
// 默认 spec 且 enabled=false（人话不阻塞 parse，合法性由生成器 planLvglComponent 校验）。
void parseLvglSection(McuProject &p, const QJsonObject &lv)
{
    if (lv.isEmpty())
        return;
    Domain::LvglComponentSpec spec;
    spec.version = lv.value(QStringLiteral("version")).toString();
    if (!Domain::lvglKnownVersions().contains(spec.version))
        return;
    spec.horRes = quint16(lv.value(QStringLiteral("horRes")).toInt(64));
    spec.verRes = quint16(lv.value(QStringLiteral("verRes")).toInt(64));
    spec.colorDepth = quint32(lv.value(QStringLiteral("colorDepth")).toInt(16));
    spec.useDefaultTheme = lv.value(QStringLiteral("useDefaultTheme")).toBool(true);
    p.lvglSpec = spec;
    p.lvglEnabled = lv.value(QStringLiteral("enabled")).toBool(false);
}

// parse 尾部字段读取合并（把 parse() 压回 120 行护栏）。
void parseTailFields(McuProject &p, const QJsonObject &root)
{
    p.selectedPeripherals = readStringListField(root, QStringLiteral("peripherals"));
    p.userDefines = readStringListField(root, QStringLiteral("userDefines"));
    p.userIncludeDirs = readStringListField(root, QStringLiteral("userIncludeDirs"));
    p.extraLinkFlags = readStringListField(root, QStringLiteral("extraLinkFlags"));
    parseFreertosSection(p, root.value(QStringLiteral("freertos")).toObject());
    parseLvglSection(p, root.value(QStringLiteral("lvgl")).toObject());
}

} // namespace

U32FieldResult readU32Field(const QJsonObject &object, const U32FieldSpec &spec,
                            const QString &section)
{
    U32FieldResult r;
    const QString key = QString::fromLatin1(spec.key);
    const QString where = section.isEmpty() ? key : section + QLatin1Char('.') + key;
    const QJsonValue v = object.value(key);
    if (v.isUndefined()) {          // 缺键：v2.22 之前的旧工程没有这些段
        // D56 澄清：这里有意为之绕过 min 校验，不是漏网。stackSize 的
        // default=0 < min=512 是**合法兼容语义**——旧工程没写这个键，0 由
        // LdScriptBuilder::buildFor 兜底成 RAM/4（见 test_generator 的 legacy 用例）；
        // 而显式 0 被拒是"用户明确要 0 字节栈"的非法意图。两者口径不同且都有意为之。
        // 校验默认值反而会误伤全部旧工程，故保持原状、仅在此说明。
        r.value = spec.defaultValue;
        return r;
    }

    const auto fail = [&](const QString &what) {
        r.ok = false;
        r.value = spec.defaultValue;
        r.error = Tr::tr("%1 非法：%2；期望 %3..%4 的整数（缺该键时用默认 %5）")
                      .arg(where, what)
                      .arg(spec.minValue)
                      .arg(spec.maxValue)
                      .arg(spec.defaultValue);
        return r;
    };
    if (!v.isDouble())              // 字符串 / bool / 数组 / 对象 / 显式 null
        return fail(Tr::tr("不是数字（读到 \"%1\"）").arg(v.toVariant().toString()));
    const double d = v.toDouble();
    if (d < 0.0 || d > static_cast<double>(spec.maxValue) || d != std::floor(d))
        return fail(Tr::tr("读到 %1").arg(QString::number(d, 'g', 15)));
    if (d < static_cast<double>(spec.minValue))
        return fail(Tr::tr("读到 %1，小于下限").arg(QString::number(d, 'g', 15)));
    r.value = static_cast<quint32>(d);
    return r;
}

McuProject McuProject::read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        McuProject p;
        p.error = Tr::tr("打不开 %1").arg(path);
        return p;
    }
    // v2.167（M7-②）：旧工程缺顶层 projectName 时用目录名派生兜底
    return parse(file.readAll(), QFileInfo(path).absoluteDir().dirName());
}

QString McuProject::deriveProjectName(const QString &dirName)
{
    const QString trimmed = dirName.trimmed();
    QString out;
    out.reserve(trimmed.size());
    for (const QChar c : trimmed) {
        const ushort u = c.unicode();
        out += ((u >= QLatin1Char('A').unicode() && u <= QLatin1Char('Z').unicode())
                || (u >= QLatin1Char('a').unicode() && u <= QLatin1Char('z').unicode())
                || (u >= QLatin1Char('0').unicode() && u <= QLatin1Char('9').unicode())
                || u == QLatin1Char('_').unicode())
                   ? c
                   : QLatin1Char('_');
    }
    if (out.isEmpty())                  // 目录名本身就是空的
        return QString();
    if (out.front().isNumber())         // CMake/目标名不以数字开头
        out.prepend(QLatin1Char('_'));
    // 全 _（目录名没有可用的 ASCII 成分，比如纯中文）→ 派生失败
    if (QString(out).remove(QLatin1Char('_')).isEmpty())
        return QString();
    return out;
}

McuProject McuProject::parse(const QByteArray &json, const QString &fallbackName)
{
    McuProject p;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError) {
        p.error = Tr::tr("JSON 解析失败（偏移 %1）：%2")
                      .arg(err.offset)
                      .arg(err.errorString());
        return p;
    }
    if (!doc.isObject()) {
        p.error = Tr::tr("顶层不是对象");
        return p;
    }

    const QJsonObject root = doc.object();
    // Trae 需求⑦ 第 4 项：布局回写走新增的可选 layout 段（带自己的子版本），
    // 顶层 schema 保持 mcupack/1 —— 它是所有读取端的硬门槛，升到 /2 会让已部署
    // 的 IDE 插件、Run 页、调整分区与 OTA 槽整体拒绝老工程。这里只做前向兼容：
    // 将来真要升 /2 时老读取端不会被自己写出的文件挡在门外。
    const QString schema = root.value(QStringLiteral("schema")).toString();
    if (schema != QLatin1String("mcupack/1") && schema != QLatin1String("mcupack/2")) {
        p.error = Tr::tr("不是 mcupack/1 或 mcupack/2（读到 \"%1\"）").arg(schema);
        return p;
    }

    const QJsonObject dev = root.value(QStringLiteral("device")).toObject();
    p.deviceName = dev.value(QStringLiteral("name")).toString();
    p.devicePack = dev.value(QStringLiteral("pack")).toString();
    p.devicePackPath = toSlash(dev.value(QStringLiteral("packPath")).toString());
    p.cpu = dev.value(QStringLiteral("cpu")).toString();
    p.coreHeader = dev.value(QStringLiteral("coreHeader")).toString();
    p.svdPath = dev.value(QStringLiteral("svd")).toString();
    if (p.deviceName.isEmpty()) {
        p.error = Tr::tr("device.name 为空（生成的 json 不完整）");
        return p;
    }

    // v2.167（M7-②）：projectName 读取 + 旧工程目录名派生兜底，抽 helper 护住
    // parse 的 120 行护栏；返回空 ⟺ nameError 已置。
    QString nameError;
    p.projectName = resolveProjectName(root, fallbackName, &nameError);
    if (p.projectName.isEmpty()) {
        p.error = nameError;
        return p;
    }

    p.templateId = root.value(QStringLiteral("template")).toString();

    const QJsonObject tool = root.value(QStringLiteral("toolchain")).toObject();
    p.gccDir = toSlash(tool.value(QStringLiteral("gccDir")).toString());
    p.cStd = tool.value(QStringLiteral("std")).toString();
    // M49：C++ 变体标记（旧工程没这键 → false，与生成端默认一致）
    p.cpp = tool.value(QStringLiteral("language")).toString() == QLatin1String("cpp");
    p.optLevelDebug = tool.value(QStringLiteral("optLevelDebug")).toString();
    p.optLevelRelease = tool.value(QStringLiteral("optLevelRelease")).toString();
    // v2.124（M4-1）：M64-③ 警告等级回读。缺键（老工程）→ all，与生成端默认一致。
    p.warnLevel = tool.value(QStringLiteral("warnLevel")).toString(QStringLiteral("all"));

    // v2.136（F6-1）：newlib 开关与留档回读。两个 bool 必须同时显式存在才算
    // "工程事实"；缺一个按老工程处理（回退默认 true，行为逐字节不变）。
    const QJsonValue nanoV = tool.value(QStringLiteral("useNano"));
    const QJsonValue nosysV = tool.value(QStringLiteral("useNosys"));
    p.hasNanoNosysInJson = nanoV.isBool() && nosysV.isBool();
    if (p.hasNanoNosysInJson) {
        p.useNano = nanoV.toBool();
        p.useNosys = nosysV.toBool();
    }
    // version/capabilities 是写端的留档字段，回读保真——再生成若不填会让
    // JSON 里这两项被抹成空串/空数组（同一类配置漂移）。
    p.toolchainVersion = tool.value(QStringLiteral("version")).toString();
    p.toolchainCapabilities = readStringListField(tool, QStringLiteral("capabilities"));

    // v2.70 评审 A19：四个数值字段统一走带范围校验的读取。任何一个非法值都当场
    // 报人话（含字段全名与允许区间），不再静默变 0 让 HardFault 发生在几步之外。
    const auto readField = [&p](const QJsonObject &obj, const U32FieldSpec &spec,
                                const QString &section, quint32 *out) {
        const U32FieldResult res = readU32Field(obj, spec, section);
        if (!res.ok) {
            p.error = res.error;
            return false;
        }
        *out = res.value;
        return true;
    };

    const QJsonObject link = root.value(QStringLiteral("link")).toObject();
    p.ldScript = toSlash(link.value(QStringLiteral("script")).toString());
    if (!readField(link, kStackField, QStringLiteral("link"), &p.stackSize)
        || !readField(link, kHeapField, QStringLiteral("link"), &p.heapSize)
        // v2.61 ⑦：调整分区重挂 ld 要用（旧工程没这两键 → 默认值，与生成端语义一致）
        || !readField(link, kRamOverrideField, QStringLiteral("link"), &p.ramSizeOverride))
        return p;   // valid 仍为 false，error 已带人话

    p.useRam2 = link.value(QStringLiteral("useRam2")).toBool();

    const QJsonObject rt = root.value(QStringLiteral("runtime")).toObject();
    if (!readField(rt, kHseField, QStringLiteral("runtime"), &p.hseHz))
        return p;
    if (!readInterruptCount(rt, &p))
        return p;
    p.printfUart = rt.value(QStringLiteral("printfUart")).toString();
    const QJsonObject led = rt.value(QStringLiteral("led")).toObject();
    p.ledPort = led.value(QStringLiteral("port")).toString();
    p.ledPin = led.contains(QStringLiteral("pin")) ? led.value(QStringLiteral("pin")).toInt() : -1;
    p.ledActiveLow = led.value(QStringLiteral("activeLow")).toBool();

    // v2.22 之前生成的工程没有 debug 段：保留结构体默认值，不报错
    parseDebugSection(p, root.value(QStringLiteral("debug")).toObject());

    // v2.124（M4-1）四个生成参数 + FreeRTOS 段落回读（口径见 readStringListField）
    parseTailFields(p, root);

    p.valid = true;
    return p;
}

// debug 段字段名的唯一来源。生成器落盘与 Run 页写回都走这里——
// 两端各手抄一份迟早对不上（v2.23 的教训反过来用）。
QJsonObject debugSectionToJson(const McuProjectDebug &debug)
{
    QJsonObject dbg;
    dbg[QStringLiteral("backend")] = debug.backend;
    dbg[QStringLiteral("probeSerial")] = debug.probeSerial;
    dbg[QStringLiteral("connectMode")] = debug.connectMode;
    dbg[QStringLiteral("probeKind")] = debug.probeKind;
    dbg[QStringLiteral("portBase")] = debug.portBase;
    dbg[QStringLiteral("freezeWatchdog")] = debug.freezeWatchdog;
    dbg[QStringLiteral("flashVerify")] = debug.flashVerify;
    dbg[QStringLiteral("eraseMode")] = debug.eraseMode;
    dbg[QStringLiteral("timeoutSec")] = debug.timeoutSec;
    // v2.114（M3 attach）：新键 startMode 是三态真相；runAfterFlash 仍写以兼容
    // 只读旧字段的工具。startMode 显式给出时旧字段跟随归一（attach/halt→false、
    // run→true），避免两处打架；startMode 空（老工程原样回写）时保留原值。
    const bool runCompat = debug.startMode.isEmpty()
                               ? debug.runAfterFlash
                               : debug.startMode == QStringLiteral("run");
    dbg[QStringLiteral("runAfterFlash")] = runCompat;
    dbg[QStringLiteral("resetType")] = debug.resetType;
    dbg[QStringLiteral("startMode")] = debug.startMode;
    dbg[QStringLiteral("speedKhz")] = debug.speedKhz;
    return dbg;
}

bool McuProject::updateDebug(const QString &path, const McuProjectDebug &debug,
                             QString *error, const QSet<QString> &dirtyKeys)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(Tr::tr("打不开 %1").arg(path));
    QJsonParseError err{};
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    file.close();
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return fail(Tr::tr("JSON 解析失败（偏移 %1）：%2").arg(err.offset).arg(err.errorString()));

    QJsonObject root = doc.object();
    // F13-1（v2.145）：dirtyKeys 非空 = 字段级合并——以盘上 debug 段为底，仅
    // 覆盖本次真正变更的键；键名仍以 debugSectionToJson 为唯一来源（盘上没有
    // 的新键照常写入，盘上的陌生键原样保留）。空 = 全字段写回（旧语义）。
    QJsonObject fresh = debugSectionToJson(debug);
    if (!dirtyKeys.isEmpty()) {
        QJsonObject merged = root.value(QStringLiteral("debug")).toObject();
        for (const QString &key : dirtyKeys)
            if (fresh.contains(key))
                merged.insert(key, fresh.value(key));
        root.insert(QStringLiteral("debug"), merged);
    } else {
        root.insert(QStringLiteral("debug"), fresh);
    }
    doc.setObject(root);

    // QSaveFile 原子写：写一半崩了也不会留半截 json 给下次读
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        return fail(Tr::tr("写不开 %1").arg(path));
    // v2.119：write 返回值必须查——短写/磁盘满时 commit() 仍可能成功，
    // 落一个截断的 json 却报成功，下次 read 解析失败（与 pack_index.cpp:162 同款）。
    const QByteArray bytes = doc.toJson(QJsonDocument::Indented).replace("\n", "\r\n");
    if (out.write(bytes) != qint64(bytes.size()))
        return fail(Tr::tr("写入 %1 失败：%2").arg(path, out.errorString()));
    if (!out.commit())
        return fail(Tr::tr("提交 %1 失败").arg(path));
    return true;
}

} // namespace McuPack::App
