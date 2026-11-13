// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SVD 缓存（P1 外设寄存器视图）：Keil Peripherals 对标 —— 调试会话需要把 pack 里的
// SVD 落到磁盘（QtC 的 Debugger 引擎用 gdb Python 解析文件，不认 zip 内条目）。
// 缓存路径镜像 pack 内相对路径（<projectDir>/mcupack/<svdEntry>），这样同系列不同
// 器件共用一个约定，生成器的 json 里 svd 字段怎么写、缓存就怎么放。

#pragma once

#include <QString>

namespace McuPack::App {

// <projectDir>/mcupack/<svdEntry>；svdEntry 为空或含可疑片段（..、盘符、反斜杠）返回空
QString svdCachePath(const QString &projectDir, const QString &svdEntry);

// 把 packPath 内的 svdEntry 抽到 svdCachePath，返回落盘文件；拿不到返回空并给 *error。
//   svdEntry 为空 → 返回空且 *error 不动（工程本来就不带 SVD，不是错）
//   pack 可用    → 每次重抽（覆盖），pack 换版本后不会拿旧描述
//   pack 不可用  → 已有旧缓存就退回旧缓存（SVD 只影响显示，不影响调试本身）
QString extractSvdToCache(const QString &packPath, const QString &svdEntry,
                          const QString &projectDir, QString *error = nullptr);

} // namespace McuPack::App
