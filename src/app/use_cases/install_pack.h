// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M69-①：安装一个 pack 文件（校验链 → 解压落库 → 登记已装索引）。
//
// 用例层（§5.2）：无 QObject、无 UI，输入"本地 .pack 文件"输出结果——
// 在线下载是 PackStoreTask 的壳（事件循环等 PackDownloader），装的动作全在这。
//
// 校验链（§6.8.5 F.2 顺序，任一失败即拒绝入库）：
//   文件大小 == 索引声明（size<0 未知则跳过）
//   → PackArchive 可打开 → findPdsc 找得到 → PdscReader::parse 可解析
//   → QCryptographicHash::Sha256（expectedSha256 非空才比对；不符即回滚拒绝）
//
// 落库规则（§6.8.3）：packs/<vendor>/<pack>/<version>/，版本目录并存不覆盖；
// 目标版本目录已存在 → 直接报「该版本已安装」，不动磁盘。

#pragma once

#include <QString>

#include <functional>

namespace McuPack::App {

struct InstallPackOutcome
{
    QString error;         // 空 = 成功
    QString warning;       // 空 = 无警告（v2.53：无器件描述的驱动/中间件包装上了也提示）
    QString vendor;        // 来自 pdsc（安装落库目录也用它）
    QString pack;
    QString version;
    QString installDir;    // packs/<vendor>/<pack>/<version> 绝对路径
    QString sha256;
};

// status 为可选阶段回调（给任务壳发「正在校验…」之类的人话文本）
// expectedSha256 为期望摘要（十六进制 hex，大小写不敏感）：
//   空串 = 无期望摘要来源（商店索引 Keil index.pidx 不携带每包 sha256，
//   下载层也不校验摘要；本地文件安装同理）——只算只记，不比对。
//   非空 = 算完即比对，不符回滚拒绝入库（供未来带摘要的索引源接入）。
InstallPackOutcome installPackFromFile(const QString &packFile, const QString &packsRoot,
                                       qint64 expectedSize = -1,
                                       const std::function<void(const QString &)> &status = {},
                                       const QString &expectedSha256 = QString());

} // namespace McuPack::App
