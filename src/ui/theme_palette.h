// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 语义状态色（v2.166，M41-①）：错误/警告/成功/灰注四色按 IDE 亮/暗主题自适应。
// 为什么在 ui 层自己造而不是用 Utils::CreatorTheme：mcupack_ui 只链 Qt6::Widgets
// （对 ui 层禁 include coreplugin 头的强制检查，见 src/CMakeLists.txt），拿不到
// QtC 的主题色；QApplication::palette() 由 QtC 按主题设置，窗口色亮度即可判亮/暗。
// 页面每次 setStyleSheet / 拼 span 时取值——向导页随打开重建、设置页随刷新重渲染，
// 无需监听主题切换。

#pragma once

#include <QColor>

namespace McuPack::Ui {

struct UiThemeColors
{
    QColor error;    // 状态行/红字提示（错误、拦停）
    QColor warning;  // 黄字提示（可继续但要注意）
    QColor success;  // 绿字提示（就绪、通过）
    QColor note;     // 灰字注释（说明、非阻断）
};

// 以当前 QApplication palette 推亮/暗主题并返回对应语义色。
// 亮色档 = 历史硬编码常量逐字节不变（回归零风险）；暗色档 = 亮变体（GitHub Dark 系）。
UiThemeColors uiTheme();

// 四个语义色的便捷取值（= uiTheme() 对应字段），调用点少一层成员访问。
QColor statusError();
QColor statusWarning();
QColor statusSuccess();
QColor statusNote();

// 状态行样式表片段（`color:#rrggbb;`），各页 setStyleSheet 共用同一拼装逻辑。
inline QString statusStyle(const QColor &c)
{
    return QStringLiteral("color:%1;").arg(c.name(QColor::HexRgb));
}

} // namespace McuPack::Ui
