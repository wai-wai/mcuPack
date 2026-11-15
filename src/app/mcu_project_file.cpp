// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcu_project_file.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonObject>
#include <QSaveFile>

namespace McuPack::App {

namespace {

quint32 toU32(const QJsonValue &v)
{
    const double d = v.toDouble();
    return d <= 0.0 ? 0u : static_cast<quint32>(d);
}

QString toSlash(QString s)
{
    return s.replace(QLatin1Char('\\'), QLatin1Char('/'));
}

} // namespace

McuProject McuProject::read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        McuProject p;
        p.error = QStringLiteral("打不开 %1").arg(path);
        return p;
    }
    return parse(file.readAll());
}

McuProject McuProject::parse(const QByteArray &json)
{
    McuProject p;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError) {
        p.error = QStringLiteral("JSON 解析失败（偏移 %1）：%2")
                      .arg(err.offset)
                      .arg(err.errorString());
        return p;
    }
    if (!doc.isObject()) {
        p.error = QStringLiteral("顶层不是对象");
        return p;
    }

    const QJsonObject root = doc.object();
    const QString schema = root.value(QStringLiteral("schema")).toString();
    if (schema != QLatin1String("mcupack/1")) {
        p.error = QStringLiteral("不是 mcupack/1（读到 \"%1\"）").arg(schema);
        return p;
    }

    p.projectName = root.value(QStringLiteral("projectName")).toString();

    const QJsonObject dev = root.value(QStringLiteral("device")).toObject();
    p.deviceName = dev.value(QStringLiteral("name")).toString();
    p.devicePack = dev.value(QStringLiteral("pack")).toString();
    p.devicePackPath = toSlash(dev.value(QStringLiteral("packPath")).toString());
    p.cpu = dev.value(QStringLiteral("cpu")).toString();
    p.coreHeader = dev.value(QStringLiteral("coreHeader")).toString();
    p.svdPath = dev.value(QStringLiteral("svd")).toString();
    if (p.deviceName.isEmpty()) {
        p.error = QStringLiteral("device.name 为空（生成的 json 不完整）");
        return p;
    }
    if (p.projectName.isEmpty()) {
        // v2.22 之前的生成器只在 device 段写字号，顶层没有 projectName。
        // 这里不能"容忍"：Run 配置要靠它拼 <构建目录>/<projectName> 找产物。
        p.error = QStringLiteral("顶层 projectName 为空（v2.22 之前生成的旧工程，用当前生成器重生成一次）");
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

    const QJsonObject link = root.value(QStringLiteral("link")).toObject();
    p.ldScript = toSlash(link.value(QStringLiteral("script")).toString());
    p.stackSize = toU32(link.value(QStringLiteral("stackSize")));
    p.heapSize = toU32(link.value(QStringLiteral("heapSize")));
    // v2.61 ⑦：调整分区重挂 ld 要用（旧工程没这两键 → 默认值，与生成端语义一致）
    p.ramSizeOverride = toU32(link.value(QStringLiteral("ramSizeOverride")));
    p.useRam2 = link.value(QStringLiteral("useRam2")).toBool();

    const QJsonObject rt = root.value(QStringLiteral("runtime")).toObject();
    p.hseHz = toU32(rt.value(QStringLiteral("hseHz")));
    p.interruptCount = rt.value(QStringLiteral("interrupts")).toInt();
    p.printfUart = rt.value(QStringLiteral("printfUart")).toString();
    const QJsonObject led = rt.value(QStringLiteral("led")).toObject();
    p.ledPort = led.value(QStringLiteral("port")).toString();
    p.ledPin = led.contains(QStringLiteral("pin")) ? led.value(QStringLiteral("pin")).toInt() : -1;
    p.ledActiveLow = led.value(QStringLiteral("activeLow")).toBool();

    // v2.22 之前生成的工程没有 debug 段：保留结构体默认值，不报错
    const QJsonObject dbg = root.value(QStringLiteral("debug")).toObject();
    if (!dbg.isEmpty()) {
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
    }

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
    dbg[QStringLiteral("runAfterFlash")] = debug.runAfterFlash;
    dbg[QStringLiteral("resetType")] = debug.resetType;
    return dbg;
}

bool McuProject::updateDebug(const QString &path, const McuProjectDebug &debug, QString *error)
{
    const auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("打不开 %1").arg(path));
    QJsonParseError err{};
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    file.close();
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return fail(QStringLiteral("JSON 解析失败（偏移 %1）：%2").arg(err.offset).arg(err.errorString()));

    QJsonObject root = doc.object();
    root.insert(QStringLiteral("debug"), debugSectionToJson(debug));
    doc.setObject(root);

    // QSaveFile 原子写：写一半崩了也不会留半截 json 给下次读
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("写不开 %1").arg(path));
    out.write(doc.toJson(QJsonDocument::Indented).replace("\n", "\r\n"));
    if (!out.commit())
        return fail(QStringLiteral("提交 %1 失败").arg(path));
    return true;
}

} // namespace McuPack::App
