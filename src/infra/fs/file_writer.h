// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 `infra/fs` → `FileWriter`：写盘这件事归 infra。
//
// 以前它躺在 `project_generator.cpp` 的匿名 namespace 里，签名还顺手往
// `GenerationResult::files` 里塞路径 —— 于是"写文件"和"记账"绑死，
// 谁想复用就得先造一个 GenerationResult。这里只留写盘本身。

#pragma once

#include <QString>

namespace McuPack::Infra {

// 建父目录 + 以 UTF-8 覆盖写 + 长度复核。成功返回 true；失败时把
// 给人看的一句话原因填进 error（可为空指针）。
bool writeTextFile(const QString &path, const QString &text, QString *error = nullptr);

} // namespace McuPack::Infra
