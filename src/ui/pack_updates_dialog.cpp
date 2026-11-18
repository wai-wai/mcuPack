// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mcupacktr.h"
#include "pack_updates_dialog.h"

#include "pack_store_dialog.h"
#include "settings_store.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace McuPack::Internal {

PackUpdatesDialog::PackUpdatesDialog(App::SettingsStore &settings,
                                     const QVector<App::PackUpdate> &updates, QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
    , m_updates(updates)
{
    setWindowTitle(tr("Pack 更新提示"));
    resize(520, 320);

    auto *tip = new QLabel(tr("以下已安装的 pack 在商店索引里有更新的版本（仅提示，不自动更新）："),
                           this);
    tip->setWordWrap(true);

    m_list = new QListWidget(this);
    for (const App::PackUpdate &u : m_updates) {
        m_list->addItem(Tr::tr("%1.%2：已装 %3 → 最新 %4%5")
                            .arg(u.vendor, u.pack, u.installedVersion, u.latestVersion,
                                 u.date.isEmpty() ? QString()
                                                  : QStringLiteral("（%1）").arg(u.date)));
    }

    auto *storeBtn = new QPushButton(tr("打开 Pack 商店…"), this);
    auto *closeBtn = new QPushButton(tr("关闭"), this);

    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(storeBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);

    auto *root = new QVBoxLayout(this);
    root->addWidget(tip);
    root->addWidget(m_list, 1);
    root->addLayout(btnRow);

    connect(storeBtn, &QPushButton::clicked, this, &PackUpdatesDialog::openStore);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
}

void PackUpdatesDialog::openStore()
{
    // 过滤框预设成首个更新项的 pack 名：商店打开即见目标行（§6.8.3「仅提示 + 链接」）
    const QString filter =
        m_updates.isEmpty() ? QString() : m_updates.first().pack;
    McuPack::Ui::PackStoreDialog dialog(m_settings, this, filter);
    connect(&dialog, &McuPack::Ui::PackStoreDialog::packsChanged, this, &QDialog::accept);
    dialog.exec();
}

} // namespace McuPack::Internal
