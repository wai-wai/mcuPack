// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "install_pack.h"

#include "error_codes.h"
#include "installed_packs.h"
#include "mcupacktr.h"
#include "pack/pack_archive.h"
#include "pdsc_reader.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace McuPack::App {

using McuPack::Domain::DeviceIndex;
using McuPack::Domain::PdscReader;
using McuPack::Infra::PackArchive;

InstallPackOutcome installPackFromFile(const QString &packFile, const QString &packsRoot,
                                       qint64 expectedSize,
                                       const std::function<void(const QString &)> &status,
                                       const QString &expectedSha256)
{
    InstallPackOutcome out;
    const auto fail = [&out](const QString &msg) {
        out.error = msg;
        return out;
    };

    const QFileInfo fi(packFile);
    if (!fi.isFile())
        return fail(Tr::tr("pack 文件不存在：%1").arg(packFile));

    // ---- 校验链 ①：文件大小与索引声明一致（手动 URL / 本地文件无声明则跳过）----
    const qint64 actualSize = fi.size();
    if (expectedSize >= 0 && actualSize != expectedSize) {
        return fail(Tr::tr("文件大小不符：实际 %1 字节，索引声明 %2 字节（下载可能不完整）")
                        .arg(actualSize)
                        .arg(expectedSize));
    }

    // ---- 校验链 ②：zip 可打开 ----
    if (status)
        status(Tr::tr("正在打开 pack…"));
    PackArchive archive(packFile);
    if (!archive.isOpen())
        return fail(Tr::tr("%1无法打开 pack（不是有效的 zip 包？）：%2")
                        .arg(Domain::errorTag(QStringLiteral("MCU-E003")), archive.errorString()));

    // ---- 校验链 ③：根目录找得到 .pdsc ----
    const QString pdscEntry = archive.findPdsc();
    if (pdscEntry.isEmpty())
        return fail(Tr::tr("%1pack 里没有找到 .pdsc 描述文件，无法入库")
                        .arg(Domain::errorTag(QStringLiteral("MCU-E003"))));

    // ---- 校验链 ④：pdsc 可解析（顺带拿到 vendor/pack/version 三个落库事实）----
    if (status)
        status(Tr::tr("正在解析 %1…").arg(pdscEntry));
    QString parseError;
    const QByteArray pdscBytes = archive.read(pdscEntry);
    if (pdscBytes.isEmpty())
        return fail(Tr::tr("读取 %1 失败：%2").arg(pdscEntry, archive.lastError()));
    const DeviceIndex index = PdscReader::parse(pdscBytes, &parseError);
    if (!parseError.isEmpty() || index.vendor.isEmpty() || index.packName.isEmpty()
        || index.packVersion.isEmpty()) {
        return fail(parseError.isEmpty()
                        ? Tr::tr("pdsc 缺少 vendor/pack/version，无法确定落库位置")
                        : parseError);
    }
    out.vendor = index.vendor;
    out.pack = index.packName;
    out.version = index.packVersion;

    // R2：三个落库目录组件都来自外部 pdsc 原文——不做白名单就等于把
    // packsRoot 的出口交给包作者（../ 越界解包 + 失败分支越界删树）。
    // 白名单口径：字母数字开头、可见 ASCII 限定集，长度 ≤64；
    // 分隔符/冒号/反斜杠全不在集合内，".." 首字符非字母数字天然拒绝。
    const QRegularExpression pathComponentRe(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_. +()-]{0,63}$"));
    for (const QString &comp : { index.vendor, index.packName, index.packVersion }) {
        if (!pathComponentRe.match(comp).hasMatch()) {
            return fail(Tr::tr("pdsc 的 vendor/pack/version 含非法字符，拒绝落库：\"%1\"")
                            .arg(comp));
        }
    }

    // v2.53：无 <device> 的 pdsc 是合法的驱动/中间件包（mdwpack 类，商店里存在）。
    // 照常落库，但带 warning 让调用方提示——不静默。
    if (index.devices.isEmpty())
        out.warning = Tr::tr("该包不含器件描述（驱动/中间件包），已安装但不会出现在器件向导的器件列表里");

    // ---- 落库位置与重复安装拦截（版本目录并存，不覆盖）----
    const QDir root(packsRoot);
    const QString installDir = root.filePath(
        QStringLiteral("%1/%2/%3").arg(index.vendor, index.packName, index.packVersion));
    if (QFileInfo::exists(installDir))
        return fail(Tr::tr("该版本已安装：%1").arg(installDir));

    // ---- 解压全部条目（extractEntry 自带 M5 zip-slip 防护）----
    if (status)
        status(Tr::tr("正在解压到 %1…").arg(installDir));
    const QStringList entries = archive.filePaths();
    QDir().mkpath(installDir);
    for (const QString &entry : entries) {
        QString extractError;
        if (!archive.extractEntry(entry, installDir, &extractError)) {
            // D4：半截解压的残目录必须清掉——判重在解压前，残目录留着会让
            // 重装同版本永久命中"已安装"判重，坏状态无法自愈
            QDir(installDir).removeRecursively();
            return fail(Tr::tr("解压 %1 失败：%2").arg(entry, extractError));
        }
    }

    // ---- 校验链 ⑤：sha256（算完记进已装索引；有期望摘要来源才比对）----
    // R-P2 追踪结论：期望摘要当前无任何来源——商店索引（Keil index.pidx）的
    // <pdsc> 属性只有 vendor/name/version/url/date/size，不带每包 sha256；
    // PackDownloader / Aria2Downloader 下载层也不校验摘要。所以商店与本地两条
    // 安装路径都传空 expectedSha256 = 只算只记（摘要落 installed.json 供迁移/
    // 排查）。比对分支为未来带摘要的索引源预留：非空即启用。
    if (status)
        status(Tr::tr("正在计算 sha256…"));
    QFile packIo(packFile);
    if (!packIo.open(QIODevice::ReadOnly))
        return fail(Tr::tr("无法读回 pack 计算 sha256：%1").arg(packFile));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    constexpr qint64 kChunk = 1LL << 20;
    while (!packIo.atEnd())
        hash.addData(packIo.read(kChunk));
    out.sha256 = QString::fromLatin1(hash.result().toHex());
    if (!expectedSha256.trimmed().isEmpty()) {
        const QString expected = expectedSha256.trimmed().toLower();
        if (out.sha256 != expected) {
            // 摘要不符 = 包被篡改/半截：残目录必须清掉（同 D4——判重在解压前，
            // 残目录留着会让重装正确版本永久命中「已安装」，坏状态无法自愈）
            QDir(installDir).removeRecursively();
            return fail(Tr::tr("sha256 校验不符：实际 %1…，期望 %2…（安装已回滚）")
                            .arg(out.sha256.left(16), expected.left(16)));
        }
    }
    out.installDir = QDir(installDir).absolutePath();

    // ---- 登记已装索引 ----
    InstalledPackRecord record;
    record.vendor = out.vendor;
    record.pack = out.pack;
    record.version = out.version;
    record.sha256 = out.sha256;
    record.installedAt = QDateTime::currentDateTime().toString(Qt::ISODate);
    record.url = QStringLiteral("file://%1").arg(QDir::fromNativeSeparators(fi.absoluteFilePath()));
    QString regError;
    if (!InstalledPacks::upsert(packsRoot, record, &regError)) {
        // 目录已落库但登记失败：如实报告，下次装同版本会触发"已安装"而非坏状态
        return fail(regError);
    }
    return out;
}

} // namespace McuPack::App
