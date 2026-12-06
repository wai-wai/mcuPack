// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "theme_palette.h"

#include <QApplication>
#include <QColor>
#include <QPalette>

namespace McuPack::Ui {

namespace {

// 全插件唯一允许的 hex 色常量点（test_layering v2166UiThemeSemanticColors 白名单）。
// 亮色档 = v2.165 及更早散落各页的硬编码值，逐字节一致。
QColor lightError()   { return QColor(0xc0, 0x39, 0x2b); }   // #c0392b
QColor lightWarning() { return QColor(0xb8, 0x86, 0x0b); }   // #b8860b
QColor lightSuccess() { return QColor(0x1e, 0x84, 0x49); }   // #1e8449
QColor lightNote()    { return QColor(0x7f, 0x8c, 0x8d); }   // #7f8c8d
// 暗色档：GitHub Dark 系——深底上的可读变体（v2.166 定盘 §6.6.25）
QColor darkError()    { return QColor(0xff, 0x7b, 0x72); }   // #ff7b72
QColor darkWarning()  { return QColor(0xe3, 0xb3, 0x41); }   // #e3b341
QColor darkSuccess()  { return QColor(0x3f, 0xb9, 0x50); }   // #3fb950
QColor darkNote()     { return QColor(0x8b, 0x94, 0x9e); }   // #8b949e

} // namespace

UiThemeColors uiTheme()
{
    const QPalette palette = QApplication::palette();
    const bool dark = palette.color(QPalette::Window).lightness() < 128;
    UiThemeColors c;
    c.error = dark ? darkError() : lightError();
    c.warning = dark ? darkWarning() : lightWarning();
    c.success = dark ? darkSuccess() : lightSuccess();
    c.note = dark ? darkNote() : lightNote();
    return c;
}

QColor statusError()   { return uiTheme().error; }
QColor statusWarning() { return uiTheme().warning; }
QColor statusSuccess() { return uiTheme().success; }
QColor statusNote()    { return uiTheme().note; }

} // namespace McuPack::Ui
