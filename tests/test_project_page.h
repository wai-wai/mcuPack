// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 工程向导第 1 页的真控件测试（M50 路径检查）。
// 拦截规则本体在 project_page.cpp 的匿名命名空间，这里从 UI 进去测：
// 真往输入框里打非 ASCII / 结尾点 / 超长路径，断言 isComplete 与状态栏联动。
// 控件树建在 offscreen 平台上（同 test_partition_page）。

#pragma once

#include <QObject>

class TestProjectPage : public QObject
{
    Q_OBJECT

private slots:
    void asciiPathIsQuietAndComplete();
    void nonAsciiPathWarnsAndCompletes();   // v2.156：B11 关满，阻断降级为警示
    void trailingDotInPathBlocks();
    void spaceInPathBlocks();
    void overlongPathBlocks();
    void moderatelyLongPathWarns();
};
