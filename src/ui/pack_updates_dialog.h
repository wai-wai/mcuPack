// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// §6.8.7 M70-①（v2.54）：已装 pack 的更新提示对话框。
//
// 只读清单 +「打开 Pack 商店…」（把商店过滤框预设成首个更新项的 pack 名）；
// §6.8.3 更新规则不变：仅提示 + 链接，更新动作由用户在商店里确认，绝不自动装。

#pragma once

#include "use_cases/check_pack_updates.h"

#include <QDialog>
#include <QVector>

class QListWidget;

namespace McuPack::App {
class SettingsStore;
}

// 与 tool_center_dialog / pack_store_dialog 同命名空间（ide/menu_actions 无需限定名）
namespace McuPack::Internal {

class PackUpdatesDialog : public QDialog
{
    Q_OBJECT

public:
    PackUpdatesDialog(App::SettingsStore &settings, const QVector<App::PackUpdate> &updates,
                      QWidget *parent = nullptr);

private:
    void openStore();

    App::SettingsStore &m_settings;
    QVector<App::PackUpdate> m_updates;
    QListWidget *m_list = nullptr;
};

} // namespace McuPack::Internal
