// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.13.2 / §6.13.5：工具 → 选项 → MCU Pack 的设置页。
//
// 分层纪律：
//   * 本类只做"绑字段 + 校验 + 写回 SettingsStore"，不拼 CMake 文本、不写工程文件。
//   * 所有键读写都经 App::SettingsStore，页面里不出现 QSettings / 键名。
//   * 诊断按钮不写真实设置：先把界面上的待生效值灌进一个临时 QSettings，
//     再跑 App::EnvironmentCheck —— 否则"改完还没 Apply 就想诊断"会得到旧结论。

#pragma once

#include <coreplugin/dialogs/ioptionspage.h>

#include <QByteArray>

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Internal {

class McuPackOptionsWidget;

class McuPackOptionsPage : public Core::IOptionsPage
{
public:
    explicit McuPackOptionsPage(App::SettingsStore *store);
    ~McuPackOptionsPage() override;

private:
    App::SettingsStore *m_store = nullptr;   // 不持有，插件持有的
};

} // namespace McuPack::Internal
