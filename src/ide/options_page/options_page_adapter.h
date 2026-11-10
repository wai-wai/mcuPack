// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §5.2 `ide/options_page` → `OptionsPageAdapter`（v2.32）。
//
// 为什么要有这一层：`Core::IOptionsPage` 和 `Core::IOptionsPageWidget` 是 IDE 类型，
// 而 §5.1 规定 IDE 类型只许出现在 `ide/`。界面本身是纯 Qt Widgets（`ui/`），
// 这里只做两件事：把 IDE 的 apply/cancel/isDirty 转发给它，以及注册分类与关键字。
//
// 好处是可验证的而不是口头的：`ui/settings_page/` 下现在一个 coreplugin 头都不 include。

#pragma once

#include <coreplugin/dialogs/ioptionspage.h>

namespace McuPack::App {
class SettingsStore;
}

namespace McuPack::Internal {

class McuPackOptionsPage : public Core::IOptionsPage
{
public:
    explicit McuPackOptionsPage(App::SettingsStore *store);
    ~McuPackOptionsPage() override;

private:
    App::SettingsStore *m_store = nullptr;   // 不持有，插件持有的
};

} // namespace McuPack::Internal
