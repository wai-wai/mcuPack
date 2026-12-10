// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pack/pack_locator.h"

#include "mcupacktr.h"

#include "pack/pack_archive.h"
#include "pdsc_reader.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QThread>

#include <algorithm>

namespace McuPack::Infra {

QString PackEntry::displayName() const
{
    if (!error.isEmpty())
        return Tr::tr("%1（%2）").arg(fileName, error);
    return Tr::tr("%1 %2（%3 器件）").arg(packName, version).arg(deviceCount);
}

QString PackEntry::summary() const
{
    if (!error.isEmpty())
        return Tr::tr("%1：%2").arg(fileName, error);
    return Tr::tr("%1 %2  vendor=%3  器件=%4  %5%6")
        .arg(packName, version, vendor)
        .arg(deviceCount)
        .arg(path)
        .arg(reader.isEmpty() ? QString()
                              : Tr::tr("（pdsc 由 %1 解出）").arg(reader));
}

PackLocator::PackLocator(const QStringList &roots)
    : m_roots(roots)
{
}

void PackLocator::setRoots(const QStringList &roots)
{
    if (m_roots == roots)
        return;
    m_roots = roots;
    m_scanned = false;
    m_packs.clear();
    m_cache.clear();
}

void PackLocator::ensureScanned()
{
    if (m_scanned)
        return;

    m_packs.clear();
    m_lastError.clear();

    // v2.128：worker 线程（PackScanTask）打断时提前收场。GUI / CLI 线程永远
    // 不会被 requestInterruption，这里恒 false，无副作用。契约：只有 worker
    // 线程会打断本调用（PackScanTask::stopThread 链路）。
    const auto interrupted = [] {
        return QThread::currentThread()->isInterruptionRequested();
    };
    // 半截结果不入缓存：m_scanned 保持 false，解除打断后 packs(true) 重扫全量
    const auto abandonScan = [this] {
        m_packs.clear();
        m_lastError += Tr::tr("扫描被打断，未完成；");
    };

    QStringList seen;
    for (const QString &root : m_roots) {
        if (interrupted()) {
            abandonScan();
            return;
        }
        const QFileInfo rootInfo(root);
        if (!rootInfo.isDir()) {
            m_lastError += Tr::tr("%1 不是目录；").arg(root);
            continue;
        }
        const QString rootAbs = rootInfo.absoluteFilePath();
        QDirIterator it(rootAbs, {QStringLiteral("*.pack")},
                        QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = QFileInfo(it.next()).absoluteFilePath();
            if (examinePackPath(rootAbs, path, seen))
                return;   // 已 abandonScan，收场
        }

        // v2.181：商店/手动导入的落库形态是解压目录（见 scanExtractedLayout）
        scanExtractedLayout(rootAbs, seen);
        if (interrupted())
            return;
    }

    std::sort(m_packs.begin(), m_packs.end(), [](const PackEntry &a, const PackEntry &b) {
        if (a.packName != b.packName)
            return a.packName < b.packName;
        return a.path < b.path;
    });
    m_scanned = true;
}

bool PackLocator::examinePackPath(const QString &root, const QString &path, QStringList &seen)
{
    // worker 打断快速短路：半截结果不入列（ensureScanned 收场时不缓存）
    if (QThread::currentThread()->isInterruptionRequested())
        return true;
    if (seen.contains(path))
        return false;
    seen << path;

    PackEntry entry;
    entry.path = path;
    // 目录形态用相对路径展示（Keil/Keil.STM32F1xx_DFP/2.4.1），zip 维持文件名
    entry.fileName = QFileInfo(path).isDir()
        ? QDir(root).relativeFilePath(path)
        : QFileInfo(path).fileName();

    Infra::PackArchive archive(path);   // v2.181：zip 与解压目录两形态同口径支持
    if (!archive.isOpen()) {
        entry.error = archive.errorString().isEmpty() ? Tr::tr("无法打开")
                                                      : archive.errorString();
        m_packs << entry;
        return false;
    }
    const QString pdsc = archive.findPdsc();
    if (pdsc.isEmpty()) {
        entry.error = Tr::tr("包内无 .pdsc");
        m_packs << entry;
        return false;
    }
    QString parseError;
    const QByteArray pdscData = archive.read(pdsc);
    if (pdscData.isEmpty()) {
        entry.error = archive.lastError().isEmpty()
            ? Tr::tr("pdsc 读取为空")
            : archive.lastError();
        m_packs << entry;
        return false;
    }
    entry.reader = archive.lastReadMethod();
    const Domain::DeviceIndex index = Domain::PdscReader::parse(pdscData, &parseError);
    if (!parseError.isEmpty()) {
        entry.error = parseError;
        m_packs << entry;
        return false;
    }
    entry.packName = index.packName;
    entry.version = index.packVersion;
    entry.vendor = index.vendor.isEmpty() ? QString() : index.vendor;
    entry.deviceCount = index.count();
    if (entry.deviceCount == 0)
        entry.error = Tr::tr("该包不含器件描述（驱动/中间件包）");   // v2.53 人话

    CachedIndex ci;
    ci.size = QFileInfo(path).size();
    ci.mtimeMs = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    ci.index = index;
    ci.valid = true;
    m_cache.insert(path, ci);

    m_packs << entry;
    return false;
}

void PackLocator::scanExtractedLayout(const QString &root, QStringList &seen)
{
    // v2.181：商店/手动导入的落库形态是解压目录 <root>/<vendor>/<pack>/<version>/，
    // 装完缓存 zip 即删——PackLocator 之前只认 *.pack，商店装多少都"扫到 0 个"（E003）。
    // 按落库三级布局发现版本目录；installed.json/store/cache 等非包目录自然落空。
    const QDir rootDir(root);
    for (const QString &vendor : rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir vendorDir(rootDir.filePath(vendor));
        for (const QString &pack : vendorDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QDir packDir(vendorDir.filePath(pack));
            for (const QString &version : packDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                const QString vdir = QFileInfo(packDir.filePath(version)).absoluteFilePath();
                // v2.183：禁用标记——Pack 管理器给版本目录放 .mcupack-disabled，
                // 向导/器件解析扫描直接跳过（管理器自己枚举磁盘不受此限）
                if (QDir(vdir).exists(QStringLiteral(".mcupack-disabled")))
                    continue;
                // 预筛：直下有 *.pdsc 才值得开档案（CMSIS-Pack 规定包根唯一 pdsc，
                // 商店/手动导入的解压结果必然满足；store/cache 等杂质目录被挡在外面）
                if (QDir(vdir).entryList({QStringLiteral("*.pdsc")}, QDir::Files).isEmpty())
                    continue;
                if (examinePackPath(root, vdir, seen))
                    return;   // 打断：半截不入缓存
            }
        }
    }
}

QVector<PackEntry> PackLocator::packs(bool refresh)
{
    if (refresh)
        m_scanned = false;
    ensureScanned();
    return m_packs;
}

const Domain::DeviceIndex *PackLocator::deviceIndex(const QString &packPath)
{
    const QString path = QFileInfo(packPath).absoluteFilePath();
    const QFileInfo fi(path);
    if (!fi.exists()) {
        m_lastError = Tr::tr("pack 不存在：%1").arg(path);
        return nullptr;
    }

    const qint64 size = fi.size();
    const qint64 mtimeMs = fi.lastModified().toMSecsSinceEpoch();

    auto it = m_cache.find(path);
    if (it != m_cache.end() && it->valid && it->size == size && it->mtimeMs == mtimeMs)
        return &it->index;

    Infra::PackArchive archive(path);
    if (!archive.isOpen()) {
        m_lastError = archive.errorString();
        return nullptr;
    }
    const QString pdsc = archive.findPdsc();
    if (pdsc.isEmpty()) {
        m_lastError = Tr::tr("包内无 .pdsc：%1").arg(path);
        return nullptr;
    }
    QString parseError;
    const Domain::DeviceIndex index = Domain::PdscReader::parse(archive.read(pdsc), &parseError);
    if (!parseError.isEmpty()) {
        m_lastError = parseError;
        return nullptr;
    }

    CachedIndex ci;
    ci.size = size;
    ci.mtimeMs = mtimeMs;
    ci.index = index;
    ci.valid = true;
    m_cache.insert(path, ci);
    // 刚 insert 完，地址本调用内有效；跨调用的 rehash 失效约束见头文件 deviceIndex 注释
    return &m_cache[path].index;
}

bool PackLocator::hasCachedIndex(const QString &packPath) const
{
    const QString path = QFileInfo(packPath).absoluteFilePath();
    const QFileInfo fi(path);
    if (!fi.exists())
        return false;
    const auto it = m_cache.constFind(path);
    return it != m_cache.constEnd() && it->valid
        && it->size == fi.size() && it->mtimeMs == fi.lastModified().toMSecsSinceEpoch();
}

void PackLocator::primeIndex(const QString &packPath, const Domain::DeviceIndex &index)
{
    const QString path = QFileInfo(packPath).absoluteFilePath();
    const QFileInfo fi(path);
    CachedIndex ci;
    ci.size = fi.size();
    ci.mtimeMs = fi.lastModified().toMSecsSinceEpoch();
    ci.index = index;
    ci.valid = true;
    m_cache.insert(path, ci);
}

QStringList PackLocator::deviceNames(const QString &packPath)
{
    QStringList names;
    if (const Domain::DeviceIndex *index = deviceIndex(packPath)) {
        names.reserve(index->devices.size());
        for (const Domain::DeviceDescriptor &d : index->devices)
            names << d.name;
    }
    return names;
}

QStringList PackLocator::packsContaining(const QString &deviceNameOrVariant)
{
    QStringList hits;
    ensureScanned();
    for (const PackEntry &entry : m_packs) {
        if (!entry.isUsable())
            continue;
        if (const Domain::DeviceIndex *index = deviceIndex(entry.path)) {
            if (index->find(deviceNameOrVariant))
                hits << entry.path;
        }
    }
    return hits;
}

} // namespace McuPack::Infra
