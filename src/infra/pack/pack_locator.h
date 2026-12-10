// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.6 第 2 步 / §6.13.5：PackLocator —— 扫 packs/roots，建 pack 列表与器件索引。
//
// 归属（M59 裁定 2026-11-09）：infra/pack。它读文件、开 zip，属 L1；app 层只编排。
//
// 纪律：
//   * 页面里不许解压/读 zip；解压读包只在 infra::PackArchive（本模块调用它）。
//   * 索引按 (路径, 大小, mtime) 缓存，用户换 pack 不必重启 IDE。
//   * 只读、无 QObject、不弹窗 —— 可在 CLI 与单测里直接跑。

#pragma once

#include "devicedescriptor.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

namespace McuPack::Infra {

struct PackEntry
{
    QString path;          // .pack 绝对路径
    QString fileName;      // 文件名（下拉框显示用）
    QString packName;      // 来自 pdsc：Keil.STM32F1xx_DFP
    QString version;       // 来自 pdsc：2.4.0
    QString vendor;
    int deviceCount = 0;
    QString error;         // 打不开/没 pdsc/解析失败的原因；空 = 可用
    QString reader;        // 空 = QZipReader；非空 = 退回的外部解压工具名（诊断用）

    bool isUsable() const { return error.isEmpty() && deviceCount > 0; }
    QString displayName() const;   // "STM32F1xx_DFP 2.4.0（95 器件）"
    QString summary() const;
};

class PackLocator
{
public:
    explicit PackLocator(const QStringList &roots = {});

    void setRoots(const QStringList &roots);
    QStringList roots() const { return m_roots; }

    // 扫全部根目录下的 *.pack（递归）。refresh=false 时复用上次结果。
    // v2.128：当前线程被打断（QThread::isInterruptionRequested）时提前返回空
    // 清单、且不缓存半截状态（m_scanned 保持 false，可重扫）；GUI/CLI 线程
    // 恒不打断，行为不变。
    QVector<PackEntry> packs(bool refresh = false);

    // 器件索引（懒加载 + 缓存）；失败返回 nullptr，原因见 lastError()。
    // 指针契约（R-P2 批3 钉死）：返回值指向 m_cache（QHash<QString, CachedIndex>）
    // 内元素的 index 成员。Qt 6 的 QHash 是开放寻址扁平表，新键 insert 触发 rehash
    // 时元素会被搬动 —— 所以这个指针只在"当次取、立即解引用"的用法下有效
    // （deviceNames / packsContaining / packs_probe / 单测全是这个用法）；不得跨
    // 本 locator 的任何变更调用持有（对未缓存路径调 deviceIndex、primeIndex 新
    // 键、setRoots 清缓存、packs(true) 重扫回填都算变更）。需要长存就拷贝
    // DeviceIndex 值（全 QString/QVector，COW，拷贝近乎免费）。
    const Domain::DeviceIndex *deviceIndex(const QString &packPath);

    // v2.29：页面在工作线程用独立实例解析 zip，再回到主线程 prime —— 之后
    // deviceIndex() 就是纯缓存命中，UI 线程不再解包（不再解压；指针本身的
    // rehash 失效约束见上方 deviceIndex 注释）。
    bool hasCachedIndex(const QString &packPath) const;
    void primeIndex(const QString &packPath, const Domain::DeviceIndex &index);
    QStringList deviceNames(const QString &packPath);

    // 在所有已扫到的 pack 里按器件名/订购型号找（返回命中的 pack 路径）
    QStringList packsContaining(const QString &deviceNameOrVariant);

    QString lastError() const { return m_lastError; }

private:
    struct CachedIndex
    {
        qint64 size = -1;
        qint64 mtimeMs = -1;
        Domain::DeviceIndex index;
        bool valid = false;
    };

    void ensureScanned();
    // 单个 pack 形态（zip 文件或解压目录）的"打开→找 pdsc→解析→入列"，zip 与
    // 目录两条发现路径共用。返回是否已被打断（打断时半截结果不入缓存）。
    bool examinePackPath(const QString &root, const QString &path, QStringList &seen);
    // 解压落库布局发现：<root>/<vendor>/<pack>/<version>/ 直下含 *.pdsc 的版本目录
    void scanExtractedLayout(const QString &root, QStringList &seen);

    QStringList m_roots;
    QVector<PackEntry> m_packs;
    bool m_scanned = false;
    QString m_lastError;
    QHash<QString, CachedIndex> m_cache;   // key = 绝对路径
};

} // namespace McuPack::Infra
