// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.125（M4-1）：再生成预览对话框——只读展示 will-write 清单 + 逐文件 diff，
// 用户确认后才 apply。刻意只摆控件 + 收集"接受/拒绝"，不碰规划逻辑（那在 app use case）。

#pragma once

#include "use_cases/regenerate_project.h"

#include <QDialog>

class QLabel;
class QPlainTextEdit;

namespace McuPack::Internal {

class RegeneratePreviewDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RegeneratePreviewDialog(const App::RegenerationPlan &plan,
                                     QWidget *parent = nullptr);
};

} // namespace McuPack::Internal
